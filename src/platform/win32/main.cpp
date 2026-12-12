// Workspace Cleaner의 진입점이다. 조립과 실행뿐이다.
//
// 명령줄
//   workspace-cleaner.exe [<작업 영역 폴더>] [--theme=system|light|dark] [--position=x,y]
//   - 첫 위치 인자는 시작하자마자 여는 작업 영역이다. 상대 경로는 지금 폴더 기준으로 푼다.
//     UI 자동화가 폴더 대화상자를 거치지 않고 화면을 띄우는 길이기도 하다.
//   - --theme는 시스템 설정 대신 테마를 고정한다(시안 비교, 스크린샷).
//   - --position은 창이 뜰 자리다(물리 픽셀).

#include "platform/win32/resources/resource_ids.h"
#include "presentation/cleaner_driver.h"
#include "presentation/views/app_caption.h"

#include "luil/text/fonts.h"

#include <windows.h>

#include <string>
#include <string_view>
#include <utility>

namespace {
    [[nodiscard]] wsc::cleaner_options command_line_options(luil::win32::window_config& config)
    {
        wsc::cleaner_options options {};
        const auto arguments { luil::win32::command_line_arguments() };
        if (arguments.has_value() == false)
            return options;

        constexpr std::u8string_view theme_prefix { u8"--theme=" };
        constexpr std::u8string_view position_prefix { u8"--position=" };
        // 0번은 실행 파일 경로다.
        for (std::size_t index = 1; index < arguments->size(); ++index)
        {
            const std::u8string& argument { (*arguments)[index] };
            if (argument.starts_with(theme_prefix))
            {
                const std::u8string_view value { std::u8string_view { argument }.substr(theme_prefix.size()) };
                if (value == u8"light")
                    options.theme = luil::theme_preference::light;
                else if (value == u8"dark")
                    options.theme = luil::theme_preference::dark;
                else
                    options.theme = luil::theme_preference::system;
            }
            else if (argument.starts_with(position_prefix))
            {
                config.initial_position = luil::win32::parse_window_position(std::u8string_view { argument }.substr(position_prefix.size()));
            }
            else if (argument.starts_with(u8"--") == false && options.initial_workspace.empty())
            {
                options.initial_workspace = argument;
            }
        }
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
    //  - 맑은 고딕이 앞이면 U+005C가 ₩로 그려져 경로(S:\Lusain\...)가 다른 글자로 읽힌다. 경로를 보이는 앱이라 받아들일 수 없다.
    luil::set_ui_typeface_families({ u8"Segoe UI", u8"Malgun Gothic" });

    luil::win32::window_config config {};
    config.class_name = L"WorkspaceCleaner.Window";
    config.icon_resource = IDI_WSC_APP;
    // caption 값은 한 함수에서만 짓는다. 비클라이언트 판정과 tree의 caption이 같은 치수를 본다.
    config.caption = wsc::make_app_caption(nullptr);
    config.initial_width = 1280;
    config.initial_height = 800;
    config.minimum_client_width = 960;
    config.minimum_client_height = 600;
    // 폴더를 창에 끌어 놓으면 그 폴더를 연다 (`cleaner_delegate::on_file_dropped`).
    config.accept_file_drop = true;

    // driver·policy·delegate는 창이 도는 동안 살아 있어야 한다.
    wsc::cleaner_driver driver { command_line_options(config) };
    wsc::cleaner_policy policy {};
    wsc::cleaner_delegate delegate { &driver.relay() };
    luil::win32::window_environment environment {};
    environment.driver = &driver;
    environment.policy = &policy;
    environment.delegate = &delegate;

    // 메시지 루프가 끝날 때까지 여기서 돈다. 반환값이 프로세스 종료 코드다.
    return luil::win32::run_application_window(config, environment);
}
