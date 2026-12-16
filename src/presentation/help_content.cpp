#include "presentation/help_content.h"

#include "presentation/app_state.h"
#include "presentation/commands.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <limits>
#include <utility>

namespace wsc {
    namespace {
        // 분류 강조 여섯 명령의 꼬리다. 명령 표의 순서(Ctrl+1~6)와 같다.
        constexpr std::array<std::u8string_view, 6> highlight_keys { u8"certain", u8"candidate", u8"review", u8"dependency", u8"protected", u8"other" };

        // 명령이 없는 줄의 키다. 안쪽 목록 하나가 칸 묶음 하나이고, 둘 이상이면 따로 누르는 짝이다.
        [[nodiscard]] help_key_chord keys(const std::initializer_list<std::initializer_list<std::u8string_view>> parts)
        {
            help_key_chord chord {};
            for (const std::initializer_list<std::u8string_view>& part : parts)
            {
                help_key_part piece {};
                for (const std::u8string_view key : part)
                    piece.keys.emplace_back(key);
                chord.parts.push_back(std::move(piece));
            }
            return chord;
        }

        // 묶음 하나를 짓는다. 명령 줄은 명령 표의 글에서, 그 밖의 줄은 받은 키로 짓는다.
        class group_builder
        {
        public:
            group_builder(std::u8string_view key, std::u8string_view title, const help_shortcut_lookup& text, const help_shortcut_lookup& extra)
                : text_ { text }
                , extra_ { extra }
            {
                group_.key = std::u8string { key };
                group_.title = std::u8string { title };
            }

            // 명령 줄이다. 단축키 글이 비면(명령 표에서 키를 뺐으면) 줄을 넣지 않는다.
            //  - press는 같은 명령을 내는 마우스 단추다. 키가 아니라 명령 표에 없으므로 여기서 대안으로 덧붙인다. 키를 빼도 단추는
            //    들으므로 그때는 단추만으로 줄을 둔다.
            group_builder& command(std::u8string_view id, std::u8string_view description, std::u8string_view qualifier = {}, std::u8string_view sub = {}, std::vector<std::u8string> also = {}, std::u8string_view press = {})
            {
                const std::u8string first { text_(id) };
                if (first.empty() && press.empty())
                    return *this;
                help_key_row row { make_row(id, description, qualifier, sub) };
                if (first.empty() == false)
                    row.chords.push_back(parse_help_chord(first));
                if (const std::u8string second { extra_(id) }; second.empty() == false)
                    row.chords.push_back(parse_help_chord(second));
                if (press.empty() == false)
                    row.chords.push_back(keys({ { press } }));
                row.covers.emplace_back(id);
                for (std::u8string& other : also)
                    row.covers.push_back(std::move(other));
                group_.rows.push_back(std::move(row));
                return *this;
            }

            // 명령이 없는 줄이다(`local.<이름>`).
            group_builder& local(std::u8string_view name, std::u8string_view description, std::vector<help_key_chord> chords, std::u8string_view qualifier = {}, std::u8string_view sub = {})
            {
                help_key_row row { make_row(u8"local." + std::u8string { name }, description, qualifier, sub) };
                row.chords = std::move(chords);
                group_.rows.push_back(std::move(row));
                return *this;
            }

            // 명령이 덮지만 키 글은 이 표의 것인 줄이다(Esc 줄: 명령은 스캔 중지 하나지만 줄은 Esc의 차례 전부를 말한다).
            group_builder& covered(std::u8string_view name, std::u8string_view id, std::u8string_view description, std::u8string_view sub)
            {
                const std::u8string first { text_(id) };
                if (first.empty())
                    return *this;
                help_key_row row { make_row(u8"local." + std::u8string { name }, description, {}, sub) };
                row.chords.push_back(parse_help_chord(first));
                row.covers.emplace_back(id);
                group_.rows.push_back(std::move(row));
                return *this;
            }

