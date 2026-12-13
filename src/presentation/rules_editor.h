#pragma once

// 규칙·예외 관리 대화상자(S10)의 상태와 순수 계산이다. 화면(views/rules_dialog)과 driver가 함께 쓴다.
//
// 고치는 것은 모두 사본(`rules_editor_state::draft`, 저장된 user_rule_set의 복사)에만 간다. "저장"에서만 설정으로 옮기고
// 다시 판정한다 — 다시 스캔하지 않는다. 미리 보기는 사본 규칙으로 실제 분류기(classify)를 돌린 결과다(작업 스레드,
// `rules_preview_controller`). 여기의 함수는 모두 상태 없는 계산이라 테스트가 화면 없이 부른다.

#include "application/saved_settings.h"
#include "domain/artifact_model.h"
#include "domain/classifier.h"
#include "domain/scan_model.h"
#include "domain/user_rules.h"

#include "luil/text/text_edit.h"
#include "luil/ui/ui_interaction.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace wsc {
    enum class rules_tab : std::uint8_t
    {
        conditions,
        exclusions,
        builtin,
    };

    // 미리 보기 줄의 글리프와 색이다. 화면이 이 값으로 glyph·색을 고른다.
    enum class rules_preview_mark : std::uint8_t
    {
        // 처음부터 체크하는 후보(`check`, 강조색)
        checked,
        // 후보지만 처음 체크하지 않는다(`circle_outline`, 보조 색)
        unchecked,
        // 수동 파일 의심이 걸린 후보(`warning`, 경고색). 처음 체크하지 않는다.
        suspect,
        // 다른 규칙이 먼저 잡았다(그 규칙의 글리프, 흐림)
        other_rule,
        // 예외가 보호한다(`shield`)
        protect,
        // 이 예외를 품은 후보 — 나눠 지운다(`package`)
        split,
        // 저장된 판정에서 후보였는데 이 예외로 빠진다(`circle_slash`)
        released,
    };

    struct rules_preview_row
    {
        // 스캔 루트 기준 상대 경로다. 줄을 누르면 이 키를 고른다.
        std::u8string key {};
        // 보일 경로다. 폴더 열기면 작업 영역 이름을 앞에 붙인다("luil › build\dist").
        std::u8string path {};
        std::uint64_t bytes { 0 };
        bool directory { true };
        rules_preview_mark mark { rules_preview_mark::checked };
        // 오른쪽 칸 글이다("체크", "CM-06 대신", "보호").
        std::u8string tag {};
        // 줄 툴팁이다. 비면 전체 경로다.
        std::u8string tooltip {};
    };

    // 미리 보기 묶음의 종류다. 빠른 지정의 미리 보기 줄이 제목 글이 아니라 이 값으로 묶음을 고른다.
    enum class rules_preview_group_kind : std::uint8_t
    {
        // 새로 후보가 됩니다
        fresh,
        // 짐작 판정을 대신합니다
        guess,
        // 다른 규칙이 먼저입니다
        other_rule,
        // 판정하지 않습니다
        idle,
        // 보호합니다
        guarded,
        // 이 예외를 품은 후보(나눠 지움)
        split,
        // 후보에서 빠집니다
        released,
    };

    struct rules_preview_group_view
    {
        rules_preview_group_kind kind { rules_preview_group_kind::fresh };
        // 묶음 머리 글이다("새로 후보가 됩니다").
        std::u8string title {};
        // 머리 오른쪽 끝 글이다("처음 체크"). 비면 두지 않는다.
        std::u8string trailing {};
        std::size_t count { 0 };
        std::uint64_t bytes { 0 };
        // 묶음의 단위 말이다. 후보 묶음은 "개", 나머지는 "곳"이다.
        std::u8string unit { u8"곳" };
        // 보일 줄이다. 묶음마다 앞의 `rules_preview_row_limit`줄만 든다. 나머지는 count가 센다.
        std::vector<rules_preview_row> rows {};
        bool dim { false };
    };

    // 조건·예외 하나의 미리 보기다.
    struct rules_item_preview
    {
        // 맞는 곳의 수와 크기다(같은 조건이 잡은 후보 안쪽은 세지 않는다). 목록 줄의 "7곳 · 1.2 GB"다.
        std::size_t count { 0 };
        std::uint64_t bytes { 0 };
        std::size_t directories { 0 };
        std::size_t files { 0 };
        std::vector<rules_preview_group_view> groups {};
        // 막대의 앞 칸 비율이다(조건: 새로 후보가 되는 크기 / 맞는 크기). 음수면 막대를 두지 않는다.
        double fraction { -1.0 };
        // 묶음 아래의 한 줄이다("지우는 양은 102 MB 줄어듭니다. 체크는 그대로 남습니다.").
        std::u8string note {};
        // 범위(workspace)가 연 곳에 맞지 않아 이 작업 영역에는 쓰이지 않는다.
        bool out_of_scope { false };
        // 사본 판정에서 이 조건이 잡은 후보 가운데 수동 파일 의심이 선 수다.
        std::size_t suspects { 0 };
        // 조건이 맞는 곳 전부다(후보 안쪽도 센다). 같은 종류·범위의 "*"가 맞는 곳(population)과 견줘 거의 모든 곳에 맞는지 본다.
        std::size_t reach { 0 };
        std::size_t population { 0 };
    };

    struct rules_builtin_count
    {
        std::size_t count { 0 };
        std::uint64_t bytes { 0 };
    };

    // 미리 보기 계산의 결과 한 벌이다. 작업 스레드가 만들어 driver로 보낸다(읽기만 한다).
    // 빠른 지정 대화상자 선택지의 "N곳"을 셀 대상이다. 노드 전체를 몇 번 걸으므로 logic thread가 아니라 미리 보기 작업
    // 스레드에서 센다(열 때 한 번 — 다 셀 때까지 요청마다 다시 싣는다).
    struct quick_count_request
    {
        // 예외 대화상자다(예외 맞춤으로 센다). 아니면 산출물 조건이다.
        bool exclusion { false };
        // "이 폴더만": 작업 영역 기준 상대 경로와 그 작업 영역이다.
        std::u8string workspace {};
        std::u8string relative {};
        // "같은 이름 모두": 이름과 맞출 것이다. 모든 작업 영역 범위로 센다.
        user_match_kind same_kind { user_match_kind::folder_name };
        std::u8string leaf {};
        // 센 판정의 열기 방식이다(저장된 판정의 것).
        open_mode mode { open_mode::workspace };
    };

    // 맞은 곳 가운데 다른 맞은 곳의 안쪽이 아닌 것의 수다(판정은 맞은 곳에서 멈추므로 바깥 하나가 "한 곳"이다).
    struct quick_rule_counts
    {
        std::size_t this_count { 0 };
        std::size_t same_count { 0 };
    };

    [[nodiscard]] quick_rule_counts count_quick_rule(const scan_result& result, const quick_count_request& request, std::stop_token cancel = {});

    struct rules_preview_result
    {
        // 어느 스캔 결과로 셌는가. 스캔이 바뀌면(다시 스캔, 닫기) 이 값으로 버린다.
        std::shared_ptr<const scan_result> result {};
        // 빠른 지정 선택지의 "N곳"이다. 요청에 셀 대상이 있었을 때만 있다.
        std::optional<quick_rule_counts> quick_counts {};
        // "N곳"만 센 결과다. 조건·예외 미리 보기는 비어 있다.
        bool counts_only { false };
        // 조건(US-…)·예외(EX-…) id별이다.
        std::map<std::u8string, rules_item_preview> items {};
        // 사본 판정에서 기본 규칙 id별로 판정한 곳이다(기본 규칙 탭의 "지금 잡은 것").
        std::map<std::u8string, rules_builtin_count> builtin {};
    };

    struct rules_preview_input
    {
        std::shared_ptr<const scan_result> result {};
        // 저장된 규칙의 판정이다. 예외 미리 보기의 "후보에서 빠집니다"가 이것과 견준다. 없으면 그 묶음을 두지 않는다.
        std::shared_ptr<const classification> saved {};
        std::set<std::u8string> checked {};
        // 사본 규칙과 열기 방식이다. 열기 방식은 스캔과 같이 effective_open_mode로 맞춘다.
        classify_options options {};
        size_basis basis { size_basis::allocated };
        // 빠른 지정 선택지의 "N곳"도 함께 센다(아직 세지 않았을 때만 싣는다).
        std::optional<quick_count_request> quick_counts {};
        // "N곳"만 센다(직접 입력 패턴이 틀려 미리 보기를 세지 않을 때).
        bool counts_only { false };
    };

    inline constexpr std::size_t rules_preview_row_limit { 50 };

    // 사본 규칙으로 판정하고 조건·예외마다 묶는다. 작업 스레드에서 부른다(classify와 같은 조건).
    //  - cancel: 새 요청이 오거나 대화상자를 닫으면 멈춘다. 멈췄으면 덜 센 값이라 부른 쪽이 버린다(`rules_preview_controller`).
    [[nodiscard]] rules_preview_result compute_rules_preview(const rules_preview_input& input, const read_text_file& read_file, std::stop_token cancel = {});

    // 대화상자의 상태다. 떠 있는 동안만 있다(`app_state::rules`).
    // 사본에서 지운 항목 하나다. 되돌리면 같은 자리에 다시 넣는다.
    struct rules_deleted_item
    {
        rules_tab tab { rules_tab::conditions };
        std::optional<user_artifact_rule> rule {};
        std::optional<user_exclusion> exclusion {};
        std::size_t index { 0 };
        std::chrono::steady_clock::time_point until {};
    };

    struct rules_editor_state
    {
        rules_tab tab { rules_tab::conditions };
        // 고치는 사본이다. 열 때 settings.user_rules를 복사한다.
        user_rule_set draft {};
        // 탭마다 고른 항목의 id다. 기본 규칙 탭은 규칙 ID다.
        std::u8string selected_rule {};
        std::u8string selected_exclusion {};
        std::u8string selected_builtin {};

        // 글 칸의 편집 초안이다. 값의 기준은 draft이고, 고른 항목이 바뀌면 driver가 draft에서 다시 채운다.
        luil::text::text_edit_state name {};
        luil::text::text_edit_state pattern {};
        luil::text::text_edit_state note {};
        luil::text::text_edit_state search {};
        std::optional<luil::text_composition_event> composition {};

        // 기본 규칙 표의 거르기다("all", "on", "off").
        std::u8string builtin_filter { u8"all" };
        // 분류 드롭다운과 "예외 추가" 메뉴가 열렸다.
        bool category_open { false };
        bool add_menu_open { false };
        // 바꾼 것이 있는데 닫으려 했다. "바꾼 내용을 저장할까요?"를 띄운다.
        bool confirm_close { false };
        // "폴더 고르기…"가 작업 영역 밖을 골랐다. 그 예외의 패턴 칸 아래에 오류로 보인다.
        std::u8string folder_error {};
        std::u8string folder_error_id {};
        // 설정 파일에 쓰지 못했다. 대화상자는 그대로 두고 꼬리에 알린다.
        std::u8string save_error {};
        // 저장을 눌렀다. 빈 패턴 오류는 이때부터 보인다 — 새 항목을 만들자마자 오류로 맞지 않게 한다.
        bool reveal_errors { false };
        // 고른 항목의 패턴을 검사했다(칸을 떠났다, 저장을 눌렀다, 항목을 골랐다). 거짓이면 치는 동안 새로 생긴 형식 오류를 아직
        // 보이지 않는다 — 다 치기 전의 "C:"가 오류로 깜박이지 않는다. 오류가 보이는 동안 고치면 맞는 순간 사라지고 다시 거짓이 된다.
        bool pattern_checked { true };

        // 기본 규칙 표의 정렬이다. 빈 열은 카탈로그 순서(ID)다.
        std::u8string builtin_sort {};
        bool builtin_descending { false };

        // 방금 지운 항목이다. 목록 아래 상태 줄에 6초 동안 "US-3을 지웠습니다" + "되돌리기"를 보인다.
        std::optional<rules_deleted_item> deleted {};

        // 사본이 바뀔 때마다 오른다. 미리 보기가 어느 판의 것인지 견준다.
        std::uint64_t draft_revision { 1 };
        std::shared_ptr<const rules_preview_result> preview {};
        std::uint64_t preview_revision { 0 };

        float list_scroll { 0.0f };
        float preview_scroll { 0.0f };
        float builtin_scroll { 0.0f };
        float form_scroll { 0.0f };
    };

    // 사본이 저장된 것과 몇 군데 다른지다. 조건·예외는 id마다 하나(새것·바뀐 것·지운 것), 남은 것끼리 순서가 바뀌었으면
    // 목록마다 하나, 끈 기본 규칙은 켜고 끈 규칙마다 하나다(목록 순서는 보지 않는다).
    [[nodiscard]] std::size_t count_rule_changes(const user_rule_set& saved, const user_rule_set& draft);
    // 손대지 않은 새 빈 항목(저장본에 없고 이름·패턴·메모가 모두 빈 것)을 뺀 사본이다. "추가"를 누르자마자 닫을 때는 묻지 않고
    // 버린다 — 물으면 빈 패턴 때문에 "패턴 오류가 있어 지금은 저장할 수 없습니다"가 뜬다.
    [[nodiscard]] user_rule_set without_blank_new_items(const user_rule_set& saved, const user_rule_set& draft);
    // 남은 조건끼리의 순서만 바뀌었는가.
    [[nodiscard]] bool rules_reordered(const user_rule_set& saved, const user_rule_set& draft);
    // 그 항목이 저장된 것과 다른가(새것 포함). 목록 줄의 점이다.
    [[nodiscard]] bool rule_item_dirty(const user_rule_set& saved, const user_rule_set& draft, std::u8string_view id);
    // 끈 기본 규칙 목록이 같은가(순서는 보지 않는다).
    [[nodiscard]] bool same_disabled_rules(const std::vector<std::u8string>& left, const std::vector<std::u8string>& right);

    // 패턴 오류다. 비면 저장할 수 있다. exclusion이면 상대 경로 칸의 절대 경로를 받는다(그 경로 하나를 보호한다).
    [[nodiscard]] std::u8string pattern_error(user_match_kind kind, std::u8string_view pattern, bool exclusion);
    // 같은 조건이 위에 있으면 그 id다("US-1과 같은 조건입니다"). 이름·분류는 보지 않는다.
    [[nodiscard]] std::u8string duplicate_rule_of(const user_rule_set& draft, std::u8string_view id);
    // 패턴이 별표뿐이라 모든 곳에 맞는다.
    [[nodiscard]] bool pattern_matches_everything(std::u8string_view pattern) noexcept;
    // 미리 보기가 센 맞는 곳이 같은 종류의 곳 전체의 절반을 넘는다(5곳 이상 가운데). 패턴 글자가 아니라 실제 개수로 본다 —
    // "*"뿐인 패턴만이 아니라 "?*"·"*.*"·"**"처럼 사실상 모두에 맞는 패턴도 경고한다(design.md 패턴 검사).
    [[nodiscard]] bool pattern_matches_most(const rules_item_preview& item) noexcept;
    // 넓은 패턴의 주의 글이다. 넓지 않으면 빈 글이다. 규칙·예외 관리의 패턴 칸과 빠른 지정 직접 입력이 같은 문턱·같은 글을 쓴다.
    //  - 모두 맞으면 "모든 폴더가 맞습니다 — 120곳", 절반을 넘으면 "폴더 대부분이 맞습니다 — 130곳 가운데 80곳"이다.
    //  - 저장은 막지 않고 "고칠 곳"에도 세지 않는다 — 일부러 넓게 잡을 수도 있다. item은 지금 글로 센 미리 보기여야 한다.
    [[nodiscard]] std::u8string broad_pattern_warning(user_match_kind kind, std::u8string_view pattern, const rules_item_preview& item);
    // 붙여 넣은 절대 경로가 root(범위 작업 영역 루트) 아래면 그 기준 상대 경로다. 아니면 없다(그대로 둔다).
    [[nodiscard]] std::optional<std::u8string> relative_under(std::u8string_view pattern, std::u8string_view root);
    // 오류가 있는 항목 수다. first가 있으면 첫 항목의 ID를 넣는다(꼬리 글 링크·저장 누름이 그 항목으로 간다).
    //  - skip이 있으면 그 id의 오류는 세지 않는다(아직 칸에 보이지 않는 고른 항목의 오류, rules_unshown_error_id).
    [[nodiscard]] std::size_t count_pattern_errors(const user_rule_set& draft, std::u8string* first, std::u8string_view skip = {});
    // 고른 항목의 패턴 오류가 아직 칸에 보이지 않으면 그 id다. 아니면 빈 값이다.
    //  - 치는 동안 새로 생긴 형식 오류(칸을 떠나기 전), 저장을 누르기 전의 빈 패턴이다.
    //  - 꼬리 "고칠 곳"과 저장 꺼짐도 칸과 같은 때 선다 — 칸에는 없는 오류로 꼬리가 깜박이지 않는다. 저장을 누르면 모두 드러난다.
    [[nodiscard]] std::u8string rules_unshown_error_id(const rules_editor_state& editor);

    // 조건의 보일 이름이다. 이름이 비면 패턴, 패턴도 비면 id다.
    [[nodiscard]] std::u8string rule_display_name(const user_artifact_rule& rule);

    // 꼬리의 상태 글이다(design.md "규칙·예외 관리" 꼬리). 기본 규칙 탭이면 끝에 "보호(P) 규칙은 끌 수 없습니다."를 붙인다.
    // 목적격 조사("을"/"를")다. 끝 글자의 받침으로 고른다("US-3을", "설치 위치를").
    [[nodiscard]] std::u8string_view object_particle(std::u8string_view word) noexcept;

    [[nodiscard]] std::u8string rules_footer_text(const user_rule_set& saved, const user_rule_set& draft, rules_tab tab, std::u8string_view skip = {});

    // 사본에 더할 새 조건·예외의 ID다. 사본·저장본·방금 지운 항목 가운데 가장 큰 번호의 다음이다.
    //  - 지운 뒤 더하고 그 지우기를 되돌려도 같은 ID가 둘 서지 않는다.
    //  - 저장된 것을 지우고 새로 만들어도 그 ID를 다시 쓰지 않는다. ID는 만들 때 한 번 정하고 고치지 않는다(user_rules.h) —
    //    같은 ID면 체크 이어 가기(carry_checks)가 다른 조건의 손 체크를 "판정 그대로"로 이어 간다.
    [[nodiscard]] std::u8string fresh_rule_id(const user_rule_set& saved, const rules_editor_state& editor);
    [[nodiscard]] std::u8string fresh_exclusion_id(const user_rule_set& saved, const rules_editor_state& editor);

    // 위·아래로 옮긴다. 옮겼으면 참이다.
    bool move_user_rule(user_rule_set& draft, std::u8string_view id, int delta);

    // "폴더 고르기…"의 결과다. 고른 절대 경로를 작업 영역 루트 기준 상대 경로로 바꾼다.
    struct relative_pick
    {
        bool ok { false };
        // 상대 경로 패턴이다(구분자 `\`).
        std::u8string pattern {};
        // 그 경로를 품은 작업 영역 루트(절대 경로)다. 예외의 범위("이 작업 영역")가 된다.
        std::u8string workspace {};
    };

    // opened는 연 폴더다. 작업 영역 하나로 열었으면 그것이 루트다. 폴더 열기면 고른 곳을 품은 찾은 작업 영역이 루트다
    // (result·classes로 찾는다. 품은 작업 영역이 없으면 연 폴더 기준이다). 루트 자신이나 바깥이면 ok가 거짓이다.
    [[nodiscard]] relative_pick pick_relative_path(
        std::u8string_view chosen
        , std::u8string_view opened
        , open_mode mode
        , const scan_result* result
        , const classification* classes
    );

    // 기본 규칙 표의 설명이다(합니다체, 시안 RulesBuiltin). 카탈로그의 요약(했다체)과 따로 둔다.
    [[nodiscard]] std::u8string_view builtin_rule_description(std::u8string_view id) noexcept;
    // 마커 없이 짐작만 하는 기본 규칙이다("짐작" 배지, user_rule_overrides_builtin과 같은 기준).
    [[nodiscard]] bool builtin_rule_is_guess(std::u8string_view id) noexcept;
    // 기본 규칙 표의 순서다(카탈로그 순서, 19개).
    [[nodiscard]] const std::vector<std::u8string>& builtin_rule_ids();

    // 규칙 묶음의 개수와 꺼진 수다. 규칙·예외 관리의 탭 배지와 설정의 요약 칸이 같은 수를 보인다.
    struct rules_summary
    {
        std::size_t conditions { 0 };
        std::size_t conditions_off { 0 };
        std::size_t exclusions { 0 };
        std::size_t exclusions_off { 0 };
        // 기본 규칙은 카탈로그 전체(19개)다. 꺼진 수는 끌 수 있는 규칙 가운데 끈 것만 센다(보호 규칙은 늘 켜져 있다).
        std::size_t builtin { 0 };
        std::size_t builtin_off { 0 };
        std::size_t builtin_switchable { 0 };
    };

    [[nodiscard]] rules_summary summarize_rules(const user_rule_set& rules);
}
