// Plumi의 진입점이다. 조립과 실행뿐이다.
//
// 명령줄
//   Plumi.exe [<작업 영역 폴더>] [--folder] [--settings=<설정 파일>] [--theme=system|light|dark] [--position=x,y]
//   - 첫 위치 인자는 시작하자마자 여는 작업 영역이다. 상대 경로는 지금 폴더 기준으로 푼다.
//     UI 자동화가 폴더 대화상자를 거치지 않고 화면을 띄우는 길이기도 하다.
//   - --folder면 그 폴더를 폴더 열기(여러 작업 영역)로 연다. 없으면 작업 영역 하나로 연다.
//   - --settings는 설정 파일 경로다. 없으면 WSC_SETTINGS_PATH, 그것도 없으면 기존 설정이나 새 설치의 기본값인 %LOCALAPPDATA%\plumi\settings.json을 쓴다.
//     경로는 여기서 한 번만 정해 driver에 넘긴다. 그 아래 코드는 경로를 스스로 찾지 않는다(테스트·UIA가 사용자 설정을 건드리지 않는다).
//   - --theme는 설정의 테마 대신 테마를 고정한다(시안 비교, 스크린샷). 설정 파일에는 쓰지 않는다.
//   - --position은 창이 뜰 자리다(물리 픽셀). 주면 설정에 저장한 창 자리(`saved_settings::window`)를 되살리지 않는다 —
//     luil은 저장 배치를 initial_position보다 앞세우므로, 둘 다 넣으면 명령줄 자리가 조용히 무시된다.

#include "infrastructure/win32/elevation.h"
#include "infrastructure/win32/settings_store.h"
#include "platform/win32/resources/resource_ids.h"
#include "platform/win32/win32_locale.h"
#include "presentation/cleaner_driver.h"
#include "presentation/path_text.h"
#include "presentation/views/app_caption.h"

#include "luil/text/fonts.h"

#include <windows.h>

#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace {
    // 재시작 직전의 창 배치다. 저장한 설정이 없거나 다른 계정으로 승인해도 같은 자리에 연다.
    [[nodiscard]] std::optional<luil::window_placement> restart_placement(const std::u8string_view text)
    {
        const auto first { text.find(u8':') };
        const auto last { text.rfind(u8':') };
        if (first == last || text.size() - last != 2 || (text.back() != u8'0' && text.back() != u8'1'))
            return {};
        const auto origin { luil::win32::parse_window_position(text.substr(0, first)) };
        const auto size { luil::win32::parse_window_position(text.substr(first + 1, last - first - 1)) };
        if (origin.has_value() == false || size.has_value() == false || size->x <= 0 || size->y <= 0)
            return {};
        return luil::window_placement { .x = origin->x, .y = origin->y, .width = size->x, .height = size->y, .maximized = text.back() == u8'1' };
    }

    [[nodiscard]] wsc::cleaner_options command_line_options(luil::win32::window_config& config)
    {
        wsc::cleaner_options options {};
        options.is_elevated = wsc::process_is_elevated();
        const auto arguments { luil::win32::command_line_arguments() };
        if (arguments.has_value() == false)
        {
            options.settings_path = wsc::resolve_settings_path({});
            return options;
        }

        constexpr std::u8string_view theme_prefix { u8"--theme=" };
        constexpr std::u8string_view position_prefix { u8"--position=" };
        constexpr std::u8string_view placement_prefix { u8"--restore-window=" };
        constexpr std::u8string_view settings_prefix { u8"--settings=" };
        std::u8string settings_override {};
        // 0번은 실행 파일 경로다.
        for (std::size_t index = 1; index < arguments->size(); ++index)
        {
            const std::u8string& argument { (*arguments)[index] };
            if (argument.starts_with(theme_prefix))
            {
                const std::u8string_view value { std::u8string_view { argument }.substr(theme_prefix.size()) };
                if (value == u8"light")
                    options.theme = wsc::theme_choice::light;
                else if (value == u8"dark")
                    options.theme = wsc::theme_choice::dark;
                else
                    options.theme = wsc::theme_choice::system;
            }
            else if (argument.starts_with(settings_prefix))
            {
                settings_override = argument.substr(settings_prefix.size());
            }
            else if (argument.starts_with(position_prefix))
            {
                config.initial_position = luil::win32::parse_window_position(std::u8string_view { argument }.substr(position_prefix.size()));
            }
            else if (argument.starts_with(placement_prefix))
                config.initial_placement = restart_placement(std::u8string_view { argument }.substr(placement_prefix.size()));
            else if (argument == u8"--quick-cleanup")
            {
                options.initial_cleanup = true;
            }
            else if (argument == u8"--folder")
            {
                options.initial_mode = wsc::open_mode::folder_of_workspaces;
            }
            else if (argument.starts_with(u8"--") == false && options.initial_workspace.empty())
            {
                options.initial_workspace = argument;
            }
        }
        options.settings_path = wsc::resolve_settings_path(wsc::to_wide(settings_override));
        return options;
    }
}