            // 분류 강조 여섯 명령을 한 줄 "Ctrl+1~6"으로 묶는다. 앞자리가 같지 않으면 대안 여섯으로 둔다.
            group_builder& highlight_range(std::u8string_view description, std::u8string_view sub)
            {
                help_key_row row { make_row(command_ids::highlight, description, {}, sub) };
                std::vector<help_key_chord> chords {};
                for (const std::u8string_view key : highlight_keys)
                {
                    const std::u8string id { std::u8string { command_ids::highlight_prefix } + std::u8string { key } };
                    const std::u8string text { text_(id) };
                    if (text.empty())
                        continue;
                    chords.push_back(parse_help_chord(text));
                    row.covers.push_back(id);
                }
                if (chords.empty())
                    return *this;
                const help_key_chord& first { chords.front() };
                const help_key_chord& last { chords.back() };
                bool same_lead { chords.size() > 1 };
                for (const help_key_chord& chord : chords)
                {
                    if (chord.parts.size() != first.parts.size() || chord.parts.back().keys.size() != 1)
                        same_lead = false;
                    for (std::size_t index = 0; same_lead && index + 1 < chord.parts.size(); ++index)
                    {
                        if (chord.parts[index].keys != first.parts[index].keys)
                            same_lead = false;
                    }
                }
                if (same_lead)
                {
                    help_key_chord range { first };
                    range.parts.back().keys = { first.parts.back().keys.front() + u8"~" + last.parts.back().keys.front() };
                    row.chords.push_back(std::move(range));
                }
                else
                {
                    row.chords = std::move(chords);
                }
                group_.rows.push_back(std::move(row));
                return *this;
            }

            [[nodiscard]] help_key_group take()
            {
                return std::move(group_);
            }

        private:
            [[nodiscard]] static help_key_row make_row(std::u8string_view id, std::u8string_view description, std::u8string_view qualifier, std::u8string_view sub)
            {
                help_key_row row {};
                row.id = std::u8string { id };
                row.description = std::u8string { description };
                row.qualifier = std::u8string { qualifier };
                row.sub = std::u8string { sub };
                return row;
            }

            const help_shortcut_lookup& text_;
            const help_shortcut_lookup& extra_;
            help_key_group group_ {};
        };

        [[nodiscard]] char8_t fold_char(const char8_t value) noexcept
        {
            return value >= u8'A' && value <= u8'Z' ? static_cast<char8_t>(value - u8'A' + u8'a') : value;
        }

        [[nodiscard]] bool folded_contains(const std::u8string_view text, const std::u8string_view folded_query)
        {
            return fold_help_text(text).find(folded_query) != std::u8string::npos;
        }

        [[nodiscard]] bool row_matches(const help_key_group& group, const help_key_row& row, const std::u8string_view folded_query)
        {
            return folded_contains(row.description, folded_query)
                || folded_contains(row.qualifier, folded_query)
                || folded_contains(group.title, folded_query)
                || folded_contains(help_key_text(row), folded_query);
        }

        // 가장 높은 열이 가장 낮은 나눔을 찾는다. 자르는 자리를 앞에서부터 차례로 보고, 더 낮을 때만 바꾼다(시안 help.py의 split과 같은 차례).
        void search_cuts(
            const std::vector<help_key_group>& groups
            , const std::size_t columns
            , const std::size_t start
            , std::vector<std::size_t>& cuts
            , float& best_height
            , std::vector<std::size_t>& best_cuts
        )
        {
            if (cuts.size() + 1 == columns)
            {
                std::vector<std::size_t> bounds { 0 };
                bounds.insert(bounds.end(), cuts.begin(), cuts.end());
                bounds.push_back(groups.size());
                float tallest { 0.0f };
                for (std::size_t index = 0; index + 1 < bounds.size(); ++index)
                {
                    std::vector<std::size_t> column {};
                    for (std::size_t group = bounds[index]; group < bounds[index + 1]; ++group)
                        column.push_back(group);
                    tallest = std::max(tallest, help_column_height(groups, column));
                }
                if (tallest < best_height)
                {
                    best_height = tallest;
                    best_cuts = cuts;
                }
                return;
            }
            for (std::size_t cut = start; cut < groups.size(); ++cut)
            {
                cuts.push_back(cut);
                search_cuts(groups, columns, cut + 1, cuts, best_height, best_cuts);
                cuts.pop_back();
            }
        }
    }

