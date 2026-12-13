#include "infrastructure/win32/recycle_bin.h"

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <knownfolders.h>
#include <wrl/client.h>

#include <cstdio>
#include <cwchar>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace wsc {
    namespace {
        using Microsoft::WRL::ComPtr;

        // sherrors.h의 COPYENGINE_E_USER_CANCELLED다. 그 헤더를 끌어오지 않으려고 값만 둔다.
        constexpr HRESULT copy_engine_user_cancelled { static_cast<HRESULT>(0x80270000L) };

        class handle_owner
        {
        public:
            explicit handle_owner(const HANDLE handle)
                : handle_ { handle }
            {
            }

            handle_owner(const handle_owner&) = delete;
            handle_owner& operator=(const handle_owner&) = delete;

            ~handle_owner()
            {
                if (valid())
                    CloseHandle(handle_);
            }

            [[nodiscard]] HANDLE get() const noexcept
            {
                return handle_;
            }

            [[nodiscard]] bool valid() const noexcept
            {
                return handle_ != nullptr
                    && handle_ != INVALID_HANDLE_VALUE;
            }

        private:
            HANDLE handle_ { INVALID_HANDLE_VALUE };
        };

        // 이미 MTA로 초기화된 스레드에서는 RPC_E_CHANGED_MODE가 돌아온다. 그때 CoUninitialize를 부르면
        // 남의 초기화를 풀어 버리므로 성공했을 때만 짝을 맞춘다.
        class com_apartment
        {
        public:
            com_apartment()
                : result_ { CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE) }
            {
            }

            com_apartment(const com_apartment&) = delete;
            com_apartment& operator=(const com_apartment&) = delete;

            ~com_apartment()
            {
                if (SUCCEEDED(result_))
                    CoUninitialize();
            }

            [[nodiscard]] HRESULT result() const noexcept
            {
                return result_;
            }

        private:
            HRESULT result_ { E_FAIL };
        };

        [[nodiscard]] std::u8string to_utf8(const std::wstring_view text)
        {
            if (text.empty())
                return {};

            const int size {
                WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr)
            };
            if (size <= 0)
                return {};

            std::string bytes(static_cast<std::size_t>(size), '\0');
            WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), bytes.data(), size, nullptr, nullptr);
            return std::u8string { bytes.begin(), bytes.end() };
        }

        [[nodiscard]] std::u8string with_code(const std::u8string_view text, const HRESULT hresult)
        {
            char buffer[32] {};
            std::snprintf(buffer, sizeof(buffer), " (HRESULT 0x%08lX)", static_cast<unsigned long>(hresult));
            std::u8string output { text };
            for (const char* cursor { buffer }; *cursor != '\0'; ++cursor)
                output.push_back(static_cast<char8_t>(*cursor));
            return output;
        }

        [[nodiscard]] std::uint32_t win32_error_of(const HRESULT hresult)
        {
            if (HRESULT_FACILITY(hresult) == FACILITY_WIN32)
                return static_cast<std::uint32_t>(HRESULT_CODE(hresult));
            return 0;
        }

        // HRESULT_FROM_WIN32는 인라인 함수라 case 라벨에 쓸 수 없어 if로 고른다.
        [[nodiscard]] std::u8string_view hint_for(const HRESULT hresult)
        {
            if (hresult == HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION)
                || hresult == HRESULT_FROM_WIN32(ERROR_LOCK_VIOLATION))
                return u8"다른 프로그램이 사용 중인 파일이 있어 옮기지 못했습니다.";
            if (hresult == E_ACCESSDENIED)
                return u8"권한이 없어 옮기지 못했습니다.";
            if (hresult == HRESULT_FROM_WIN32(ERROR_CANCELLED)
                || hresult == copy_engine_user_cancelled)
                return u8"사용자가 취소했습니다.";
            if (hresult == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)
                || hresult == HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND)
                || hresult == HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE))
                return u8"경로를 찾지 못했거나 경로가 너무 깁니다.";
            return u8"휴지통으로 보내지 못했습니다.";
        }

        // 파일 시스템 함수에는 `\\?\` 접두를 붙여 MAX_PATH를 넘는 경로도 다룬다. 셸에는 접두 없는 경로를 준다.
        [[nodiscard]] std::wstring to_extended(const std::wstring_view path)
        {
            if (path.starts_with(LR"(\\?\)"))
                return std::wstring { path };
            if (path.starts_with(LR"(\\)"))
                return LR"(\\?\UNC\)" + std::wstring { path.substr(2) };
            return LR"(\\?\)" + std::wstring { path };
        }

        [[nodiscard]] std::wstring strip_extended(std::wstring path)
        {
            if (path.starts_with(LR"(\\?\UNC\)"))
                return L"\\\\" + path.substr(8);
            if (path.starts_with(LR"(\\?\)"))
                return path.substr(4);
            return path;
        }

        [[nodiscard]] std::wstring trim_separator(std::wstring path)
        {
            while (path.size() > 3
                && path.back() == L'\\')
                path.pop_back();
            return path;
        }

        [[nodiscard]] bool equals_ignore_case(const std::wstring_view left, const std::wstring_view right)
        {
            if (left.size() != right.size())
                return false;
            if (left.empty())
                return true;
            return CompareStringOrdinal(
                left.data(), static_cast<int>(left.size())
                , right.data(), static_cast<int>(right.size())
                , TRUE
            ) == CSTR_EQUAL;
        }

        // `C:\ws`가 `C:\ws2`의 조상으로 잡히지 않게 구분자 경계까지 본다.
        [[nodiscard]] bool is_same_or_under(const std::wstring_view child, const std::wstring_view parent)
        {
            if (parent.empty()
                || child.size() < parent.size()
                || !equals_ignore_case(child.substr(0, parent.size()), parent))
                return false;
            return child.size() == parent.size()
                || parent.back() == L'\\'
                || child[parent.size()] == L'\\';
        }

        [[nodiscard]] bool is_strictly_under(const std::wstring_view child, const std::wstring_view parent)
        {
            return child.size() > parent.size()
                && is_same_or_under(child, parent);
        }

        [[nodiscard]] std::wstring_view relative_part(const std::wstring_view child, const std::wstring_view parent)
        {
            std::wstring_view rest { child.substr(parent.size()) };
            while (!rest.empty()
                && rest.front() == L'\\')
                rest.remove_prefix(1);
            return rest;
        }

        [[nodiscard]] bool has_bad_component(const std::wstring_view path)
        {
            if (path.find(L'/') != std::wstring_view::npos)
                return true;

            std::size_t start { 0 };
            while (start <= path.size())
            {
                std::size_t end { path.find(L'\\', start) };
                if (end == std::wstring_view::npos)
                    end = path.size();
                const std::wstring_view component { path.substr(start, end - start) };
                if (component == L"."
                    || component == L"..")
                    return true;
                // Win32 경로 해석은 끝의 점·공백을 떼어 버린다. `\\?\`로 검사한 `a.`와 셸이 지울 `a`가 다른 항목이 된다.
                if (!component.empty()
                    && (component.back() == L'.' || component.back() == L' '))
                    return true;
                // 드라이브 문자 뒤가 아닌 `:`는 대체 데이터 스트림이나 장치 이름이다. 스캐너가 만든 이름에는 없다.
                const std::size_t colon { component.find(L':') };
                if (colon != std::wstring_view::npos
                    && !(start == 0 && colon == 1 && component.size() == 2))
                    return true;
                start = end + 1;
            }
            return false;
        }

        [[nodiscard]] bool has_git_component(const std::wstring_view relative)
        {
            std::size_t start { 0 };
            while (start <= relative.size())
            {
                std::size_t end { relative.find(L'\\', start) };
                if (end == std::wstring_view::npos)
                    end = relative.size();
                if (equals_ignore_case(relative.substr(start, end - start), L".git"))
                    return true;
                start = end + 1;
            }
            return false;
        }

        [[nodiscard]] bool is_absolute(const std::wstring_view path)
        {
            return path.starts_with(L"\\\\")
                || (path.size() >= 3
                    && path[1] == L':'
                    && path[2] == L'\\');
        }

        struct final_path_result
        {
            std::optional<std::wstring> path {};
            DWORD attributes { 0 };
            DWORD error { ERROR_SUCCESS };
        };

        // TOCTOU를 줄이려고 속성과 실제 경로를 같은 핸들에서 읽는다.
        // follow_last가 false면 마지막 구성 요소가 링크여도 따라가지 않고 링크 자체를 연다.
        [[nodiscard]] final_path_result read_final_path(const std::wstring_view path, const bool follow_last)
        {
            final_path_result output {};
            DWORD flags { FILE_FLAG_BACKUP_SEMANTICS };
            if (!follow_last)
                flags |= FILE_FLAG_OPEN_REPARSE_POINT;

            const handle_owner handle {
                CreateFileW(
                    to_extended(path).c_str()
                    , FILE_READ_ATTRIBUTES
                    , FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE
                    , nullptr
                    , OPEN_EXISTING
                    , flags
                    , nullptr
                )
            };
            if (!handle.valid())
            {
                output.error = GetLastError();
                return output;
            }

            BY_HANDLE_FILE_INFORMATION information {};
            if (!GetFileInformationByHandle(handle.get(), &information))
            {
                output.error = GetLastError();
                return output;
            }
            output.attributes = information.dwFileAttributes;

            std::wstring buffer(MAX_PATH, L'\0');
            for (;;)
            {
                const DWORD length {
                    GetFinalPathNameByHandleW(
                        handle.get()
                        , buffer.data()
                        , static_cast<DWORD>(buffer.size())
                        , FILE_NAME_NORMALIZED | VOLUME_NAME_DOS
                    )
                };
                if (length == 0)
                {
                    output.error = GetLastError();
                    return output;
                }
                if (length < buffer.size())
                {
                    buffer.resize(length);
                    break;
                }
                buffer.resize(length);
            }
            output.path = trim_separator(strip_extended(std::move(buffer)));
            return output;
        }

        [[nodiscard]] std::wstring profile_final_path()
        {
            PWSTR raw { nullptr };
            std::wstring profile {};
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile, 0, nullptr, &raw))
                && raw != nullptr)
                profile = raw;
            CoTaskMemFree(raw);
            if (profile.empty())
                return {};

            const final_path_result resolved { read_final_path(profile, true) };
            return resolved.path.value_or(trim_separator(profile));
        }

        // 폴더 하나를 휴지통으로 보낼 때 셸이 하위 항목마다 PostDeleteItem을 부를 수 있다.
        // 그 경우 자식의 결과가 최상위 결과를 덮지 않도록 최상위는 경로로 가려서 따로 둔다.
        class progress_sink final : public IFileOperationProgressSink
        {
        public:
            explicit progress_sink(std::wstring target)
                : target_ { std::move(target) }
            {
            }

            IFACEMETHODIMP QueryInterface(REFIID riid, void** object) override
            {
                if (object == nullptr)
                    return E_POINTER;
                if (riid == __uuidof(IUnknown)
                    || riid == __uuidof(IFileOperationProgressSink))
                {
                    *object = static_cast<IFileOperationProgressSink*>(this);
                    AddRef();
                    return S_OK;
                }
                *object = nullptr;
                return E_NOINTERFACE;
            }

            IFACEMETHODIMP_(ULONG) AddRef() override
            {
                return ++references_;
            }

            IFACEMETHODIMP_(ULONG) Release() override
            {
                const ULONG remaining { --references_ };
                if (remaining == 0)
                    delete this;
                return remaining;
            }

            IFACEMETHODIMP StartOperations() override
            {
                return S_OK;
            }

            IFACEMETHODIMP FinishOperations(HRESULT) override
            {
                return S_OK;
            }

            IFACEMETHODIMP PreRenameItem(DWORD, IShellItem*, LPCWSTR) override
            {
                return S_OK;
            }

            IFACEMETHODIMP PostRenameItem(DWORD, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override
            {
                return S_OK;
            }

            IFACEMETHODIMP PreMoveItem(DWORD, IShellItem*, IShellItem*, LPCWSTR) override
            {
                return S_OK;
            }

            IFACEMETHODIMP PostMoveItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override
            {
                return S_OK;
            }

            IFACEMETHODIMP PreCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR) override
            {
                return S_OK;
            }

            IFACEMETHODIMP PostCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override
            {
                return S_OK;
            }

            IFACEMETHODIMP PreDeleteItem(DWORD, IShellItem*) override
            {
                return S_OK;
            }

            IFACEMETHODIMP PostDeleteItem(DWORD, IShellItem* item, const HRESULT delete_result, IShellItem* newly_created) override
            {
                ++calls_;
                if (is_target(item))
                {
                    top_seen_ = true;
                    top_result_ = delete_result;
                    top_recycled_ = newly_created != nullptr;
                }
                else if (FAILED(delete_result)
                    && SUCCEEDED(first_child_failure_))
                {
                    first_child_failure_ = delete_result;
                }
                last_result_ = delete_result;
                last_recycled_ = newly_created != nullptr;
                return S_OK;
            }

            IFACEMETHODIMP PreNewItem(DWORD, IShellItem*, LPCWSTR) override
            {
                return S_OK;
            }

            IFACEMETHODIMP PostNewItem(DWORD, IShellItem*, LPCWSTR, LPCWSTR, DWORD, HRESULT, IShellItem*) override
            {
                return S_OK;
            }

            IFACEMETHODIMP UpdateProgress(UINT, UINT) override
            {
                return S_OK;
            }

            IFACEMETHODIMP ResetTimer() override
            {
                return S_OK;
            }

            IFACEMETHODIMP PauseTimer() override
            {
                return S_OK;
            }

            IFACEMETHODIMP ResumeTimer() override
            {
                return S_OK;
            }

            [[nodiscard]] std::uint32_t calls() const noexcept
            {
                return calls_;
            }

            // 최상위 결과가 있으면 그것을, 없으면 마지막 호출을 쓴다. 자식 실패는 성공을 이긴다.
            [[nodiscard]] HRESULT result() const noexcept
            {
                const HRESULT chosen { top_seen_ ? top_result_ : last_result_ };
                if (SUCCEEDED(chosen)
                    && FAILED(first_child_failure_))
                    return first_child_failure_;
                return chosen;
            }

            [[nodiscard]] bool recycled() const noexcept
            {
                return top_seen_ ? top_recycled_ : last_recycled_;
            }

        private:
            ~progress_sink() = default;

            [[nodiscard]] bool is_target(IShellItem* item) const
            {
                if (item == nullptr)
                    return false;

                PWSTR name { nullptr };
                if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &name))
                    || name == nullptr)
                    return false;

                const bool same { equals_ignore_case(trim_separator(name), target_) };
                CoTaskMemFree(name);
                return same;
            }

            ULONG references_ { 1 };
            std::wstring target_ {};
            std::uint32_t calls_ { 0 };
            bool top_seen_ { false };
            HRESULT top_result_ { S_OK };
            bool top_recycled_ { false };
            HRESULT last_result_ { S_OK };
            bool last_recycled_ { false };
            HRESULT first_child_failure_ { S_OK };
        };

        struct sink_release
        {
            void operator()(progress_sink* sink) const
            {
                sink->Release();
            }
        };

        void set_failure(delete_report_item& report, const HRESULT hresult, const std::u8string_view text)
        {
            report.outcome = delete_outcome::failed;
            report.hresult = static_cast<std::int32_t>(hresult);
            report.win32_error = win32_error_of(hresult);
            report.message = with_code(text, hresult);
        }

        void set_skipped(
            delete_report_item& report
            , const delete_skip_reason reason
            , const std::u8string_view text
            , const DWORD error = ERROR_SUCCESS
            , std::wstring detail = {}
        )
        {
            report.outcome = delete_outcome::skipped_revalidation;
            report.skip_reason = reason;
            report.skip_detail = std::move(detail);
            report.win32_error = error;
            if (error != ERROR_SUCCESS)
                report.hresult = static_cast<std::int32_t>(HRESULT_FROM_WIN32(error));
            report.message = std::u8string { text };
        }

        [[nodiscard]] bool path_exists(const std::wstring_view path)
        {
            return GetFileAttributesW(to_extended(path).c_str()) != INVALID_FILE_ATTRIBUTES;
        }

        class find_owner
        {
        public:
            explicit find_owner(const HANDLE handle)
                : handle_ { handle }
            {
            }

            find_owner(const find_owner&) = delete;
            find_owner& operator=(const find_owner&) = delete;

            ~find_owner()
            {
                if (handle_ != INVALID_HANDLE_VALUE)
                    FindClose(handle_);
            }

            [[nodiscard]] HANDLE get() const noexcept
            {
                return handle_;
            }

        private:
            HANDLE handle_ { INVALID_HANDLE_VALUE };
        };

        // 바로 아래 이름을 읽는다. 스캐너와 같이 `.`과 `..`만 뺀다. 빈 폴더는 빈 목록이고, 읽지 못하면 nullopt다.
        [[nodiscard]] std::optional<std::vector<std::wstring>> list_children(const std::wstring_view path)
        {
            WIN32_FIND_DATAW data {};
            const find_owner find {
                FindFirstFileExW((to_extended(path) + L"\\*").c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, 0)
            };
            std::vector<std::wstring> names {};
            if (find.get() == INVALID_HANDLE_VALUE)
            {
                if (GetLastError() == ERROR_FILE_NOT_FOUND)
                    return names;
                return std::nullopt;
            }
            do
            {
                const std::wstring_view name { data.cFileName };
                if (name != L"."
                    && name != L"..")
                    names.emplace_back(name);
            } while (FindNextFileW(find.get(), &data));
            if (GetLastError() != ERROR_NO_MORE_FILES)
                return std::nullopt;
            return names;
        }

        void recycle_one(delete_report_item& report, const std::wstring& path)
        {
            ComPtr<IFileOperation> operation {};
            HRESULT hresult { CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&operation)) };
            if (FAILED(hresult))
            {
                set_failure(report, hresult, u8"셸 파일 작업을 만들지 못했습니다.");
                return;
            }

            // FOF_NOERRORUI를 넣지 않는다(spec 7.6 [결정]). 휴지통 용량을 넘으면 셸이 직접 물어 사용자가 영구 삭제를 고르게 한다.
            hresult = operation->SetOperationFlags(FOF_ALLOWUNDO | FOFX_RECYCLEONDELETE | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING | FOF_SILENT);
            if (FAILED(hresult))
            {
                set_failure(report, hresult, u8"셸 파일 작업 설정에 실패했습니다.");
                return;
            }

            ComPtr<IShellItem> item {};
            hresult = SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item));
            if (FAILED(hresult))
            {
                const std::u8string_view text {
                    path.size() >= MAX_PATH
                        ? std::u8string_view { u8"경로가 길어 셸이 항목을 열지 못했습니다." }
                        : std::u8string_view { u8"셸이 항목을 열지 못했습니다." }
                };
                set_failure(report, hresult, text);
                return;
            }

            const std::unique_ptr<progress_sink, sink_release> sink { new progress_sink { path } };
            hresult = operation->DeleteItem(item.Get(), sink.get());
            if (FAILED(hresult))
            {
                set_failure(report, hresult, u8"삭제 작업을 등록하지 못했습니다.");
                return;
            }

            hresult = operation->PerformOperations();
            BOOL aborted { FALSE };
            const HRESULT aborted_result { operation->GetAnyOperationsAborted(&aborted) };
            if (FAILED(hresult))
            {
                set_failure(report, hresult, hint_for(hresult));
                return;
            }
            if (SUCCEEDED(aborted_result)
                && aborted != FALSE)
            {
                const HRESULT reason { FAILED(sink->result()) ? sink->result() : HRESULT_FROM_WIN32(ERROR_CANCELLED) };
                set_failure(report, reason, u8"작업이 중단되었습니다(사용자 취소 또는 오류).");
                return;
            }
            if (sink->calls() == 0)
            {
                const std::u8string_view text {
                    path_exists(path)
                        ? std::u8string_view { u8"셸이 삭제 결과를 알리지 않았고 대상이 남아 있습니다." }
                        : std::u8string_view { u8"셸이 삭제 결과를 알리지 않았습니다. 대상은 사라졌지만 휴지통에 들어갔는지 확인하지 못했습니다." }
                };
                set_failure(report, E_UNEXPECTED, text);
                return;
            }
            if (FAILED(sink->result()))
            {
                set_failure(report, sink->result(), hint_for(sink->result()));
                return;
            }
            if (path_exists(path))
            {
                set_failure(report, E_FAIL, u8"작업은 끝났지만 대상이 아직 남아 있습니다.");
                return;
            }

            report.hresult = S_OK;
            if (sink->recycled())
            {
                report.outcome = delete_outcome::recycled;
                report.message = u8"휴지통으로 옮겼습니다.";
            }
            else
            {
                report.outcome = delete_outcome::permanent_fallback;
                report.message = u8"휴지통에 들어가지 않고 영구 삭제되었습니다.";
            }
        }

        // spec 8.3-8: v0.1은 고정 드라이브에서만 지운다. 이동식·네트워크 드라이브는 휴지통이 없거나 영구 삭제로
        // 떨어질 수 있다. 마운트된 폴더도 있으므로 드라이브 문자가 아니라 실제 경로의 볼륨으로 묻는다.
        [[nodiscard]] bool is_fixed_volume(const std::wstring& final_root)
        {
            std::wstring volume(final_root.size() + 2, L'\0');
            if (!GetVolumePathNameW(final_root.c_str(), volume.data(), static_cast<DWORD>(volume.size())))
                return false;
            volume.resize(std::wcslen(volume.c_str()));
            return GetDriveTypeW(volume.c_str()) == DRIVE_FIXED;
        }

        struct workspace_context
        {
            std::wstring lexical_root {};
            std::wstring final_root {};
            std::wstring profile {};
        };

        // 재검증을 통과하면 true다. 실패하면 report를 skipped_revalidation으로 채운다.
        [[nodiscard]] bool revalidate(delete_report_item& report, const workspace_context& context)
        {
            const std::wstring path { trim_separator(report.item.path) };
            if (path.empty()
                || !is_absolute(path)
                || path.starts_with(LR"(\\?\)")
                || has_bad_component(path))
            {
                set_skipped(report, delete_skip_reason::other, u8"경로 형식이 올바르지 않습니다.");
                return false;
            }
            if (equals_ignore_case(path, context.lexical_root))
            {
                set_skipped(report, delete_skip_reason::other, u8"작업 영역 루트 자신은 지우지 않습니다.");
                return false;
            }
            if (!is_strictly_under(path, context.lexical_root))
            {
                set_skipped(report, delete_skip_reason::outside_workspace, u8"작업 영역 밖의 경로입니다.");
                return false;
            }
            if (has_git_component(relative_part(path, context.lexical_root)))
            {
                set_skipped(report, delete_skip_reason::other, u8"Git 메타데이터는 지우지 않습니다.");
                return false;
            }

            const DWORD attributes { GetFileAttributesW(to_extended(path).c_str()) };
            if (attributes == INVALID_FILE_ATTRIBUTES)
            {
                const DWORD error { GetLastError() };
                const bool missing { error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND };
                set_skipped(report, missing ? delete_skip_reason::missing : delete_skip_reason::other, missing ? u8"대상이 더 이상 없습니다." : u8"대상의 속성을 읽지 못했습니다.", error);
                return false;
            }
            if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
            {
                set_skipped(report, delete_skip_reason::reparse_point, u8"재분석 지점(정션·링크)은 지우지 않습니다.");
                return false;
            }

            const final_path_result resolved { read_final_path(path, false) };
            if (!resolved.path)
            {
                set_skipped(report, delete_skip_reason::other, u8"대상을 열어 실제 경로를 확인하지 못했습니다.", resolved.error);
                return false;
            }
            if ((resolved.attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
            {
                set_skipped(report, delete_skip_reason::reparse_point, u8"재분석 지점(정션·링크)은 지우지 않습니다.");
                return false;
            }
            if (!is_strictly_under(*resolved.path, context.final_root))
            {
                set_skipped(report, delete_skip_reason::outside_workspace, u8"실제 경로가 작업 영역 밖입니다.");
                return false;
            }
            // 중간 폴더가 정션으로 바뀌면 실제 경로는 루트 아래여도 계획과 다른 곳을 가리킨다.
            if (!equals_ignore_case(relative_part(*resolved.path, context.final_root), relative_part(path, context.lexical_root)))
            {
                set_skipped(report, delete_skip_reason::reparse_point, u8"실제 경로가 계획한 경로와 다릅니다. 중간 경로가 바뀌었을 수 있습니다.");
                return false;
            }
            if (!context.profile.empty()
                && is_same_or_under(context.profile, *resolved.path))
            {
                set_skipped(report, delete_skip_reason::other, u8"사용자 프로필 폴더는 지우지 않습니다.");
                return false;
            }

            if (!report.item.expected_marker.empty()
                && !path_exists(report.item.expected_marker))
            {
                const std::wstring_view marker { report.item.expected_marker };
                const std::size_t slash { marker.find_last_of(L'\\') };
                const std::wstring_view name { slash == std::wstring_view::npos ? marker : marker.substr(slash + 1) };
                set_skipped(report, delete_skip_reason::marker_missing, u8"재검증 마커(" + to_utf8(name) + u8")가 없습니다. 빌드 트리가 바뀌었을 수 있습니다.");
                return false;
            }

            if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0
                && path_exists(path + L"\\.git"))
            {
                set_skipped(report, delete_skip_reason::git_appeared, u8"바로 아래에 .git이 있습니다. 다른 저장소일 수 있어 지우지 않습니다.");
                return false;
            }

            // 마커 없이 판정한 항목은 스캔 뒤 같은 이름의 다른 것으로 바뀌어도 위의 검사를 모두 지난다(실측: 폴더를 소스 폴더로
            // 바꿔치기, 폴더를 파일로 바꿔치기). 종류와 바로 아래 이름을 스캔 때와 비교한다.
            const bool directory { (resolved.attributes & FILE_ATTRIBUTE_DIRECTORY) != 0 };
            if (report.item.expected_kind != delete_item_kind::unknown
                && directory != (report.item.expected_kind == delete_item_kind::directory))
            {
                set_skipped(report, delete_skip_reason::kind_changed, u8"스캔 뒤 폴더·파일 종류가 바뀌었습니다. 다시 스캔하세요.");
                return false;
            }
            if (report.item.verify_children)
            {
                const std::optional<std::vector<std::wstring>> children { list_children(path) };
                if (!children)
                {
                    set_skipped(report, delete_skip_reason::other, u8"폴더 안을 다시 읽지 못했습니다.");
                    return false;
                }
                if (const std::optional<std::wstring> added { find_unexpected_child(report.item, *children) }; added)
                {
                    set_skipped(report, delete_skip_reason::new_child, u8"스캔 뒤 새로 생긴 항목(" + to_utf8(*added) + u8")이 있습니다. 다른 내용으로 바뀌었을 수 있어 지우지 않습니다. 다시 스캔하세요.", ERROR_SUCCESS, *added);
                    return false;
                }
            }
            return true;
        }
    }

    std::vector<delete_report_item> recycle_items(
        const std::vector<delete_item>& items
        , const std::wstring& workspace_root
        , delete_progress& progress
        , const std::stop_token stop
    )
    {
        std::vector<delete_report_item> reports {};
        reports.reserve(items.size());
        for (const delete_item& item : items)
        {
            delete_report_item report {};
            report.item = item;
            reports.push_back(std::move(report));
        }
        progress.set_total(static_cast<std::uint32_t>(items.size()));
        if (items.empty())
            return reports;

        const com_apartment apartment {};
        const bool com_ready { SUCCEEDED(apartment.result()) };

        workspace_context context {};
        context.lexical_root = trim_separator(workspace_root);
        bool root_ready { false };
        DWORD root_error { ERROR_SUCCESS };
        if (is_absolute(context.lexical_root)
            && !has_bad_component(context.lexical_root))
        {
            const final_path_result resolved_root { read_final_path(context.lexical_root, true) };
            root_ready = resolved_root.path.has_value()
                && (resolved_root.attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            root_error = resolved_root.error;
            if (root_ready)
                context.final_root = *resolved_root.path;
        }
        const bool fixed_drive { root_ready && is_fixed_volume(context.final_root) };
        context.profile = profile_final_path();

        for (std::size_t index { 0 }; index < reports.size(); ++index)
        {
            delete_report_item& report { reports[index] };
            if (stop.stop_requested())
            {
                report.outcome = delete_outcome::cancelled;
                report.message = u8"취소되어 실행하지 않았습니다.";
                continue;
            }

            if (!com_ready)
            {
                set_failure(report, apartment.result(), u8"이 스레드에서 COM(STA)을 초기화하지 못했습니다. 전용 스레드에서 실행해야 합니다.");
            }
            else if (!root_ready)
            {
                set_skipped(report, delete_skip_reason::other, u8"작업 영역 루트를 열어 실제 경로를 확인하지 못했습니다.", root_error);
            }
            else if (!fixed_drive)
            {
                set_skipped(report, delete_skip_reason::other, u8"고정 드라이브가 아니라 지우지 않습니다(이동식·네트워크 드라이브).");
            }
            else if (revalidate(report, context))
            {
                recycle_one(report, trim_separator(report.item.path));
            }
            progress.complete_one();
        }
        return reports;
    }
}
