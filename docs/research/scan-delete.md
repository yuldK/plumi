# Windows C++20에서 디렉터리 크기를 측정하고 파일을 정리하는 방법

> 2026-12-13에 조사한 설계 자료입니다. 현재 Plumi의 휴지통 이동과 재검증 절차는 [제품 명세](../spec.md)에서 확인할 수 있습니다.

**표기 규칙**
- `[문서]`는 이번 조사에서 learn.microsoft.com 또는 MS STL 소스를 직접 열어 확인한 내용입니다.
- `[추측]`은 문서로 확인하지 못해 추정이나 기억에 의존한 내용입니다. 구현 전에 실측이 필요합니다.
- 코드는 luil 저장소 스타일(Allman 중괄호, snake_case)로 썼습니다. 전부 컴파일해 보지는 않은 조각이므로 골격으로 보십시오.

## 0. 결론 요약

- **1차(단순안):**
  - 열거는 `FindFirstFileExW(FindExInfoBasic, FIND_FIRST_EX_LARGE_FETCH)`와 디렉터리 단위 작업 큐 스레드 풀로 합니다.
  - 크기는 "클러스터 반올림 할당 크기"로 계산합니다. 압축·스파스 파일만 `GetCompressedFileSizeW`로 보정합니다.
  - 재분석 지점은 따라가지 않습니다. 클라우드 플레이스홀더는 크기 0으로 집계하고 "클라우드" 태그를 붙입니다.
  - 삭제는 "계획(plan) 생성 → 실행" 2단계로 나눕니다. 드라이런은 실행 단계만 건너뛰면 됩니다.
  - 휴지통은 `IFileOperation`으로 최상위 산출물 폴더 단위로 보냅니다. 영구 삭제는 `FileDispositionInfoEx`(POSIX 의미론)를 직접 호출합니다.
- **후속 최적화안:**
  - 열거를 `GetFileInformationByHandleEx(FileIdExtdDirectoryInfo)` 일괄 조회로 바꿉니다. 열거 한 번에 `AllocationSize`와 128비트 파일 ID를 얻습니다.
  - 하드링크 중복 제거, 디스크 종류별 스레드 수 조정, 잠금 프로세스 표시(Restart Manager)를 넣습니다.
  - 관리자 권한 MFT 스캔(WizTree 방식)은 "드라이브 전체 시각화" 단계에서만 선택 기능으로 검토합니다. 구현 난도가 높습니다.
- **중요한 발견:** 클라우드 파일 API(OneDrive 등)는 자신의 재분석 지점을 일반 앱에서 숨깁니다. 따라서 재분석 태그 검사만으로는 OneDrive 플레이스홀더를 못 거를 수 있습니다. `FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS`·`OFFLINE` 속성을 함께 봐야 합니다(1.3절, 2.3절).

## 1. 열거

### 1.1 FindFirstFileExW

```cpp
HANDLE FindFirstFileExW(
  LPCWSTR lpFileName, FINDEX_INFO_LEVELS fInfoLevelId, LPVOID lpFindFileData,
  FINDEX_SEARCH_OPS fSearchOp, LPVOID lpSearchFilter, DWORD dwAdditionalFlags);
```

확인된 내용입니다.
- **`FindExInfoBasic`:** 8.3 대체 이름(`cAlternateFileName`) 조회를 생략하며, 이 필드는 항상 빈 문자열이 됩니다. [문서: WIN32_FIND_DATAW]
- **`FIND_FIRST_EX_LARGE_FETCH`(2):** "더 큰 버퍼로 디렉터리를 질의해 성능을 높일 수 있다"고 되어 있습니다. [문서: FindFirstFileExW]
- **`FIND_FIRST_EX_ON_DISK_ENTRIES_ONLY`(4):** 물리적으로 디스크에 있는 항목만 반환합니다. 파일 가상화 필터가 있을 때만 의미가 있습니다. OneDrive 같은 가상화 디렉터리를 펼치지 않으려는 목적에 후보가 됩니다. [문서] 실제 효과는 [추측]이므로 실측이 필요합니다.
- **경로 규칙:**
  - `lpFileName`은 끝에 백슬래시가 올 수 없습니다. 디렉터리 내용은 `dir\*`로 질의합니다.
  - 루트 디렉터리에는 `\\?\` 접두를 쓸 수 없습니다. `C:\*` 형태를 씁니다. [문서]
- **심볼릭 링크:** 경로가 심볼릭 링크를 가리키면 `WIN32_FIND_DATA`에는 대상이 아니라 링크 자체의 정보가 담깁니다. [문서]
- **재분석 태그:** `FILE_ATTRIBUTE_REPARSE_POINT`가 있으면 `dwReserved0`에 재분석 태그가 들어옵니다. 예: `IO_REPARSE_TAG_MOUNT_POINT`=0xA0000003, `IO_REPARSE_TAG_SYMLINK`=0xA000000C. [문서: WIN32_FIND_DATAW]
- **최신 속성:** NTFS에서는 속성이 최신이 아닐 수 있다는 주의가 있습니다. 정확한 속성이 필요하면 `GetFileInformationByHandle`을 쓰라고 합니다. [문서]

**한계:**
- `WIN32_FIND_DATA`에는 할당 크기가 없습니다. 논리 크기(`nFileSize*`)만 있습니다.
- 파일 ID도 없습니다. 그래서 하드링크 중복 제거와 정확한 디스크 사용량 계산에는 부족합니다.

**단일 디렉터리 열거 예제**

```cpp
#include <windows.h>
#include <stop_token>
#include <string>
#include <string_view>

#ifndef FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS
#define FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS 0x00400000
#endif
#ifndef FILE_ATTRIBUTE_RECALL_ON_OPEN
#define FILE_ATTRIBUTE_RECALL_ON_OPEN 0x00040000
#endif

enum class entry_kind { file, directory, link, cloud, other_reparse };

inline entry_kind classify(const WIN32_FIND_DATAW& fd)
{
    constexpr DWORD recall = FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS
        | FILE_ATTRIBUTE_RECALL_ON_OPEN
        | FILE_ATTRIBUTE_OFFLINE;
    const DWORD a = fd.dwFileAttributes;
    if (a & FILE_ATTRIBUTE_REPARSE_POINT)
    {
        if (fd.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT || fd.dwReserved0 == IO_REPARSE_TAG_SYMLINK)
            return entry_kind::link;
        return (a & recall) ? entry_kind::cloud : entry_kind::other_reparse;
    }
    if (a & recall)
        return entry_kind::cloud;      // 재분석 태그가 숨겨진 플레이스홀더 대비
    return (a & FILE_ATTRIBUTE_DIRECTORY) ? entry_kind::directory : entry_kind::file;
}