    std::vector<help_key_group> make_help_key_groups(const help_shortcut_lookup& text, const help_shortcut_lookup& extra, const std::u8string& menu_keys)
    {
        namespace id = command_ids;
        std::vector<help_key_group> groups {};

        groups.push_back(group_builder { u8"file", u8"파일·작업 영역", text, extra }
            .command(id::open, u8"작업 영역 열기…")
            .command(id::open_folder, u8"폴더 열기(여러 작업 영역)…")
            .command(id::close_workspace, u8"작업 영역 닫기")
            .command(id::rescan, u8"다시 스캔")
            .command(id::recycle, u8"휴지통으로 이동…")
            .command(id::settings, u8"설정…")
            .command(id::exit, u8"끝내기")
            .local(u8"recent-remove", u8"최근 목록에서 빼기", { keys({ { u8"Delete" } }) }, u8"시작 화면")
            .take()
        );

        groups.push_back(group_builder { u8"navigate", u8"탐색·확대", text, extra }
            .command(id::zoom, u8"선택한 폴더로 확대")
            .command(id::back, u8"뒤로", {}, {}, {}, u8"마우스 뒤로 단추")
            .command(id::forward, u8"앞으로", {}, {}, {}, u8"마우스 앞으로 단추")
            .command(id::up, u8"위로")
            .command(id::home, u8"처음으로", u8"연 루트")
            .local(u8"focus-next", u8"다음 영역으로", { keys({ { u8"F6" } }) }, {}, u8"작업 영역 목록 → 크기 지도 → 상세 카드 → 표 → 요약 막대")
            .local(u8"focus-previous", u8"이전 영역으로", { keys({ { u8"Shift" }, { u8"F6" } }) })
            .local(u8"focus-control", u8"다음 · 이전 컨트롤", { keys({ { u8"Tab" } }), keys({ { u8"Shift" }, { u8"Tab" } }) })
            .command(id::find, u8"찾기", u8"표 검색 상자로")
            .take()
        );

        groups.push_back(group_builder { u8"check", u8"선택·체크", text, extra }
            .command(id::check_selected, u8"선택한 항목 체크 / 체크 해제", {}, {}, { std::u8string { id::check_selection }, std::u8string { id::uncheck_selection } })
            .local(u8"group-check", u8"묶음 체크 / 체크 해제", { keys({ { u8"Space" } }) }, u8"묶음 행에서")
            .command(id::select_all, u8"모두 선택", u8"표의 보이는 행")
            .command(id::check_all, u8"모두 체크")
            .command(id::uncheck_all, u8"모두 체크 해제")
            .command(id::invert_checks, u8"체크 반전")
            .command(id::copy_path, u8"경로 복사")
            .command(id::reveal, u8"탐색기에서 보기")
            .take()
        );

        groups.push_back(group_builder { u8"rules", u8"규칙", text, extra }
            .command(id::mark_artifact, u8"선택한 폴더를 산출물로 지정…")
            .command(id::mark_exclusion, u8"선택한 폴더를 예외로 지정…")
            .command(id::manage_rules, u8"규칙·예외 관리…")
            .take()
        );

        groups.push_back(group_builder { u8"view", u8"보기", text, extra }
            .command(id::highlight_all, u8"분류 강조 풀기")
            .highlight_range(u8"분류 강조 켜고 끄기", u8"1 확실 · 2 후보 · 3 검토 · 4 의존성 · 5 보호 · 6 기타")
            .command(id::hide_protected, u8"보호 행 숨기기")
            .command(id::panel, u8"오른쪽 패널")
            .command(id::sidebar, u8"작업 영역 목록", u8"여러 작업 영역")
            .take()
        );

        // Esc의 차례는 luil이 먼저 받는 것(열린 메뉴, 대화상자)과 driver의 차례(스캔 중지 → 분류 강조 풀기 → 검색 글 지우기,
        // cleaner_driver.cpp run_command)를 이은 것이다.
        groups.push_back(group_builder { u8"help", u8"도움말·명령", text, extra }
            .command(id::shortcuts, u8"단축키")
            .command(id::palette, u8"명령 찾기…")
            .local(u8"menu-bar", u8"메뉴 막대로", { keys({ { u8"Alt" } }), keys({ { u8"F10" } }) }, {}, u8"Alt+" + menu_keys + u8"로 그 메뉴를 바로 엽니다")
            .local(u8"context-menu", u8"우클릭 메뉴", { keys({ { u8"Shift" }, { u8"F10" } }), keys({ { u8"메뉴 키" } }) })
            .covered(u8"escape", id::stop_scan, u8"닫기·취소", u8"차례로 하나만: 메뉴 → 대화상자 → 스캔 → 분류 강조 → 검색 글")
            .take()
        );

        groups.push_back(group_builder { u8"treemap", u8"크기 지도 안", text, extra }
            .local(u8"treemap-parent", u8"부모 칸", { keys({ { u8"↑" } }) })
            .local(u8"treemap-child", u8"첫 자식 칸", { keys({ { u8"↓" } }) })
            .local(u8"treemap-sibling", u8"형제 칸", { keys({ { u8"←", u8"→" } }) })
            .local(u8"treemap-check", u8"칸 체크 뒤집기", { keys({ { u8"Ctrl" }, { u8"누르기" } }), keys({ { u8"가운데 누르기" } }) }, {}, u8"선택은 그대로 둡니다")
            .local(u8"treemap-wheel", u8"한 단계 확대 · 축소", { keys({ { u8"휠" } }) })
            .local(u8"treemap-double", u8"그 칸으로 확대", { keys({ { u8"두 번 누르기" } }) })
            .take()
        );

        groups.push_back(group_builder { u8"table", u8"표 안", text, extra }
            .local(u8"table-move", u8"행 이동", { keys({ { u8"↑", u8"↓" } }) })
            .local(u8"table-ends", u8"처음 · 끝 행", { keys({ { u8"Home", u8"End" } }) })
            .local(u8"table-page", u8"한 쪽 위 · 아래", { keys({ { u8"PageUp", u8"PageDown" } }) })
            .local(u8"table-range", u8"선택 넓히기", { keys({ { u8"Shift" }, { u8"↑", u8"↓" } }) }, u8"이동 키와 함께")
            .local(u8"table-cursor", u8"커서만 옮기기", { keys({ { u8"Ctrl" }, { u8"↑", u8"↓" } }) }, u8"선택은 그대로")
            .local(u8"table-toggle", u8"커서 행 선택 더하기 · 빼기", { keys({ { u8"Ctrl" }, { u8"Space" } }) })
            .local(u8"table-fold", u8"묶음 접기 · 펴기", { keys({ { u8"←", u8"→" } }) }, u8"묶음 행에서")
            .local(u8"table-type", u8"이름으로 행 찾아가기", { keys({ { u8"글자 입력" } }) }, u8"표에 초점이 있을 때")
            .take()
        );
        return groups;
    }

