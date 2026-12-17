#include "presentation/commands.h"

#include "domain/size_format.h"
#include "domain/text_catalog.h"
#include "domain/user_rules.h"
#include "presentation/path_text.h"
#include "presentation/workspace_groups.h"
#include "presentation/workspace_view_model.h"

#include "luil/generated/codicons.h"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

namespace wsc {
    namespace {
        using luil::key_code;

        [[nodiscard]] constexpr luil::key_chord chord(const key_code key, const bool control = false, const bool shift = false, const bool alt = false) noexcept
        {
            return luil::key_chord { .key = key, .control = control, .shift = shift, .alt = alt };
        }

        // 명령 하나의 모양이다. 단축키 글은 보드의 글 그대로다("Alt+←") — luil의 `shortcut_label`은 키 이름("Alt+Left")을 쓴다.
        struct command_spec
        {
            std::u8string_view id {};
            std::u8string_view label {};
            char32_t access_key { 0 };
            luil::key_chord shortcut {};
            std::u8string_view shortcut_text {};
            char32_t icon { 0 };
            // 같은 명령을 부르는 둘째 단축키다(위로 = Alt+↑와 Backspace).
            luil::key_chord extra {};
            bool checkable { false };
            // 둘째 단축키의 글이다(도움말 단축키 탭이 "또는"으로 잇는다). 메뉴는 첫 단축키 글만 보인다.
            std::u8string_view extra_text {};
        };

        // 분류 강조·분류별 체크가 쓰는 분류 이름과 순서다.
        struct class_entry
        {
            std::u8string_view key {};
            display_class kind { display_class::other };
            char32_t check_access { 0 };
            key_code digit { key_code::none };
        };

        constexpr std::array<class_entry, 6> class_entries {
            class_entry { u8"certain", display_class::certain, U'C', key_code::key_1 }
            , class_entry { u8"candidate", display_class::candidate, U'H', key_code::key_2 }
            , class_entry { u8"review", display_class::review, U'M', key_code::key_3 }
            , class_entry { u8"dependency", display_class::dependency, U'D', key_code::key_4 }
            , class_entry { u8"protected", display_class::protected_, 0, key_code::key_5 }
            , class_entry { u8"other", display_class::other, 0, key_code::key_6 }
        };

        [[nodiscard]] const class_entry* find_class(const std::u8string_view key) noexcept
        {
            for (const class_entry& entry : class_entries)
            {
                if (entry.key == key)
                    return &entry;
            }
            return nullptr;
        }

        constexpr std::u8string_view cmake_tree_rules[] { u8"CM-01", u8"CM-02", u8"CM-03" };
        constexpr std::u8string_view build_name_rules[] { u8"CM-06" };
        constexpr std::u8string_view install_rules[] { u8"CM-07" };
        constexpr std::u8string_view dependency_rules[] { u8"CM-11", u8"CM-12", u8"OT-08" };
        constexpr std::u8string_view vs_cache_rules[] { u8"VS-01", u8"VS-03", u8"VS-04" };
        constexpr std::u8string_view vs_output_rules[] { u8"VS-07", u8"VS-08" };
        constexpr std::u8string_view python_rules[] { u8"OT-09", u8"PY-01" };
        constexpr std::u8string_view javascript_rules[] { u8"JS-01", u8"JS-02", u8"JS-03" };
        constexpr std::u8string_view build_output_rules[] { u8"RS-01", u8"JV-01", u8"JV-02", u8"DN-01" };
        constexpr std::u8string_view temp_cache_rules[] { u8"FS-01", u8"FS-02", u8"FS-03" };

        // 메뉴 막대·팔레트가 쓰는 정적 명령이다. 하위 메뉴의 항목(분류·테마·기본 규칙 묶음)은 아래 `dynamic_specs`가 더한다.
        const std::vector<command_spec>& static_specs()
        {
            namespace id = command_ids;
            namespace ci = luil::codicons;
            static const std::vector<command_spec> specs {
                { id::open, tr(u8"menu.open"), U'O', chord(key_code::key_o, true), u8"Ctrl+O", ci::icon_folder_opened }
                , { id::cleanup_locations, tr(u8"locations.command"), U'Q', {}, {}, ci::icon_sparkle }
                , { id::open_folder, tr(u8"menu.open_folder"), U'F', chord(key_code::key_o, true, true), u8"Ctrl+Shift+O", ci::icon_folder_library }
                , { id::recent, tr(u8"menu.recent"), U'R', {}, {}, ci::icon_history }
                , { id::recent_clear, tr(u8"menu.recent_clear"), U'C' }
                , { id::rescan, tr(u8"menu.rescan"), U'S', chord(key_code::f5), u8"F5", ci::icon_refresh }
                , { id::stop_scan, tr(u8"menu.stop_scan"), U'T', chord(key_code::escape), u8"Esc", ci::icon_debug_stop }
                , { id::recycle, tr(u8"menu.recycle"), U'D', chord(key_code::delete_forward, true, true), u8"Ctrl+Shift+Delete", ci::icon_trash }
                , { id::reveal_root, tr(u8"menu.reveal_root"), U'E', {}, {}, ci::icon_link_external }
                , { id::close_workspace, tr(u8"menu.close_workspace"), U'C', chord(key_code::key_w, true), u8"Ctrl+W" }
                , { id::settings, tr(u8"menu.settings"), U'P', chord(key_code::comma, true), u8"Ctrl+,", ci::icon_settings_gear }
                , { id::restart_elevated, tr(u8"menu.restart_elevated"), U'A', {}, {}, ci::icon_shield }
                // Alt+F4는 OS가 먼저 받는 키라 글로만 보인다(`system_reserved_chord`). 단축키로 맞추지 않는다.
                , { id::exit, tr(u8"menu.exit"), U'X', {}, u8"Alt+F4" }

                , { id::check_selected, tr(u8"menu.check_selected"), U'K', chord(key_code::space), u8"Space" }
                , { id::select_all, tr(u8"menu.select_all"), U'A', chord(key_code::key_a, true), u8"Ctrl+A" }
                , { id::check_all, tr(u8"menu.check_all"), U'C', chord(key_code::key_a, true, true), u8"Ctrl+Shift+A", ci::icon_check_all }
                , { id::uncheck_all, tr(u8"menu.uncheck_all"), U'U', chord(key_code::key_d, true, true), u8"Ctrl+Shift+D", ci::icon_clear_all }
                , { id::invert_checks, tr(u8"menu.invert_checks"), U'I', chord(key_code::key_i, true, true), u8"Ctrl+Shift+I" }
                , { id::check_class, tr(u8"menu.check_class"), U'G' }
                , { id::reset_checks, tr(u8"menu.reset_checks"), U'R' }
                , { id::copy_path, tr(u8"menu.copy_path"), U'P', chord(key_code::key_c, true, true), u8"Ctrl+Shift+C", ci::icon_copy }
                , { id::reveal, tr(u8"menu.reveal"), U'E', chord(key_code::key_e, true, true), u8"Ctrl+Shift+E", ci::icon_link_external }
                , { id::find, tr(u8"menu.find"), U'F', chord(key_code::key_f, true), u8"Ctrl+F", ci::icon_search }
                // 여러 행 우클릭 메뉴의 둘이다. 단축키는 Space(선택한 항목 체크)가 같은 일을 하므로 글로만 보인다.
                , { id::check_selection, tr(u8"menu.check_selected"), 0, {}, u8"Space" }
                , { id::uncheck_selection, tr(u8"menu.uncheck_selected"), 0, {}, u8"Space" }

                , { id::zoom, tr(u8"menu.zoom"), U'Z', chord(key_code::enter), u8"Enter", ci::icon_zoom_in }
                , { id::back, tr(u8"menu.back"), U'B', chord(key_code::arrow_left, false, false, true), u8"Alt+←", ci::icon_arrow_left }
                , { id::forward, tr(u8"menu.forward"), U'F', chord(key_code::arrow_right, false, false, true), u8"Alt+→", ci::icon_arrow_right }
                , { id::up, tr(u8"menu.up"), U'U', chord(key_code::arrow_up, false, false, true), u8"Alt+↑", ci::icon_arrow_up, chord(key_code::backspace), false, u8"Backspace" }
                , { id::home, tr(u8"menu.home"), U'H', chord(key_code::home, false, false, true), u8"Alt+Home", ci::icon_home }
                , { id::highlight, tr(u8"menu.highlight"), U'L', {}, {}, ci::icon_filter }
                , { id::candidate_tree, tr(u8"menu.candidate_tree"), U'C', {}, {}, 0, {}, true }
                , { id::hide_protected, tr(u8"menu.hide_protected"), U'P', chord(key_code::key_h, true), u8"Ctrl+H", 0, {}, true }
                , { id::basis, tr(u8"menu.basis"), U'S' }
                , { id::theme, tr(u8"menu.theme"), U'T', {}, {}, ci::icon_color_mode }
                , { id::panel, tr(u8"menu.panel"), U'R', chord(key_code::key_b, true), u8"Ctrl+B", 0, {}, true }
                , { id::sidebar, tr(u8"menu.sidebar"), U'W', chord(key_code::key_b, true, true), u8"Ctrl+Shift+B", 0, {}, true }

                , { id::add_rule, tr(u8"menu.add_rule"), U'A', {}, {}, ci::icon_add }
                , { id::add_exclusion, tr(u8"menu.add_exclusion"), U'E', {}, {}, ci::icon_shield }
                , { id::mark_artifact, tr(u8"menu.mark_artifact"), U'M', chord(key_code::key_m, true), u8"Ctrl+M" }
                , { id::mark_same_name, tr(u8"menu.mark_same_name"), U'N' }
                , { id::mark_exclusion, tr(u8"menu.mark_exclusion"), U'X', chord(key_code::key_e, true), u8"Ctrl+E" }
                , { id::manage_rules, tr(u8"menu.manage_rules"), U'R', chord(key_code::key_r, true, true), u8"Ctrl+Shift+R", ci::icon_law }
                , { id::builtin, tr(u8"menu.builtin"), U'B' }
                , { id::builtin_manage, tr(u8"menu.builtin_manage"), U'R' }
                , { id::builtin_note, tr(u8"menu.builtin_note"), 0, {}, {}, ci::icon_lock }

                , { id::shortcuts, tr(u8"menu.shortcuts"), U'K', chord(key_code::f1), u8"F1", ci::icon_keyboard }
                , { id::palette, tr(u8"menu.palette"), U'C', chord(key_code::key_p, true, true), u8"Ctrl+Shift+P" }
                , { id::judgment, tr(u8"menu.judgment"), U'J' }
                , { id::open_logs, tr(u8"menu.open_logs"), U'L' }
                , { id::about, tr(u8"menu.about"), U'P', {}, {}, ci::icon_info }
                , { id::ask_ai, tr(u8"menu.ask_ai"), 0, {}, {}, ci::icon_sparkle }
            };
            return specs;
        }