// dir: 정규화된 절대 경로, 끝 백슬래시 없음 (필요하면 \\?\ 접두 포함)
template <class on_entry_fn>
DWORD enumerate_dir(const std::wstring& dir, std::stop_token st, on_entry_fn&& on_entry)
{
    const std::wstring pattern = dir + L"\\*";
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &fd,
        FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE)
        return GetLastError();
    do
    {
        if (st.stop_requested())
            break;
        const std::wstring_view name{fd.cFileName};
        if (name == L"." || name == L"..")
            continue;
        on_entry(fd);
    } while (FindNextFileW(h, &fd));
    const DWORD err = GetLastError();  // 정상 종료는 ERROR_NO_MORE_FILES
    FindClose(h);
    return (err == ERROR_NO_MORE_FILES) ? ERROR_SUCCESS : err;
}
```

### 1.2 GetFileInformationByHandleEx 일괄 조회 (후속 최적화안의 핵심)

- 디렉터리 핸들 하나로 `FileIdExtdDirectoryInfo`(0x13, 첫 호출은 `...RestartInfo` 0x14)를 쓰면 한 번에 여러 항목이 옵니다. 개수는 버퍼 크기에 따라 정해지고, 같은 핸들에서 재호출하면 이어서 열거합니다. [문서: FILE_INFO_BY_HANDLE_CLASS]
- `FILE_ID_EXTD_DIR_INFO`에는 `EndOfFile`, `AllocationSize`(보통 섹터·클러스터 크기의 배수), `FileAttributes`, `ReparsePointTag`, `FILE_ID_128 FileId`가 있습니다. [문서: FILE_ID_EXTD_DIR_INFO]
  - 파일마다 따로 열지 않고도 할당 크기와 파일 ID를 얻습니다. 이것이 FindFirstFileEx 대비 가장 큰 이점입니다.
- `FileIdExtdDirectoryInfo`와 `FileFullDirectoryInfo`는 Windows 8 / Server 2012 이상입니다. [문서]
- `FileIdBothDirectoryInfo`는 Vista 이상입니다. `FILE_ID_BOTH_DIR_INFO`에는 8.3 이름과 64비트 ID가 있습니다.
- 디렉터리 핸들은 `FILE_FLAG_BACKUP_SEMANTICS`로 열어야 합니다. [문서: CreateFileW]
- 재분석 지점을 따라가지 않으려면 `FILE_FLAG_OPEN_REPARSE_POINT`도 줍니다. [문서]
- 열거 완료는 `GetLastError() == ERROR_NO_MORE_FILES`로 판단합니다. 이 판정은 문서에서 직접 확인하지 못했고, 흔한 관례입니다. [추측]

```cpp
#include <windows.h>
#include <cstdint>
#include <memory>
#include <string>

struct file_id_128 { std::uint8_t b[16]; };