    std::u8string menu_access_keys_text()
    {
        // 막대의 항목과 접근 키는 상태와 무관하다(켜짐만 바뀐다). 빈 상태로 짓는다.
        std::u8string text {};
        for (const luil::menu_bar_item_config& item : menu_bar_items(app_state {}))
        {
            if (item.access_key == 0 || item.access_key >= 0x80)
                continue;
            if (text.empty() == false)
                text += u8" · ";
            const char32_t key { item.access_key >= U'a' && item.access_key <= U'z' ? item.access_key - U'a' + U'A' : item.access_key };
            text += static_cast<char8_t>(key);
        }
        return text;
    }

    const std::vector<help_key_group>& help_key_groups()
    {
        static const std::vector<help_key_group> groups {
            make_help_key_groups(
                [](const std::u8string_view id) { return command_shortcut_text(id); }
                , [](const std::u8string_view id) { return command_extra_shortcut_text(id); }
                , menu_access_keys_text()
            )
        };
        return groups;
    }

    help_key_chord parse_help_chord(const std::u8string_view text)
    {
        help_key_chord chord {};
        std::size_t start { 0 };
        while (start <= text.size())
        {
            std::size_t end { text.find(u8'+', start) };
            // "Ctrl++"처럼 키가 "+" 자신이면 빈 조각이 생긴다. 그 "+"를 키로 붙인다.
            if (end == start && end < text.size())
                end = text.find(u8'+', end + 1);
            const std::u8string_view piece { text.substr(start, end == std::u8string_view::npos ? std::u8string_view::npos : end - start) };
            if (piece.empty() == false)
                chord.parts.push_back({ .keys = { std::u8string { piece } } });
            if (end == std::u8string_view::npos)
                break;
            start = end + 1;
        }
        return chord;
    }