        // 하위 메뉴 항목의 모양이다. 라벨은 하위 메뉴 안의 글이고, 팔레트는 부모 라벨을 앞에 붙인다.
        struct dynamic_spec
        {
            std::u8string id {};
            std::u8string label {};
            char32_t access_key { 0 };
            luil::key_chord shortcut {};
            std::u8string shortcut_text {};
            // 오른쪽 글의 뜻이다. 단축키가 아닌 글(기본 규칙 묶음의 규칙 ID)은 보조 기술에 도움말로 읽힌다(luil menu_trailing_kind).
            luil::menu_trailing_kind trailing_kind { luil::menu_trailing_kind::shortcut };
            std::u8string_view parent {};
            luil::menu_item_kind kind { luil::menu_item_kind::action };
        };

        const std::vector<dynamic_spec>& dynamic_specs()
        {
            static const std::vector<dynamic_spec> specs { []
                {
                    namespace id = command_ids;
                    std::vector<dynamic_spec> list {};
                    for (const class_entry& entry : class_entries)
                    {
                        if (entry.check_access == 0)
                            continue;
                        list.push_back({
                            .id = std::u8string { id::check_class_prefix } + std::u8string { entry.key }
                            , .label = std::u8string { display_class_name(entry.kind) }
                            , .access_key = entry.check_access
                            , .parent = id::check_class
                            , .kind = luil::menu_item_kind::check
                        });
                    }
                    list.push_back({ .id = std::u8string { id::highlight_all }, .label = tr(u8"menu.highlight_all"), .access_key = U'0', .shortcut = chord(key_code::key_0, true), .shortcut_text = u8"Ctrl+0", .parent = id::highlight });
                    for (std::size_t index = 0; index < class_entries.size(); ++index)
                    {
                        const class_entry& entry { class_entries[index] };
                        const auto digit { static_cast<char8_t>(u8'1' + index) };
                        list.push_back({
                            .id = std::u8string { id::highlight_prefix } + std::u8string { entry.key }
                            , .label = std::u8string { display_class_name(entry.kind) }
                            , .access_key = static_cast<char32_t>(digit)
                            , .shortcut = chord(entry.digit, true)
                            , .shortcut_text = u8"Ctrl+" + std::u8string(1, digit)
                            , .parent = id::highlight
                            , .kind = luil::menu_item_kind::check
                        });
                    }
                    list.push_back({ .id = std::u8string { id::basis_allocated }, .label = tr(u8"menu.basis_allocated"), .access_key = U'A', .parent = id::basis, .kind = luil::menu_item_kind::radio });
                    list.push_back({ .id = std::u8string { id::basis_logical }, .label = tr(u8"menu.basis_logical"), .access_key = U'L', .parent = id::basis, .kind = luil::menu_item_kind::radio });
                    list.push_back({ .id = std::u8string { id::theme_system }, .label = tr(u8"menu.theme_system"), .access_key = U'S', .parent = id::theme, .kind = luil::menu_item_kind::radio });
                    list.push_back({ .id = std::u8string { id::theme_light }, .label = tr(u8"menu.theme_light"), .access_key = U'L', .parent = id::theme, .kind = luil::menu_item_kind::radio });
                    list.push_back({ .id = std::u8string { id::theme_dark }, .label = tr(u8"menu.theme_dark"), .access_key = U'D', .parent = id::theme, .kind = luil::menu_item_kind::radio });
                    for (const builtin_rule_group& group : builtin_rule_groups())
                    {
                        list.push_back({
                            .id = std::u8string { id::builtin_prefix } + std::u8string { group.key }
                            , .label = std::u8string { group.label }
                            , .access_key = group.access_key
                            , .shortcut_text = std::u8string { group.rule_text }
                            , .trailing_kind = luil::menu_trailing_kind::detail
                            , .parent = id::builtin
                            , .kind = luil::menu_item_kind::check
                        });
                    }
                    return list;
                }()
            };
            return specs;
        }

        [[nodiscard]] const command_spec* find_static(const std::u8string_view id) noexcept
        {
            for (const command_spec& spec : static_specs())
            {
                if (spec.id == id)
                    return &spec;
            }
            return nullptr;
        }

        [[nodiscard]] const dynamic_spec* find_dynamic(const std::u8string_view id) noexcept
        {
            for (const dynamic_spec& spec : dynamic_specs())
            {
                if (spec.id == id)
                    return &spec;
            }
            return nullptr;
        }

        [[nodiscard]] std::u8string parent_key(const std::u8string_view key)
        {
            const std::size_t separator { key.rfind(u8'\\') };
            return separator == std::u8string_view::npos ? std::u8string {} : std::u8string { key.substr(0, separator) };
        }