int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ LPWSTR, _In_ int)
{
    // DPI 인지는 창을 만들기 전에 한 번 켠다.
    luil::win32::enable_per_monitor_dpi_awareness();
    // 파일 대화상자·탐색기 열기·OS 끌어 놓기·UIA가 COM STA를 요구한다.
    const luil::win32::com_sta_scope com {};
    // Segoe UI를 먼저 두고 한글은 글자 단위 대체(맑은 고딕)에 맡긴다. 시안(.dc.html)의 글꼴 순서다.
    //  - 맑은 고딕이 앞이면 U+005C가 ₩로 그려져 경로(C:\work\...)가 다른 글자로 읽힌다. 경로를 보이는 앱이라 받아들일 수 없다.
    luil::set_ui_typeface_families({ u8"Segoe UI", u8"Malgun Gothic" });

    luil::win32::window_config config {};
    auto options { command_line_options(config) };
    const auto language { wsc::read_language_preference(options.settings_path) };
    wsc::install_ui_language(wsc::resolve_ui_language(language, wsc::system_ui_language()));
    config.class_name = L"Plumi.Window";
    config.icon_resource = IDI_WSC_APP;
    // caption 값은 한 함수에서만 짓는다. 비클라이언트 판정과 tree의 caption이 같은 치수를 본다.
    config.caption = wsc::make_app_caption();
    config.initial_width = 1280;
    config.initial_height = 800;
    config.minimum_client_width = 960;
    config.minimum_client_height = 600;
    // 폴더를 창에 끌어 놓으면 그 폴더를 연다 (`cleaner_delegate::on_file_dropped`).
    config.accept_file_drop = true;

    // driver·policy·delegate는 창이 도는 동안 살아 있어야 한다.
    wsc::cleaner_driver driver { std::move(options) };
    if (driver.state().is_elevated)
        config.caption.title += wsc::tr(u8"app.admin_suffix");
    // 지난번 창 자리다. 설정은 driver가 이미 읽었으므로 그 값을 쓴다(두 번 읽지 않는다). 화면 밖·최소 크기 미달은 luil이 버린다.
    const wsc::saved_window_placement& window { driver.state().settings.window };
    if (window.valid && config.initial_position.has_value() == false && config.initial_placement.has_value() == false)
    {
        config.initial_placement = luil::window_placement {
            .x = window.x
            , .y = window.y
            , .width = window.width
            , .height = window.height
            , .maximized = window.maximized
        };
    }
    wsc::cleaner_policy policy {};
    wsc::cleaner_delegate delegate { &driver.relay() };
    luil::win32::window_environment environment {};
    environment.driver = &driver;
    environment.policy = &policy;
    environment.delegate = &delegate;

    // 메시지 루프가 끝날 때까지 여기서 돈다. 반환값이 프로세스 종료 코드다.
    return luil::win32::run_application_window(config, environment);
}
