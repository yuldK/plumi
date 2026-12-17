#include "test_support.h"
#include "platform/win32/win32_locale.h"

int main(int argc, char** argv)
{
    const bool english { argc == 2 && std::string_view { argv[1] } == "--english" };
    wsc::install_ui_language(english ? wsc::ui_language::english : wsc::ui_language::korean);
    if (english)
    {
        // 기존 한국어 문구 비교를 제외한 카탈로그 검사와 화면 그리기를 별도 프로세스에서 실행한다.
        std::erase_if(wsc::test::registry(), [](const auto& item) {
            const std::string_view name { item.name };
            return !name.starts_with("locale:") && !name.starts_with("snapshot:");
        });
    }
    return wsc::test::run_all();
}