        // 메인 화면에 결과가 있다.
        [[nodiscard]] bool has_result(const app_state& state) noexcept
        {
            return state.stage == app_stage::main
                && state.result != nullptr
                && state.classes != nullptr
                && state.rows != nullptr;
        }

        [[nodiscard]] node_index selected_node(const app_state& state)
        {
            if (state.result == nullptr)
                return no_node;
            return state.selected.empty() ? 0 : find_node_by_relative_path(*state.result, state.selected);
        }

        // 선택한 것으로 확대할 자리다. 파일·빈 폴더면 부모다.
        [[nodiscard]] std::optional<std::u8string> zoom_target(const app_state& state)
        {
            const node_index node { selected_node(state) };
            if (node == no_node)
                return std::nullopt;
            const scan_node& item { state.result->nodes[node] };
            const bool enterable { item.is_directory() && item.has(node_flag::reparse_point) == false && item.child_count > 0 };
            return enterable ? state.selected : parent_key(state.selected);
        }

        // 걸러서 보이는 행 가운데 체크할 수 있는 행이다.
        template <typename visit>
        void for_visible_checkable(const app_state& state, visit&& function)
        {
            if (state.rows == nullptr)
                return;
            for (const artifact_row& row : *state.rows)
            {
                if (row.checkable && row_visible(state, row))
                    function(row);
            }
        }

        [[nodiscard]] command_status off(std::u8string reason = {})
        {
            return command_status { .enabled = false, .reason = std::move(reason) };
        }

        [[nodiscard]] command_status on(const bool checked = false)
        {
            return command_status { .enabled = true, .checked = checked };
        }

        [[nodiscard]] command_status when(const bool enabled, std::u8string_view reason)
        {
            return enabled ? on() : off(std::u8string { reason });
        }

        // 파일 ▸ 최근 작업 영역의 오른쪽 글이다. 작업 영역은 부모 폴더, 폴더 열기로 연 곳은 찾은 작업 영역 수다(Menus 보드).
        // 최근 작업 영역 하위 메뉴의 글 길이 상한이다(글자 수). 이름 20 + 부모 경로 18이면 12px 글꼴에서 하위 메뉴가 300 안팎이다.
        constexpr std::size_t recent_label_limit { 20 };
        constexpr std::size_t recent_detail_limit { 18 };

        [[nodiscard]] std::u8string recent_detail_text(const recent_workspace& recent)
        {
            if (recent.mode == open_mode::folder_of_workspaces)
                return recent.workspace_count > 0 ? tr(u8"menu.workspace_count", { { u8"count", format_count(recent.workspace_count) } }) : tr(u8"menu.multiple_workspaces");
            const std::size_t separator { recent.path.find_last_of(u8"\\/") };
            if (separator == std::u8string::npos)
                return recent.path;
            // "C:\work"의 부모는 드라이브 루트 "C:\"다. 구분자까지 남겨 "C:"만 보이지 않게 한다.
            return recent.path.substr(0, separator < 3 ? separator + 1 : separator);
        }

        // 하위 메뉴 항목(동적 ID)의 상태다.
        [[nodiscard]] std::optional<command_status> evaluate_dynamic(const app_state& state, const std::u8string_view id)
        {
            namespace ids = command_ids;
            if (id.starts_with(ids::check_class_prefix))
            {
                const class_entry* const entry { find_class(id.substr(ids::check_class_prefix.size())) };
                if (entry == nullptr || has_result(state) == false)
                    return off(tr(u8"menu.no_result"));
                std::size_t count { 0 };
                std::uint64_t bytes { 0 };
                // 작업 영역 하나를 보고 있으면 그 안의 행만 센다. 묶음 체크가 다루는 행과 같다(class_check_covers).
                const std::u8string workspace { current_workspace(state) };
                for (const artifact_row& row : *state.rows)
                {
                    if (class_check_covers(row, entry->kind, workspace) == false)
                        continue;
                    ++count;
                    bytes += row.bytes;
                }
                command_status status { when(count > 0, tr(u8"menu.no_candidates")) };
                // 수동 파일 의심 행은 묶음이 체크하지 않으므로 "모두 체크됨"에 세지 않는다(class_fully_checked).
                status.checked = count > 0 && class_fully_checked(state, entry->kind);
                status.detail = tr(u8"menu.category_detail", { { u8"count", format_count(count) }, { u8"size", format_bytes(bytes) } });
                return status;
            }
            if (id == ids::highlight_all)
                return when(has_result(state) && state.highlight != 0, tr(u8"menu.no_highlights"));
            if (id.starts_with(ids::highlight_prefix))
            {
                const class_entry* const entry { find_class(id.substr(ids::highlight_prefix.size())) };
                if (entry == nullptr)
                    return off();
                command_status status { when(has_result(state), tr(u8"menu.no_result")) };
                status.checked = (state.highlight & highlight_bit(entry->kind)) != 0;
                return status;
            }
            if (id == ids::basis_allocated)
                return on(state.settings.basis == size_basis::allocated);
            if (id == ids::basis_logical)
                return on(state.settings.basis == size_basis::logical);
            if (id == ids::theme_system)
                return on(effective_theme(state) == theme_choice::system);
            if (id == ids::theme_light)
                return on(effective_theme(state) == theme_choice::light);
            if (id == ids::theme_dark)
                return on(effective_theme(state) == theme_choice::dark);
            if (id.starts_with(ids::builtin_prefix))
            {
                const builtin_rule_group* const group { find_builtin_rule_group(id.substr(ids::builtin_prefix.size())) };
                if (group == nullptr)
                    return off();
                command_status status { on(builtin_group_enabled(state.settings.user_rules, *group)) };
                status.detail = std::u8string { group->rule_text };
                return status;
            }
            if (id.starts_with(ids::recent_prefix))
            {
                const std::u8string_view number { id.substr(ids::recent_prefix.size()) };
                std::size_t index { 0 };
                for (const char8_t digit : number)
                {
                    if (digit < u8'0' || digit > u8'9')
                        return off();
                    index = index * 10 + static_cast<std::size_t>(digit - u8'0');
                }
                if (number.empty() || index >= state.settings.recents.size())
                    return off();
                // 폴더를 찾을 수 없는 항목도 켜 둔다. 누르면 열지 않고 알림의 [빼기]로 목록에서 뺄 길을 준다.
                command_status status { on() };
                const recent_workspace& recent { state.settings.recents[index] };
                // 메뉴 폭은 가장 긴 줄이 정한다. 긴 이름·경로는 가운데를 줄여 하위 메뉴가 시안 폭(약 270)을 크게 넘지 않게 한다.
                status.label = elide_middle(leaf_name(recent.path), recent_label_limit);
                status.detail = elide_middle(recent_detail_text(recent), recent_detail_limit);
                return status;
            }
            return std::nullopt;
        }

        [[nodiscard]] luil::menu_item_config make_item(const app_state& state, const std::u8string_view id, const bool separator_above = false)
        {
            luil::menu_item_config item {};
            item.key = std::u8string { id };
            item.separator_above = separator_above;
            const command_status status { evaluate_command(state, id) };
            item.enabled = status.enabled;
            item.checked = status.checked;
            if (const command_spec* const spec { find_static(id) }; spec != nullptr)
            {
                item.label = status.label.empty() ? std::u8string { spec->label } : status.label;
                item.icon = spec->icon;
                item.access_key = spec->access_key;
                item.shortcut_text = status.detail.empty() ? std::u8string { spec->shortcut_text } : status.detail;
                if (spec->checkable)
                    item.kind = luil::menu_item_kind::check;
            }
            else if (const dynamic_spec* const dynamic { find_dynamic(id) }; dynamic != nullptr)
            {
                item.label = status.label.empty() ? dynamic->label : status.label;
                item.access_key = dynamic->access_key;
                item.kind = dynamic->kind;
                item.shortcut_text = status.detail.empty() ? dynamic->shortcut_text : status.detail;
                item.trailing_kind = dynamic->trailing_kind;
            }
            else
            {
                item.label = status.label;
                item.shortcut_text = status.detail;
            }
            // 상태의 부가 정보("2개 · 6.8 GB", 규칙 ID, 부모 폴더)는 단축키가 아니다. 보조 기술이 단축키로 읽지 않고 도움말로 읽는다.
            if (status.detail.empty() == false)
                item.trailing_kind = luil::menu_trailing_kind::detail;
            // 체크·라디오 항목은 표식 칸을 쓴다. 글리프와 겹치지 않게 아이콘을 비운다.
            if (item.kind != luil::menu_item_kind::action)
                item.icon = 0;
            return item;
        }

