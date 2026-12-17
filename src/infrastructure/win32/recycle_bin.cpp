#include "infrastructure/win32/recycle_bin.h"

#include "domain/classifier.h"
#include "domain/text_catalog.h"

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <sherrors.h>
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

        [[nodiscard]] bool user_cancelled(const HRESULT result) noexcept
        {
            return result == HRESULT_FROM_WIN32(ERROR_CANCELLED)
                || result == COPYENGINE_E_USER_CANCELLED
            ;
        }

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
                return tr(u8"infra.recycle.in_use");
            if (hresult == E_ACCESSDENIED)
                return tr(u8"infra.recycle.access_denied");
            if (user_cancelled(hresult))
                return tr(u8"infra.recycle.user_cancelled");
            if (hresult == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)
                || hresult == HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND)
                || hresult == HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE))
                return tr(u8"infra.recycle.invalid_path");
            return tr(u8"infra.recycle.failed");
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
            if (path.find(L'/') != std::wstring_view::npos || path.find(L'\0') != std::wstring_view::npos)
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

            IFACEMETHODIMP FinishOperations(const HRESULT result) override
            {
                stop_reason_ = shell_stop_reason(stop_reason_, result);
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
                // 먼저 실패한 자식이 있거나 나중에 부모의 일반 오류가 와도 작업 전체의 취소를 잃지 않는다.
                stop_reason_ = shell_stop_reason(stop_reason_, delete_result);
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

            [[nodiscard]] HRESULT stop_reason() const noexcept
            {
                return stop_reason_;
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
            HRESULT stop_reason_ { S_OK };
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

        [[nodiscard]] std::u8string check_protection_error(const delete_protection_check& check)
        {
            if (!check)
                return {};
            std::u8string error {};
            try
            {
                if (check(error))
                    return {};
                if (error.empty() == false)
                    return error;
            }
            catch (...)
            {
                // 확인 자체에 실패해도 이 항목과 남은 항목은 모두 보호한다.
            }
            return tr(u8"infra.recycle.protection_unavailable");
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
            report.message = tr(u8"infra.recycle.cancelled");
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
        // 폴더 하나씩 열거한 값으로 대조한다. 캐시는 브라우저가 쓰는 중일 수 있어 사라진 자식도 변경으로 본다.
        [[nodiscard]] bool check_tree(delete_report_item& report, const scan_result& scan, const std::stop_token& stop)
        {
            const bool cache { report.item.rule_id == u8"QC-01" };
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
                    set_skipped(report, delete_skip_reason::other, tr(u8"infra.recycle.unverified_folder"));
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
                        set_skipped(report, delete_skip_reason::other, tr(u8"infra.recycle.ambiguous_name"));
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
                    if (error == ERROR_FILE_NOT_FOUND && (!cache || children.empty()))
                        continue;
                    set_skipped(report, delete_skip_reason::other, tr(u8"infra.recycle.read_failed"), error, path);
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
                        return skip(delete_skip_reason::reparse_point, tr(u8"infra.recycle.child_link"));
                    if ((attributes & cloud_attributes) != 0)
                        return skip(delete_skip_reason::other, tr(u8"infra.recycle.child_cloud"));

                    // 대소문자를 구별하는 폴더에서도 새 파일을 기존 파일로 오인하지 않도록 원래 표기대로 비교한다.
                    const std::u8string text { to_utf8(name) };
                    if (text.empty())
                        return skip(delete_skip_reason::other, tr(u8"infra.recycle.child_name"));
                    const auto found { children.find(text) };
                    // 스캔 때부터 있던 FetchContent 클론의 .git은 분류기가 빌드 트리 안에 허용한다.
                    if (equals_ignore_case(name, L".git")
                        && (index == report.item.node || found == children.end() || !directory.has(node_flag::has_git_marker)))
                        return skip(delete_skip_reason::git_appeared, tr(u8"infra.recycle.child_git"));
                    if (found == children.end())
                        return skip(delete_skip_reason::new_child, tr(u8"infra.recycle.child_added"));

                    const scan_node& child { scan.nodes[found->second] };
                    if (child.is_directory() != ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0))
                        return skip(delete_skip_reason::kind_changed, tr(u8"infra.recycle.child_kind_changed"));
                    if (child.is_directory())
                        pending.push_back(found->second);
                    else if (file_changed(child, data.nFileSizeHigh, data.nFileSizeLow, data.ftLastWriteTime))
                        return skip(delete_skip_reason::file_changed, tr(u8"infra.recycle.child_file_changed"));
                    if (cache)
                        children.erase(found);
                } while (FindNextFileW(find.get(), &data));

                if (const DWORD error { GetLastError() }; error != ERROR_NO_MORE_FILES)
                {
                    set_skipped(report, delete_skip_reason::other, tr(u8"infra.recycle.read_incomplete"), error, path);
                    return false;
                }
                if (cache && !children.empty())
                {
                    set_skipped(report, delete_skip_reason::missing, tr(u8"infra.recycle.cache_changed"));
                    return false;
                }
            }
            return true;
        }

        void recycle_one(delete_report_item& report, const std::wstring& path, const std::stop_token& stop)
        {
            ComPtr<IFileOperation> operation {};
            HRESULT hresult { CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&operation)) };
            if (FAILED(hresult))
            {
                set_failure(report, hresult, tr(u8"infra.recycle.shell_create"));
                return;
            }

            // FOF_NOERRORUI를 넣지 않는다(spec 7.6 [결정]). 휴지통 용량을 넘으면 셸이 직접 물어 사용자가 영구 삭제를 고르게 한다.
            hresult = operation->SetOperationFlags(FOF_ALLOWUNDO | FOFX_RECYCLEONDELETE | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING | FOF_SILENT);
            if (FAILED(hresult))
            {
                set_failure(report, hresult, tr(u8"infra.recycle.shell_setup"));
                return;
            }

            ComPtr<IShellItem> item {};
            hresult = SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item));
            if (FAILED(hresult))
            {
                const std::u8string_view text {
                    path.size() >= MAX_PATH
                        ? tr(u8"infra.recycle.shell_path_length")
                        : tr(u8"infra.recycle.shell_open")
                };
                set_failure(report, hresult, text);
                return;
            }

            const std::unique_ptr<progress_sink, sink_release> sink { new progress_sink { path } };
            hresult = operation->DeleteItem(item.Get(), sink.get());
            if (FAILED(hresult))
            {
                set_failure(report, hresult, tr(u8"infra.recycle.shell_queue"));
                return;
            }

            // 셸 개체를 만들고 항목을 등록하는 사이에도 멈춤 요청이 올 수 있다. 실행 전이면 아직 취소할 수 있다.
            if (cancelled(report, stop))
                return;
            hresult = operation->PerformOperations();
            BOOL aborted { FALSE };
            const HRESULT aborted_result { operation->GetAnyOperationsAborted(&aborted) };
            // 중단은 개별 항목의 실패와 따로 보고된다. 권한 오류 같은 개별 사유를 먼저 반환하면
            // 중단 플래그나 FinishOperations에서만 온 신호를 잃고 다음 항목으로 넘어간다.
            const HRESULT operation_stop { shell_stop_reason(sink->stop_reason(), hresult) };
            const HRESULT reason { shell_stop_reason(operation_stop, aborted_result, aborted != FALSE) };
            if (FAILED(reason))
            {
                const HRESULT detail { FAILED(hresult) ? hresult : sink->result() };
                set_failure(report, reason, FAILED(detail) && detail != reason
                    ? hint_for(detail)
                    : tr(u8"infra.recycle.shell_aborted")
                );
                return;
            }
            if (FAILED(hresult))
            {
                set_failure(report, hresult, hint_for(hresult));
                return;
            }
            if (FAILED(aborted_result))
            {
                set_failure(report, aborted_result, tr(u8"infra.recycle.shell_status"));
                return;
            }
            if (sink->calls() == 0)
            {
                set_failure(report, E_UNEXPECTED, tr(u8"infra.recycle.shell_no_result"));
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
                set_failure(report, E_FAIL, tr(u8"infra.recycle.still_present"));
                return;
            }
            // 권한 오류 같은 조회 실패를 대상이 사라진 것으로 보고 성공 합계에 더하지 않는다.
            const DWORD error { GetLastError() };
            if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
            {
                set_failure(report, HRESULT_FROM_WIN32(error), tr(u8"infra.recycle.verify_original"));
                return;
            }

            report.hresult = S_OK;
            if (sink->recycled())
            {
                report.outcome = delete_outcome::recycled;
                report.message = tr(u8"infra.recycle.recycled");
            }
            else
            {
                report.outcome = delete_outcome::permanent_fallback;
                report.message = tr(u8"infra.recycle.permanent");
            }
        }

        // spec 8.3-8: v0.1은 고정 드라이브에서만 지운다. 이동식·네트워크 드라이브는 휴지통이 없거나 영구 삭제로
        // 떨어질 수 있다. 마운트된 폴더도 있으므로 드라이브 문자가 아니라 실제 경로의 볼륨으로 묻는다.
        [[nodiscard]] bool is_fixed_volume(const std::wstring& final_root)
        {
            const std::wstring extended { to_extended(final_root) };
            std::wstring volume(extended.size() + 2, L'\0');
            if (!GetVolumePathNameW(extended.c_str(), volume.data(), static_cast<DWORD>(volume.size())))
                return false;
            volume.resize(std::wcslen(volume.c_str()));
            return GetDriveTypeW(volume.c_str()) == DRIVE_FIXED;
        }

        struct exclusion_marker
        {
            std::wstring workspace {};
            std::u8string_view pattern {};
        };

        struct marker_checks
        {
            explicit marker_checks(const user_rule_set& rules)
            {
                for (const user_exclusion& item : rules.exclusions)
                {
                    if (item.enabled && item.kind == user_match_kind::contains_file && !item.pattern.empty())
                        active.push_back({ std::filesystem::path { item.workspace }.wstring(), item.pattern });
                }
            }

            std::vector<exclusion_marker> active {};
        };

        [[nodiscard]] bool check_exclusions(
            delete_report_item& report, const marker_checks& checks
            , const std::wstring& path, const std::stop_token& stop
        )
        {
            std::vector<std::u8string_view> patterns {};
            for (const exclusion_marker& rule : checks.active)
            {
                if (cancelled(report, stop))
                    return false;
                // 범위가 없으면 연 폴더 자체도 지킨다. 범위를 지정했으면 분류기처럼 그 폴더 아래에서만 맞춘다.
                const bool in_scope {
                    rule.workspace.empty()
                    || (is_path_under(path, rule.workspace) && !same_path(path, rule.workspace))
                };

                if (in_scope)
                    patterns.push_back(rule.pattern);
            }
            if (patterns.empty())
                return true;

            const auto unreadable = [&](const DWORD error)
            {
                set_skipped(report, delete_skip_reason::other, tr(u8"infra.recycle.parent_exclusion_check"), error, path);
                return false;
            };
            // 형제 단위를 옮기는 사이에 표지가 생길 수 있어 앞선 결과를 기억하지 않는다. Windows의 짧은 이름과
            // 대소문자·와일드카드 규칙이 분류기와 다르므로 실제 이름을 한 번 열거하며 적용할 예외를 모두 검사한다.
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
                if (text.empty())
                    return unreadable(ERROR_NO_UNICODE_TRANSLATION);
                for (const std::u8string_view glob : patterns)
                {
                    if (match_wildcard(glob, text, false))
                    {
                        set_skipped(report, delete_skip_reason::new_child, tr(u8"infra.recycle.parent_excluded")
                            , ERROR_SUCCESS, path + L"\\" + std::wstring { name }
                        );
                        return false;
                    }
                }
            } while (FindNextFileW(find.get(), &data));

            if (const DWORD error { GetLastError() }; error != ERROR_NO_MORE_FILES)
                return unreadable(error);
            return true;
        }

        // 분할된 빌드 트리의 조상에 저장소가 생기면 그 자식만 따로 보아서는 알 수 없다.
        [[nodiscard]] bool check_ancestors(delete_report_item& report, const scan_result& scan, const std::stop_token& stop, const marker_checks& checks)
        {
            std::wstring path { report.item.path };
            node_index current { scan.nodes[report.item.node].parent };
            while (current != no_node)
            {
                if (cancelled(report, stop))
                    return false;

                const std::size_t slash { path.rfind(L'\\') };
                if (slash == std::wstring::npos || current >= scan.nodes.size())
                {
                    set_skipped(report, delete_skip_reason::other, tr(u8"infra.recycle.parent_unverified"));
                    return false;
                }
                path.resize(slash);
                const scan_node& parent { scan.nodes[current] };
                if (!parent.has(node_flag::has_git_marker))
                {
                    const std::wstring marker { to_extended(path) + L"\\.git" };
                    if (GetFileAttributesW(marker.c_str()) != INVALID_FILE_ATTRIBUTES)
                    {
                        set_skipped(report, delete_skip_reason::git_appeared, tr(u8"infra.recycle.parent_git_added"), ERROR_SUCCESS, path);
                        return false;
                    }
                    const DWORD error { GetLastError() };
                    if (error != ERROR_FILE_NOT_FOUND)
                    {
                        set_skipped(report, delete_skip_reason::other, tr(u8"infra.recycle.parent_git_unknown"), error, path);
                        return false;
                    }
                }
                if (!checks.active.empty() && !check_exclusions(report, checks, path, stop))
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
                set_skipped(report, delete_skip_reason::marker_missing, tr(u8"infra.recycle.marker_unverified"));
                return false;
            }

            // 분할 단위는 마커를 품지 않을 수 있다. 형제 단위를 처리할 때도 마커가 그대로인지 대조한다.
            const final_path_result marker { read_final_path(item.expected_marker, false) };
            if (!marker.path
                || (marker.attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | cloud_attributes)) != 0)
            {
                set_skipped(report, delete_skip_reason::marker_missing, tr(u8"infra.recycle.marker_missing"), marker.error);
                return false;
            }
            if (file_changed(scan.nodes[index], marker.size_high, marker.size_low, marker.modified))
            {
                set_skipped(report, delete_skip_reason::file_changed, tr(u8"infra.recycle.marker_changed"), ERROR_SUCCESS, L"CMakeCache.txt");
                return false;
            }
            return true;
        }

        [[nodiscard]] bool revalidate(delete_report_item& report, const scan_result& scan, const std::stop_token stop, const marker_checks& checks)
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
                set_skipped(report, delete_skip_reason::other, tr(u8"infra.recycle.plan_mismatch"));
                return false;
            }
            if (!is_strictly_under(path, root))
            {
                set_skipped(report, delete_skip_reason::outside_workspace, tr(u8"infra.recycle.outside_or_root"));
                return false;
            }

            // 사용자가 처음부터 정션을 연 경우만 루트의 링크를 따른다. 일반 폴더가 정션으로 바뀌면 실제 경로가
            // 달라져도 그 아래의 이름들은 우연히 같은 모양일 수 있다.
            const bool root_link { (scan.root().attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 };
            if (!scan.root_identity)
            {
                set_skipped(report, delete_skip_reason::other, tr(u8"infra.recycle.workspace_identity"));
                return false;
            }
            const final_path_result workspace { read_final_path(root, root_link, &*scan.root_identity) };
            if (!workspace.path || (workspace.attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
            {
                set_skipped(report, delete_skip_reason::other, tr(u8"infra.recycle.workspace_path"), workspace.error);
                return false;
            }
            if ((workspace.attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
            {
                set_skipped(report, delete_skip_reason::reparse_point, tr(u8"infra.recycle.workspace_link"));
                return false;
            }
            if (workspace.changed_identity)
            {
                set_skipped(report, delete_skip_reason::workspace_changed, tr(u8"infra.recycle.workspace_changed"));
                return false;
            }
            if (!is_fixed_volume(*workspace.path))
            {
                set_skipped(report, delete_skip_reason::other, tr(u8"infra.recycle.non_fixed_drive"));
                return false;
            }

            const final_path_result resolved { read_final_path(path, false) };
            if (!resolved.path)
            {
                const bool missing { resolved.error == ERROR_FILE_NOT_FOUND || resolved.error == ERROR_PATH_NOT_FOUND };
                set_skipped(report, missing ? delete_skip_reason::missing : delete_skip_reason::other
                    , missing ? tr(u8"infra.recycle.item_missing") : tr(u8"infra.recycle.item_unverified")
                    , resolved.error
                );
                return false;
            }
            if ((resolved.attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
            {
                set_skipped(report, delete_skip_reason::reparse_point, tr(u8"infra.recycle.reparse_point"));
                return false;
            }
            if ((resolved.attributes & cloud_attributes) != 0)
            {
                set_skipped(report, delete_skip_reason::other, tr(u8"infra.recycle.cloud"));
                return false;
            }
            if (!is_strictly_under(*resolved.path, *workspace.path))
            {
                set_skipped(report, delete_skip_reason::outside_workspace, tr(u8"infra.recycle.outside_workspace"));
                return false;
            }
            if (has_git_component(path) || has_git_component(*resolved.path))
            {
                set_skipped(report, delete_skip_reason::other, tr(u8"infra.recycle.git_metadata"));
                return false;
            }
            if (!equals_ignore_case(relative_part(*resolved.path, *workspace.path), relative_part(path, root)))
            {
                set_skipped(report, delete_skip_reason::reparse_point, tr(u8"infra.recycle.path_changed"));
                return false;
            }
            const std::wstring profile { profile_final_path() };
            if (!profile.empty() && is_same_or_under(profile, *resolved.path))
            {
                set_skipped(report, delete_skip_reason::other, tr(u8"infra.recycle.user_profile"));
                return false;
            }

            const scan_node& node { scan.nodes[report.item.node] };
            const bool directory { (resolved.attributes & FILE_ATTRIBUTE_DIRECTORY) != 0 };
            if (directory != node.is_directory())
            {
                set_skipped(report, delete_skip_reason::kind_changed, tr(u8"infra.recycle.kind_changed"));
                return false;
            }
            if (!directory && file_changed(node, resolved.size_high, resolved.size_low, resolved.modified))
            {
                set_skipped(report, delete_skip_reason::file_changed, tr(u8"infra.recycle.file_changed"));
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

    std::int32_t shell_stop_reason(const std::int32_t previous, const std::int32_t result, const bool aborted) noexcept
    {
        if (user_cancelled(result))
            return result;
        if (user_cancelled(previous) || previous == E_ABORT || previous == COPYENGINE_E_CANCELLED)
            return previous;
        if (result == E_ABORT || result == COPYENGINE_E_CANCELLED)
            return result;
        return aborted ? E_ABORT : S_OK;
    }

    bool revalidate_delete_item(delete_report_item& report, const scan_result& scan, const std::stop_token stop, const user_rule_set& rules)
    {
        const marker_checks checks { rules };
        return revalidate(report, scan, stop, checks);
    }

    std::vector<delete_report_item> process_delete_items(
        const std::vector<delete_item>& items
        , const scan_result& scan
        , delete_progress& progress
        , const std::stop_token stop
        , const user_rule_set& rules
        , const std::function<void(delete_report_item&)>& move_one
        , const delete_protection_check& check_protection
    )
    {
        // 같은 캐시를 참조하는 분할 단위가 하나라도 남았으면, 마지막에 캐시만 옮겨 다음 판정의 근거까지
        // 잃지 않게 한다. 순서가 어긋난 계획에서도 아직 처리하지 않은 단위가 있으면 캐시를 남긴다.
        std::unordered_map<node_index, std::size_t> remaining {};
        std::vector<delete_report_item> reports {};
        reports.reserve(items.size());
        for (const delete_item& item : items)
        {
            delete_report_item report {};
            if (item.marker_node != no_node && item.marker_node != item.node)
                ++remaining[item.marker_node];
            report.item = item;
            reports.push_back(std::move(report));
        }
        progress.set_total(static_cast<std::uint32_t>(items.size()));
        if (items.empty())
            return reports;

        const marker_checks checks { rules };
        bool aborted { false };
        std::u8string protection_error {};
        for (delete_report_item& report : reports)
        {
            if (protection_error.empty() == false)
            {
                set_skipped(report, delete_skip_reason::protection_unverified, protection_error);
                progress.complete_one();
                continue;
            }
            if (aborted)
            {
                report.outcome = delete_outcome::cancelled;
                report.message = tr(u8"infra.recycle.previous_aborted");
                continue;
            }
            if (cancelled(report, stop))
                continue;

            try
            {
                if (revalidate(report, scan, stop, checks))
                {
                    if (remaining.contains(report.item.node))
                        set_failure(report, E_FAIL, tr(u8"infra.recycle.cache_kept"));
                    else
                    {
                        // 긴 하위 트리 검증 중에도 다른 창이 예외를 추가할 수 있다. 한 번이라도 대조에 실패하면
                        // 그 뒤 설정이 돌아와도 이 계획을 재개하지 않는다.
                        protection_error = check_protection_error(check_protection);
                        if (protection_error.empty() == false)
                        {
                            set_skipped(report, delete_skip_reason::protection_unverified, protection_error);
                            progress.complete_one();
                            continue;
                        }
                        if (cancelled(report, stop))
                            continue;
                        move_one(report);
                    }
                }
            }
            catch (...)
            {
                // 한 항목의 오류가 앞에서 이미 끝낸 항목들의 결과를 통째로 덮지 않게 한다.
                set_failure(report, E_UNEXPECTED, tr(u8"infra.recycle.unexpected"));
            }
            if (report.outcome == delete_outcome::recycled || report.outcome == delete_outcome::permanent_fallback)
            {
                const auto pending { remaining.find(report.item.marker_node) };
                if (pending != remaining.end() && --pending->second == 0)
                    remaining.erase(pending);
            }
            // 셸은 항목마다 별도의 IFileOperation이다. 취소를 다음 호출까지 전파하지 않으면 사용자가
            // 영구 삭제 경고에서 취소한 직후에도 다음 항목을 옮기게 된다.
            if (report.outcome == delete_outcome::failed && user_cancelled(report.hresult))
            {
                report.outcome = delete_outcome::cancelled;
                report.message = tr(u8"infra.recycle.windows_cancelled");
            }
            aborted = report.outcome == delete_outcome::cancelled
                || (report.outcome == delete_outcome::failed && shell_stop_reason(S_OK, report.hresult) != S_OK)
            ;
            if (report.outcome != delete_outcome::cancelled)
                progress.complete_one();
        }
        return reports;
    }

    std::vector<delete_report_item> recycle_items(
        const std::vector<delete_item>& items
        , const scan_result& scan
        , delete_progress& progress
        , const std::stop_token stop
        , const user_rule_set& rules
        , const delete_protection_check& check_protection
    )
    {
        const com_apartment apartment {};
        return process_delete_items(items, scan, progress, stop, rules, [&](delete_report_item& report)
        {
            if (FAILED(apartment.result()))
                set_failure(report, apartment.result(), tr(u8"infra.recycle.com_init"));
            else
                recycle_one(report, report.item.path, stop);
        }, check_protection);
    }
}
