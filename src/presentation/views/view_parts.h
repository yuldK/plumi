#pragma once

// 여러 화면이 같이 쓰는 작은 조립기와 직접 그리는 표시 요소다.
//
// 직접 그리는 요소는 그림 자체가 정보인 것만 둔다(분류 색 칩, 배지, 고정폭 근거 상자, 표의 크기 막대).
// 색은 값이 아니라 (팔레트, 테마) 선택자로 받는다 — 분류 색의 알파가 테마마다 달라 팔레트만으로는 정할 수 없다.

#include "domain/artifact_model.h"
#include "domain/text_catalog.h"
#include "presentation/element_kinds.h"
#include "presentation/help_content.h"

#include "luil/text/font_style.h"
#include "luil/theme/ui_theme.h"
#include "luil/ui/dialog_elements.h"
#include "luil/ui/label_element.h"
#include "luil/ui/stack_element.h"
#include "luil/ui/text_block.h"
#include "luil/ui/ui_element.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    using theme_color = std::function<luil::ui_color(const luil::ui_color_palette&, luil::color_theme)>;

    // 글 한 줄(또는 wrap)이다. 잘린 글은 툴팁으로 되살리고, 누를 수 없으니 아래 클릭을 먹지 않는다.
    [[nodiscard]] std::unique_ptr<luil::label_element> make_label(
        std::u8string owner
        , std::u8string text
        , float size = 12.0f
        , luil::label_color_role role = luil::label_color_role::primary
        , luil::font_weight weight = luil::font_weight::regular
    );

    // 경로를 담은 글 한 줄이다. 길면 가운데를 줄여 드라이브 쪽과 끝 폴더 이름을 남긴다(툴팁은 전체 글).
    //  - 끝을 줄이면 "C:\Users\…"만 남아 어느 작업 영역·폴더인지 모른다(사이드바 "전체" 꼬리, 시작 화면 경로 칸과 같은 까닭).
    //  - 가운데 줄임은 앞뒤를 같은 글자 수만큼 남긴다. 끝 이름이 그 몫보다 길면 이름의 앞이 줄어든다.
    //  - 굵기는 그 자리의 글과 같게 받는다(결과 카드의 항목 경로는 굵다).
    [[nodiscard]] std::unique_ptr<luil::label_element> make_path_label(
        std::u8string owner
        , std::u8string text
        , float size = 12.0f
        , luil::label_color_role role = luil::label_color_role::primary
        , luil::font_weight weight = luil::font_weight::regular
    );

    // 머리글 뒤에 경로를 두는 안내 한 줄이다("이 작업 영역 = <경로>"). owner가 줄이고 머리글은 owner-prefix, 경로는 owner-path다.
    //  - 머리글은 제 폭을 갖고 줄지 않는다. 경로는 고정폭 글(시안의 code)로 남는 자리를 갖고, 길면 make_path_label처럼 가운데를 줄인다.
    //  - 머리글과 경로를 한 글로 두면 경로만 고정폭으로 그릴 수 없고, 가운데 줄임의 앞쪽 몫을 머리글이 써서 경로의 드라이브 쪽이 사라진다.
    //    머리글이 긴 안내("연 폴더 기준 경로입니다 — 연 폴더 =")는 경로가 받는 글자 수도 그만큼 준다.
    //  - 경로 글자색은 흐린 보조 글(secondary_foreground)이다. 경로의 툴팁과 보조 기술 이름은 전체 경로이고, 머리글의 툴팁은 안내 전체다.
    //    머리글은 줄 높이에 맞춰 선다. 경로가 비면 머리글만 둔다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> make_path_hint(std::u8string owner, std::u8string prefix, std::u8string path, float size = 11.0f);

    [[nodiscard]] std::unique_ptr<luil::stack_element> make_row(std::u8string owner, float spacing, luil::edge_insets padding = {});
    [[nodiscard]] std::unique_ptr<luil::stack_element> make_column(std::u8string owner, float spacing, luil::edge_insets padding = {});

    // 누르는 요소의 포인터 모양이다. 켜진 동안만 손 모양이고 꺼지면 화살표다.
    //  - luil은 지을 때 건 커서를 끌 때 바꾸지 않는데, 툴팁·커서·액션이 있으면 꺼져도 포인터를 받는다. 손 모양이 남으면 누를 수 있는 것처럼 보인다.
    [[nodiscard]] luil::ui_cursor button_cursor(bool enabled) noexcept;

    // 선택 묶음(choice_group)을 통째로 끈다. 묶음을 끄고 칸의 커서를 화살표로 둔다.
    //  - luil 묶음의 set_enabled는 배치에서 칸까지 끈다(흐린 글자·hover 없음). 칸은 지을 때 받은 손 모양을 그대로 두고 기본
    //    hit_test가 그 칸을 집으므로, 커서를 바꾸지 않으면 꺼진 칸 위의 포인터가 손 모양이다.
    //  - 선택 묶음이 아닌 요소는 건드리지 않고, 칸(choice)이 아닌 자식도 건드리지 않는다.
    void disable_choice_group(luil::ui_element& group);

    // 아이콘만 있는 단추다. 이름은 동작("경로 복사")이고 툴팁은 이름 + 단축키, 꺼졌으면 까닭이다(design.md 보조 기술 이름).
    //  - 이름을 따로 주지 않으면 luil이 툴팁을 이름으로 읽어 단축키와 꺼진 까닭이 이름이 된다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> make_icon_button(std::u8string owner, char32_t glyph, std::u8string name, std::u8string tooltip, luil::ui_action action, bool enabled = true);

    // 아이콘 단추의 이름이다. 메뉴 글의 끝 "…"(대화상자를 연다)는 화면 읽기가 "점 점 점"으로 읽거나 버려 뺀다.
    [[nodiscard]] std::u8string icon_name(std::u8string_view label);

    // 보조 기술에 영역(묶음) 하나로 서는 감싸개다. 안의 요소를 그대로 그리고 배치하며, 이름과 역할만 더한다.
    //  - luil의 stack·panel은 구조(none)라 이름을 주어도 접근 tree에서 접히고 자식이 위로 올라온다. 영역 이름("선택한 항목",
    //    "분류 강조")은 이 감싸개가 단다.
    //  - luil 7695e7d에 배치 요소에 구조 역할(pane·group·list 등)을 주는 `ui_element::set_access_role`이 생겼다. 앱은 아직
    //    쓰지 않는다 — 시안·결정이 먼저다.
    class access_frame final : public luil::ui_element
    {
    public:
        access_frame(luil::ui_element_id id, luil::access_role role, std::u8string name, std::unique_ptr<luil::ui_element> content);

        void arrange(const luil::arrange_context& context) override;
        void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override;
        [[nodiscard]] std::optional<luil::size_f> preferred_size(const luil::measure_context& context, float available_width) const override;
        [[nodiscard]] luil::access_info accessibility() const override;

    private:
        luil::access_role role_ { luil::access_role::group };
        std::u8string name_ {};
    };

    [[nodiscard]] std::unique_ptr<luil::ui_element> make_region(std::u8string owner, luil::access_role role, std::u8string name, std::unique_ptr<luil::ui_element> content);

    // 보조 기술에 잎 하나로 서는 감싸개다(우선순위 조각 줄, 판 줄). 한 문장으로 읽혀야 하는 줄을 조각 글로 쪼개 읽지 않게 한다.
    //  - luil은 이름 있는 요소의 자식도 접근 tree에 낸다(구조 none만 접는다). 그래서 안의 그림(글 조각·배지)을 tree의 자식으로 두지
    //    않고 이 요소가 들고 배치·그리기만 한다. 찾기·누름·초점에도 서지 않으므로 안에 누르는 요소를 두지 않는다.
    //  - luil 7695e7d에 자식을 접근 tree에서만 빼는 `ui_element::set_access_leaf`가 생겼다. 앱은 아직 쓰지 않는다 — 시안·결정이
    //    먼저다.
    class access_leaf final : public luil::ui_element
    {
    public:
        access_leaf(luil::ui_element_id id, luil::access_role role, std::u8string name, std::unique_ptr<luil::ui_element> content);

        void arrange(const luil::arrange_context& context) override;
        void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override;
        [[nodiscard]] std::optional<luil::size_f> preferred_size(const luil::measure_context& context, float available_width) const override;
        [[nodiscard]] luil::access_info accessibility() const override;

    private:
        luil::access_role role_ { luil::access_role::static_text };
        std::u8string name_ {};
        std::unique_ptr<luil::ui_element> content_ {};
    };

    // 제목 줄이다: [이름] [배지…] ─ 빈 자리 ─ [끝 요소]. 상세 카드(이름·배지·"체크")와 규칙 편집 머리(이름·ID·켜짐 스위치)가 쓴다.
    //  - 끝 요소는 늘 오른쪽 끝에 제 폭으로 선다. 맞춤(add_fit) 줄은 줄지 않아 긴 이름·배지가 끝 요소를 창 밖으로 밀었다.
    //  - 폭이 모자라면 먼저 이름을 name_minimum까지 줄이고(말줄임은 글 요소가 그린다), 그래도 모자라면 배지를 뒤에서부터 숨긴다.
    //    앞의 배지일수록 중요하다(분류 → 비용 → 규칙 이름).
    class title_row final : public luil::ui_element
    {
    public:
        title_row(std::u8string owner, float gap, float name_minimum = 72.0f);

        void set_name(std::unique_ptr<luil::ui_element> name);
        void add_badge(std::unique_ptr<luil::ui_element> badge);
        // 끝 요소와 그 앞 빈 자리의 최소 폭이다(논리 픽셀).
        void set_trailing(std::unique_ptr<luil::ui_element> trailing, float gap);

        void arrange(const luil::arrange_context& context) override;
        void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override;

    private:
        float gap_ { 6.0f };
        float name_minimum_ { 72.0f };
        float trailing_gap_ { 8.0f };
        luil::ui_element* name_ { nullptr };
        std::vector<luil::ui_element*> badges_ {};
        luil::ui_element* trailing_ { nullptr };
    };

    // 글자 단추다(add_fit으로 담는다).
    [[nodiscard]] std::unique_ptr<luil::ui_element> make_text_button(
        std::u8string owner
        , std::u8string text
        , luil::text_button_visual visual
        , char32_t glyph
        , luil::ui_action action
        , bool enabled = true
        , bool default_button = false
    );

    // OS에서 끌어 온 파일·폴더를 받는 drop 대상이다. 첫 경로 하나를 `drop_folder_intent`로 보낸다(방식은 driver가 정한다).
    //  - 시작 화면과 작업 영역 틀이 단다. 그 밖의 자리(caption·메뉴 막대 줄)는 창 전체의 물러섬(`on_file_dropped`)이 받는다.
    [[nodiscard]] luil::drop_target make_folder_drop_target();

    // 마우스 뒤로·앞으로 단추(X1·X2)에 뒤로·앞으로 명령을 단다. Alt+←·Alt+→와 같은 명령이라 갈 수 있는지는 driver가 본다.
    //  - luil은 누른 자리에서 조상으로 올라가며 이 액션을 가진 첫 요소를 찾는다. 화면의 뿌리에 한 번 달면 안쪽 어디서 눌러도 온다.
    //  - 작업 영역 틀과 메뉴 막대 줄이 단다. 둘은 형제라 하나에 달면 다른 쪽 위에서는 듣지 않는다.
    //  - 여러 줄 툴팁(크기 지도 칸, 드라이브 게이지)의 글도 단다. 떠 있는 툴팁 상자는 안에 든 누름을 제 글의 것으로만 보아
    //    아래 화면으로 내려보내지 않는다. 글 둘레의 여백에서는 luil이 누름을 버린다.
    void set_side_button_commands(luil::ui_element& element);

    // codicon 글리프 하나다. description이 비면 장식(보조 기술에서 접힘)이다.
    class glyph_mark final : public luil::ui_element
    {
    public:
        glyph_mark(std::u8string owner, char32_t glyph, float size, theme_color color, std::u8string description = {});

        void arrange(const luil::arrange_context& context) override;
        void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override;
        [[nodiscard]] luil::access_info accessibility() const override;

    private:
        char32_t glyph_ { 0 };
        float size_ { 16.0f };
        theme_color color_ {};
        std::u8string description_ {};
    };

    // 대화상자 머리의 제목 앞에 글리프(16px)를 둔다. 색은 보조 글자색이다(design.md "대화상자 공통"). 꾸밈이라 접근 이름은 제목
    // 그대로다.
    void set_caption_glyph(luil::dialog_caption_config& caption, char32_t glyph);

    // 경고 글리프와 한 줄 글이다(넘치면 끝을 줄인다). 대화상자 머리 아래의 "이번 실행은 저장하지 않습니다" 줄이 쓴다.
    inline constexpr float warning_line_height { 24.0f };
    [[nodiscard]] std::unique_ptr<luil::ui_element> make_warning_line(const std::u8string& owner, std::u8string text, luil::edge_insets padding = {});

    // 아이콘 도구 단추다(26×26, 글리프 14). 메뉴 막대 줄 오른쪽과 표 머리 막대(거르기·보호 행 숨기기)가 쓴다.
    //
    // luil `button_element`를 쓰지 않는 까닭: 켜고 끄는 단추("오른쪽 패널")는 켜졌는지를 보조 기술에 알려야 한다
    // (UIA Toggle). 앞 판 `button_element`는 `active`를 바탕색으로만 그리고 접근 정보에 `checked`를 싣지 않았다. 그래서 같은
    // 모양으로 그리고 `checked`를 싣는 단추를 둔다. (luil 7695e7d에 켜짐을 싣는 `button_config::toggle`이 생겼다. 앱은 아직
    // 쓰지 않는다 — 시안·결정이 먼저다.)
    //  - pressed가 있으면 켜고 끄는 단추다(눌린 바탕 + accent 글리프). accent는 켜고 끄지 않는 단추의 글리프만 accent로
    //    그린다(거르는 중인 거르기 단추).
    class tool_button final : public luil::ui_element
    {
    public:
        tool_button(std::u8string owner, char32_t glyph, std::u8string name, std::u8string tooltip, luil::ui_action action, bool enabled, std::optional<bool> pressed, bool accent = false);

        void arrange(const luil::arrange_context& context) override;
        void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override;
        [[nodiscard]] luil::access_info accessibility() const override;

    private:
        char32_t glyph_ { 0 };
        std::u8string name_ {};
        std::optional<bool> pressed_ {};
        bool accent_ { false };
    };

    // 범례 칩의 상태다. action이 있으면 눌리는 칩(분류 강조)이 된다.
    struct legend_state
    {
        luil::ui_action action {};
        // 강조한 분류다. 칩에 accent 테와 옅은 accent 바탕을 둔다. 강조 밖 칩은 보통 모양 그대로다 — 흐리게 하지 않는다
        // (다른 분류로 바로 바꿔 누를 수 있어야 하고, 칩의 글이 대비를 잃으면 안 된다).
        bool highlighted { false };
        // 툴팁 끝의 단축키다("Ctrl+1").
        std::u8string shortcut {};
        // 비어 있지 않으면 꺼진 칩이다(스캔 중). 단추로 서되 누를 수 없고, 툴팁은 "<분류> — <까닭>"이다. 글은 꺼진 색이다(StatesV2 `.lg.dis`).
        std::u8string disabled_reason {};
    };

    // 범례 칩이다(MainV2 `.lg`): 높이 22, 모서리 11, 1px divider 테, 안쪽 왼 6·오른 8, 견본 10×10(모서리 2) + 5 + 이름(11px 보조) +
    // 크기(11px 본문색). 견본은 크기 지도 칸과 같은 그림이다 — 검토는 사선, 보호는 점선 테.
    class legend_item final : public luil::ui_element
    {
    public:
        legend_item(std::u8string owner, display_class kind, std::u8string name, std::u8string size, legend_state state = {});

        void arrange(const luil::arrange_context& context) override;
        [[nodiscard]] std::optional<luil::size_f> preferred_size(const luil::measure_context& context, float available_width) const override;
        void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override;
        [[nodiscard]] luil::access_info accessibility() const override;

    private:
        display_class kind_ { display_class::other };
        std::u8string name_ {};
        std::u8string size_ {};
        bool clickable_ { false };
        bool highlighted_ { false };
        bool disabled_ { false };
    };

    // 알약 모양 배지다. 바탕·글자 색을 테마 선택자로 받는다(확실 배지의 다크 분홍 글자처럼 팔레트에 없는 색).
    class pill_badge final : public luil::ui_element
    {
    public:
        pill_badge(std::u8string owner, std::u8string text, theme_color background, theme_color foreground);

        [[nodiscard]] static constexpr float height() noexcept
        {
            return 18.0f;
        }

        void arrange(const luil::arrange_context& context) override;
        [[nodiscard]] std::optional<luil::size_f> preferred_size(const luil::measure_context& context, float available_width) const override;
        void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override;
        [[nodiscard]] luil::access_info accessibility() const override;

    private:
        std::u8string text_ {};
        theme_color background_ {};
        theme_color foreground_ {};
    };

    // 단축키 줄의 키 칸들이다(도움말 단축키 탭, design.md "키 칸"). 칸은 높이 20, 최소 폭 20, 좌우 6, 모서리 3, 바탕
    // raised_background, 1px group_border 테, 11px 본문 색 글이다. 함께 누르는 키 사이 "+", 대안 사이 "또는"(양옆 4)은 11px 보조
    // 색이고, 따로 누르는 짝(↑ ↓)은 칸 둘을 3 띄워 나란히 둔다. 폭은 글 폭으로 잰다(add_fit으로 담는다).
    //  - 칸과 "+"·"또는"을 한 요소로 그린다. 접근 tree에서 통째로 뺀다 — 줄의 접근 이름이 키 글을 말한다(design.md).
    class key_combo final : public luil::ui_element
    {
    public:
        key_combo(std::u8string owner, std::vector<help_key_chord> chords);

        [[nodiscard]] static constexpr float height() noexcept
        {
            return 20.0f;
        }

        void arrange(const luil::arrange_context& context) override;
        [[nodiscard]] std::optional<luil::size_f> preferred_size(const luil::measure_context& context, float available_width) const override;
        void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override;
        [[nodiscard]] luil::access_info accessibility() const override;

    private:
        std::vector<help_key_chord> chords_ {};
    };

    // 분류 견본이다(도움말 판정 방식 표의 28×16). 범례 칩·크기 지도 칸과 같은 칠·테·무늬다 — 검토는 사선, 보호는 점선 테.
    //  - lock이면 가운데에 lock 11을 얹는다(보호 줄). 접근 tree에서 뺀다(옆의 이름 글이 같은 것을 말한다).
    class category_swatch final : public luil::ui_element
    {
    public:
        category_swatch(std::u8string owner, display_class kind, bool lock = false);

        void arrange(const luil::arrange_context& context) override;
        void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override;
        [[nodiscard]] luil::access_info accessibility() const override;

    private:
        display_class kind_ { display_class::other };
        bool lock_ { false };
    };

    // 판정 우선순위다. 규칙·예외 관리의 우선순위 줄과 도움말 판정 방식 탭이 같은 글을 쓴다.
    [[nodiscard]] inline std::u8string_view priority_tip()
    {
        return tr(u8"priority.hint");
    }
    [[nodiscard]] inline std::u8string_view priority_name()
    {
        return tr(u8"priority.accessible");
    }
    [[nodiscard]] inline std::array<std::u8string_view, 4> priority_parts()
    {
        return { tr(u8"priority.folders"), tr(u8"priority.protect"), tr(u8"priority.builtin"), tr(u8"priority.conditions") };
    }

    // 우선순위 조각을 줄에 더한다: 알약 조각(input_background 바탕, 11px) 사이 chevron_right 12. current 색인의 조각만 옅은
    // accent로 칠한다(없으면 -1). owner는 조각마다 "<owner>-<색인>", 화살표는 "<owner>-<색인>-arrow"다.
    void add_priority_pieces(luil::stack_element& row, std::u8string_view owner, std::span<const std::u8string_view> parts, int current);

    // 판정 배지다(design.md 배지). 분류는 확실이면 붉은 배지, 나머지는 중립이다. 비용은 다시 받기(R2)만 주의 색이다.
    // 상세 카드와 빠른 지정 대화상자의 대상 상자가 함께 쓴다.
    [[nodiscard]] std::unique_ptr<luil::ui_element> make_class_badge(std::u8string owner, display_class kind, confidence grade);
    [[nodiscard]] std::unique_ptr<luil::ui_element> make_cost_badge(std::u8string owner, regen_cost cost);
    // 중립 배지다(기타, 규칙 ID).
    [[nodiscard]] std::unique_ptr<luil::ui_element> make_neutral_badge(std::u8string owner, std::u8string text);

    // 고정폭 글 상자의 한 줄이다. lead(규칙 ID)는 강조색으로 먼저 그린다.
    struct mono_line
    {
        std::u8string lead {};
        std::u8string text {};
        // 앞 줄이 넘쳐 이어지는 줄이다. 앞 줄에 머리(lead)가 있었으면 그 폭만큼 들여 본문 열에 맞춘다(머리는 비어 있다).
        bool continued { false };
    };

    // 상자 폭(논리 픽셀)을 넘는 줄을 이어지는 줄로 나눈다. 근거 상자는 줄임표로 끊지 않고 흐른다(design.md "패널 폭 420에서는
    // 두 줄로 흐른다"). 폭은 고정폭 어림(mono_text_width)으로 재고, 공백·`\`·`/`·`,`·`·` 뒤에서 먼저 끊는다.
    // 한 줄은 두 줄까지다 — 둘째 줄에 남은 것을 모두 두고, 넘치면 그리는 쪽이 끝을 줄인다(접근 이름은 전체 글이다).
    [[nodiscard]] std::vector<mono_line> wrap_mono_lines(const std::vector<mono_line>& lines, float box_width);

    // 고정폭 11px, 줄 높이 17의 상자다(근거 목록, 스캔 중 현재 경로). 바탕은 window_background, 모서리 3.
    class mono_box final : public luil::ui_element
    {
    public:
        mono_box(std::u8string owner, std::vector<mono_line> lines, luil::text_elide elide, theme_color lead_color = {});

        // 줄 수에 맞는 높이다(논리 픽셀).
        [[nodiscard]] static float height_for(std::size_t line_count) noexcept;
        // height_for의 거꾸로다: 그 높이(논리 픽셀)에 온전히 드는 줄 수다. 한 줄도 들지 않으면 0이다.
        [[nodiscard]] static std::size_t lines_for(float height) noexcept;

        // 바탕(window_background, 모서리 3)을 그리지 않는다. 흘리는 창 안에 담을 때 바탕은 바깥 판이 그린다 —
        // 안쪽이 그리면 흘린 내용의 둥근 모서리가 창 가운데로 지나가고 막대 칸만 다른 색이 된다.
        void set_background(bool shown) noexcept;

        void arrange(const luil::arrange_context& context) override;
        void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override;
        [[nodiscard]] luil::access_info accessibility() const override;

    private:
        std::vector<mono_line> lines_ {};
        luil::text_elide elide_ { luil::text_elide::end };
        theme_color lead_color_ {};
        std::u8string joined_ {};
        bool background_ { true };
    };

    // 고정폭 글 한 줄의 어림 폭이다(ASCII 0.6em, 그 밖 1em, 논리 픽셀). 앞 판 measure_context::text_width는 UI 글꼴만 쟀다.
    //  - luil 7695e7d에 글꼴 면(code)으로 재는 `measure_context::text_width(text, size, style, face)`가 생겼다. 앱은 아직 쓰지
    //    않는다 — 시안·결정이 먼저다.
    [[nodiscard]] float mono_text_width(std::u8string_view text, float size) noexcept;

    // 고정폭 글 한 줄이다(패턴·경로). 앞 판 label_element는 글꼴 면(code)을 고를 수 없어 이것으로 그린다.
    //  - luil 7695e7d에 `label_config::face`가 생겼다. 앱은 아직 쓰지 않는다 — 시안·결정이 먼저다.
    class mono_text final : public luil::ui_element
    {
    public:
        mono_text(std::u8string owner, std::u8string text, float size, theme_color color, luil::text_elide elide = luil::text_elide::end);

        void arrange(const luil::arrange_context& context) override;
        // measure_context::text_width는 UI 글꼴만 잰다. 고정폭 글꼴의 한 글자 폭(ASCII 0.6em, 그 밖 1em)으로 어림한다.
        [[nodiscard]] std::optional<luil::size_f> preferred_size(const luil::measure_context& context, float available_width) const override;
        void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override;
        [[nodiscard]] luil::access_info accessibility() const override;

    private:
        std::u8string text_ {};
        float size_ { 12.0f };
        theme_color color_ {};
        luil::text_elide elide_ { luil::text_elide::end };
    };

    // 한 줄 글이다. 색을 테마 선택자로 받는다(표의 등급·비용 글자).
    //  - 넘치면 끝을 줄인다. 경로 칸은 가운데를 줄여(elide) 드라이브 쪽과 끝 이름을 남긴다(make_path_label과 같은 까닭).
    class colored_text final : public luil::ui_element
    {
    public:
        colored_text(
            luil::ui_element_id id
            , std::u8string text
            , float size
            , luil::text_align align
            , theme_color color
            , luil::font_weight weight = luil::font_weight::regular
            , luil::text_elide elide = luil::text_elide::end
        );

        void arrange(const luil::arrange_context& context) override;
        [[nodiscard]] std::optional<luil::size_f> preferred_size(const luil::measure_context& context, float available_width) const override;
        void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override;
        [[nodiscard]] luil::access_info accessibility() const override;

    private:
        std::u8string text_ {};
        float size_ { 12.0f };
        luil::text_align align_ { luil::text_align::start };
        theme_color color_ {};
        luil::font_weight weight_ { luil::font_weight::regular };
        luil::text_elide elide_ { luil::text_elide::end };
    };

    // 한 줄 글 head + path + tail을 상자(물리 픽셀)에 그린다. 넘치면 path만 가운데를 줄여 앞뒤 글과 끝 폴더 이름을 남긴다.
    //  - 한 덩이로 끝을 줄이면 줄 뒤쪽의 경로가 폴더 이름부터 사라진다(규칙 목록 둘째 줄 "종류 · <패턴>", 크기 지도 툴팁의
    //    "상위 <경로>의 판정을 따릅니다").
    //  - path가 비었거나 path 자리가 path_minimum(논리 픽셀)보다 좁으면 줄 전체를 가운데 줄임으로 그린다.
    void draw_path_line(
        luil::draw_context& context
        , std::u8string_view head
        , std::u8string_view path
        , std::u8string_view tail
        , const luil::rect_f& box
        , const luil::text_font& font
        , luil::ui_color color
        , float path_minimum = 48.0f
    );

    // 표의 크기 칸이다. 오른쪽에 크기 글, 그 왼쪽에 행 크기 비율의 4px 막대를 분류 색으로 그린다.
    class size_cell final : public luil::ui_element
    {
    public:
        size_cell(luil::ui_element_id id, std::u8string text, float fraction, display_class kind, bool dimmed);

        void arrange(const luil::arrange_context& context) override;
        void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override;
        [[nodiscard]] luil::access_info accessibility() const override;

    private:
        std::u8string text_ {};
        float fraction_ { 0.0f };
        display_class kind_ { display_class::other };
        bool dimmed_ { false };
    };
}