        // 하위 메뉴를 담은 항목이다. 하위 항목이 모두 꺼졌으면 담은 항목도 꺼진다.
        [[nodiscard]] luil::menu_item_config make_submenu(const app_state& state, const std::u8string_view id, std::vector<luil::menu_item_config> children, const bool separator_above = false)
        {
            luil::menu_item_config item { make_item(state, id, separator_above) };
            item.shortcut_text.clear();
            item.children = std::move(children);
            const bool any { std::ranges::any_of(item.children, [](const luil::menu_item_config& child) { return child.enabled; }) };
            item.enabled = item.enabled && any;
            return item;
        }

        [[nodiscard]] std::vector<luil::menu_item_config> recent_children(const app_state& state)
        {
            namespace ids = command_ids;
            std::vector<luil::menu_item_config> items {};
            const std::size_t count { std::min<std::size_t>(state.settings.recents.size(), 9) };
            for (std::size_t index = 0; index < count; ++index)
            {
                const std::u8string id { std::u8string { ids::recent_prefix } + std::u8string(1, static_cast<char8_t>(u8'0' + index)) };
                luil::menu_item_config item { make_item(state, id) };
                const recent_workspace& recent { state.settings.recents[index] };
                item.icon = recent.pinned ? luil::codicons::icon_pinned : (recent.mode == open_mode::folder_of_workspaces ? luil::codicons::icon_folder_library : luil::codicons::icon_root_folder);
                item.access_key = static_cast<char32_t>(U'1' + index);
                // 고정한 곳과 최근 순 사이에 구분선을 둔다.
                item.separator_above = index > 0 && state.settings.recents[index - 1].pinned && recent.pinned == false;
                items.push_back(std::move(item));
            }
            items.push_back(make_item(state, ids::recent_clear, items.empty() == false));
            return items;
        }

        [[nodiscard]] std::vector<luil::menu_item_config> dynamic_children(const app_state& state, const std::u8string_view parent)
        {
            std::vector<luil::menu_item_config> items {};
            for (const dynamic_spec& spec : dynamic_specs())
            {
                if (spec.parent != parent)
                    continue;
                // 분류 강조는 "모두 보이기" 아래에 구분선을 둔다(보드).
                const bool separator { parent == command_ids::highlight && spec.id != command_ids::highlight_all && items.size() == 1 };
                items.push_back(make_item(state, spec.id, separator));
            }
            return items;
        }

        // 빠른 지정의 대상(선택한 노드)을 본다.
        struct target_facts
        {
            node_index node { no_node };
            bool directory { false };
            const verdict* own { nullptr };
            const verdict* covering { nullptr };
            display_class kind { display_class::other };
        };

        [[nodiscard]] target_facts facts_of(const app_state& state)
        {
            target_facts facts {};
            if (has_result(state) == false || state.selected.empty())
                return facts;
            const node_index node { find_node_by_relative_path(*state.result, state.selected) };
            if (node == no_node || node == 0)
                return facts;
            const classification& classes { *state.classes };
            facts.node = node;
            facts.directory = state.result->nodes[node].is_directory();
            if (node < classes.node_classes.size())
                facts.kind = classes.node_classes[node];
            if (node < classes.node_verdicts.size() && classes.node_verdicts[node] >= 0)
            {
                const auto index { static_cast<std::size_t>(classes.node_verdicts[node]) };
                if (index < classes.verdicts.size())
                {
                    facts.covering = &classes.verdicts[index];
                    if (facts.covering->node == node)
                        facts.own = facts.covering;
                }
            }
            return facts;
        }

        [[nodiscard]] bool is_user_rule_id(const std::u8string_view id) noexcept
        {
            return id.starts_with(u8"US-");
        }

        // 여러 작업 영역 찾기에서 정리 조건이 닿지 않는 자리인가. 찾은 작업 영역의 루트 자신은 판정 대상이 아니고(PR-07),
        // 어느 작업 영역에도 들지 않은 곳은 판정하지 않는다. 그런 곳의 "이 폴더만" 조건은 어디에도 맞지 않는다.
        enum class workspace_position { inside, root, outside };

        [[nodiscard]] workspace_position locate_in_workspaces(const app_state& state, const node_index node)
        {
            if (state.mode != open_mode::folder_of_workspaces || has_result(state) == false)
                return workspace_position::inside;
            const std::vector<discovered_workspace>& workspaces { state.classes->workspaces };
            const auto is_root = [&workspaces](const node_index index)
            {
                return std::ranges::any_of(workspaces, [index](const discovered_workspace& workspace) { return workspace.node == index; });
            };
            if (is_root(node))
                return workspace_position::root;
            for (node_index index { state.result->nodes[node].parent }; index != no_node; index = state.result->nodes[index].parent)
            {
                if (is_root(index))
                    return workspace_position::inside;
            }
            return workspace_position::outside;
        }

        // 보호 판정의 근거 규칙 ID다. 보호 경계 안이면 덮는 판정의 것이다.
        [[nodiscard]] std::u8string protection_id(const target_facts& facts)
        {
            if (facts.covering != nullptr && facts.covering->grade == confidence::protected_)
                return facts.covering->rule_id;
            return {};
        }
    }

    const std::u8string& dialog_not_ready_reason()
    {
        return tr(u8"menu.not_ready");
    }

    std::span<const builtin_rule_group> builtin_rule_groups() noexcept
    {
        static const std::array groups {
            builtin_rule_group { u8"cmake-tree", tr(u8"menu.builtin_cmake"), U'C', u8"CM-01~03", cmake_tree_rules }
            , builtin_rule_group { u8"build-name", tr(u8"menu.builtin_build_name"), U'B', u8"CM-06", build_name_rules }
            , builtin_rule_group { u8"install", tr(u8"menu.builtin_install"), U'I', u8"CM-07", install_rules }
            , builtin_rule_group { u8"dependency", tr(u8"menu.builtin_dependency"), U'D', u8"CM-11·12, OT-08", dependency_rules }
            , builtin_rule_group { u8"vs-cache", tr(u8"menu.builtin_vs_cache"), U'V', u8"VS-01·03·04", vs_cache_rules }
            , builtin_rule_group { u8"vs-output", tr(u8"menu.builtin_vs_output"), U'O', u8"VS-07·08", vs_output_rules }
            , builtin_rule_group { u8"python", tr(u8"menu.builtin_python"), U'P', u8"OT-09, PY-01", python_rules }
            , builtin_rule_group { u8"javascript", tr(u8"menu.builtin_javascript"), U'J', u8"JS-01~03", javascript_rules }
            , builtin_rule_group { u8"build-outputs", tr(u8"menu.builtin_build_outputs"), U'N', u8"RS-01, JV-01·02, DN-01", build_output_rules }
            , builtin_rule_group { u8"temp-cache", tr(u8"menu.builtin_temp_cache"), U'T', u8"FS-01~03", temp_cache_rules }
        };
        return groups;
    }

    const builtin_rule_group* find_builtin_rule_group(const std::u8string_view key) noexcept
    {
        for (const builtin_rule_group& group : builtin_rule_groups())
        {
            if (group.key == key)
                return &group;
        }
        return nullptr;
    }