    std::u8string help_key_text(const help_key_row& row)
    {
        std::u8string text {};
        for (std::size_t index = 0; index < row.chords.size(); ++index)
        {
            if (index > 0)
                text += u8" 또는 ";
            const help_key_chord& chord { row.chords[index] };
            for (std::size_t part = 0; part < chord.parts.size(); ++part)
            {
                if (part > 0)
                    text += u8"+";
                const std::vector<std::u8string>& keys { chord.parts[part].keys };
                for (std::size_t key = 0; key < keys.size(); ++key)
                {
                    if (key > 0)
                        text += u8" ";
                    text += keys[key];
                }
            }
        }
        return text;
    }

    std::u8string help_row_access_name(const help_key_row& row)
    {
        std::u8string name { row.description };
        if (row.qualifier.empty() == false)
            name += u8", " + row.qualifier;
        name += u8", " + help_key_text(row);
        if (row.sub.empty() == false)
            name += u8", " + row.sub;
        return name;
    }

    std::u8string fold_help_text(const std::u8string_view text)
    {
        std::u8string folded {};
        folded.reserve(text.size());
        for (const char8_t value : text)
        {
            if (value == u8'+' || value == u8' ' || value == u8'\t')
                continue;
            folded.push_back(fold_char(value));
        }
        return folded;
    }

    std::vector<help_key_group> filter_help_groups(const std::vector<help_key_group>& groups, const std::u8string_view query)
    {
        const std::u8string folded { fold_help_text(query) };
        if (folded.empty())
            return groups;
        std::vector<help_key_group> output {};
        for (const help_key_group& group : groups)
        {
            help_key_group kept { .key = group.key, .title = group.title };
            for (const help_key_row& row : group.rows)
            {
                if (row_matches(group, row, folded))
                    kept.rows.push_back(row);
            }
            if (kept.rows.empty() == false)
                output.push_back(std::move(kept));
        }
        return output;
    }

    std::size_t help_row_count(const std::vector<help_key_group>& groups) noexcept
    {
        std::size_t count { 0 };
        for (const help_key_group& group : groups)
            count += group.rows.size();
        return count;
    }

    float help_group_height(const help_key_group& group) noexcept
    {
        float height { help_group_head_height };
        for (const help_key_row& row : group.rows)
            height += help_row_height + (row.sub.empty() ? 0.0f : help_sub_height);
        return height;
    }

    std::size_t help_column_count(const float list_width) noexcept
    {
        if (list_width >= 960.0f)
            return 3;
        if (list_width >= 600.0f)
            return 2;
        return 1;
    }

    float help_column_height(const std::vector<help_key_group>& groups, const std::vector<std::size_t>& column) noexcept
    {
        float height { 0.0f };
        for (std::size_t index = 0; index < column.size(); ++index)
        {
            if (index > 0)
                height += help_group_gap;
            height += help_group_height(groups[column[index]]);
        }
        return height;
    }

    std::vector<std::vector<std::size_t>> split_help_columns(const std::vector<help_key_group>& groups, const std::size_t columns)
    {
        std::vector<std::vector<std::size_t>> output {};
        if (groups.empty())
            return output;
        const std::size_t count { std::clamp<std::size_t>(columns, 1, groups.size()) };
        std::vector<std::size_t> cuts {};
        std::vector<std::size_t> best_cuts {};
        float best_height { std::numeric_limits<float>::max() };
        search_cuts(groups, count, 1, cuts, best_height, best_cuts);
        std::vector<std::size_t> bounds { 0 };
        bounds.insert(bounds.end(), best_cuts.begin(), best_cuts.end());
        bounds.push_back(groups.size());
        for (std::size_t index = 0; index + 1 < bounds.size(); ++index)
        {
            std::vector<std::size_t> column {};
            for (std::size_t group = bounds[index]; group < bounds[index + 1]; ++group)
                column.push_back(group);
            output.push_back(std::move(column));
        }
        return output;
    }
}
