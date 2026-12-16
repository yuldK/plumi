#pragma once

// 도움말 대화상자의 내용이다(단축키 줄, 찾기, 열 나누기, 함께 쓰는 글).
//
// 화면과 떼어 둔다. 단축키 줄은 명령 표의 단축키 글(`command_shortcut_text`)에서 짓는다 — 메뉴·명령 찾기와 같은 출처라
// 명령 표에서 키를 바꾸면 도움말 줄도 바뀐다. 명령이 없는 키(F6, 표 안의 화살표 …)와 키가 아닌 누름(마우스 단추)만 이 파일의 표에 둔다.

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    // 키 칸 묶음 하나다. 키가 둘 이상이면 따로 누르는 짝이다("↑ ↓", "Home End" — 칸 둘을 나란히 둔다).
    struct help_key_part
    {
        std::vector<std::u8string> keys {};
    };

    // 대안 하나다. 함께 누르는 자리들이고 사이에 "+"가 선다("Ctrl+Shift+O").
    struct help_key_chord
    {
        std::vector<help_key_part> parts {};
    };

    struct help_key_row
    {
        // 접근 owner의 꼬리다(`help-keys-row:<id>`). 명령이 있으면 명령 id, 없으면 `local.<이름>`이다.
        std::u8string id {};
        std::u8string description {};
        // 설명 뒤의 꼬리 글이다(11px 보조, "시작 화면").
        std::u8string qualifier {};
        // 줄 아래의 보조 줄이다(11px 보조, 줄 높이 16).
        std::u8string sub {};
        // 대안들이다. 사이에 "또는"이 선다.
        std::vector<help_key_chord> chords {};
        // 이 줄이 보이는 명령 id다(분류 강조 여섯은 한 줄, Esc 줄은 스캔 중지). 명령 표와 맞춰 보는 테스트가 쓴다.
        std::vector<std::u8string> covers {};
    };

    struct help_key_group
    {
        // 접근 owner의 꼬리다(`help-keys-group:<key>`).
        std::u8string key {};
        std::u8string title {};
        std::vector<help_key_row> rows {};
    };

    // 명령 id의 단축키 글을 돌려준다. 테스트가 키를 바꾼 명령 표를 흉내 내려고 바꿔 넣는다.
    using help_shortcut_lookup = std::function<std::u8string(std::u8string_view id)>;

    // 묶음 여덟이다. text는 첫 단축키 글, extra는 둘째 단축키 글이다. 글이 빈 명령의 줄은 빠진다(키가 없다). 마우스 단추로도 하는
    // 줄(뒤로·앞으로)은 키가 없어도 단추를 보이며 남는다.
    //  - menu_keys는 메뉴 막대 접근 키를 " · "로 이은 글이다("F · E · V · R · H", `menu_access_keys_text`).
    [[nodiscard]] std::vector<help_key_group> make_help_key_groups(const help_shortcut_lookup& text, const help_shortcut_lookup& extra, const std::u8string& menu_keys = u8"F · E · V · R · H");
    // 메뉴 막대(`menu_bar_items`)의 접근 키를 차례로 " · "로 이은 글이다. 단축키 탭의 "메뉴 막대로" 보조 줄이 쓴다.
    [[nodiscard]] std::u8string menu_access_keys_text();

    // 명령 표(`command_shortcut_text`·`command_extra_shortcut_text`)로 지은 묶음이다. 명령 표가 바뀌지 않으므로 한 번만 짓는다.
    [[nodiscard]] const std::vector<help_key_group>& help_key_groups();

    // 단축키 글 하나를 키 칸으로 나눈다("Ctrl+Shift+O" → Ctrl, Shift, O).
    [[nodiscard]] help_key_chord parse_help_chord(std::u8string_view text);

    // 키 글이다("Alt+↑ 또는 Backspace", "Ctrl+↑ ↓"). 접근 이름과 찾기가 쓴다.
    [[nodiscard]] std::u8string help_key_text(const help_key_row& row);

    // 줄의 접근 이름이다: "<설명>[, <꼬리 글>], <키 글>[, <보조 줄>]".
    [[nodiscard]] std::u8string help_row_access_name(const help_key_row& row);

    // 찾기에 쓰는 접은 글이다. ASCII 대소문자를 가리지 않고 "+"·빈칸을 뺀다("ctrl shift a" = "Ctrl+Shift+A").
    [[nodiscard]] std::u8string fold_help_text(std::u8string_view text);

    // 찾기 글에 맞는 줄만 남긴다. 설명·꼬리 글·묶음 이름·키 글(대안 모두)에서 찾는다. 맞는 줄이 없는 묶음은 뺀다.
    //  - 접은 찾기 글이 비면 그대로 돌려준다.
    [[nodiscard]] std::vector<help_key_group> filter_help_groups(const std::vector<help_key_group>& groups, std::u8string_view query);

    [[nodiscard]] std::size_t help_row_count(const std::vector<help_key_group>& groups) noexcept;

    // 묶음 높이다(머리 24 + 줄 24, 보조 줄이 있으면 +16, 논리 픽셀).
    inline constexpr float help_group_head_height { 24.0f };
    inline constexpr float help_row_height { 24.0f };
    inline constexpr float help_sub_height { 16.0f };
    inline constexpr float help_group_gap { 12.0f };
    [[nodiscard]] float help_group_height(const help_key_group& group) noexcept;

    // 목록 폭(논리 픽셀)에 맞는 열 수다: 960 이상 3열, 600 이상 2열, 그보다 좁으면 1열.
    [[nodiscard]] std::size_t help_column_count(float list_width) noexcept;

    // 묶음 순서를 지키며 columns 열로 나눈다. 가장 높은 열이 가장 낮아지는 나눔이고, 같으면 앞에서 자르는 나눔이다
    // (시안 help.py의 split과 같은 차례).
    // 돌려주는 값은 열마다의 묶음 색인이다. 묶음이 열보다 적으면 빈 열은 만들지 않는다.
    [[nodiscard]] std::vector<std::vector<std::size_t>> split_help_columns(const std::vector<help_key_group>& groups, std::size_t columns);

    // 열 하나의 높이다(묶음 사이 12).
    [[nodiscard]] float help_column_height(const std::vector<help_key_group>& groups, const std::vector<std::size_t>& column) noexcept;

    // 안전 원칙 한 줄이다. 시작 화면 아래 줄과 도움말 ▸ 정보가 같은 글을 쓴다.
    inline constexpr std::u8string_view help_principle_text { u8"근거로 판정하고, 지우기 직전에 다시 확인하고, 지우지 않고 휴지통으로 옮깁니다." };
}