    bool builtin_group_enabled(const user_rule_set& rules, const builtin_rule_group& group)
    {
        for (const std::u8string_view rule : group.rules)
        {
            if (std::ranges::find(rules.disabled_rules, rule) != rules.disabled_rules.end())
                return false;
        }
        return true;
    }

    bool toggle_builtin_group(user_rule_set& rules, const builtin_rule_group& group)
    {
        if (builtin_group_enabled(rules, group))
        {
            for (const std::u8string_view rule : group.rules)
            {
                if (can_disable_builtin_rule(rule) && std::ranges::find(rules.disabled_rules, rule) == rules.disabled_rules.end())
                    rules.disabled_rules.emplace_back(rule);
            }
            return builtin_group_enabled(rules, group);
        }
        std::erase_if(rules.disabled_rules, [&group](const std::u8string& rule)
        {
            return std::ranges::find(group.rules, std::u8string_view { rule }) != group.rules.end();
        });
        return true;
    }

    quick_rule_availability assess_quick_rules(const app_state& state)
    {
        quick_rule_availability result {};
        // 여러 행을 골랐으면 대상이 하나가 아니다. 선택이 없을 때와 같이 끈다(design.md 빠른 지정 표).
        const target_facts facts { multi_selected(state) ? target_facts {} : facts_of(state) };

        if (facts.node == no_node)
        {
            result.mark_artifact_reason = tr(u8"menu.mark_pick_folder");
            result.mark_same_name_reason = tr(u8"menu.mark_pick_item");
            result.mark_exclusion_reason = tr(u8"menu.exclude_pick_folder");
            return result;
        }

        // 빠른 정리에서는 정해진 범위만 검사한다. 남길 폴더는 일반 스캔과 같이 예외로 지정할 수 있다.
        std::u8string blocked {};
        const std::u8string protector { protection_id(facts) };
        if (state.active_cleanup.has_value())
        {
            blocked = tr(u8"locations.restricted");
        }
        else if (facts.kind == display_class::protected_ || protector.empty() == false)
        {
            blocked = tr(u8"menu.mark_protected");
        }
        else if (facts.own != nullptr)
        {
            // 같은 노드의 판정: 짐작 판정(CM-06·CM-07)이면 조건이 이기고, 확인한 기본 판정이면 조건이 진다.
            if (is_user_rule_id(facts.own->rule_id))
                blocked = tr(u8"menu.mark_user_rule", { { u8"rule", facts.own->rule_id } });
            else if (user_rule_overrides_builtin(facts.own->rule_id) == false)
                blocked = tr(u8"menu.mark_builtin_rule", { { u8"rule", facts.own->rule_id } });
        }
        else if (facts.covering != nullptr)
        {
            // 다른 후보의 안쪽이다. 바깥 후보가 이미 통째로 지우므로 조건이 더할 것이 없다.
            const std::u8string& owner { facts.covering->rule_id };
            blocked = is_user_rule_id(owner)
                ? tr(u8"menu.mark_inside_user", { { u8"rule", owner } })
                : tr(u8"menu.mark_inside_builtin", { { u8"rule", owner } })
            ;
        }

        // 같은 이름 모두는 범위가 모든 작업 영역이라 연 곳 밖의 폴더에서 시작해도 뜻이 있다. 이 폴더만은 없다.
        const workspace_position position { locate_in_workspaces(state, facts.node) };
        result.outside_workspaces = position == workspace_position::outside;
        if (facts.directory == false)
            result.mark_artifact_reason = tr(u8"menu.mark_pick_folder");
        else if (blocked.empty() == false)
            result.mark_artifact_reason = blocked;
        else if (position != workspace_position::inside)
        {
            const auto& reason { result.outside_workspaces ? tr(u8"menu.outside_workspace") : tr(u8"menu.workspace_root") };
            result.mark_artifact_reason = tr(u8"menu.mark_unavailable", { { u8"reason", reason } });
        }
        else
            result.mark_artifact = true;

        if (blocked.empty() == false)
            result.mark_same_name_reason = blocked;
        else
            result.mark_same_name = true;

        if (protector.empty() == false || facts.kind == display_class::protected_)
        {
            result.mark_exclusion_reason = tr(u8"menu.already_protected");
            if (protector.empty() == false)
                result.mark_exclusion_reason += u8" — " + protector;
            if (protector.starts_with(u8"EX-"))
                result.exclusion_id = protector;
        }
        else if (facts.directory == false)
        {
            result.mark_exclusion_reason = tr(u8"menu.exclude_pick_folder");
        }
        else if (exclusion_pick(state, to_utf8(node_absolute_path(*state.result, facts.node))).ok == false)
        {
            // 어느 작업 영역에도 들지 않고 작업 영역을 품지도 않은 밖 폴더다. 판정하지 않는 곳이라 예외가 지킬 것이 없다
            // (예외 폴더 추가·폴더 고르기와 같은 판단 — exclusion_pick). 밖 폴더 메뉴는 탐색기에서 보기·경로 복사만이다.
            result.mark_exclusion_reason = tr(u8"menu.exclusion_outside");
        }
        else
        {
            result.mark_exclusion = true;
        }
        return result;
    }

    bool add_exclusion_available(const app_state& state)
    {
        if (state.workspace_path.empty() || state.stage == app_stage::welcome)
            return false;
        // 작업 영역 하나로 열었으면 연 폴더가 기준이라 스캔 중에도 고를 수 있다. 폴더 열기는 찾은 작업 영역(판정)이 있어야 한다.
        if (state.mode == open_mode::folder_of_workspaces)
            return workspace_groups_active(state) && state.overview != nullptr;
        return true;
    }

    std::u8string scope_workspace_path(const app_state& state)
    {
        if (state.workspace_path.empty())
            return {};
        if (state.mode != open_mode::folder_of_workspaces || state.result == nullptr || state.classes == nullptr || state.classes->workspaces.empty())
            return state.workspace_path;
        // 대상이 속한 작업 영역, 고른 것이 없으면 사이드바에서 고른(또는 확대한) 작업 영역이다. "전체"면 묶지 않는다(2차 A2).
        const std::optional<std::u8string> key { scope_workspace_key(state) };
        if (key.has_value() == false)
            return {};
        return workspace_absolute_path(state, *key);
    }

    std::span<const luil::app_command> command_table()
    {
        static const std::vector<luil::app_command> table { []
            {
                std::vector<luil::app_command> commands {};
                for (const command_spec& spec : static_specs())
                {
                    luil::app_command command {};
                    command.id = std::u8string { spec.id };
                    command.label = std::u8string { spec.label };
                    command.shortcut = spec.shortcut;
                    command.checkable = spec.checkable;
                    if (spec.extra.key != key_code::none)
                        command.extra_shortcuts.push_back(spec.extra);
                    commands.push_back(std::move(command));
                }
                for (const dynamic_spec& spec : dynamic_specs())
                {
                    luil::app_command command {};
                    command.id = spec.id;
                    command.label = spec.label;
                    command.shortcut = spec.shortcut;
                    command.checkable = spec.kind != luil::menu_item_kind::action;
                    commands.push_back(std::move(command));
                }
                return commands;
            }()
        };
        return table;
    }

    std::u8string command_label(const app_state& state, const std::u8string_view id)
    {
        const command_status status { evaluate_command(state, id) };
        if (status.label.empty() == false)
            return status.label;
        if (const command_spec* const spec { find_static(id) }; spec != nullptr)
            return std::u8string { spec->label };
        if (const dynamic_spec* const spec { find_dynamic(id) }; spec != nullptr)
            return spec->label;
        return {};
    }

