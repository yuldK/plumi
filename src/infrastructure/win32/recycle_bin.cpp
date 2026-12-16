#include "infrastructure/win32/recycle_bin.h"

#include "domain/classifier.h"

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <knownfolders.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>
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
                WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr)
            };
            if (size <= 0)
                return {};

            std::string bytes(static_cast<std::size_t>(size), '\0');
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), bytes.data(), size, nullptr, nullptr);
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
            DWORD size_high { 0 };
            DWORD size_low { 0 };
            FILETIME modified {};
            bool changed_identity { false };
            DWORD error { ERROR_SUCCESS };
        };

        // TOCTOU를 줄이려고 속성과 실제 경로를 같은 핸들에서 읽는다.
        // follow_last가 false면 마지막 구성 요소가 링크여도 따라가지 않고 링크 자체를 연다.
        [[nodiscard]] final_path_result read_final_path(const std::wstring_view path, const bool follow_last, const directory_identity* const expected = nullptr)
        {
            final_path_result output {};
            DWORD flags { FILE_FLAG_BACKUP_SEMANTICS };
            if (!follow_last)
                flags |= FILE_FLAG_OPEN_REPARSE_POINT;

            const std::wstring extended { to_extended(path) };
            const handle_owner handle {
                CreateFileW(
                    extended.c_str()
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
            output.size_high = information.nFileSizeHigh;
            output.size_low = information.nFileSizeLow;
            output.modified = information.ftLastWriteTime;
            if (expected != nullptr)
            {
                FILE_ID_INFO id {};
                if (!GetFileInformationByHandleEx(handle.get(), FileIdInfo, &id, sizeof(id)))
                {
                    output.error = GetLastError();
                    return output;
                }
                output.changed_identity = id.VolumeSerialNumber != expected->volume
                    || !std::equal(expected->file.begin(), expected->file.end(), id.FileId.Identifier)
                ;
            }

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

        constexpr DWORD cloud_attributes {
            FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS
            | FILE_ATTRIBUTE_RECALL_ON_OPEN
            | FILE_ATTRIBUTE_OFFLINE
        };

        [[nodiscard]] bool cancelled(delete_report_item& report, const std::stop_token& stop)
        {
            if (!stop.stop_requested())
                return false;
            report.outcome = delete_outcome::cancelled;
            report.message = u8"취소되어 실행하지 않았습니다.";
            return true;
        }

        [[nodiscard]] bool file_changed(const scan_node& expected, const DWORD high, const DWORD low, const FILETIME modified) noexcept
        {
            const std::uint64_t size { (static_cast<std::uint64_t>(high) << 32) | low };
            const std::uint64_t ticks { (static_cast<std::uint64_t>(modified.dwHighDateTime) << 32) | modified.dwLowDateTime };
            return expected.logical_bytes != size
                || expected.newest_write_time != static_cast<std::int64_t>(ticks)
            ;
        }

        // 새 예외 대상·수동 파일이 생길 수 있어 이름 규칙·마커가 있는 폴더도 끝까지 본다. 파일마다 열지 않고
        // 폴더 하나씩 열거한 값으로 대조한다. 이름 대조용 표는 한 폴더만큼만 들고, 사라진 자식은 무시한다.
        [[nodiscard]] bool check_tree(delete_report_item& report, const scan_result& scan, const std::stop_token& stop)
        {
            std::vector<node_index> pending { report.item.node };
            std::unordered_map<std::u8string_view, node_index> children {};
            while (!pending.empty())
            {
                if (cancelled(report, stop))
                    return false;

                const node_index index { pending.back() };
                pending.pop_back();
                const scan_node& directory { scan.nodes[index] };
                if (directory.has(node_flag::access_denied) || directory.has(node_flag::cloud_placeholder))
                {
                    set_skipped(report, delete_skip_reason::other, u8"스캔 때 내용을 확인하지 못한 폴더입니다.");
                    return false;
                }

                children.clear();
                children.reserve(directory.child_count);
                for (std::uint32_t position { 0 }; position < directory.child_count; ++position)
                {
                    if (cancelled(report, stop))
                        return false;
                    const node_index child { scan.child(directory, position) };
                    if (!children.emplace(scan.nodes[child].name, child).second)
                    {
                        set_skipped(report, delete_skip_reason::other, u8"스캔한 항목의 이름을 구별할 수 없습니다.");
                        return false;
                    }
                }

                const std::wstring path { node_absolute_path(scan, index) };
                WIN32_FIND_DATAW data {};
                const std::wstring pattern { to_extended(path) + L"\\*" };
                const find_owner find {
                    FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH)
                };

                if (find.get() == INVALID_HANDLE_VALUE)
                {
                    const DWORD error { GetLastError() };
                    if (error == ERROR_FILE_NOT_FOUND)
                        continue;
                    set_skipped(report, delete_skip_reason::other, u8"폴더 안을 다시 읽지 못했습니다.", error, path);
                    return false;
                }
                do
                {
                    if (cancelled(report, stop))
                        return false;
                    const std::wstring_view name { data.cFileName };
                    if (name == L"." || name == L"..")
                        continue;

                    const auto skip = [&](const delete_skip_reason reason, const std::u8string_view message)
                    {
                        std::wstring detail { relative_part(path, report.item.path) };
                        if (!detail.empty())
                            detail.push_back(L'\\');
                        detail.append(name);
                        set_skipped(report, reason, message, ERROR_SUCCESS, std::move(detail));
                        return false;
                    };
                    const DWORD attributes { data.dwFileAttributes };
                    if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
                        return skip(delete_skip_reason::reparse_point, u8"하위에 정션·링크가 있어 지우지 않습니다.");
                    if ((attributes & cloud_attributes) != 0)
                        return skip(delete_skip_reason::other, u8"하위에 클라우드 전용 항목이 있어 지우지 않습니다.");

                    // 대소문자를 구별하는 폴더에서도 새 파일을 기존 파일로 오인하지 않도록 원래 표기대로 비교한다.
                    const auto found { children.find(to_utf8(name)) };
                    // 스캔 때부터 있던 FetchContent 클론의 .git은 분류기가 빌드 트리 안에 허용한다.
                    if (equals_ignore_case(name, L".git")
                        && (index == report.item.node || found == children.end() || !directory.has(node_flag::has_git_marker)))
                        return skip(delete_skip_reason::git_appeared, u8"하위에 .git이 생겼습니다. 다른 저장소일 수 있어 지우지 않습니다.");
                    if (found == children.end())
                        return skip(delete_skip_reason::new_child, u8"스캔 뒤 새로 생긴 항목이 있습니다. 다시 스캔하세요.");

                    const scan_node& child { scan.nodes[found->second] };
                    if (child.is_directory() != ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0))
                        return skip(delete_skip_reason::kind_changed, u8"하위 항목의 폴더·파일 종류가 바뀌었습니다. 다시 스캔하세요.");
                    if (child.is_directory())
                        pending.push_back(found->second);
                    else if (file_changed(child, data.nFileSizeHigh, data.nFileSizeLow, data.ftLastWriteTime))
                        return skip(delete_skip_reason::file_changed, u8"하위 파일의 크기나 수정 시각이 바뀌었습니다. 다시 스캔하세요.");
                } while (FindNextFileW(find.get(), &data));

                if (const DWORD error { GetLastError() }; error != ERROR_NO_MORE_FILES)
                {
                    set_skipped(report, delete_skip_reason::other, u8"폴더 안을 끝까지 확인하지 못했습니다.", error, path);
                    return false;
                }
            }
            return true;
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
            if (FAILED(aborted_result))
            {
                set_failure(report, aborted_result, u8"셸 작업의 중단 여부를 확인하지 못했습니다. 원래 경로와 휴지통을 확인하세요.");
                return;
            }
            if (aborted != FALSE)
            {
                const HRESULT reason { FAILED(sink->result()) ? sink->result() : HRESULT_FROM_WIN32(ERROR_CANCELLED) };
                set_failure(report, reason, u8"작업이 중단되었습니다(사용자 취소 또는 오류).");
                return;
            }
            if (sink->calls() == 0)
            {
                set_failure(report, E_UNEXPECTED, u8"셸이 삭제 결과를 알리지 않았습니다. 원래 경로와 휴지통을 확인하세요.");
                return;
            }
            if (FAILED(sink->result()))
            {
                set_failure(report, sink->result(), hint_for(sink->result()));
                return;
            }
            const std::wstring extended { to_extended(path) };
            if (GetFileAttributesW(extended.c_str()) != INVALID_FILE_ATTRIBUTES)
            {
                set_failure(report, E_FAIL, u8"작업은 끝났지만 대상이 아직 남아 있습니다.");
                return;
            }
            // 권한 오류 같은 조회 실패를 대상이 사라진 것으로 보고 성공 합계에 더하지 않는다.
            const DWORD error { GetLastError() };
            if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
            {
                set_failure(report, HRESULT_FROM_WIN32(error), u8"작업 뒤 원래 경로를 확인하지 못했습니다. 휴지통을 확인하세요.");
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

        struct exclusion_marker
        {
            std::wstring workspace {};
            std::u8string_view pattern {};
            std::wstring literal {};
        };

        struct marker_checks
        {
            explicit marker_checks(const user_rule_set& rules)
            {
                for (const user_exclusion& item : rules.exclusions)
                {
                    if (!item.enabled || item.kind != user_match_kind::contains_file || item.pattern.empty())
                        continue;
                    // 한 이름에 맞추는 조건이므로 구분자나 대체 데이터 스트림이 든 경로를 직접 조회하지 않는다.
                    if (item.pattern.find_first_of(u8"\\/:") != std::u8string::npos
                        || item.pattern == u8"." || item.pattern == u8"..")
                        continue;
                    exclusion_marker marker {};
                    marker.workspace = std::filesystem::path { item.workspace }.wstring();
                    marker.pattern = item.pattern;
                    if (item.pattern.find_first_of(u8"*?") == std::u8string::npos)
                        marker.literal = std::filesystem::path { item.pattern }.wstring();
                    active.push_back(std::move(marker));
                }
            }

            std::vector<exclusion_marker> active {};
            // 같은 폴더에서 수천 개를 나눠 옮겨도 와일드카드 때문에 매번 형제를 전부 열거하지 않는다.
            std::unordered_map<node_index, std::wstring> wildcard_matches {};
        };

        [[nodiscard]] bool check_exclusions(
            delete_report_item& report, marker_checks& checks, const node_index parent
            , const std::wstring& path, const std::stop_token& stop
        )
        {
            const auto blocked = [&](const std::wstring_view name)
            {
                set_skipped(report, delete_skip_reason::new_child, u8"상위 폴더에 사용자 예외와 맞는 항목이 있습니다. 다시 스캔하세요."
                    , ERROR_SUCCESS, path + L"\\" + std::wstring { name }
                );
                return false;
            };
            const auto unreadable = [&](const DWORD error)
            {
                set_skipped(report, delete_skip_reason::other, u8"상위 폴더에서 사용자 예외를 확인하지 못했습니다.", error, path);
                return false;
            };

            std::vector<std::u8string_view> wildcards {};
            for (const exclusion_marker& rule : checks.active)
            {
                // 분류기와 같이 범위 폴더 자신은 빼고 그 아래에서만 맞춘다. 범위 아래를 따로 열면 연 폴더도 포함한다.
                if (rule.workspace.empty() ? parent == 0 : !is_path_under(path, rule.workspace) || same_path(path, rule.workspace))
                    continue;
                if (rule.literal.empty())
                {
                    wildcards.push_back(rule.pattern);
                    continue;
                }
                const std::wstring marker { to_extended(path) + L"\\" + rule.literal };
                if (GetFileAttributesW(marker.c_str()) != INVALID_FILE_ATTRIBUTES)
                    return blocked(rule.literal);
                if (const DWORD error { GetLastError() }; error != ERROR_FILE_NOT_FOUND)
                    return unreadable(error);
            }
            if (wildcards.empty())
                return true;
            if (const auto cached { checks.wildcard_matches.find(parent) }; cached != checks.wildcard_matches.end())
                return cached->second.empty() || blocked(cached->second);

            const std::wstring pattern { to_extended(path) + L"\\*" };
            WIN32_FIND_DATAW data {};
            const find_owner find {
                FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH)
            };

            if (find.get() == INVALID_HANDLE_VALUE)
            {
                const DWORD error { GetLastError() };
                return error == ERROR_FILE_NOT_FOUND || unreadable(error);
            }
            do
            {
                if (cancelled(report, stop))
                    return false;
                const std::wstring_view name { data.cFileName };
                if (name == L"." || name == L"..")
                    continue;
                const std::u8string text { to_utf8(name) };
                for (const std::u8string_view glob : wildcards)
                {
                    if (match_wildcard(glob, text, false))
                    {
                        checks.wildcard_matches.emplace(parent, name);
                        return blocked(name);
                    }
                }
            } while (FindNextFileW(find.get(), &data));

            if (const DWORD error { GetLastError() }; error != ERROR_NO_MORE_FILES)
                return unreadable(error);
            checks.wildcard_matches.try_emplace(parent);
            return true;
        }

        // 분할된 빌드 트리의 조상에 저장소가 생기면 그 자식만 따로 보아서는 알 수 없다.
        [[nodiscard]] bool check_ancestors(delete_report_item& report, const scan_result& scan, const std::stop_token& stop, marker_checks& checks)
        {
            std::wstring path { report.item.path };
            node_index current { scan.nodes[report.item.node].parent };
            while (current != no_node)
            {
                if (cancelled(report, stop))
                    return false;

                path.resize(path.rfind(L'\\'));
                const scan_node& parent { scan.nodes[current] };
                if (!parent.has(node_flag::has_git_marker))
                {
                    const std::wstring marker { to_extended(path) + L"\\.git" };
                    if (GetFileAttributesW(marker.c_str()) != INVALID_FILE_ATTRIBUTES)
                    {
                        set_skipped(report, delete_skip_reason::git_appeared, u8"상위 폴더에 .git이 생겼습니다. 다시 스캔하세요.", ERROR_SUCCESS, path);
                        return false;
                    }
                    const DWORD error { GetLastError() };
                    if (error != ERROR_FILE_NOT_FOUND)
                    {
                        set_skipped(report, delete_skip_reason::other, u8"상위 폴더의 .git 유무를 확인하지 못했습니다.", error, path);
                        return false;
                    }
                }
                if (!checks.active.empty() && !check_exclusions(report, checks, current, path, stop))
                    return false;
                current = parent.parent;
            }
            return true;
        }

        [[nodiscard]] bool check_marker(delete_report_item& report, const scan_result& scan)
        {
            const delete_item& item { report.item };
            if (item.expected_marker.empty())
                return true;

            const node_index index { item.marker_node };
            if (index >= scan.nodes.size()
                || item.expected_marker != node_absolute_path(scan, index)
                || scan.nodes[index].is_directory())
            {
                set_skipped(report, delete_skip_reason::marker_missing, u8"스캔 결과에서 마커 파일을 확인하지 못했습니다.");
                return false;
            }

            // 분할 단위는 마커를 품지 않을 수 있다. 형제 단위를 처리할 때도 마커가 그대로인지 대조한다.
            const final_path_result marker { read_final_path(item.expected_marker, false) };
            if (!marker.path
                || (marker.attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | cloud_attributes)) != 0)
            {
                set_skipped(report, delete_skip_reason::marker_missing, u8"재검증 마커(CMakeCache.txt)가 없거나 일반 파일이 아닙니다.", marker.error);
                return false;
            }
            if (file_changed(scan.nodes[index], marker.size_high, marker.size_low, marker.modified))
            {
                set_skipped(report, delete_skip_reason::file_changed, u8"스캔 뒤 빌드 트리의 마커 파일이 바뀌었습니다.", ERROR_SUCCESS, L"CMakeCache.txt");
                return false;
            }
            return true;
        }

        [[nodiscard]] bool revalidate(delete_report_item& report, const scan_result& scan, const std::stop_token stop, marker_checks& checks)
        {
            if (cancelled(report, stop))
                return false;

            const std::wstring& root { scan.root_path };
            const std::wstring& path { report.item.path };
            if (scan.cancelled || scan.nodes.empty() || report.item.node >= scan.nodes.size()
                || !is_absolute(root) || has_bad_component(root)
                || !is_absolute(path) || path.starts_with(LR"(\\?\)") || has_bad_component(path)
                || path != node_absolute_path(scan, report.item.node))
            {
                set_skipped(report, delete_skip_reason::other, u8"스캔한 경로와 계획한 경로가 일치하지 않습니다.");
                return false;
            }
            if (!is_strictly_under(path, root))
            {
                set_skipped(report, delete_skip_reason::outside_workspace, u8"작업 영역 밖의 경로나 루트 자신은 지우지 않습니다.");
                return false;
            }

            // 사용자가 처음부터 정션을 연 경우만 루트의 링크를 따른다. 일반 폴더가 정션으로 바뀌면 실제 경로가
            // 달라져도 그 아래의 이름들은 우연히 같은 모양일 수 있다.
            const bool root_link { (scan.root().attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 };
            if (!scan.root_identity)
            {
                set_skipped(report, delete_skip_reason::other, u8"스캔할 때 작업 영역 폴더의 식별자를 읽지 못했습니다.");
                return false;
            }
            const final_path_result workspace { read_final_path(root, root_link, &*scan.root_identity) };
            if (!workspace.path || (workspace.attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
            {
                set_skipped(report, delete_skip_reason::other, u8"작업 영역 루트의 실제 경로를 확인하지 못했습니다.", workspace.error);
                return false;
            }
            if ((workspace.attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
            {
                set_skipped(report, delete_skip_reason::reparse_point, u8"작업 영역 루트가 정션·링크로 바뀌었습니다.");
                return false;
            }
            if (workspace.changed_identity)
            {
                set_skipped(report, delete_skip_reason::workspace_changed, u8"스캔한 작업 영역과 실제 폴더가 다릅니다. 다시 스캔하세요.");
                return false;
            }
            if (!is_fixed_volume(*workspace.path))
            {
                set_skipped(report, delete_skip_reason::other, u8"고정 드라이브가 아니라 지우지 않습니다(이동식·네트워크 드라이브).");
                return false;
            }

            const final_path_result resolved { read_final_path(path, false) };
            if (!resolved.path)
            {
                const bool missing { resolved.error == ERROR_FILE_NOT_FOUND || resolved.error == ERROR_PATH_NOT_FOUND };
                set_skipped(report, missing ? delete_skip_reason::missing : delete_skip_reason::other
                    , missing ? u8"대상이 더 이상 없습니다." : u8"대상을 열어 실제 경로를 확인하지 못했습니다."
                    , resolved.error
                );
                return false;
            }
            if ((resolved.attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
            {
                set_skipped(report, delete_skip_reason::reparse_point, u8"재분석 지점(정션·링크)은 지우지 않습니다.");
                return false;
            }
            if ((resolved.attributes & cloud_attributes) != 0)
            {
                set_skipped(report, delete_skip_reason::other, u8"클라우드 전용 항목은 지우지 않습니다.");
                return false;
            }
            if (!is_strictly_under(*resolved.path, *workspace.path))
            {
                set_skipped(report, delete_skip_reason::outside_workspace, u8"실제 경로가 작업 영역 밖입니다.");
                return false;
            }
            if (has_git_component(path) || has_git_component(*resolved.path))
            {
                set_skipped(report, delete_skip_reason::other, u8"Git 메타데이터는 지우지 않습니다.");
                return false;
            }
            if (!equals_ignore_case(relative_part(*resolved.path, *workspace.path), relative_part(path, root)))
            {
                set_skipped(report, delete_skip_reason::reparse_point, u8"실제 경로가 계획한 경로와 다릅니다. 중간 경로가 바뀌었을 수 있습니다.");
                return false;
            }
            const std::wstring profile { profile_final_path() };
            if (!profile.empty() && is_same_or_under(profile, *resolved.path))
            {
                set_skipped(report, delete_skip_reason::other, u8"사용자 프로필 폴더는 지우지 않습니다.");
                return false;
            }

            const scan_node& node { scan.nodes[report.item.node] };
            const bool directory { (resolved.attributes & FILE_ATTRIBUTE_DIRECTORY) != 0 };
            if (directory != node.is_directory())
            {
                set_skipped(report, delete_skip_reason::kind_changed, u8"스캔 뒤 폴더·파일 종류가 바뀌었습니다. 다시 스캔하세요.");
                return false;
            }
            if (!directory && file_changed(node, resolved.size_high, resolved.size_low, resolved.modified))
            {
                set_skipped(report, delete_skip_reason::file_changed, u8"파일의 크기나 수정 시각이 바뀌었습니다. 다시 스캔하세요.");
                return false;
            }
            if (directory && !check_tree(report, scan, stop))
                return false;
            return check_ancestors(report, scan, stop, checks)
                && check_marker(report, scan)
                && !cancelled(report, stop)
            ;
        }
    }

    bool revalidate_delete_item(delete_report_item& report, const scan_result& scan, const std::stop_token stop, const user_rule_set& rules)
    {
        marker_checks checks { rules };
        return revalidate(report, scan, stop, checks);
    }

    std::vector<delete_report_item> recycle_items(
        const std::vector<delete_item>& items
        , const scan_result& scan
        , delete_progress& progress
        , const std::stop_token stop
        , const user_rule_set& rules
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

        marker_checks checks { rules };
        const com_apartment apartment {};
        const bool com_ready { SUCCEEDED(apartment.result()) };

        for (std::size_t index { 0 }; index < reports.size(); ++index)
        {
            delete_report_item& report { reports[index] };
            if (cancelled(report, stop))
                continue;

            try
            {
                if (!com_ready)
                    set_failure(report, apartment.result(), u8"이 스레드에서 COM(STA)을 초기화하지 못했습니다. 전용 스레드에서 실행해야 합니다.");
                else if (revalidate(report, scan, stop, checks))
                    recycle_one(report, report.item.path);
            }
            catch (...)
            {
                // 한 항목의 오류가 앞에서 이미 끝낸 항목들의 결과를 통째로 덮지 않게 한다.
                set_failure(report, E_UNEXPECTED, u8"이 항목을 처리하다 예기치 않은 오류가 발생했습니다. 실제 경로와 휴지통을 확인하세요.");
            }
            if (report.outcome != delete_outcome::cancelled)
                progress.complete_one();
        }
        return reports;
    }
}