template <class fn_t>
DWORD enumerate_dir_batched(const std::wstring& dir, std::stop_token st, fn_t&& on_entry)
{
    HANDLE h = CreateFileW(dir.c_str(), FILE_LIST_DIRECTORY,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return GetLastError();

    constexpr std::size_t buf_size = 256 * 1024;      // 크기는 실측으로 조정
    auto buf = std::make_unique<std::byte[]>(buf_size + 8);
    auto* base = reinterpret_cast<std::byte*>((reinterpret_cast<std::uintptr_t>(buf.get()) + 7) & ~std::uintptr_t{7});

    DWORD err = ERROR_SUCCESS;
    bool first = true;
    while (!st.stop_requested())
    {
        if (!GetFileInformationByHandleEx(h,
                first ? FileIdExtdDirectoryRestartInfo : FileIdExtdDirectoryInfo,
                base, static_cast<DWORD>(buf_size)))
        {
            err = GetLastError();
            if (err == ERROR_NO_MORE_FILES)
                err = ERROR_SUCCESS;
            break;
        }
        first = false;
        for (auto* p = reinterpret_cast<const FILE_ID_EXTD_DIR_INFO*>(base);;)
        {
            const std::wstring_view name{p->FileName, p->FileNameLength / sizeof(wchar_t)};
            if (name != L"." && name != L"..")
                on_entry(*p, name);   // p->AllocationSize, p->EndOfFile, p->FileAttributes, p->ReparsePointTag, p->FileId
            if (p->NextEntryOffset == 0)
                break;
            p = reinterpret_cast<const FILE_ID_EXTD_DIR_INFO*>(reinterpret_cast<const std::byte*>(p) + p->NextEntryOffset);
        }
    }
    CloseHandle(h);
    return err;
}
```

### 1.3 NtQueryDirectoryFile(Ex)

- `NtQueryDirectoryFileEx(FileHandle, Event, ApcRoutine, ApcContext, IoStatusBlock, FileInformation, Length, FileInformationClass, QueryFlags, FileName)`은 Windows 10 1709 이상입니다. 문서는 WDK(ntifs.h)에 있고 Win32 SDK 헤더에는 없습니다. [문서]
- 지원 클래스에는 `FileFullDirectoryInformation`, `FileIdBothDirectoryInformation`, `FileIdExtdDirectoryInformation`(60) 등이 있습니다. [문서]
- 쿼리 플래그는 다음과 같습니다. [문서]
  - `SL_RETURN_ON_DISK_ENTRIES_ONLY`(0x8): 가상화·JIT 확장 필터를 건너뛰고 디스크에 있는 항목만 반환합니다.
  - `SL_NO_CURSOR_UPDATE_QUERY`(0x10): 같은 핸들로 여러 스레드가 병렬 질의할 수 있게 합니다. 매 호출을 `SL_RESTART_SCAN`처럼 취급합니다.
- 이점: 가상화 필터 우회 옵션과 단일 큰 디렉터리 병렬 질의입니다.
- 단점:
  - `ntdll`을 `GetProcAddress`로 직접 붙여야 합니다.
  - 불안정 API 위험이 있습니다. 위험 정도는 [추측]입니다.
  - 일반 앱용 안정 헤더·라이브러리가 없습니다.
- 비-Ex `NtQueryDirectoryFile`의 winternl 문서 페이지는 404였습니다. 그래서 비-Ex는 확인하지 못했습니다.
- **권고:** 1차와 후속 최적화안 모두 채택하지 않습니다. OneDrive 가상 디렉터리 확장 문제가 실측에서 드러날 때만 재검토합니다.

### 1.4 std::filesystem의 성능 문제

- MS STL 소스(`stl/src/filesystem.cpp`)에서 확인했습니다. [문서: github.com/microsoft/STL]
  - `__std_fs_directory_iterator_open`은 `FindFirstFileExW(path, FindExInfoBasic, ..., FindExSearchNameMatch, nullptr, 0)`을 호출합니다.
  - 즉 `FindExInfoBasic`은 이미 쓰지만 `FIND_FIRST_EX_LARGE_FETCH`는 쓰지 않습니다(플래그 0).
- `std::filesystem`이 느리다는 일반론, 예를 들어 `file_size()`나 `status()`를 추가 호출하면 항목마다 시스템 호출이 늘어난다는 점은 이번에 벤치마크하지 않았습니다. [추측]
- 삭제 쪽: `std::filesystem::remove`는 내부적으로 `FILE_DISPOSITION_FLAG_DELETE | POSIX_SEMANTICS | IGNORE_READONLY_ATTRIBUTE`를 먼저 시도하고, 실패하면 일반 disposition으로 폴백합니다. [문서: STL 소스]
- **권고:** 열거와 삭제 모두 직접 구현합니다. 근거는 두 가지입니다.
  - 속성·재분석 태그·할당 크기를 직접 제어해야 합니다.
  - 항목별 실패 사유(Win32 오류 코드)를 로그에 남겨야 합니다.

### 1.5 MFT 직접 읽기(WizTree 방식)

- 방식: 파일 트리를 순회하지 않고 NTFS MFT를 한 번에 읽습니다. 관리자 권한이 필요합니다. 비관리자에서는 느린 일반 스캔으로 폴백합니다. 속도 배율은 개발사 주장이라 독립 검증이 아닙니다. [출처: WizTree FAQ 요약, ghacks, windowsforum 검색 결과]
- Win32로 접근하는 길은 두 가지입니다.
  - `FSCTL_ENUM_USN_DATA`: 볼륨 핸들(`\\.\X:`)이 필요하고 NTFS만 지원합니다. 시작점은 `MFT_ENUM_DATA`의 `StartFileReferenceNumber = 0`입니다. SMB 3.0 등 네트워크 공유는 미지원입니다. [문서]
  - 볼륨 직접 열기: 관리자 권한이 필요합니다. [문서: CreateFileW "Physical Disks and Volumes"]
- USN 레코드에서 얻는 정보는 파일 이름, 부모 참조, 속성 정도입니다. 크기(할당·논리)는 USN 레코드에 없는 것으로 알고 있습니다. [추측] 크기를 얻으려면 `$MFT` 레코드를 직접 파싱해야 합니다. 이 방식이 WizTree 속도의 근원일 것입니다. [추측]
- 장점: 드라이브 전체를 수 초 안에 훑을 수 있습니다. SpaceSniffer식 "특정 폴더 아래 전체 작업영역" 시각화에 유리합니다.
- 단점:
  - UAC 상승이 필요합니다.
  - NTFS에 한정됩니다. ReFS·exFAT·네트워크는 별도 경로가 필요합니다.
  - MFT 파싱(런리스트, 속성 리스트, 압축·스파스 계산)을 직접 구현해야 합니다. 재분석 지점과 클라우드 파일 판정이 더 어려워집니다.
  - 삭제 직전에는 어차피 일반 API로 재검증해야 합니다.
- **권고:** 후속 3단계 이후 선택 기능으로 둡니다. 1차에서는 도입하지 않습니다.

### 1.6 병렬 스캔

- **구조:** 디렉터리 단위 작업 큐를 둡니다. 워커가 디렉터리 하나를 열거하고, 하위 디렉터리를 큐에 넣습니다. 크기는 워커별 로컬 누적 후 트리 롤업으로 합칩니다.
- **스레드 수**(모두 [추측], 실측 필요):
  - SSD/NVMe는 `clamp(hardware_concurrency, 2, 8)`로 시작합니다.
  - HDD와 네트워크는 1~2로 줄입니다.
  - 디스크 종류 판별은 `IOCTL_STORAGE_QUERY_PROPERTY`의 seek penalty로 합니다. 이 방법은 기억에 의존했고 문서로 확인하지 않았습니다. [추측]
- **종료 판정:** `pending` 카운터를 씁니다. 하위 디렉터리를 큐에 넣기 전에 `pending++`, 디렉터리 처리를 마치면 `pending--` 합니다. 0이 되면 완료입니다.
- **취소:** `std::stop_token`을 디렉터리 경계와 항목 루프에서 확인합니다. 취소하면 열린 핸들(`FindClose`/`CloseHandle`)을 정리하고 부분 결과를 폐기하거나 "부분" 표시로 보존합니다.
- **진행률:** 워커가 `atomic<uint64_t>` 카운터(파일 수, 디렉터리 수, 바이트)를 갱신합니다. UI는 타이머로 10~30Hz 폴링합니다. 항목마다 콜백으로 UI를 호출하지 않습니다. 총량을 미리 알 수 없으므로 진행률은 "스캔한 항목 수"를 표시합니다. [설계 판단]

```cpp
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

struct scan_progress
{
    std::atomic<std::uint64_t> files{0};
    std::atomic<std::uint64_t> dirs{0};
    std::atomic<std::uint64_t> bytes{0};
    std::atomic<std::uint64_t> errors{0};
};

class scan_pool
{
public:
    // process_dir(dir, push_child)가 디렉터리 하나를 처리한다.
    template <class process_fn>
    void run(std::wstring root, unsigned workers, std::stop_token st, process_fn&& process_dir)
    {
        push(std::move(root));
        std::vector<std::jthread> threads;
        for (unsigned i = 0; i < workers; ++i)
        {
            threads.emplace_back([&, this] {
                std::wstring dir;
                while (pop(dir, st))
                {
                    process_dir(dir, [this](std::wstring child) { push(std::move(child)); });
                    finish_one();
                }
            });
        }
        // jthread 소멸자가 join
    }

private:
    void push(std::wstring d)
    {
        {
            std::scoped_lock lk{mu_};
            ++pending_;
            q_.push_back(std::move(d));
        }
        cv_.notify_one();
    }
    void finish_one()
    {
        std::scoped_lock lk{mu_};
        if (--pending_ == 0)
            cv_.notify_all();
    }
    bool pop(std::wstring& out, std::stop_token st)
    {
        std::unique_lock lk{mu_};
        cv_.wait(lk, [&] { return !q_.empty() || pending_ == 0 || st.stop_requested(); });
        if (q_.empty() || st.stop_requested())
            return false;
        out = std::move(q_.front());
        q_.pop_front();
        return true;
    }

    std::mutex mu_;
    std::condition_variable cv_;
    std::deque<std::wstring> q_;
    std::size_t pending_ = 0;
};
```

## 2. 크기 계산

### 2.1 논리 크기와 디스크 할당 크기

- **논리 크기:** `WIN32_FIND_DATA`의 `nFileSizeHigh/Low`입니다. 크기 = `(High << 32) | Low`입니다. [문서]
- **`GetCompressedFileSizeW(LPCWSTR path, LPDWORD high)`:** [문서]
  - 압축 파일이면 압축 후 크기를, 스파스 파일이면 스파스 크기를 돌려줍니다.
  - 압축·스파스가 아니거나 해당 기능이 없는 볼륨이면 실제 파일 크기를 돌려줍니다. 클러스터로 반올림하지 않습니다.
  - 실패하면 `INVALID_FILE_SIZE`입니다. `high`를 넘긴 경우 `GetLastError() != NO_ERROR`로 실패를 판별합니다.
  - 심볼릭 링크는 대상의 크기를 반환합니다. 링크를 열거할 때 이 함수를 쓰지 마십시오.
- **일괄 조회 방식:** 후속 최적화안은 `FILE_ID_EXTD_DIR_INFO::AllocationSize`를 그대로 씁니다. 반올림이 필요 없고 압축·스파스도 파일마다 열지 않고 얻을 수 있습니다. 압축·스파스 파일에서 이 값이 `GetCompressedFileSizeW`와 정확히 일치하는지는 실측으로 비교해야 합니다. [추측]
- **클러스터 크기(1차 단순안용):** `GetDiskFreeSpaceW(root, &spc, &bps, ...)`의 `spc * bps`입니다. 루트 경로는 끝 백슬래시가 필요합니다. [문서]
  - 볼륨별로 한 번만 계산해 캐시합니다. 마운트 지점은 건너뛰므로 보통 스캔 루트의 볼륨 하나로 충분합니다.
- 스캔 결과에는 "논리 크기 합"과 "디스크 할당 크기 합"을 둘 다 저장하고, UI에서 전환할 수 있게 합니다. [설계 제안]

```cpp
inline std::uint64_t round_up(std::uint64_t v, std::uint64_t unit)
{
    return unit ? (v + unit - 1) / unit * unit : v;
}

inline std::uint64_t allocated_size_simple(const WIN32_FIND_DATAW& fd, const std::wstring& full_path, std::uint64_t cluster)
{
    constexpr DWORD recall = FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN | FILE_ATTRIBUTE_OFFLINE;
    const std::uint64_t logical = (std::uint64_t{fd.nFileSizeHigh} << 32) | fd.nFileSizeLow;
    if (fd.dwFileAttributes & recall)
        return 0;   // 로컬 미보유로 간주 [추측: 부분 수화 파일은 과소 집계될 수 있음]
    if (fd.dwFileAttributes & (FILE_ATTRIBUTE_COMPRESSED | FILE_ATTRIBUTE_SPARSE_FILE))
    {
        DWORD high = 0;
        const DWORD low = GetCompressedFileSizeW(full_path.c_str(), &high);
        if (low == INVALID_FILE_SIZE && GetLastError() != NO_ERROR)
            return round_up(logical, cluster);
        return (std::uint64_t{high} << 32) | low;
    }
    return round_up(logical, cluster);   // NTFS 작은 파일 상주(MFT 내부) 처리는 [추측: 과대 집계 가능]
}
```

### 2.2 하드링크 중복 방지

- `FILE_STANDARD_INFO`에 `NumberOfLinks`와 `DeletePending`이 있습니다. 단, 이것은 파일을 열어서 `GetFileInformationByHandleEx(FileStandardInfo)`로 얻습니다. [문서]
- 디렉터리 일괄 조회(`FILE_ID_EXTD_DIR_INFO`)에는 링크 수가 없고 `FileId`만 있습니다. [문서]
- **권고:** 링크 수를 모르더라도 `(볼륨 일련번호, FILE_ID_128)`을 키로 한 집합에 넣어 처음 본 파일만 합산합니다.
  - 볼륨 일련번호는 스캔 루트 핸들에서 `FILE_ID_INFO`(`FileIdInfo`)로 얻습니다. 이 클래스는 Windows 8 이상입니다. [문서]
  - 메모리는 항목당 약 32바이트이므로 파일 수백만 개면 수십~백 MB입니다. [추측]
  - 부담되면 "하드링크 의심" 조건으로 한정합니다. 예를 들어 같은 `FileId`가 두 번 나올 때만 해시 집합에 올리는 지연 방식은 구현이 복잡하므로 후속 과제로 둡니다. [설계 제안]
- 1차 단순안은 `FindFirstFileEx` 기반이라 파일 ID가 없습니다. 하드링크 중복 제거를 하지 않고 "하드링크 중복 가능" 주의를 UI에 적습니다. 빌드 산출물에서 하드링크는 드뭅니다. [추측]

### 2.3 압축·스파스·클라우드 파일

- `FILE_ATTRIBUTE_COMPRESSED`는 파일이면 전체 데이터 압축, 디렉터리면 새 파일의 기본 압축을 뜻합니다. `FILE_ATTRIBUTE_SPARSE_FILE`은 파일의 어느 스트림이든 한 번이라도 스파스였다면 설정됩니다. [문서]
- 클라우드 파일의 속성 의미는 다음과 같습니다. [문서: File Attribute Constants]
  - `FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS`(0x00400000): 파일 데이터 일부 또는 전부가 로컬에 없고, 읽으면 원격에서 가져오는 비용이 듭니다. 커널 모드에서만 설정할 수 있습니다.
  - `FILE_ATTRIBUTE_RECALL_ON_OPEN`(0x00040000, `FILE_ATTRIBUTE_EA`와 같은 값): 디렉터리 열거 클래스에서만 나타납니다. 이 항목은 로컬에 물리적 표현이 없고, 열면 더 비싸다는 뜻입니다.
  - `FILE_ATTRIBUTE_OFFLINE`(0x1000): 원격 저장소로 이동된 데이터입니다.
  - `FILE_ATTRIBUTE_PINNED` / `UNPINNED`: 로컬 유지 의도입니다.
- 이 속성들은 "수화(hydration) 중이거나 플레이스홀더인 파일"을 판별하는 후보입니다. 열거 단계의 메타데이터만 읽으므로 파일 내용을 읽지 않는 한 다운로드는 일어나지 않습니다. 이 점은 [추측]이며 실측으로 확인해야 합니다.
- **클라우드 크기 정책 제안:** 이 속성이 있으면 디스크 할당은 0으로 합산하고, 논리 크기는 별도 "클라우드 전용" 항목으로 표시합니다. 정확한 부분 수화 크기는 알 수 없음을 표시합니다. [설계 제안]

## 3. 위험 처리

### 3.1 재분석 지점

- 클라우드 파일 API 문서의 핵심 문장입니다. 클라우드 파일 API는 재분석 지점을 "동기화 엔진과 `%systemroot%` 아래 이미지의 프로세스를 제외한 모든 애플리케이션에서 항상 숨깁니다." 재분석 지점을 올바르게 이해하는 앱은 `RtlSetProcessPlaceholderCompatibilityMode`로 노출을 강제할 수 있습니다. [문서: Build a Cloud Sync Engine]
  - 따라서 우리 앱에서는 OneDrive 플레이스홀더가 재분석 태그 없이 일반 파일처럼 보일 수 있습니다.
  - 그래서 위 `classify()`가 재분석 태그와 별개로 회상(RECALL) 속성을 본 것입니다.
  - 이 노출 강제 호출은 쓰지 않아도 됩니다. 쓰면 오히려 태그를 보고 판별하기 쉬워질 수 있으나, 부작용은 미검증입니다. [추측]
- 정크션·심볼릭 링크: `WIN32_FIND_DATA`는 링크 자체의 정보를 반환합니다. [문서] 재귀하지 않고 "링크" 노드로 기록만 합니다.
- 기타 재분석 태그(`IO_REPARSE_TAG_*`)는 판별 못 하면 재귀하지 않는 쪽이 안전합니다. 이 목록에는 DEDUP, DFS, HSM, SIS, WIM, NFS 등이 있습니다. [문서: WIN32_FIND_DATAW]
  - 다만 DEDUP 파일은 할당 크기 의미가 일반 파일과 다릅니다. 집계 정책은 별도로 정해야 합니다. [추측]
- `CreateFileW`에 `FILE_FLAG_OPEN_REPARSE_POINT`를 주면 심볼릭 링크에서 대상이 아니라 링크 자체의 핸들이 열립니다. `FILE_FLAG_DELETE_ON_CLOSE`를 줘도 링크 자체가 대상이 됩니다. [문서]
- `FILE_FLAG_OPEN_NO_RECALL`(0x00100000)은 "데이터를 요청하되 원격 저장소에 그대로 두라"는 플래그입니다. 원격 저장소 시스템용으로 설명되어 있고 OneDrive에 통하는지는 확인하지 못했습니다. [문서 + 추측]
- **삭제 시 링크 처리:**
  - `DeleteFileW`는 대상이 아니라 링크를 지웁니다. [문서]
  - `RemoveDirectoryW`는 정크션이면 대상이 비어 있지 않아도 링크만 제거하고 대상은 건드리지 않습니다. [문서]
  - 단, 재귀 삭제에서 정크션 안으로 들어가면 대상이 지워질 위험이 있으므로 정크션과 심볼릭 링크는 절대 따라 들어가지 않습니다. 그리고 링크 자체만 제거합니다.

### 3.2 긴 경로

- 기본 한도는 `MAX_PATH`(260)입니다. `\\?\` 접두를 쓰면 문자열 파싱을 끄고 약 32,767자까지 허용합니다. 단 이 접두에서는 `/`, `.`, `..`을 쓸 수 없고 상대 경로도 쓸 수 없습니다. UNC는 `\\?\UNC\server\share` 형태입니다. [문서: Naming Files, Paths, and Namespaces / Maximum Path Length Limitation]
- Windows 10 1607 이상에서는 레지스트리 `HKLM\SYSTEM\CurrentControlSet\Control\FileSystem\LongPathsEnabled=1`과 매니페스트 `<ws2:longPathAware>true</ws2:longPathAware>` 둘 다 있어야 접두 없이도 길게 쓸 수 있습니다. 레지스트리 값은 프로세스당 캐시되어 부팅이 필요할 수 있습니다. [문서]
- `FindFirstFileExW`, `CreateFileW`, `DeleteFileW`, `RemoveDirectoryW`, `GetCompressedFileSizeW` 등이 이 확장 대상 함수 목록에 있습니다. [문서]
- 셸과 파일 시스템은 요구 조건이 다릅니다. Win32 API로 만든 경로를 셸 UI가 제대로 해석하지 못할 수 있습니다. [문서] 그래서 `IFileOperation`/`SHCreateItemFromParsingName`에서는 긴 경로가 실패할 수 있습니다. 그 경우의 대응은 4.3절에 있습니다. [추측]
- **권고:** 앱 내부에서는 항상 `GetFullPathNameW`로 정규화한 절대 경로에 `\\?\`를 붙여 사용합니다. 매니페스트도 `longPathAware`로 선언합니다. 루트(`C:\`)는 접두를 쓰지 않습니다. [문서]
- 접두를 쓰면 이름 끝의 공백·마침표나 `nul` 같은 예약 이름도 파싱되지 않고 파일 시스템에 그대로 전달됩니다. 오동작한 빌드 도구가 만든 이런 파일 삭제에 유용할 것입니다. [추측]

```cpp
inline std::wstring to_extended_path(std::wstring_view path)
{
    std::wstring full(32768, L'\0');
    const DWORD n = GetFullPathNameW(std::wstring{path}.c_str(), static_cast<DWORD>(full.size()), full.data(), nullptr);
    if (n == 0 || n >= full.size())
        return {};
    full.resize(n);
    if (full.starts_with(LR"(\\?\)"))
        return full;
    if (full.starts_with(LR"(\\)"))
        return LR"(\\?\UNC\)" + full.substr(2);
    return LR"(\\?\)" + full;
}
```

### 3.3 읽기 전용 속성

- `DeleteFileW`는 읽기 전용 파일에서 `ERROR_ACCESS_DENIED`로 실패합니다. 지우려면 먼저 읽기 전용 속성을 제거해야 합니다. [문서: DeleteFileW]
- `FILE_ATTRIBUTE_READONLY`는 디렉터리에는 적용되지 않습니다. [문서]
- `FILE_DISPOSITION_IGNORE_READONLY_ATTRIBUTE`(0x10)는 읽기 전용 파일도 삭제 가능하게 합니다. [문서: ntddk FILE_DISPOSITION_INFORMATION_EX] MS STL도 이를 씁니다. [문서: STL 소스]
  - 폴백으로는 `SetFileInformationByHandle(FileBasicInfo)`로 속성에서 READONLY를 뺀 뒤 일반 disposition을 사용합니다.
- 빌드 산출물 중에는 git이나 일부 도구가 읽기 전용으로 만든 파일이 흔합니다. [추측]

### 3.4 잠긴 파일(VS가 잡은 PDB 등)

- `DeleteFileW`는 다른 핸들이 일반 I/O나 메모리 매핑으로 열려 있고 `FILE_SHARE_DELETE`로 열리지 않았다면 실패합니다. [문서]
- 매핑된 뷰가 있으면 `STATUS_CANNOT_DELETE`로 실패합니다. 읽기 전용이거나 매핑된 뷰가 있다는 뜻입니다. [문서: ntddk]
- 사용 중 파일 처리 정책은 다음과 같습니다.
  - 재시도를 몇 번 하되 오래 매달리지 않습니다. 횟수는 [추측]입니다.
  - 실패하면 "잠김"으로 기록하고 계속 진행합니다.
  - 가능하면 잠근 프로세스를 `RmGetList`로 찾아 사용자에게 보여줍니다. `RmStartSession → RmRegisterResources(파일) → RmGetList`입니다. 등록 경로가 디렉터리면 `ERROR_ACCESS_DENIED`이므로 파일만 등록합니다. 버퍼가 작으면 `ERROR_MORE_DATA`가 옵니다. Vista 이상입니다. [문서: RmGetList]
- 파일을 강제로 닫거나 프로세스를 종료하는 기능은 두지 않습니다. 사용자가 VS를 닫도록 안내합니다. [설계 제안]

```cpp
#include <restartmanager.h>
#pragma comment(lib, "Rstrtmgr.lib")

std::vector<std::wstring> find_lockers(const std::wstring& file_path)
{
    std::vector<std::wstring> result;
    DWORD session = 0;
    WCHAR key[CCH_RM_SESSION_KEY + 1]{};
    if (RmStartSession(&session, 0, key) != ERROR_SUCCESS)
        return result;
    LPCWSTR files[] = {file_path.c_str()};
    if (RmRegisterResources(session, 1, files, 0, nullptr, 0, nullptr) == ERROR_SUCCESS)
    {
        UINT needed = 0;
        UINT count = 0;
        DWORD reasons = 0;
        DWORD rc = RmGetList(session, &needed, &count, nullptr, &reasons);
        if (rc == ERROR_MORE_DATA)
        {
            std::vector<RM_PROCESS_INFO> info(needed);
            count = needed;
            if (RmGetList(session, &needed, &count, info.data(), &reasons) == ERROR_SUCCESS)
            {
                for (UINT i = 0; i < count; ++i)
                    result.emplace_back(info[i].strAppName);
            }
        }
    }
    RmEndSession(session);
    return result;
}
```

### 3.5 권한 거부

- 열거 중 `ERROR_ACCESS_DENIED`가 나면 해당 디렉터리만 "접근 불가"로 표시하고 합계에는 "일부 누락"을 표시합니다. 작업은 계속합니다. [설계 제안]
- 일반 사용자의 작업 폴더 스캔에서는 드물겠지만, 시스템 폴더나 다른 사용자 폴더에서는 흔합니다. [추측]
- 관리자 권한 상승은 기본 요구하지 않습니다.

## 4. 삭제

### 4.1 공통 설계: 계획 → 실행

```cpp
enum class delete_mode { recycle, permanent };

struct delete_item
{
    std::wstring path;            // \\?\ 정규화 절대 경로
    bool         is_dir = false;
    std::uint64_t logical_bytes = 0;
    std::uint64_t allocated_bytes = 0;
    std::wstring reason;          // 매칭된 규칙 id
};

struct delete_failure
{
    std::wstring path;
    DWORD        win32_error = 0;
    std::wstring hint;            // "잠김: devenv.exe" 등
};
```

- **드라이런:** 계획 생성(스캔)까지만 하고 실행 단계를 건너뜁니다. 같은 `delete_item` 목록을 UI에 그대로 보여 줍니다.
- **삭제 직전 재검증**(TOCTOU 대응):
  - 열거와 작업 사이에 다른 스레드나 프로세스가 파일을 만들거나 지울 수 있다는 경고가 문서에 있습니다. [문서: FindFirstFileExW]
  - 그래서 삭제 직전에 대상이 아직 존재하는지와 재분석 지점 여부를 다시 확인합니다.
  - `GetFinalPathNameByHandleW`로 실제 경로를 얻어 작업 영역 루트 하위인지 재확인합니다. [설계 제안, 함수 자체는 문서 목록에 있음]
- **안전장치**(모두 [설계 제안]):
  - 드라이브 루트, 사용자 프로필 루트, 작업 영역 루트 자체는 대상에서 제외합니다.
  - 소스 파일로 의심되는 대상(예: `.git`, 소스 확장자가 든 디렉터리)은 사용자 확인을 한 번 더 받습니다.
  - 기본은 휴지통, 영구 삭제는 명시 선택으로 합니다.

### 4.2 영구 삭제 (POSIX 의미론)

- **`FILE_DISPOSITION_INFO_EX`:** Win32 문서 페이지는 404였습니다. 대신 다음 근거로 확인했습니다.
  - ntddk 문서의 `FILE_DISPOSITION_INFORMATION_EX` 플래그: DELETE=0x1, POSIX_SEMANTICS=0x2, FORCE_IMAGE_SECTION_CHECK=0x4, ON_CLOSE=0x8, IGNORE_READONLY_ATTRIBUTE=0x10. [문서]
  - MS STL 소스에서 Win32 이름 `FILE_DISPOSITION_FLAG_*`가 `SetFileInformationByHandle(FileDispositionInfoEx)`에 쓰이는 것을 확인했습니다. [문서: STL 소스]
- **POSIX 의미론의 효과:**
  - 설정하지 않으면 모든 핸들이 닫힐 때까지 삭제가 지연됩니다. 설정하면 핸들이 열려 있어도 이름은 즉시 네임스페이스에서 사라집니다. 열린 핸들은 계속 데이터에 접근할 수 있습니다. [문서]
  - 즉 `DeleteFile`로는 실패하던 "다른 프로세스가 열고 있지만 `FILE_SHARE_DELETE`로 열린" 경우를 처리할 수 있습니다.
  - `DeleteFileW`/`RemoveDirectoryW` 문서에도 POSIX 삭제가 핸들이 열려 있어도 삭제하며 이후 열기가 `ERROR_FILE_NOT_FOUND`로 실패한다고 적혀 있습니다. [문서]
  - 단 다른 프로세스가 `FILE_SHARE_DELETE` 없이 열고 있으면 해 열기 자체가 `ERROR_SHARING_VIOLATION`이 됩니다. 이는 `CreateFileW`의 공유 모드 규칙 때문입니다. [문서] PDB 잠금에서 이 경우가 흔할 것입니다. [추측]
- 폴백: `FileDispositionInfoEx`가 `ERROR_INVALID_PARAMETER`/`ERROR_INVALID_FUNCTION`/`ERROR_NOT_SUPPORTED`로 실패하는 파일 시스템이 있습니다. STL이 이 세 오류에서 `FileDispositionInfo`로 폴백합니다. [문서: STL 소스]
- 디렉터리는 비어 있어야 삭제됩니다. `RemoveDirectoryW`는 빈 디렉터리 전용입니다. [문서] 재귀 삭제는 직접 구현합니다.
  - 문서는 재귀 삭제에 `SHFileOperation`을 안내하지만, 실패 항목 단위 보고·재분석 지점 제어가 안 되므로 쓰지 않습니다. [설계 판단]

```cpp
#include <windows.h>
#include <string>
#include <vector>

#ifndef FILE_DISPOSITION_FLAG_DELETE
#define FILE_DISPOSITION_FLAG_DELETE 0x1
#define FILE_DISPOSITION_FLAG_POSIX_SEMANTICS 0x2
#define FILE_DISPOSITION_FLAG_IGNORE_READONLY_ATTRIBUTE 0x10
#endif

// 파일, 디렉터리, 링크(링크 자체)를 한 개 지운다. 재분석 지점을 따라가지 않는다.
DWORD delete_one(const std::wstring& path)
{
    HANDLE h = CreateFileW(path.c_str(), DELETE | FILE_READ_ATTRIBUTES | SYNCHRONIZE,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return GetLastError();

    FILE_DISPOSITION_INFO_EX ex{};
    ex.Flags = FILE_DISPOSITION_FLAG_DELETE
        | FILE_DISPOSITION_FLAG_POSIX_SEMANTICS
        | FILE_DISPOSITION_FLAG_IGNORE_READONLY_ATTRIBUTE;
    DWORD err = ERROR_SUCCESS;
    if (!SetFileInformationByHandle(h, FileDispositionInfoEx, &ex, sizeof(ex)))
    {
        err = GetLastError();
        if (err == ERROR_INVALID_PARAMETER || err == ERROR_INVALID_FUNCTION || err == ERROR_NOT_SUPPORTED)
        {
            // 폴백: 읽기 전용 해제 후 전통적 삭제 표시
            FILE_BASIC_INFO bi{};
            bi.FileAttributes = FILE_ATTRIBUTE_NORMAL;   // 시간 필드 0 = 변경 안 함 [추측: 의미는 FILE_BASIC_INFO 문서로 재확인]
            SetFileInformationByHandle(h, FileBasicInfo, &bi, sizeof(bi));
            FILE_DISPOSITION_INFO di{TRUE};
            err = SetFileInformationByHandle(h, FileDispositionInfo, &di, sizeof(di)) ? ERROR_SUCCESS : GetLastError();
        }
    }
    CloseHandle(h);
    return err;
}

// 깊이 우선 재귀. 링크/클라우드는 따라 들어가지 않는다.
void delete_tree(const std::wstring& dir, std::stop_token st, std::vector<delete_failure>& failures)
{
    enumerate_dir(dir, st, [&](const WIN32_FIND_DATAW& fd) {
        const std::wstring child = dir + L"\\" + fd.cFileName;
        const entry_kind k = classify(fd);
        if (k == entry_kind::directory)
            delete_tree(child, st, failures);
        const DWORD e = delete_one(child);   // 링크(링크 자체), 파일, 비워진 디렉터리
        if (e != ERROR_SUCCESS && e != ERROR_FILE_NOT_FOUND && e != ERROR_PATH_NOT_FOUND)
            failures.push_back({child, e, {}});
    });
    // 호출자가 dir 자체를 마지막에 delete_one 한다.
}
```

- **예외 케이스:**
  - `ERROR_SHARING_VIOLATION`(32)이면 `find_lockers`로 힌트를 붙입니다.
  - `ERROR_DIR_NOT_EMPTY`(145)는 하위 실패의 결과이므로 별도로 중복 보고하지 않습니다. [추측: 이 오류 코드 값은 기억 기반]
  - 클라우드 플레이스홀더를 `delete_one`으로 지울 때 다운로드가 일어나는지는 확인하지 못했습니다. [추측: 삭제는 데이터를 읽지 않으므로 수화되지 않을 것으로 보지만 실측 필요]
  - 그래서 1차에서는 클라우드 항목을 기본 제외하고, 사용자가 명시적으로 선택한 경우에만 삭제합니다. [설계 제안]

### 4.3 휴지통

- **`IFileOperation`:** [문서]
  - 호출 순서: `CoCreateInstance(CLSID_FileOperation)` → (선택) `Advise` → `SetOperationFlags` → `DeleteItem(IShellItem*, sink)` → `PerformOperations`.
  - STA에서만 쓸 수 있고 MTA에서는 `SHFileOperation`을 써야 한다고 적혀 있습니다.
  - Vista 이상입니다. 그러므로 스캔 워커 스레드(MTA)와 휴지통 스레드는 분리합니다.
- **플래그:** [문서]
  - `FOFX_RECYCLEONDELETE`(0x00080000, Windows 8 이상): 삭제 시 영구 삭제하지 않고 휴지통으로 보냅니다.
  - `FOF_ALLOWUNDO`(0x0040): 되돌리기 정보를 보존합니다. 호출하지 않으면 기본값이 `FOF_ALLOWUNDO | FOF_NOCONFIRMMKDIR`입니다. 소스 경로가 완전한 경로가 아니면 이 플래그는 무시됩니다.
  - `FOF_NOCONFIRMATION`(0x10), `FOF_SILENT`(0x4), `FOF_NOERRORUI`(0x400), `FOFX_EARLYFAILURE`(0x100000: `FOF_NOERRORUI`와 함께일 때 어떤 오류든 전체 중단).
  - `FOF_WANTNUKEWARNING`(0x4000): 휴지통 대신 파괴될 때 경고를 보냅니다. `FOF_NOCONFIRMATION`을 부분적으로 덮어씁니다.
  - `FOFX_ADDUNDORECORD`(Windows 8 이상): 사용자 호출 작업이라 되돌리기 스택에 넣을 때 선호됩니다.
- **영구 삭제 감지:** `IFileOperationProgressSink::PostDeleteItem(dwFlags, psiItem, hrDelete, psiNewlyCreated)`에서 `psiNewlyCreated`가 휴지통의 새 항목입니다. **완전히 삭제되었다면 NULL**입니다. `hrDelete`는 실제 삭제 결과입니다. [문서] 이 값을 로그에 반드시 기록해 "휴지통 → 영구 삭제로 바뀌었는지"를 감지합니다.
- **휴지통 용량 한도 문제:**
  - 한도를 넘는 항목을 지울 때 "너무 커서 휴지통에 못 넣는다, 영구 삭제하겠나" 확인창이 뜹니다. 사용자가 예를 누르면 영구 삭제됩니다.
  - 기본 한도는 드라이브 용량의 약 5%이고, 한도는 휴지통 속성의 사용자 지정 크기로 바꿀 수 있습니다.
  - 한도는 한 번의 삭제 단위에 적용됩니다. 총합이 아닙니다. (일반 사용자 문서와 포럼 요약 기준이며, MS 공식 문서는 아닙니다. [출처 약함: 웹검색 요약 결과])
  - `IFileOperation` + `FOFX_RECYCLEONDELETE`가 한도 초과 시 정확히 어떻게 동작하는지는 이번에 확인하지 못했습니다. 검색에서도 해당 문서를 찾지 못했습니다. [미확인]
  - `FOF_NOERRORUI | FOF_NOCONFIRMATION`을 주었을 때 확인 없이 영구 삭제되는지, 실패하는지는 실측이 필요합니다. [미확인]
  - 레지스트리 `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\BitBucket\Volume\{볼륨 GUID}`의 `MaxCapacity`(MB)와 `NukeOnDelete`가 한도 및 휴지통 사용 안 함 설정이라는 기억이 있으나 문서로 확인하지 못했습니다. [추측]
  - `SHQueryRecycleBinW(pszRootPath, SHQUERYRBINFO*)`는 휴지통의 현재 크기와 항목 수만 알려 줍니다. 한도는 알려 주지 않습니다. `pszRootPath`는 NULL이면 안 됩니다. [문서]
- **권고안**(검증 전제):
  1. 휴지통 삭제는 "산출물 최상위 폴더 단위"(`build/`, `out/`, `x64/` 등)로 `DeleteItem`을 호출합니다. 파일 단위로 하면 느리고 휴지통이 오염됩니다. [설계 제안]
  2. 삭제 직전에 대상 크기 합과 위의 레지스트리 한도(읽을 수 있을 때)를 비교해, 한도를 넘을 가능성이 있으면 UI에서 "휴지통에 안 들어갈 수 있음 → 영구 삭제로 진행할까요?"를 물어봅니다.
  3. `FOF_WANTNUKEWARNING`과 sink의 `PostDeleteItem`으로 영구 삭제로 바뀐 항목을 로그에 `permanent_fallback`으로 남깁니다.
  4. 네트워크·이동식 드라이브에는 휴지통이 없어 영구 삭제로 처리된다고 알고 있습니다. [추측] 드라이브 종류(`GetDriveTypeW`)가 `DRIVE_FIXED`가 아니면 영구 삭제 확인창을 띄웁니다.
  5. 긴 경로 때문에 `SHCreateItemFromParsingName`이 실패하면 "휴지통 불가 → 영구 삭제만 가능"으로 안내합니다. [추측]

```cpp
#include <shobjidl.h>
#include <shlobj.h>
#include <wrl/client.h>
#include <wrl/implements.h>
using Microsoft::WRL::ComPtr;

struct recycle_result
{
    HRESULT hr = S_OK;
    bool    went_to_recycle_bin = false;
};

class recycle_sink
    : public Microsoft::WRL::RuntimeClass<
        Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IFileOperationProgressSink>
{
public:
    explicit recycle_sink(recycle_result* out) : out_{out} {}

    IFACEMETHODIMP PostDeleteItem(DWORD, IShellItem*, HRESULT hr_delete, IShellItem* newly_created) override
    {
        out_->hr = hr_delete;
        out_->went_to_recycle_bin = (newly_created != nullptr);   // NULL이면 영구 삭제 [문서]
        return S_OK;
    }
    // 나머지 메서드는 모두 S_OK 반환 (StartOperations, FinishOperations, PreDeleteItem 등)
    IFACEMETHODIMP StartOperations() override { return S_OK; }
    IFACEMETHODIMP FinishOperations(HRESULT) override { return S_OK; }
    IFACEMETHODIMP PreRenameItem(DWORD, IShellItem*, PCWSTR) override { return S_OK; }
    IFACEMETHODIMP PostRenameItem(DWORD, IShellItem*, PCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    IFACEMETHODIMP PreMoveItem(DWORD, IShellItem*, IShellItem*, PCWSTR) override { return S_OK; }
    IFACEMETHODIMP PostMoveItem(DWORD, IShellItem*, IShellItem*, PCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    IFACEMETHODIMP PreCopyItem(DWORD, IShellItem*, IShellItem*, PCWSTR) override { return S_OK; }
    IFACEMETHODIMP PostCopyItem(DWORD, IShellItem*, IShellItem*, PCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    IFACEMETHODIMP PreDeleteItem(DWORD, IShellItem*) override { return S_OK; }
    IFACEMETHODIMP PreNewItem(DWORD, IShellItem*, PCWSTR) override { return S_OK; }
    IFACEMETHODIMP PostNewItem(DWORD, IShellItem*, PCWSTR, PCWSTR, DWORD, HRESULT, IShellItem*) override { return S_OK; }
    IFACEMETHODIMP UpdateProgress(UINT, UINT) override { return S_OK; }
    IFACEMETHODIMP ResetTimer() override { return S_OK; }
    IFACEMETHODIMP PauseTimer() override { return S_OK; }
    IFACEMETHODIMP ResumeTimer() override { return S_OK; }

private:
    recycle_result* out_;
};

// STA 전용 스레드에서 호출한다. CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED) 선행.
HRESULT recycle_directory(const std::wstring& path, recycle_result& out)
{
    ComPtr<IFileOperation> op;
    HRESULT hr = CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&op));
    if (FAILED(hr))
        return hr;
    hr = op->SetOperationFlags(FOF_ALLOWUNDO | FOFX_RECYCLEONDELETE | FOF_NOCONFIRMATION
        | FOF_SILENT | FOF_NOERRORUI | FOF_WANTNUKEWARNING | FOFX_EARLYFAILURE);
    if (FAILED(hr))
        return hr;
    ComPtr<IShellItem> item;
    hr = SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item));
    if (FAILED(hr))
        return hr;                       // 긴 경로/존재하지 않음 등
    auto sink = Microsoft::WRL::Make<recycle_sink>(&out);
    hr = op->DeleteItem(item.Get(), sink.Get());
    if (FAILED(hr))
        return hr;
    hr = op->PerformOperations();
    BOOL aborted = FALSE;
    op->GetAnyOperationsAborted(&aborted);
    return (SUCCEEDED(hr) && !aborted) ? S_OK : (FAILED(hr) ? hr : HRESULT_FROM_WIN32(ERROR_CANCELLED));
}
```

### 4.4 부분 실패와 복구

- **영구 삭제:** 항목 단위 계속 진행 정책입니다. 실패는 `delete_failure`로 모읍니다.
  - 실패 디렉터리의 부모는 비어 있지 않아 자동으로 남습니다.
  - 완료 후 "N개 실패(잠김 M, 권한 K)" 요약을 보여줍니다.
  - "실패 항목만 재시도" 버튼을 둡니다. 재시도는 `failures` 목록의 경로만 다시 삭제합니다. [설계 제안]
- **휴지통:** 최상위 폴더 단위이므로 중간 실패 시 일부만 이동된 상태일 수 있습니다. `GetAnyOperationsAborted`와 `hrDelete`로 감지하고, 남은 항목을 다시 스캔해 보여줍니다. 이미 휴지통에 간 항목은 사용자가 휴지통에서 복원할 수 있습니다. [문서: `FOF_ALLOWUNDO` 설명]
- **롤백은 없습니다.** 영구 삭제는 되돌릴 수 없으므로 UI에서 다음을 보장합니다. [설계 제안]
  - 삭제 직전 요약(건수·크기·모드)을 표시합니다.
  - 휴지통이 기본값입니다.
  - 영구 삭제는 별도 확인을 받습니다.

### 4.5 삭제 로그

- **형식:** JSON Lines(UTF-8, BOM 없음)로 `%LOCALAPPDATA%\plumi\logs\delete-YYYYMMDD.jsonl`에 씁니다. [설계 제안]
- **기록 시점:** 실행 전에 의도 기록(plan 요약)을 쓰고, 항목별로 결과를 이어서 씁니다. 실패 시에도 어디까지 진행되었는지 알 수 있어야 하므로 항목별 flush가 부담이면 N개 또는 시간 간격으로 flush하고, 실패 항목은 즉시 flush합니다.
- **필드:** `ts`, `run_id`, `mode`, `path`, `kind`, `logical_bytes`, `allocated_bytes`, `rule`, `result`(ok/failed/permanent_fallback/skipped), `win32_error`, `hresult`, `hint`.
- **개인정보:** 경로에 사용자 이름이 들어갑니다. 로그는 로컬에만 두고 외부 전송이나 AI 호출 입력으로 쓰지 않습니다. AI 보조 시에도 필요한 최소 정보(상대 경로, 확장자, 크기)만 보냅니다. [설계 제안]

```cpp
struct log_record
{
    std::wstring run_id, mode, path, rule, result, hint;
    std::uint64_t logical_bytes = 0, allocated_bytes = 0;
    DWORD win32_error = 0;
    HRESULT hresult = S_OK;
};
// 직렬화는 UTF-8 변환 + JSON 이스케이프(\\, \", 제어 문자). 줄 단위로 WriteFile 후 필요 시 FlushFileBuffers.
```

## 5. 권장 조합

### 5.1 1차 구현용 단순안

| 영역 | 선택 |
|---|---|
| 열거 | `FindFirstFileExW(FindExInfoBasic, FIND_FIRST_EX_LARGE_FETCH)` + 디렉터리 단위 작업 큐 스레드 풀(SSD 기본 4~8, 1.6절) |
| 경로 | `GetFullPathNameW` + `\\?\` 접두. 매니페스트 `longPathAware` |
| 크기 | 논리 크기 + 클러스터 반올림 할당 크기. 압축·스파스만 `GetCompressedFileSizeW`. RECALL/OFFLINE이면 할당 0 + "클라우드" 태그 |
| 재분석 | 정크션·심볼릭 링크는 링크 노드로만 기록. 기타 재분석과 클라우드는 재귀 안 함 |
| 하드링크 | 중복 제거 안 함. "중복 가능" 고지 |
| 진행률·취소 | 원자 카운터 + UI 타이머 폴링. `std::stop_token` |
| 삭제(영구) | 직접 재귀 + `SetFileInformationByHandle(FileDispositionInfoEx, DELETE|POSIX|IGNORE_READONLY)`, 실패 시 `FileDispositionInfo` 폴백 |
| 삭제(휴지통) | `IFileOperation` 최상위 폴더 단위, STA 전용 스레드, `PostDeleteItem`으로 영구 삭제 감지 |
| 안전 | 계획→실행 2단계, 드라이런, 삭제 직전 재검증, 루트 제외 |
| 기록 | JSONL 로그 |
| 잠금 | 실패 보고 + Restart Manager로 프로세스 이름 힌트(선택) |

### 5.2 후속 최적화안

1. 열거를 `GetFileInformationByHandleEx(FileIdExtdDirectoryInfo)` 일괄 조회로 교체합니다.
   - 파일별 `AllocationSize`를 직접 얻습니다. 반올림 추정을 제거합니다.
   - `(볼륨 일련번호, FILE_ID_128)` 집합으로 하드링크를 중복 제거합니다.
2. 디스크 종류(SSD/HDD/네트워크)에 따라 스레드 수를 자동 조정하고, 스캔을 디렉터리 크기 가중치로 우선순위화합니다.
3. 결과 캐시: 같은 루트 재스캔 시 디렉터리별 `LastWriteTime`이 안 변한 하위 트리를 재사용하는 방식을 검토합니다. 하위 항목 변경이 부모 시각에 반영되는 범위는 NTFS 동작에 의존하므로 검증이 필요합니다. [추측]
4. `NtQueryDirectoryFileEx`는 가상화 디렉터리(OneDrive) 확장이 실측에서 문제될 때만 `SL_RETURN_ON_DISK_ENTRIES_ONLY`용으로 도입합니다. `FindFirstFileEx`의 `FIND_FIRST_EX_ON_DISK_ENTRIES_ONLY`가 먼저 시도할 후보입니다.
5. SpaceSniffer식 "폴더 아래 모든 작업영역" 단계에서 NTFS 관리자 전용 MFT 스캔을 선택 기능으로 추가합니다. 비관리자·비NTFS는 위 일반 경로로 폴백합니다.

## 6. 구현 전에 반드시 실측할 항목

1. OneDrive 플레이스홀더에 `FindFirstFileEx`와 일괄 조회를 돌렸을 때 속성값과 재분석 태그 노출, 그리고 다운로드 유발 여부.
2. 같은 상황에서 `FIND_FIRST_EX_ON_DISK_ENTRIES_ONLY`의 효과.
3. `IFileOperation` + `FOFX_RECYCLEONDELETE`로 휴지통 한도를 넘는 폴더를 지울 때의 동작(영구 삭제 / 실패 / 확인창)과 `FOF_NOERRORUI` 조합 시 거동.
4. 휴지통 한도와 `NukeOnDelete` 레지스트리 위치.
5. 클라우드 플레이스홀더를 `FileDispositionInfoEx`로 지울 때 수화가 일어나는지.
6. VS가 PDB를 잡고 있을 때 POSIX 삭제의 성공 여부. 공유 모드에 따라 `ERROR_SHARING_VIOLATION`일 가능성이 큽니다.
7. 스레드 수별 처리량(SSD/HDD)과 `AllocationSize` vs `GetCompressedFileSizeW` 일치 여부(압축·스파스).
8. `SHCreateItemFromParsingName`의 긴 경로(`\\?\` 포함) 지원 여부.

## 7. 출처

**직접 열람(learn.microsoft.com, 모두 Win32 / WDK 문서)**
- FindFirstFileExW: https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-findfirstfileexw
- WIN32_FIND_DATAW: https://learn.microsoft.com/en-us/windows/win32/api/minwinbase/ns-minwinbase-win32_find_dataw
- File Attribute Constants: https://learn.microsoft.com/en-us/windows/win32/fileio/file-attribute-constants
- FILE_INFO_BY_HANDLE_CLASS: https://learn.microsoft.com/en-us/windows/win32/api/minwinbase/ne-minwinbase-file_info_by_handle_class
- FILE_ID_EXTD_DIR_INFO: https://learn.microsoft.com/en-us/windows/win32/api/winbase/ns-winbase-file_id_extd_dir_info
- FILE_STANDARD_INFO: https://learn.microsoft.com/en-us/windows/win32/api/winbase/ns-winbase-file_standard_info
- GetCompressedFileSizeW: https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getcompressedfilesizew
- GetDiskFreeSpaceW: https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getdiskfreespacew
- CreateFileW: https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-createfilew
- DeleteFileW: https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-deletefilew
- RemoveDirectoryW: https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-removedirectoryw
- Naming Files, Paths, and Namespaces: https://learn.microsoft.com/en-us/windows/win32/fileio/naming-a-file
- Maximum Path Length Limitation: https://learn.microsoft.com/en-us/windows/win32/fileio/maximum-file-path-limitation
- Reparse Points and File Operations: https://learn.microsoft.com/en-us/windows/win32/fileio/reparse-points-and-file-operations
- Cloud Sync Engine / 재분석 지점 은닉: https://learn.microsoft.com/en-us/windows/win32/cfapi/build-a-cloud-file-sync-engine
- FILE_DISPOSITION_INFORMATION_EX (ntddk): https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/ntddk/ns-ntddk-_file_disposition_information_ex
- NtQueryDirectoryFileEx: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/ntifs/nf-ntifs-ntquerydirectoryfileex
- FSCTL_ENUM_USN_DATA: https://learn.microsoft.com/en-us/windows/win32/api/winioctl/ni-winioctl-fsctl_enum_usn_data
- IFileOperation: https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nn-shobjidl_core-ifileoperation
- IFileOperation::SetOperationFlags: https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-ifileoperation-setoperationflags
- IFileOperationProgressSink::PostDeleteItem: https://learn.microsoft.com/en-us/windows/win32/api/shobjidl_core/nf-shobjidl_core-ifileoperationprogresssink-postdeleteitem
- SHQueryRecycleBinW: https://learn.microsoft.com/en-us/windows/win32/api/shellapi/nf-shellapi-shqueryrecyclebinw
- RmGetList: https://learn.microsoft.com/en-us/windows/win32/api/restartmanager/nf-restartmanager-rmgetlist

**MS STL 소스:** https://github.com/microsoft/STL/blob/main/stl/src/filesystem.cpp

**약한 출처(웹검색 요약 결과):**
- WizTree MFT 방식: https://www.ghacks.net/2021/06/18/disk-space-analyzer-wiztree-4-00-has-been-released/
- 휴지통 크기 초과: https://www.thewindowsclub.com/this-file-is-too-big-to-recycle-windows

**열람 실패(404):**
- Win32 `FILE_DISPOSITION_INFO_EX` 페이지(winbase와 minwinbase 두 경로 모두)
- `NtQueryDirectoryFile`의 winternl 페이지
- `FILE_INFO_BY_HANDLE_CLASS`의 winbase 경로(minwinbase 경로로 대체 확인)

위 3건은 같은 내용을 다른 문서(ntddk 문서, STL 소스, minwinbase 문서)로 대체 확인했습니다.