    std::optional<display_class> command_class(const std::u8string_view id) noexcept
    {
        std::u8string_view name {};
        if (id.starts_with(command_ids::check_class_prefix))
            name = id.substr(command_ids::check_class_prefix.size());
        else if (id.starts_with(command_ids::highlight_prefix))
            name = id.substr(command_ids::highlight_prefix.size());
        else
            return std::nullopt;
        const class_entry* const entry { find_class(name) };
        if (entry == nullptr)
            return std::nullopt;
        return entry->kind;
    }

    std::u8string command_shortcut_text(const std::u8string_view id)
    {
        if (const command_spec* const spec { find_static(id) }; spec != nullptr)
            return std::u8string { spec->shortcut_text };
        if (const dynamic_spec* const spec { find_dynamic(id) }; spec != nullptr && spec->shortcut.key != key_code::none)
            return spec->shortcut_text;
        return {};
    }

    std::u8string command_extra_shortcut_text(const std::u8string_view id)
    {
        if (const command_spec* const spec { find_static(id) }; spec != nullptr && spec->extra.key != key_code::none)
            return std::u8string { spec->extra_text };
        return {};
    }

    command_status evaluate_command(const app_state& state, const std::u8string_view id)
    {
        namespace ids = command_ids;
        if (state.elevation_pending)
            return off(tr(u8"menu.elevation_pending"));
        if (id == ids::restart_elevated)
        {
            if (state.is_elevated)
                return off(tr(u8"menu.already_elevated"));
            if (state.file_dialog.has_value() || (state.modal != modal_kind::none && state.modal != modal_kind::scan_errors))
                return off(tr(u8"menu.close_dialog"));
            if (state.modal == modal_kind::scan_errors && std::ranges::none_of(state.notices, &workspace_notice::access_denied))
                return off(tr(u8"menu.no_permission_errors"));
            if (state.stage == app_stage::scanning || state.judging == judgment_state::running)
                return off(tr(u8"menu.wait_for_scan"));
            return when(state.settings_save_error.empty(), tr(u8"menu.retry_settings"));
        }
        // 도움말이 떠 있으면 도움말 세 명령은 켜 둔다. 다시 고르면 대화상자를 닫지 않고 그 탭으로 옮긴다(design.md "도움말").
        if (state.modal == modal_kind::help && (id == ids::shortcuts || id == ids::judgment || id == ids::about))
            return on();
        // 모달이 떠 있으면 모달의 키만 받는다. 메뉴 막대도 꺼진다.
        if (state.modal != modal_kind::none)
            return off(tr(u8"menu.close_dialog"));

        if (std::optional<command_status> dynamic { evaluate_dynamic(state, id) }; dynamic.has_value())
            return *dynamic;

        const bool ready { has_result(state) };
        const bool scanning { state.stage == app_stage::scanning };
        const bool opened { state.workspace_path.empty() == false };

        if (id == ids::open || id == ids::cleanup_locations || id == ids::open_folder || id == ids::settings || id == ids::exit || id == ids::palette || id == ids::open_logs)
            return on();
        if (id == ids::recent)
            return when(state.settings.recents.empty() == false, tr(u8"menu.no_recent"));
        if (id == ids::recent_clear)
        {
            const bool any { std::ranges::any_of(state.settings.recents, [](const recent_workspace& item) { return item.pinned == false; }) };
            return when(any, tr(u8"menu.nothing_to_clear"));
        }
        if (id == ids::rescan)
            return when(opened && scanning == false, scanning ? tr(u8"menu.scanning") : tr(u8"menu.no_workspace"));
        if (id == ids::stop_scan)
            return when(scanning, tr(u8"menu.not_scanning"));
        if (id == ids::recycle)
        {
            if (ready == false)
                return off(tr(u8"menu.no_result"));
            if (const std::u8string_view reason { recycle_location_error(state) }; reason.empty() == false)
                return off(std::u8string { reason });
            if (state.judging != judgment_state::current)
                return off(std::u8string { judgment_delete_text(state.judging) });
            return when(state.totals.selected_count > 0, tr(u8"menu.check_before_cleanup"));
        }
        if (id == ids::reveal_root || id == ids::close_workspace)
            return when(opened, tr(u8"menu.no_workspace"));

        if (id == ids::check_selected || id == ids::check_selection || id == ids::uncheck_selection)
        {
            if (ready == false)
                return off(tr(u8"menu.no_result"));
            if (multi_selected(state))
            {
                // 여러 행이면 고른 행 모두에 같은 값을 준다. 다 체크돼 있으면(의심 행은 세지 않는다) 해제, 아니면 체크다.
                const table_selection_summary& summary { state.selection_summary };
                if (id == ids::check_selection)
                {
                    command_status status { when(summary.checkable > summary.checked, tr(u8"menu.all_checked")) };
                    status.label = tr(u8"menu.check_count", { { u8"count", format_count(summary.rows) } });
                    return status;
                }
                if (id == ids::uncheck_selection)
                {
                    command_status status { when(summary.checked > 0, tr(u8"menu.none_checked")) };
                    status.label = tr(u8"menu.uncheck_count", { { u8"count", format_count(summary.rows) } });
                    status.unchecks = true;
                    return status;
                }
                if (summary.checkable == 0)
                    return off(tr(u8"menu.selection_unavailable"));
                command_status status { on() };
                status.unchecks = summary.open == 0 && summary.checked > 0;
                if (status.unchecks)
                    status.label = tr(u8"menu.uncheck_selected");
                return status;
            }
            if (id != ids::check_selected)
                return off(tr(u8"menu.select_multiple"));
            // 표 커서가 묶음 행이면 Space는 그 묶음의 보이는 후보를 체크(모두 체크돼 있으면 해제)한다 — 묶음 체크 상자를 키보드로
            // 누르는 길이다. 묶음 체크와 같이 apply_bulk_check를 거쳐 의심 행은 새로 체크하지 않는다.
            if (const std::optional<std::u8string> group { selected_group(state) }; group.has_value())
            {
                bool any { false };
                const std::u8string query { search_query(state) };
                for (const artifact_row& row : *state.rows)
                {
                    if (row.checkable && row.workspace == *group && row_visible_in(state, row, {}, query))
                    {
                        any = true;
                        break;
                    }
                }
                if (any == false)
                    return off(tr(u8"menu.no_visible_candidates"));
                command_status status { on() };
                status.unchecks = group_check_state(state, *group) == luil::check_state::checked;
                status.label = status.unchecks ? tr(u8"menu.uncheck_workspace") : tr(u8"menu.check_workspace");
                return status;
            }
            // 산출물 안쪽을 골랐으면 품은 후보가 체크 대상이다(크기 지도 Space·Ctrl+누르기와 같다).
            const artifact_row* const row { check_target_row(state, state.selected) };
            if (row == nullptr || row->checkable == false)
                return off(tr(u8"menu.item_unavailable"));
            command_status status { on() };
            status.unchecks = state.checked.contains(row->key);
            // 개별 확인이 필요한 후보의 안쪽에서는 체크하지 않고 [보기] 알림만 띄운다. 이름도 그 동작을 말한다.
            if (row->key != state.selected && state.result != nullptr && row->node < state.result->nodes.size())
            {
                const auto& name { state.result->nodes[row->node].name };
                if (status.unchecks)
                    status.label = tr(u8"menu.uncheck_candidate", { { u8"name", name } });
                else if (row->requires_individual_check())
                    status.label = tr(u8"menu.confirm_candidate", { { u8"name", name } });
                else
                    status.label = tr(u8"menu.check_candidate", { { u8"name", name } });
            }
            else if (status.unchecks)
                status.label = tr(u8"menu.uncheck_selected");
            return status;
        }
        if (id == ids::select_all)
            return when(ready && state.row_items != nullptr && state.row_items->empty() == false, ready ? tr(u8"menu.empty_table") : tr(u8"menu.no_result"));
        if (id == ids::check_all || id == ids::invert_checks)
        {
            if (ready == false)
                return off(tr(u8"menu.no_result"));
            bool any { false };
            for_visible_checkable(state, [&any](const artifact_row&) { any = true; });
            return when(any, tr(u8"menu.no_checkable_rows"));
        }
        if (id == ids::uncheck_all)
            return when(ready && state.checked.empty() == false, tr(u8"menu.no_checks"));
        if (id == ids::check_class || id == ids::reset_checks || id == ids::highlight)
            return when(ready, tr(u8"menu.no_result"));
        if (id == ids::copy_path)
            return when(ready && (multi_selected(state) || selected_node(state) != no_node), tr(u8"menu.no_selection"));
        if (id == ids::reveal)
        {
            if (ready && multi_selected(state))
                return off(tr(u8"menu.single_only"));
            return when(ready && selected_node(state) != no_node, tr(u8"menu.no_selection"));
        }
        if (id == ids::find)
        {
            if (state.delete_result.has_value())
                return off(tr(u8"menu.close_results"));
            return when(ready, tr(u8"menu.no_result"));
        }

        if (id == ids::zoom)
        {
            const std::optional<std::u8string> target { ready ? zoom_target(state) : std::nullopt };
            return when(target.has_value() && *target != state.zoom, tr(u8"menu.already_here"));
        }
        // 스캔 중에는 탐색 막대가 자리만 지킨다. 꺼진 까닭은 기록이 아니라 스캔이다(StatesV2 탐색 막대의 툴팁).
        if (scanning && (id == ids::back || id == ids::forward || id == ids::up || id == ids::home))
            return off(tr(u8"menu.scanning"));
        if (id == ids::back)
            return when(ready && state.zoom_back.empty() == false, tr(u8"menu.no_back"));
        if (id == ids::forward)
            return when(ready && state.zoom_forward.empty() == false, tr(u8"menu.no_forward"));
        if (id == ids::up || id == ids::home)
            return when(ready && state.zoom.empty() == false, tr(u8"menu.workspace_root"));
        if (id == ids::candidate_tree)
            return on(state.settings.candidate_tree);
        if (id == ids::hide_protected)
            return on(state.settings.hide_protected_rows);
        if (id == ids::basis || id == ids::theme || id == ids::builtin)
            return on();
        if (id == ids::panel)
        {
            // 시작 화면에는 오른쪽 패널이 없다. 꺼진 단추가 눌린 모양으로 서면 "켜져 있다"로 읽히므로 체크도 내린다.
            command_status status { when(state.stage != app_stage::welcome, tr(u8"menu.open_first")) };
            status.checked = status.enabled && right_panel_visible(state);
            return status;
        }
        if (id == ids::sidebar)
        {
            command_status status { when(state.mode == open_mode::folder_of_workspaces && state.stage != app_stage::welcome, tr(u8"menu.folder_only")) };
            status.checked = status.enabled && state.settings.sidebar_visible;
            return status;
        }

        if (id == ids::mark_artifact || id == ids::mark_same_name || id == ids::mark_exclusion)
        {
            const quick_rule_availability availability { assess_quick_rules(state) };
            bool possible { false };
            std::u8string reason {};
            if (id == ids::mark_artifact)
            {
                possible = availability.mark_artifact;
                reason = availability.mark_artifact_reason;
            }
            else if (id == ids::mark_same_name)
            {
                possible = availability.mark_same_name;
                reason = availability.mark_same_name_reason;
            }
            else
            {
                possible = availability.mark_exclusion;
                reason = availability.mark_exclusion_reason;
            }
            // 켜짐과 꺼진 이유는 assess_quick_rules 하나가 정한다(메뉴 막대·우클릭·상세 카드·단축키가 같은 답을 본다).
            return possible ? on() : off(std::move(reason));
        }
        // 규칙·예외 관리는 작업 영역 없이도, 스캔 중에도 연다(design.md 빈 상태·스캔 중). 미리 보기만 결과를 기다린다.
        if (id == ids::add_rule || id == ids::manage_rules || id == ids::builtin_manage)
            return on();
        if (id == ids::add_exclusion)
        {
            // 폴더를 먼저 고르고 연 곳의 작업 영역 루트 기준 상대 경로로 만든다. 연 곳이 없으면 기준이 없다.
            if (opened == false)
                return off(tr(u8"menu.exclusion_required_workspace"));
            // 폴더 열기는 찾은 작업 영역이 있어야 어느 루트 기준인지 안다(스캔이 끝나야 찾는다).
            if (add_exclusion_available(state) == false)
                return off(tr(u8"menu.exclusion_wait"));
            return on();
        }
        if (id == ids::shortcuts || id == ids::judgment || id == ids::about)
            return on();
        if (id == ids::builtin_note || id == ids::ask_ai)
            return off();
        return off();
    }

