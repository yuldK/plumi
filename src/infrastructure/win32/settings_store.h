#pragma once

// 앱 설정을 JSON 파일로 읽고 쓴다.
//
// 새 설치의 기본 위치는 %LOCALAPPDATA%\plumi\settings.json이다. 실행 인자 `--settings=<경로>`나 환경 변수
// WSC_SETTINGS_PATH가 있으면 그 경로를 쓴다. 자동 검증(UIA)과 테스트는 별도의 임시 경로를 넘겨
// 사용자의 실제 설정(최근 목록, 사용자 조건·예외)을 건드리지 않는다.
//
// 쓰기는 원자적이다(임시 파일에 쓰고 바꿔 끼운다). 읽기는 모르는 키를 무시하고, 값이 틀린 키는 기본값으로 둔다.
// 사용자 규칙·예외가 일부 깨졌으면 원본을 .bad로 보관하고 읽은 항목과 경고 표시(unreviewed_bad_file)를 함께 저장한다.
// 경고 표시는 값이 틀려도 "있음, 이름 모름"으로 읽는다(닫힌 쪽으로 실패).
// 파일이 통째로 깨졌으면 기본 설정으로 시작하되 깨진 파일은 덮어쓰기 전에 `settings.json.bad`로 옮겨 둔다(있으면 `.bad.1`부터 빈 이름).

#include "application/saved_settings.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace wsc {
    struct settings_load_result
    {
        saved_settings settings {};
        // 파일이 있었다.
        bool found { false };
        // 읽고 해석했다. 거짓이면 settings는 기본값이고 error에 이유가 있다.
        bool ok { true };
        std::u8string error {};
        // 내용이 깨졌다(읽기는 됐다). 일부 복구에 성공하면 ok와 damaged가 모두 참이고 settings에 경고 표시가 있다.
        bool damaged { false };
        // 깨진 파일을 옮겨 둔 실제 경로다(`<설정 파일>.bad`, 앞서 옮긴 것이 있으면 `.bad.N`). 옮기지 않았거나(읽기 실패) 옮기지 못했으면 비어 있다.
        std::wstring moved_to {};
    };

    // 새 설치에는 plumi를 쓰고, 기존 설치에서는 예외와 경고를 담은 설정 경로를 유지한다.
    [[nodiscard]] std::wstring default_settings_path(std::wstring_view app_data);
    // 설정 파일이 사라지고 백업만 남았는지 살핀다. 백업을 한 파일로 특정할 수 없으면 빈 경로다.
    [[nodiscard]] std::optional<std::wstring> orphan_bad_file(const std::wstring& settings_path);

    // 설정 파일 경로를 정한다. override_path가 비지 않았으면 그것, 아니면 WSC_SETTINGS_PATH, 아니면 기본 위치다.
    //  - 상대 경로는 지금 작업 폴더로 절대 경로로 만든다(absolute_settings_path).
    [[nodiscard]] std::wstring resolve_settings_path(std::wstring_view override_path);

    // 설정 파일 경로를 절대 경로로 만든다. 비었거나 만들지 못하면 받은 그대로다.
    //  - `s.json`처럼 파일 이름뿐이면 부모 폴더가 비어, 옆의 .bad를 찾는 목록·설정 폴더 열기·삭제 기록 폴더가 모두 빈 폴더를
    //    본다. 실행 중 작업 폴더가 바뀌어도 같은 파일을 가리키게 시작할 때 한 번 정한다.
    [[nodiscard]] std::wstring absolute_settings_path(std::wstring_view path);

    [[nodiscard]] settings_load_result load_settings(const std::wstring& path);
    // 창을 만들기 전에 언어만 확인한다. 깨진 파일의 복구나 이동은 원래 설정 읽기에서만 한다.
    [[nodiscard]] language_preference read_language_preference(const std::wstring& path);

    // 원자적으로 쓴다. 폴더가 없으면 만든다. 실패하면 false이고 error에 이유를 적는다.
    [[nodiscard]] bool save_settings(const std::wstring& path, const saved_settings& settings, std::u8string* error = nullptr);

    // JSON 문자열과 오간다. 사용자 규칙·예외가 일부 깨졌으면 읽은 항목과 경고 표시를 돌려주면서 error에도 까닭을 적는다.
    [[nodiscard]] std::string settings_to_json(const saved_settings& settings);
    [[nodiscard]] std::optional<saved_settings> settings_from_json(std::string_view json, std::u8string* error = nullptr);

    // 한 창이 마지막으로 읽거나 저장한 보호 설정이다. 다른 창에서 예외를 추가한 뒤 이 창의 최근 목록 저장이
    // 그 예외를 지우거나 예전 판정으로 정리를 시작하지 않게 한다. 화면 위치만 달라진 것은 충돌로 보지 않는다.
    class settings_session
    {
    public:
        [[nodiscard]] settings_load_result load(const std::wstring& path);
        [[nodiscard]] bool save(const std::wstring& path, const saved_settings& settings, std::u8string* error = nullptr);
        [[nodiscard]] bool protection_current(const std::wstring& path, std::u8string* error) const;
        // 이동을 시작할 때의 보호 설정을 복사한다. 작업 스레드에서 창의 세션을 다시 참조하지 않는다.
        [[nodiscard]] std::function<bool(std::u8string&)> make_protection_check(std::wstring path) const;

    private:
        void remember(const saved_settings& settings, bool exists);
        [[nodiscard]] bool check_protection(const std::wstring& path, std::u8string* error, std::string* verified) const;
        [[nodiscard]] bool matches_file(const std::wstring& path, std::u8string* error, std::string* verified = nullptr) const;

        user_rule_set rules_ {};
        std::optional<std::u8string> warning_ {};
        bool check_medium_ { false };
        bool check_redownload_ { false };
        bool exists_ { false };
        int next_backup_ { -1 };
    };
}
