#include "infrastructure/win32/workspace_scanner.h"

#include "domain/classifier.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <condition_variable>
#include <optional>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace wsc {
    namespace {
        // 클라우드 파일 API는 동기화 엔진이 아닌 앱에는 재분석 태그를 숨기므로 태그 대신 속성으로 플레이스홀더를 거른다.
        constexpr DWORD cloud_attributes {
            FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS
            | FILE_ATTRIBUTE_RECALL_ON_OPEN
            | FILE_ATTRIBUTE_OFFLINE
        };

        constexpr std::array<std::wstring_view, 10> handwritten_extensions {
            L".cpp", L".h", L".hpp", L".c", L".md", L".ps1", L".py", L".sln", L".slnx", L".vcxproj"
        };

        struct directory_task
        {
            node_index node { no_node };
            // `\\?\` 접두를 붙인 절대 경로다. 끝 구분자는 없다.
            std::wstring path {};
            // 표지 탐색만 멈춘다. 작업 영역 안의 의존성과 빌드 폴더도 크기는 모두 센다.
            workspace_search search { workspace_search::none };
        };

        // 워커가 함께 쓰는 상태다. 노드 벡터와 작업 큐를 한 mutex로 지킨다. 잠금은 디렉터리 하나를 다 열거한 뒤
        // 자식 묶음을 붙일 때 한 번만 잡으므로 항목 수가 아니라 디렉터리 수만큼만 다툰다. 자식이 늘 부모보다 뒤에
        // 붙으므로 부모 인덱스 < 자식 인덱스가 보장되고, 롤업은 뒤에서 앞으로 한 번 훑으면 된다.
        struct scan_state
        {
            std::mutex mutex {};
            std::condition_variable_any wake {};
            std::vector<directory_task> queue {};
            std::size_t pending { 0 };
            std::vector<scan_node> nodes {};
            std::uint32_t error_count { 0 };
            std::vector<scan_failure> failures {};
            std::uint64_t cluster_size { 4096 };
            scan_progress* progress { nullptr };
            // 연 폴더 자체의 표지는 모두 보되, 그 아래에는 하위 폴더와 같은 탐색 기준을 쓴다.
            workspace_search root_search { workspace_search::none };
            // 찾은 폴더의 상대 경로는 연 폴더의 `\\?\` 경로 길이 뒤를 잘라 얻는다.
            std::size_t root_length { 0 };
            std::wstring_view only_root_child {};
        };

        [[nodiscard]] bool equals_ignore_case(const std::wstring_view left, const std::wstring_view right) noexcept
        {
            return CompareStringOrdinal(
                left.data(), static_cast<int>(left.size())
                , right.data(), static_cast<int>(right.size())
                , TRUE
            ) == CSTR_EQUAL;
        }

        [[nodiscard]] std::wstring_view extension_of(const std::wstring_view name) noexcept
        {
            const std::size_t dot { name.rfind(L'.') };
            if (dot == std::wstring_view::npos)
                return {};
            return name.substr(dot);
        }

        // 바로 아래 항목 하나가 부모에게 세우는 마커 플래그다.
        [[nodiscard]] std::uint32_t marker_flags_of(const std::wstring_view name, const bool directory) noexcept
        {
            // worktree·서브모듈의 `.git`은 파일이라 폴더와 똑같이 경계로 본다.
            if (equals_ignore_case(name, L".git"))
                return node_flag::has_git_marker;

            const std::wstring_view extension { extension_of(name) };
            if (directory)
            {
                if (equals_ignore_case(name, L"CMakeFiles"))
                    return node_flag::has_cmake_files;
                if (equals_ignore_case(extension, L".tlog"))
                    return node_flag::has_msbuild_marker;
                return 0;
            }

            if (equals_ignore_case(name, L"CMakeCache.txt"))
                return node_flag::has_cmake_cache;
            if (equals_ignore_case(name, L"CMakeLists.txt"))
                return node_flag::has_cmake_lists;
            if (equals_ignore_case(name, L"tasks.vs.json")
                || equals_ignore_case(name, L"launch.vs.json")
                || equals_ignore_case(extension, L".suo"))
                return node_flag::has_vs_user_settings;
            if (equals_ignore_case(extension, L".lastbuildstate"))
                return node_flag::has_msbuild_marker;

            const bool handwritten {
                std::any_of(handwritten_extensions.begin(), handwritten_extensions.end()
                    , [extension](const std::wstring_view candidate) { return equals_ignore_case(extension, candidate); })
            };
            return handwritten ? node_flag::has_handwritten_file : 0;
        }

        [[nodiscard]] std::u8string to_utf8(const std::wstring_view text)
        {
            if (text.empty())
                return {};

            const int text_length { static_cast<int>(text.size()) };
            const int size { WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), text_length, nullptr, 0, nullptr, nullptr) };
            if (size <= 0)
                return {};

            std::u8string result(static_cast<std::size_t>(size), u8'\0');
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), text_length, reinterpret_cast<char*>(result.data()), size, nullptr, nullptr);
            return result;
        }

        // 사용자가 직접 연 정션은 따라간다. 이때도 링크가 아니라 실제 폴더의 ID를 남겨야
        // 같은 정션이 다른 작업 영역을 가리키도록 바뀐 것을 삭제 직전에 알아볼 수 있다.
        [[nodiscard]] std::optional<directory_identity> read_root_identity(const std::wstring& path) noexcept
        {
            const HANDLE handle {
                CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES
                    , FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE
                    , nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr
                )
            };

            if (handle == INVALID_HANDLE_VALUE)
                return std::nullopt;

            FILE_ID_INFO id {};
            const BOOL known { GetFileInformationByHandleEx(handle, FileIdInfo, &id, sizeof(id)) };
            CloseHandle(handle);
            if (!known)
                return std::nullopt;

            directory_identity result {};
            result.volume = id.VolumeSerialNumber;
            std::copy_n(id.FileId.Identifier, result.file.size(), result.file.begin());
            return result;
        }

        [[nodiscard]] std::uint64_t round_up(const std::uint64_t value, const std::uint64_t unit) noexcept
        {
            if (unit == 0)
                return value;
            return (value + unit - 1) / unit * unit;
        }

        [[nodiscard]] std::int64_t to_ticks(const FILETIME& time) noexcept
        {
            return static_cast<std::int64_t>((static_cast<std::uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime);
        }

        [[nodiscard]] std::uint64_t logical_size_of(const WIN32_FIND_DATAW& data) noexcept
        {
            return (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
        }

        // 압축·스파스 파일만 파일마다 크기를 묻는다. 나머지는 클러스터 반올림으로 충분하고 파일을 열지 않아 빠르다.
        // NTFS가 MFT 안에 담는 아주 작은 파일은 반올림 탓에 과대 집계된다.
        [[nodiscard]] std::uint64_t allocated_size_of(const WIN32_FIND_DATAW& data, const std::wstring& parent, const std::uint64_t cluster_size)
        {
            const std::uint64_t logical { logical_size_of(data) };
            if ((data.dwFileAttributes & (FILE_ATTRIBUTE_COMPRESSED | FILE_ATTRIBUTE_SPARSE_FILE)) == 0)
                return round_up(logical, cluster_size);

            // 대부분인 일반 파일은 경로를 조립할 필요가 없다. 크기를 따로 묻는 파일만 절대 경로를 만든다.
            const std::wstring path { parent + L"\\" + data.cFileName };
            DWORD high { 0 };
            SetLastError(NO_ERROR);
            const DWORD low { GetCompressedFileSizeW(path.c_str(), &high) };
            if (low == INVALID_FILE_SIZE
                && GetLastError() != NO_ERROR)
                return round_up(logical, cluster_size);
            return (static_cast<std::uint64_t>(high) << 32) | low;
        }

        [[nodiscard]] bool is_drive_root(const std::wstring_view path) noexcept
        {
            return path.size() == 3 && path[1] == L':' && path[2] == L'\\';
        }

        [[nodiscard]] std::wstring strip_extended_prefix(const std::wstring_view path)
        {
            if (path.starts_with(L"\\\\?\\UNC\\"))
                return std::wstring { L"\\\\" } + std::wstring { path.substr(8) };
            if (path.starts_with(L"\\\\?\\"))
                return std::wstring { path.substr(4) };
            return std::wstring { path };
        }

        [[nodiscard]] std::wstring normalize_root(const std::wstring_view input)
        {
            std::wstring path { strip_extended_prefix(input) };
            std::replace(path.begin(), path.end(), L'/', L'\\');

            const DWORD needed { GetFullPathNameW(path.c_str(), 0, nullptr, nullptr) };
            if (needed > 0)
            {
                std::wstring full(needed, L'\0');
                const DWORD written { GetFullPathNameW(path.c_str(), needed, full.data(), nullptr) };
                if (written > 0 && written < needed)
                {
                    full.resize(written);
                    path = std::move(full);
                }
            }

            // `C:`만 남기면 "그 드라이브의 현재 폴더"가 되므로 드라이브 루트의 구분자는 남긴다.
            while (path.size() > 1
                && path.back() == L'\\'
                && !is_drive_root(path))
                path.pop_back();
            return path;
        }

        [[nodiscard]] std::wstring to_extended(const std::wstring& root_path)
        {
            std::wstring path {};
            if (root_path.starts_with(L"\\\\"))
                path = L"\\\\?\\UNC\\" + root_path.substr(2);
            else
                path = L"\\\\?\\" + root_path;
            if (path.back() == L'\\')
                path.pop_back();
            return path;
        }

        // 화면에 보일 경로다. 사용자가 고른 모양(`\\?\` 없음)으로 되돌린다.
        [[nodiscard]] std::wstring display_path_of(const std::wstring& extended_path)
        {
            std::wstring path { strip_extended_prefix(extended_path) };
            if (path.size() == 2 && path[1] == L':')
                path.push_back(L'\\');
            return path;
        }

        [[nodiscard]] std::wstring find_pattern_of(const std::wstring& extended_path)
        {
            // `\\?\` 접두로는 루트 디렉터리에 접근하지 못한다는 문서 주의를 따라 드라이브 루트만 접두 없이 묻는다.
            if (extended_path.size() == 6 && extended_path[5] == L':')
                return extended_path.substr(4) + L"\\*";
            return extended_path + L"\\*";
        }

        [[nodiscard]] std::wstring root_name_of(const std::wstring& root_path)
        {
            if (is_drive_root(root_path))
                return root_path.substr(0, 2);

            const std::size_t separator { root_path.rfind(L'\\') };
            if (separator == std::wstring::npos)
                return root_path;
            return root_path.substr(separator + 1);
        }

        // 마운트된 폴더 아래를 열었을 수 있으므로 드라이브 문자가 아니라 볼륨 경로로 클러스터 크기를 묻는다.
        [[nodiscard]] std::uint64_t cluster_size_of(const std::wstring& root_path)
        {
            constexpr std::uint64_t fallback { 4096 };
            std::array<wchar_t, MAX_PATH + 1> volume {};
            if (!GetVolumePathNameW(root_path.c_str(), volume.data(), static_cast<DWORD>(volume.size())))
                return fallback;

            DWORD sectors_per_cluster { 0 };
            DWORD bytes_per_sector { 0 };
            DWORD free_clusters { 0 };
            DWORD total_clusters { 0 };
            if (!GetDiskFreeSpaceW(volume.data(), &sectors_per_cluster, &bytes_per_sector, &free_clusters, &total_clusters))
                return fallback;

            const std::uint64_t size { static_cast<std::uint64_t>(sectors_per_cluster) * bytes_per_sector };
            return size == 0 ? fallback : size;
        }

        // 열지 못한 폴더를 적는다. state.mutex를 쥔 채 부른다. 한 폴더는 처음 까닭 하나만 센다 —
        // 열거가 끊긴 뒤 항목 수 넘침이 겹쳐도 "열지 못한 폴더 N개"가 부풀지 않는다.
        void record_failure_locked(scan_state& state, const node_index node, const scan_failure_kind kind, const DWORD code)
        {
            scan_node& target { state.nodes[node] };
            if (target.has(node_flag::access_denied))
                return;
            target.flags |= node_flag::access_denied;
            ++state.error_count;
            state.failures.push_back({ .node = node, .kind = kind, .code = static_cast<std::uint32_t>(code) });
        }

        void mark_directory_failed(scan_state& state, const node_index node, const scan_failure_kind kind, const DWORD code)
        {
            std::scoped_lock lock { state.mutex };
            record_failure_locked(state, node, kind, code);
        }

        // 열거 도중 예외(bad_alloc 등)가 나도 찾기 핸들을 닫는다. 워커는 예외를 잡아 다음 디렉터리로 넘어가므로
        // 핸들이 새면 스캔이 끝날 때까지 그 폴더가 열린 채 남는다.
        class find_handle
        {
        public:
            explicit find_handle(const HANDLE handle) noexcept
                : handle_ { handle }
            {
            }

            find_handle(const find_handle&) = delete;
            find_handle& operator=(const find_handle&) = delete;

            ~find_handle()
            {
                if (valid())
                    FindClose(handle_);
            }

            [[nodiscard]] HANDLE get() const noexcept
            {
                return handle_;
            }

            [[nodiscard]] bool valid() const noexcept
            {
                return handle_ != INVALID_HANDLE_VALUE;
            }

        private:
            HANDLE handle_ { INVALID_HANDLE_VALUE };
        };

        struct descend_entry
        {
            std::size_t local_index { 0 };
            std::wstring name {};
            workspace_search search { workspace_search::none };
        };

        void process_directory(scan_state& state, const directory_task& task, const std::stop_token& stop)
        {
            state.progress->set_current_path(display_path_of(task.path));

            const std::wstring pattern { find_pattern_of(task.path) };
            WIN32_FIND_DATAW data {};
            const find_handle find {
                FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH)
            };

            if (!find.valid())
            {
                // 드라이브 루트에는 `.`이 없어 빈 루트는 FILE_NOT_FOUND로 끝난다. 실패가 아니다.
                if (const DWORD code { GetLastError() }; code != ERROR_FILE_NOT_FOUND)
                    mark_directory_failed(state, task.node, scan_failure_kind::open_failed, code);
                return;
            }

            std::vector<scan_node> children {};
            std::vector<descend_entry> descend {};
            std::uint32_t marker_flags { 0 };
            const workspace_search child_search { task.node == 0 ? state.root_search : task.search };
            workspace_files files {};
            bool cancelled { false };
            do
            {
                // 종료 예산(3초)을 지키려고 디렉터리 경계가 아니라 항목마다 본다.
                if (stop.stop_requested())
                {
                    cancelled = true;
                    break;
                }

                const std::wstring_view name { data.cFileName };
                if (name == L"." || name == L"..")
                    continue;
                if (task.node == 0 && !state.only_root_child.empty() && name != state.only_root_child)
                    continue;

                const DWORD attributes { data.dwFileAttributes };
                const bool directory { (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0 };
                const bool reparse { (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 };
                const bool cloud { (attributes & cloud_attributes) != 0 };

                scan_node node {};
                node.parent = task.node;
                node.name = to_utf8(name);
                // 변환할 수 없는 이름을 U+FFFD로 바꾸면 실제 이름에 U+FFFD가 있는 이웃을 가리킬 수 있다.
                // 해당 노드를 만들지 않고 이 폴더도 통째 정리하지 못하게 한다.
                if (node.name.empty())
                {
                    mark_directory_failed(state, task.node, scan_failure_kind::enumeration_cut, ERROR_NO_UNICODE_TRANSLATION);
                    continue;
                }
                node.attributes = attributes;
                node.newest_write_time = to_ticks(data.ftLastWriteTime);
                if (directory)
                    node.flags |= node_flag::directory;
                if (reparse)
                    node.flags |= node_flag::reparse_point;
                if (cloud)
                    node.flags |= node_flag::cloud_placeholder;
                marker_flags |= marker_flags_of(name, directory);

                if (directory)
                {
                    state.progress->add_directory();
                    // 재분석 지점은 대상이 작업 영역 밖(다른 드라이브)일 수 있어 내려가지 않는다. 클라우드 폴더는
                    // 열거만으로도 원격 목록을 받아 올 수 있어 내려가지 않는다 [결정].
                    if (!reparse && !cloud)
                        descend.push_back({ children.size(), std::wstring { name }, workspace_search_in(child_search, node.name) });
                }
                else
                {
                    // 재분석 지점 파일(심볼릭 링크 등)은 크기 0이다. GetCompressedFileSizeW는 링크 대상 크기를
                    // 돌려주므로 부르지 않는다.
                    if (!reparse)
                    {
                        node.logical_bytes = logical_size_of(data);
                        if (!cloud)
                            node.allocated_bytes = allocated_size_of(data, task.path, state.cluster_size);
                    }
                    state.progress->add_file(node.allocated_bytes);
                    if (task.search != workspace_search::none)
                        files.observe(node, task.search);
                }
                children.push_back(std::move(node));
            } while (FindNextFileW(find.get(), &data));

            const DWORD enumeration_error { cancelled ? static_cast<DWORD>(ERROR_SUCCESS) : GetLastError() };
            if (cancelled)
                return;

            // 판정과 같은 표지로 고른다. 작업 영역이 하나 나오면 그 아래에서는 더 찾지 않는다.
            std::optional<workspace_kind> found_kind {};
            if (task.search != workspace_search::none)
            {
                found_kind = files.kind((marker_flags & node_flag::has_git_marker) != 0
                    , (marker_flags & node_flag::has_cmake_lists) != 0
                );
            }

            std::size_t pushed { 0 };
            {
                std::scoped_lock lock { state.mutex };
                // 도중에 끊긴 열거는 못 본 항목(.git·정션일 수 있다)이 남으므로 열지 못한 폴더와 같이 표시한다.
                // 분류기는 이 플래그가 선 폴더를 통째 삭제 단위로 쓰지 않는다.
                if (enumeration_error != ERROR_NO_MORE_FILES)
                    record_failure_locked(state, task.node, scan_failure_kind::enumeration_cut, enumeration_error);

                const std::size_t base { state.nodes.size() };
                // node_index는 32비트다. 넘치면 이 폴더의 자식을 버리고 오류로 센다.
                if (base + children.size() >= static_cast<std::size_t>(no_node))
                {
                    record_failure_locked(state, task.node, scan_failure_kind::too_many_items, ERROR_SUCCESS);
                    return;
                }

                // 자리를 먼저 잡는다. 부모의 자식 구간을 적은 뒤 insert가 bad_alloc으로 실패하면 구간이 없는 노드를
                // 가리켜 finalize가 범위 밖을 읽는다. 두 배씩 늘려 매번 정확히 잡는 O(n²) 재할당을 피한다.
                const std::size_t needed { base + children.size() };
                if (state.nodes.capacity() < needed)
                    state.nodes.reserve(std::max(needed, state.nodes.capacity() * 2));

                // 부모 기록을 노드 벡터를 늘리기 전에 끝낸다. 늘린 뒤에는 참조가 무효가 된다.
                {
                    scan_node& self { state.nodes[task.node] };
                    self.first_child = static_cast<std::uint32_t>(base);
                    self.child_count = static_cast<std::uint32_t>(children.size());
                    self.flags |= marker_flags;
                    // MSBuild 표식은 "바로 아래 또는 한 단계 아래"라 부모에게도 세운다. 이 디렉터리가 직접 본 표식만
                    // 올리므로 두 단계 넘게 번지지 않는다.
                    if ((marker_flags & node_flag::has_msbuild_marker) != 0
                        && self.parent != no_node)
                        state.nodes[self.parent].flags |= node_flag::has_msbuild_marker;
                }

                state.nodes.insert(state.nodes.end()
                    , std::make_move_iterator(children.begin())
                    , std::make_move_iterator(children.end())
                );
                for (descend_entry& entry : descend)
                {
                    const workspace_search search { found_kind.has_value() ? workspace_search::none : entry.search };
                    state.queue.push_back({ static_cast<node_index>(base + entry.local_index), task.path + L"\\" + entry.name, search });
                    ++state.pending;
                    ++pushed;
                }
            }
            if (pushed > 0)
                state.wake.notify_all();

            // 자식과 표지 플래그가 노드에 붙은 뒤에만 알린다. 항목 수 넘침으로 자식을 버린 폴더는 판정도 작업 영역으로 보지 않으므로
            // 그 길(위의 return)에서는 알리지 않는다. 노드 0(연 폴더)은 행이 아니다 — 판정이 작업 영역 하나로 연다.
            if (found_kind.has_value())
            {
                if (task.node == 0)
                {
                    state.progress->set_root_workspace();
                }
                else
                {
                    const std::wstring_view relative { std::wstring_view { task.path }.substr(std::min(task.path.size(), state.root_length + 1)) };
                    const std::size_t separator { relative.rfind(L'\\') };
                    const std::wstring_view name { separator == std::wstring_view::npos ? relative : relative.substr(separator + 1) };
                    state.progress->add_workspace({ .key = to_utf8(relative), .name = to_utf8(name), .kind = *found_kind });
                }
            }
        }

        void run_worker(scan_state& state, const std::stop_token& stop)
        {
            for (;;)
            {
                directory_task task {};
                {
                    std::unique_lock lock { state.mutex };
                    // stop_token을 받는 wait는 취소 요청 때 깨워 준다. 평범한 condition_variable이면 빈 큐에서
                    // 기다리던 워커가 취소를 모르고 영영 잠든다.
                    const bool ready { state.wake.wait(lock, stop, [&state] { return !state.queue.empty() || state.pending == 0; }) };
                    if (!ready
                        || stop.stop_requested()
                        || state.queue.empty())
                        return;

                    // 뒤에서 꺼내 깊이 우선으로 돈다. 너비 우선보다 큐에 쌓이는 경로 수가 적다.
                    task = std::move(state.queue.back());
                    state.queue.pop_back();
                }

                // jthread 밖으로 예외가 새면 프로세스가 끝나고, 여기서 pending을 줄이지 못하면 나머지 워커가 영영
                // 기다린다. 그 폴더만 열지 못한 것으로 치고 계속한다(spec 7.2: 워커 오류는 결과 구조체로 나른다).
                try
                {
                    process_directory(state, task, stop);
                }
                catch (...)
                {
                    mark_directory_failed(state, task.node, scan_failure_kind::unexpected, ERROR_SUCCESS);
                }

                bool finished { false };
                {
                    std::scoped_lock lock { state.mutex };
                    --state.pending;
                    finished = state.pending == 0;
                }
                if (finished)
                    state.wake.notify_all();
            }
        }

        [[nodiscard]] char8_t fold_ascii(const char8_t value) noexcept
        {
            if (value >= u8'A' && value <= u8'Z')
                return static_cast<char8_t>(value - u8'A' + u8'a');
            return value;
        }

        // 이름 비교는 find_node_by_relative_path와 같은 ASCII 접기를 쓴다. 접은 값이 같으면 바이트 순으로 정해
        // 실행마다 순서가 같게 한다.
        [[nodiscard]] bool name_less(const std::u8string& left, const std::u8string& right) noexcept
        {
            const std::size_t length { std::min(left.size(), right.size()) };
            for (std::size_t index { 0 }; index < length; ++index)
            {
                const char8_t left_folded { fold_ascii(left[index]) };
                const char8_t right_folded { fold_ascii(right[index]) };
                if (left_folded != right_folded)
                    return left_folded < right_folded;
            }
            if (left.size() != right.size())
                return left.size() < right.size();
            return left < right;
        }

        void finalize(scan_result& result)
        {
            std::vector<scan_node>& nodes { result.nodes };

            // 한 디렉터리의 자식은 노드 벡터에 연속으로 붙었으므로, 자식 인덱스 배열을 항등 배열로 두면 각 노드의
            // first_child가 그대로 구간 시작이 된다. 자리 0(루트)은 누구의 자식도 아니라 쓰이지 않는다.
            result.child_indices.resize(nodes.size());
            for (std::size_t index { 0 }; index < nodes.size(); ++index)
                result.child_indices[index] = static_cast<node_index>(index);

            // 자식이 늘 부모보다 뒤에 있으므로 뒤에서 앞으로 한 번 훑으면 손자까지 다 더해진 값이 부모로 올라간다.
            for (std::size_t index { nodes.size() - 1 }; index > 0; --index)
            {
                const scan_node& child { nodes[index] };
                scan_node& parent { nodes[child.parent] };
                parent.logical_bytes += child.logical_bytes;
                parent.allocated_bytes += child.allocated_bytes;
                parent.file_count += child.file_count;
                parent.directory_count += child.directory_count;
                if (child.is_directory())
                    ++parent.directory_count;
                else
                    ++parent.file_count;
                parent.newest_write_time = std::max(parent.newest_write_time, child.newest_write_time);

                if (child.has(node_flag::reparse_point)
                    || child.has(node_flag::contains_reparse_point))
                    parent.flags |= node_flag::contains_reparse_point;
                // 자기 바로 아래의 `.git`(has_git_marker)은 넣지 않는다. 자손 노드에 표식이 있을 때만 세운다.
                if (child.has(node_flag::has_git_marker)
                    || child.has(node_flag::contains_git_marker))
                    parent.flags |= node_flag::contains_git_marker;
            }

            // 크기는 롤업 뒤에야 정해지므로 정렬은 마지막에 한다.
            for (const scan_node& node : nodes)
            {
                if (node.child_count < 2)
                    continue;

                const auto first { result.child_indices.begin() + node.first_child };
                std::sort(first, first + node.child_count
                    , [&nodes](const node_index left, const node_index right)
                    {
                        const scan_node& left_node { nodes[left] };
                        const scan_node& right_node { nodes[right] };
                        if (left_node.allocated_bytes != right_node.allocated_bytes)
                            return left_node.allocated_bytes > right_node.allocated_bytes;
                        return name_less(left_node.name, right_node.name);
                    }
                );
            }
        }

        void keep_root_only(scan_result& result)
        {
            result.nodes.resize(1);
            scan_node& root { result.nodes.front() };
            root.first_child = 0;
            root.child_count = 0;
            result.child_indices.assign(1, 0);
        }

        [[nodiscard]] unsigned worker_count_of(const unsigned requested) noexcept
        {
            if (requested != 0)
                return requested;
            return std::clamp(std::thread::hardware_concurrency(), 2U, 8U);
        }
    }

    void scan_progress::add_file(const std::uint64_t allocated)
    {
        files_.fetch_add(1, std::memory_order_relaxed);
        bytes_.fetch_add(allocated, std::memory_order_relaxed);
    }

    void scan_progress::add_directory()
    {
        directories_.fetch_add(1, std::memory_order_relaxed);
    }

    void scan_progress::set_current_path(const std::wstring& path)
    {
        std::scoped_lock lock { path_mutex_ };
        current_path_ = path;
    }

    void scan_progress::add_workspace(found_workspace value)
    {
        std::scoped_lock lock { workspaces_mutex_ };
        workspaces_.push_back(std::move(value));
    }

    void scan_progress::set_root_workspace() noexcept
    {
        root_workspace_.store(true, std::memory_order_relaxed);
    }

    scan_progress_snapshot scan_progress::snapshot() const
    {
        scan_progress_snapshot result {};
        result.files = files_.load(std::memory_order_relaxed);
        result.directories = directories_.load(std::memory_order_relaxed);
        result.bytes = bytes_.load(std::memory_order_relaxed);
        result.root_workspace = root_workspace_.load(std::memory_order_relaxed);
        {
            std::scoped_lock lock { path_mutex_ };
            result.current_path = current_path_;
        }
        return result;
    }

    std::vector<found_workspace> scan_progress::workspaces_since(const std::size_t first) const
    {
        std::scoped_lock lock { workspaces_mutex_ };
        if (first >= workspaces_.size())
            return {};
        return { workspaces_.begin() + static_cast<std::ptrdiff_t>(first), workspaces_.end() };
    }

    bool folder_has_workspace_marker(const std::wstring_view root_path)
    {
        const std::wstring normalized { normalize_root(root_path) };
        if (normalized.empty())
            return false;
        const std::wstring base { to_extended(normalized) + L"\\" };
        if (GetFileAttributesW((base + L".git").c_str()) != INVALID_FILE_ATTRIBUTES)
            return true;
        const auto is_file = [&base](const std::wstring& name, const DWORD ignored)
        {
            const DWORD attributes { GetFileAttributesW((base + name).c_str()) };
            return attributes != INVALID_FILE_ATTRIBUTES && (attributes & (FILE_ATTRIBUTE_DIRECTORY | ignored)) == 0;
        };
        if (is_file(L"CMakeLists.txt", 0))
            return true;
        constexpr DWORD ignored { FILE_ATTRIBUTE_REPARSE_POINT | cloud_attributes };
        for (const std::u8string_view marker : project_manifest_names)
        {
            if (is_file(std::wstring { marker.begin(), marker.end() }, ignored))
                return true;
        }

        // *.sln*과 *.*proj는 확장자가 다른 파일도 찾으므로 스캔과 같은 이름 판정으로 거른다.
        for (const auto* const pattern : { L"*.sln*", L"*.*proj" })
        {
            WIN32_FIND_DATAW data {};
            const find_handle find { FindFirstFileExW((base + pattern).c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, 0) };
            if (find.valid() == false)
                continue;
            do
            {
                if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
                    continue;
                const std::u8string name { to_utf8(data.cFileName) };
                if (is_solution_file_name(name) || ((data.dwFileAttributes & ignored) == 0 && is_project_manifest_name(name)))
                    return true;
            } while (FindNextFileW(find.get(), &data));
        }
        return false;
    }

    scan_result scan_workspace(const scan_options& options, scan_progress& progress, const std::stop_token stop)
    {
        scan_result result {};
        FILETIME started {};
        GetSystemTimeAsFileTime(&started);
        result.scanned_at = to_ticks(started);
        result.root_path = normalize_root(options.root_path);
        result.cluster_size = cluster_size_of(result.root_path);

        const std::wstring extended_root { to_extended(result.root_path) };

        scan_node root {};
        root.name = to_utf8(root_name_of(result.root_path));
        root.flags = node_flag::directory;
        root.attributes = FILE_ATTRIBUTE_DIRECTORY;

        // 드라이브 루트는 `\\?\C:`가 아니라 `C:\`로 묻는다.
        const std::wstring attribute_path { is_drive_root(result.root_path) ? result.root_path : extended_root };
        WIN32_FILE_ATTRIBUTE_DATA root_data {};
        const bool root_exists { GetFileAttributesExW(attribute_path.c_str(), GetFileExInfoStandard, &root_data) != FALSE };
        if (root_exists)
        {
            root.attributes = root_data.dwFileAttributes;
            root.newest_write_time = to_ticks(root_data.ftLastWriteTime);
        }

        // 사용자가 연 폴더 자신이 정션이어도 사용자가 고른 것이므로 따라가 연다. 그 아래의 재분석 지점만 막는다.
        if (!root_exists
            || (root_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0
            || (options.restricted_root && (root_data.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | cloud_attributes)) != 0))
        {
            const DWORD code { root_exists ? static_cast<DWORD>(ERROR_DIRECTORY) : GetLastError() };
            root.flags |= node_flag::access_denied;
            result.nodes.push_back(std::move(root));
            result.child_indices.assign(1, 0);
            result.error_count = 1;
            result.failures.push_back({ .node = 0, .kind = scan_failure_kind::root_missing, .code = static_cast<std::uint32_t>(code) });
            result.cancelled = stop.stop_requested();
            return result;
        }

        result.root_identity = read_root_identity(attribute_path);
        scan_state state {};
        state.cluster_size = result.cluster_size;
        state.progress = &progress;
        const workspace_search search { options.find_workspaces ? workspace_search::all : workspace_search::none };
        state.root_search = workspace_search_in(search, root.name);
        state.root_length = extended_root.size();
        state.only_root_child = options.only_root_child;
        state.nodes.push_back(std::move(root));
        state.queue.push_back({ 0, extended_root, search });
        state.pending = 1;

        {
            const unsigned worker_count { worker_count_of(options.thread_count) };
            std::vector<std::jthread> workers {};
            workers.reserve(worker_count);
            for (unsigned index { 0 }; index < worker_count; ++index)
                workers.emplace_back([&state, stop] { run_worker(state, stop); });
            // jthread 소멸자가 join한다. 워커는 바깥 stop만 보며, jthread 자신의 stop 요청은 쓰지 않는다.
        }

        result.nodes = std::move(state.nodes);
        result.error_count = state.error_count;
        result.failures = std::move(state.failures);
        if (stop.stop_requested())
        {
            // v0.1은 부분 결과를 보이지 않으므로(spec 3.2) 루트만 남겨 메모리를 바로 돌려준다.
            result.cancelled = true;
            keep_root_only(result);
            return result;
        }

        finalize(result);
        return result;
    }
}