    luil::app_command command_for(const app_state& state, const std::u8string_view id)
    {
        luil::app_command command {};
        for (const luil::app_command& item : command_table())
        {
            if (item.id == id)
            {
                command = item;
                break;
            }
        }
        const command_status status { evaluate_command(state, id) };
        command.id = std::u8string { id };
        command.label = command_label(state, id);
        command.enabled = status.enabled;
        command.checked = status.checked;
        return command;
    }

    std::vector<luil::menu_bar_item_config> menu_bar_items(const app_state& state)
    {
        const bool enabled { state.modal == modal_kind::none };
        return {
            { .key = std::u8string { menu_file }, .label = tr(u8"menu.file"), .access_key = U'F', .enabled = enabled }
            , { .key = std::u8string { menu_edit }, .label = tr(u8"menu.edit"), .access_key = U'E', .enabled = enabled }
            , { .key = std::u8string { menu_view }, .label = tr(u8"menu.view"), .access_key = U'V', .enabled = enabled }
            , { .key = std::u8string { menu_rules }, .label = tr(u8"menu.rules"), .access_key = U'R', .enabled = enabled }
            , { .key = std::u8string { menu_help }, .label = tr(u8"menu.help"), .access_key = U'H', .enabled = enabled }
        };
    }

    std::vector<luil::menu_item_config> menu_items(const app_state& state, const std::u8string_view menu)
    {
        namespace ids = command_ids;
        std::vector<luil::menu_item_config> items {};
        if (menu == menu_file)
        {
            items.push_back(make_item(state, ids::open));
            items.push_back(make_item(state, ids::cleanup_locations));
            items.push_back(make_item(state, ids::open_folder));
            items.push_back(make_submenu(state, ids::recent, recent_children(state)));
            items.push_back(make_item(state, ids::rescan, true));
            items.push_back(make_item(state, ids::stop_scan));
            items.push_back(make_item(state, ids::recycle, true));
            items.push_back(make_item(state, ids::reveal_root, true));
            items.push_back(make_item(state, ids::close_workspace));
            items.push_back(make_item(state, ids::settings, true));
            if (state.is_elevated == false)
                items.push_back(make_item(state, ids::restart_elevated));
            items.push_back(make_item(state, ids::exit, true));
        }
        else if (menu == menu_edit)
        {
            items.push_back(make_item(state, ids::check_selected));
            items.push_back(make_item(state, ids::select_all, true));
            items.push_back(make_item(state, ids::check_all));
            items.push_back(make_item(state, ids::uncheck_all));
            items.push_back(make_item(state, ids::invert_checks));
            items.push_back(make_submenu(state, ids::check_class, dynamic_children(state, ids::check_class)));
            items.push_back(make_item(state, ids::reset_checks));
            items.push_back(make_item(state, ids::copy_path, true));
            items.push_back(make_item(state, ids::reveal));
            items.push_back(make_item(state, ids::find, true));
        }
        else if (menu == menu_view)
        {
            items.push_back(make_item(state, ids::zoom));
            items.push_back(make_item(state, ids::back));
            items.push_back(make_item(state, ids::forward));
            items.push_back(make_item(state, ids::up));
            items.push_back(make_item(state, ids::home));
            items.push_back(make_submenu(state, ids::highlight, dynamic_children(state, ids::highlight), true));
            items.push_back(make_item(state, ids::hide_protected));
            items.push_back(make_item(state, ids::candidate_tree));
            items.push_back(make_submenu(state, ids::basis, dynamic_children(state, ids::basis), true));
            items.push_back(make_submenu(state, ids::theme, dynamic_children(state, ids::theme)));
            items.push_back(make_item(state, ids::panel, true));
            items.push_back(make_item(state, ids::sidebar));
        }
        else if (menu == menu_rules)
        {
            items.push_back(make_item(state, ids::add_rule));
            items.push_back(make_item(state, ids::add_exclusion));
            items.push_back(make_item(state, ids::mark_artifact, true));
            items.push_back(make_item(state, ids::mark_same_name));
            items.push_back(make_item(state, ids::mark_exclusion));
            items.push_back(make_item(state, ids::manage_rules, true));
            std::vector<luil::menu_item_config> builtin { dynamic_children(state, ids::builtin) };
            builtin.push_back(make_item(state, ids::builtin_manage, true));
            builtin.push_back(make_item(state, ids::builtin_note, true));
            items.push_back(make_submenu(state, ids::builtin, std::move(builtin)));
        }
        else if (menu == menu_help)
        {
            items.push_back(make_item(state, ids::shortcuts));
            items.push_back(make_item(state, ids::palette));
            items.push_back(make_item(state, ids::judgment));
            items.push_back(make_item(state, ids::open_logs, true));
            items.push_back(make_item(state, ids::about, true));
        }
        return items;
    }

    std::vector<luil::app_command> palette_commands(const app_state& state)
    {
        namespace ids = command_ids;
        std::vector<luil::app_command> commands {};
        for (const command_spec& spec : static_specs())
        {
            // 하위 메뉴를 담는 항목과 꺼진 안내 줄은 실행할 것이 없다.
            if (state.is_elevated && spec.id == ids::restart_elevated)
                continue;
            if (spec.id == ids::recent || spec.id == ids::check_class || spec.id == ids::highlight || spec.id == ids::basis
                || spec.id == ids::theme || spec.id == ids::builtin || spec.id == ids::builtin_note || spec.id == ids::ask_ai
                || spec.id == ids::check_selection || spec.id == ids::uncheck_selection)
                continue;
            luil::app_command command { command_for(state, spec.id) };
            // 하위 메뉴 안의 고정 항목도 부모를 붙인다. "목록 지우기"만으로는 무엇의 목록인지 모른다.
            if (spec.id == ids::recent_clear)
                command.label = command_label(state, ids::recent) + u8" ▸ " + command.label;
            else if (spec.id == ids::builtin_manage)
                command.label = command_label(state, ids::builtin) + u8" ▸ " + command.label;
            commands.push_back(std::move(command));
        }
        for (const dynamic_spec& spec : dynamic_specs())
        {
            luil::app_command command { command_for(state, spec.id) };
            command.label = command_label(state, spec.parent) + u8" ▸ " + command.label;
            commands.push_back(std::move(command));
        }
        return commands;
    }

    std::vector<luil::menu_item_config> node_menu_items(const app_state& state)
    {
        namespace ids = command_ids;
        // 우클릭 메뉴는 접근 키를 받지 않는다(컨텍스트 메뉴의 글자는 검색 칸의 것이다). 라벨은 보드의 짧은 글이다.
        const auto item = [&state](const std::u8string_view id, std::u8string_view label, const bool separator)
        {
            luil::menu_item_config config { make_item(state, id, separator) };
            config.access_key = 0;
            if (label.empty() == false)
                config.label = std::u8string { label };
            return config;
        };
        const auto short_label = [&state](const std::u8string_view id)
        {
            return command_surface_label(state, id, command_surface::node_menu);
        };
        std::vector<luil::menu_item_config> items {};
        if (multi_selected(state))
        {
            // 여러 행 메뉴다: 고른 행 모두에 대해 하는 명령만 둔다(시안 Menus "표에서 여러 행을 골랐을 때").
            items.push_back(item(ids::check_selection, {}, false));
            items.push_back(item(ids::uncheck_selection, {}, false));
            items.back().shortcut_text.clear();
            items.push_back(item(ids::copy_path, tr(u8"menu.copy_count", { { u8"count", format_count(state.selection_summary.rows) } }), true));
            return items;
        }
        items.push_back(item(ids::reveal, {}, false));
        items.push_back(item(ids::copy_path, {}, false));
        items.push_back(item(ids::zoom, short_label(ids::zoom), true));
        items.push_back(item(ids::check_selected, short_label(ids::check_selected), false));
        items.push_back(item(ids::mark_exclusion, short_label(ids::mark_exclusion), true));
        items.push_back(item(ids::mark_artifact, short_label(ids::mark_artifact), false));
        items.push_back(item(ids::mark_same_name, {}, false));
        items.push_back(item(ids::ask_ai, {}, true));
        // 단축키 글은 그대로 보이되 아이콘은 보드처럼 달린 것만 남긴다.
        items[4].icon = luil::codicons::icon_shield;
        items[5].icon = luil::codicons::icon_add;
        return items;
    }

    std::vector<luil::menu_item_config> filter_menu_items(const app_state& state)
    {
        namespace ids = command_ids;
        // 분류 강조 하위 메뉴와 같은 항목·같은 명령이다. 단추에서 연 메뉴라 접근 키는 두지 않는다(우클릭 메뉴와 같다).
        std::vector<luil::menu_item_config> items { dynamic_children(state, ids::highlight) };
        items.push_back(make_item(state, ids::hide_protected, true));
        for (luil::menu_item_config& item : items)
            item.access_key = 0;
        return items;
    }

    bool multi_selected(const app_state& state) noexcept
    {
        return state.selection_summary.rows >= 2;
    }

    std::u8string command_surface_label(const app_state& state, const std::u8string_view id, const command_surface surface)
    {
        namespace ids = command_ids;
        if (id == ids::zoom)
            return tr(u8"menu.zoom_here");
        if (id == ids::check_selected)
            return evaluate_command(state, ids::check_selected).unchecks ? tr(u8"menu.uncheck") : tr(u8"menu.check");
        if (id == ids::mark_exclusion)
            return tr(u8"menu.exclude");
        if (id == ids::mark_artifact)
            return surface == command_surface::node_menu ? tr(u8"menu.mark_folder") : tr(u8"menu.mark");
        return command_label(state, id);
    }

    std::u8string command_card_tooltip(const app_state& state, const std::u8string_view id)
    {
        namespace ids = command_ids;
        const command_status status { evaluate_command(state, id) };
        if (status.enabled == false && status.reason.empty() == false)
            return status.reason;
        std::u8string text {};
        if (id == ids::mark_exclusion)
            text = tr(u8"menu.protect_hint");
        else if (id == ids::zoom)
            text = tr(u8"menu.zoom_hint");
        else if (id == ids::mark_artifact)
        {
            const target_facts facts { facts_of(state) };
            if (facts.own != nullptr && user_rule_overrides_builtin(facts.own->rule_id))
                text = tr(u8"menu.mark_override_hint", { { u8"rule", facts.own->rule_id } });
            else
                text = tr(u8"menu.mark_hint");
        }
        else
            return command_tooltip_text(state, id);
        const std::u8string shortcut { command_shortcut_text(id) };
        return shortcut.empty() ? text : text + u8" (" + shortcut + u8")";
    }

    std::u8string command_tooltip_text(const app_state& state, const std::u8string_view id)
    {
        const command_status status { evaluate_command(state, id) };
        if (status.enabled == false && status.reason.empty() == false)
            return status.reason;
        const std::u8string label { command_label(state, id) };
        const std::u8string shortcut { command_shortcut_text(id) };
        return shortcut.empty() ? label : label + u8" (" + shortcut + u8")";
    }
}
