#include "test_support.h"
#include "classifier_test_tree.h"

#include "domain/classifier.h"
#include "domain/size_format.h"
#include "infrastructure/win32/settings_store.h"
#include "presentation/app_state.h"
#include "presentation/cleaner_driver.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/quick_rule.h"
#include "presentation/rules_preview_controller.h"
#include "presentation/views/artifact_table.h"
#include "presentation/views/quick_rule_dialog.h"
#include "presentation/workspace_view_model.h"

#include "luil/ui/ui_interaction.h"
#include "luil/ui/ui_tree.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <process.h>
#include <set>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

// 빠른 지정(QuickRule)의 test다: 명령의 켜짐, 대상에서 채운 패턴과 범위, 미리 보기 줄, 저장 뒤 다시 판정과 알림, 되돌리기,
// "자세히 편집…"으로 넘기기, 대화상자 frame과 키.
namespace wsc {
    namespace {
        class quick_scratch
        {
        public:
            explicit quick_scratch(const std::wstring_view name)
            {
                static int counter { 0 };
                path_ = std::filesystem::temp_directory_path()
                    / (std::wstring { name } + L"-" + std::to_wstring(_getpid()) + L"-" + std::to_wstring(++counter));
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
                std::filesystem::create_directories(path_, error);
            }

            quick_scratch(const quick_scratch&) = delete;
            quick_scratch& operator=(const quick_scratch&) = delete;

            ~quick_scratch()
            {
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
            }

            [[nodiscard]] const std::filesystem::path& path() const noexcept
            {
                return path_;
            }

        private:
            std::filesystem::path path_ {};
        };

        void put_file(const std::filesystem::path& path, const std::string_view text)
        {
            std::error_code error {};
            std::filesystem::create_directories(path.parent_path(), error);
            std::ofstream stream { path, std::ios::binary };
            stream << text;
        }

        // 작은 작업 영역이다. gen-out은 어떤 규칙도 잡지 않는다. out\gen은 CM-06 짐작, .vs는 VS-03 후보다.
        // tools\gen-out은 같은 이름의 두 번째 폴더다(같은 이름 모두의 개수).
        void make_workspace(const std::filesystem::path& workspace)
        {
            put_file(workspace / L".vs" / L"Browse.VC.db", std::string(9000, 'v'));
            put_file(workspace / L"out" / L"gen" / L"app.bin", std::string(6000, 'a'));
            put_file(workspace / L"gen-out" / L"data.bin", std::string(5000, 'd'));
            put_file(workspace / L"tools" / L"gen-out" / L"more.bin", std::string(4000, 'm'));
            put_file(workspace / L"src" / L"main.cpp", "int main() {}");
        }

        [[nodiscard]] bool settle(cleaner_driver& driver, const std::function<bool(const app_state&)>& done)
        {
            for (int round { 0 }; round < 1000; ++round)
            {
                driver.handle(luil::app_message { relay_drain_intent {} });
                driver.tick(std::chrono::steady_clock::now() + std::chrono::seconds { 1 });
                if (done(driver.state()))
                    return true;
                std::this_thread::sleep_for(std::chrono::milliseconds { 10 });
            }
            return false;
        }

        [[nodiscard]] const verdict* verdict_at(const app_state& state, const std::u8string_view key)
        {
            if (state.result == nullptr || state.classes == nullptr)
                return nullptr;
            const node_index node { find_node_by_relative_path(*state.result, key) };
            if (node == no_node || node >= state.classes->node_verdicts.size() || state.classes->node_verdicts[node] < 0)
                return nullptr;
            const verdict& value { state.classes->verdicts[static_cast<std::size_t>(state.classes->node_verdicts[node])] };
            return value.node == node ? &value : nullptr;
        }

        [[nodiscard]] bool quick_preview_ready(const app_state& state)
        {
            return state.quick.has_value()
                && state.quick->preview != nullptr
                && state.quick->preview_revision == state.quick->revision
                ;
        }

        void type_into(cleaner_driver& driver, const luil::text_input_target target, const std::u8string_view text)
        {
            luil::text_edit_request select_all {};
            select_all.target = target;
            select_all.command = luil::text::text_edit_command::select_all;
            driver.handle(luil::app_message { text_edit_intent { select_all } });
            luil::text_edit_request insert {};
            insert.target = target;
            insert.command = luil::text::text_edit_command::insert;
            insert.text = std::u8string { text };
            driver.handle(luil::app_message { text_edit_intent { insert } });
        }

        [[nodiscard]] const app_toast* toast_with(const app_state& state, const toast_action action)
        {
            const auto found { std::ranges::find_if(state.toasts, [action](const app_toast& toast) { return toast.action == action; }) };
            return found == state.toasts.end() ? nullptr : &*found;
        }

        // 작업 영역을 열고 스캔이 끝날 때까지 기다린다. 실패하면 false다.
        [[nodiscard]] bool open_and_wait(cleaner_driver& driver, const std::filesystem::path& workspace)
        {
            driver.handle(luil::app_message { open_workspace_intent { to_utf8(workspace.native()) } });
            return settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; });
        }

        // 선택 묶음 group의 value 칸이다. 칸 id는 값만 들어 다른 묶음의 같은 값과 겹치므로 묶음의 자식에서 찾는다.
        [[nodiscard]] const luil::ui_element* choice_cell(const luil::ui_frame& frame, const std::u8string_view group, const std::u8string_view value)
        {
            const luil::ui_element* const owner { frame.tree->find(luil::ui_element_id { luil::ui_element_kind::choice_group, std::u8string { group } }) };
            if (owner == nullptr)
                return nullptr;
            for (const std::unique_ptr<luil::ui_element>& cell : owner->children())
            {
                if (cell->id().kind == luil::ui_element_kind::choice && cell->id().owner == value)
                    return cell.get();
            }
            return nullptr;
        }

        // 선택 묶음 칸 위의 포인터다. 칸 가운데의 hit가 그 칸인지 먼저 보고, 켜진 칸은 손 모양·꺼진 칸은 화살표인지 본다.
        //  - luil은 칸을 지을 때 손 모양을 건다. 묶음의 set_enabled는 배치에서 칸까지 끄지만 커서는 바꾸지 않아, 앱이 화살표로 두지 않으면 꺼진 묶음의 칸이 손 모양이다.
        void check_cell_pointer(const luil::ui_frame& frame, const std::u8string_view group, const std::u8string_view value, const bool enabled)
        {
            const luil::ui_element* const cell { choice_cell(frame, group, value) };
            WSC_CHECK(cell != nullptr);
            if (cell == nullptr)
                return;
            const luil::rect_f box { cell->bounds() };
            const float x { box.x + box.width / 2.0f };
            const float y { box.y + box.height / 2.0f };
            WSC_CHECK(frame.tree->hit_test(x, y) == cell);
            WSC_CHECK(frame.tree->cursor_at(x, y, {}) == (enabled ? luil::ui_cursor::hand : luil::ui_cursor::arrow));
            WSC_CHECK(cell->enabled() == enabled);
        }
    }

    WSC_TEST("quick rule: the dialog fills the pattern and scope from the selected folder and counts both options")
    {
        const quick_scratch folder { L"wsc-quick-fill" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const std::u8string root { driver.state().workspace_path };

        // 고른 것이 없으면(루트) 켜지지 않고, 눌러도 대화상자가 뜨지 않는다.
        driver.handle(luil::app_message { select_node_intent { u8"" } });
        WSC_CHECK(evaluate_command(driver.state(), command_ids::mark_artifact).enabled == false);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_artifact } } });
        WSC_CHECK(driver.state().modal == modal_kind::none);

        // tools\gen-out: 이 폴더만 = 상대 경로 + 이 작업 영역, 같은 이름 모두 = 폴더 이름 2곳.
        driver.handle(luil::app_message { select_node_intent { u8"tools\\gen-out" } });
        WSC_CHECK(evaluate_command(driver.state(), command_ids::mark_artifact).enabled);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_artifact }, true } });
        WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
        WSC_CHECK(driver.state().quick.has_value());
        if (driver.state().quick.has_value() == false)
        {
            driver.stop_workers();
            return;
        }
        // 선택지의 "N곳"은 logic thread에서 세지 않는다. 열린 직후에는 "세는 중…"이고 미리 보기 작업 스레드가 센다.
        WSC_CHECK(driver.state().quick->counts_ready == false);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const count { frame->tree->find({ kind_label, u8"quick-same-count" }) };
            WSC_CHECK(count != nullptr && count->accessibility().name == u8"폴더 이름 · 세는 중…");
        }
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.quick.has_value() && state.quick->counts_ready; }));
        {
            const quick_rule_state& quick { *driver.state().quick };
            WSC_CHECK(quick.kind == quick_rule_kind::artifact);
            WSC_CHECK(quick.choice == quick_rule_choice::this_folder);
            WSC_CHECK(quick.relative == u8"tools\\gen-out");
            WSC_CHECK(quick.leaf == u8"gen-out");
            WSC_CHECK(same_path(to_wide(quick.workspace), to_wide(root)));
            WSC_CHECK(quick.this_workspace);
            WSC_CHECK_EQ(std::size_t { 1 }, quick.this_count);
            WSC_CHECK_EQ(std::size_t { 2 }, quick.same_count);
            WSC_CHECK(quick.item_id == u8"US-1");
            WSC_CHECK(quick.grade == confidence::high && quick.cost == regen_cost::r1_rebuild && quick.default_checked);
            WSC_CHECK(quick.facts.find(u8"지금 판정 없음(기타)") != std::u8string::npos);
            const user_artifact_rule rule { quick_rule_condition(quick) };
            WSC_CHECK(rule.kind == user_match_kind::relative_path && rule.pattern == u8"tools\\gen-out" && same_path(to_wide(rule.workspace), to_wide(root)));
        }
        // 대화상자가 떠 있으면 다른 명령은 꺼진다.
        WSC_CHECK(evaluate_command(driver.state(), command_ids::mark_exclusion).enabled == false);

        // 같은 이름 모두로 바꾸면 범위가 모든 작업 영역으로 따라간다(손대기 전까지).
        driver.handle(luil::app_message { quick_rule_choice_intent { quick_rule_choice::same_name } });
        WSC_CHECK(driver.state().quick->this_workspace == false);
        WSC_CHECK(quick_rule_pattern(*driver.state().quick) == u8"gen-out");
        WSC_CHECK(quick_rule_match_kind(*driver.state().quick) == user_match_kind::folder_name);
        WSC_CHECK(settle(driver, quick_preview_ready));
        if (quick_preview_ready(driver.state()))
        {
            const quick_rule_preview_line line { quick_rule_preview_text(*driver.state().quick) };
            WSC_CHECK(line.headline.starts_with(u8"맞는 폴더 2개 · "));
            WSC_CHECK(line.detail == u8"새 후보 2곳");
            WSC_CHECK(line.warning == false);
        }

        // 범위를 한 번 고르면 선택지를 바꿔도 그대로다.
        driver.handle(luil::app_message { quick_rule_scope_intent { true } });
        driver.handle(luil::app_message { quick_rule_choice_intent { quick_rule_choice::this_folder } });
        driver.handle(luil::app_message { quick_rule_choice_intent { quick_rule_choice::same_name } });
        WSC_CHECK(driver.state().quick->this_workspace);

        // 직접 입력은 직전 선택지(같은 이름 모두)의 종류·패턴으로 채우고 그 칸에 선다. 잘못된 패턴은 만들기를 막는다.
        driver.handle(luil::app_message { quick_rule_choice_intent { quick_rule_choice::custom } });
        WSC_CHECK(driver.state().quick->custom_kind == user_match_kind::folder_name);
        WSC_CHECK(driver.state().quick->pattern.text == u8"gen-out");
        WSC_CHECK(driver.state().focus_target == u8"quick-pattern");
        type_into(driver, target_quick_pattern, u8"tools\\gen-out");
        WSC_CHECK(quick_rule_error(*driver.state().quick).empty() == false);
        WSC_CHECK(quick_rule_preview_text(*driver.state().quick).warning);
        driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::save } });
        WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
        WSC_CHECK(driver.state().settings.user_rules.rules.empty());
        // 맞출 것을 상대 경로로 바꾸면 같은 패턴이 맞다.
        driver.handle(luil::app_message { quick_rule_kind_open_intent { true } });
        WSC_CHECK(driver.state().quick->kind_open);
        driver.handle(luil::app_message { quick_rule_kind_intent { user_match_kind::relative_path } });
        WSC_CHECK(driver.state().quick->kind_open == false);
        WSC_CHECK(quick_rule_error(*driver.state().quick).empty());

        // 등급은 확실·후보·검토만 받는다.
        driver.handle(luil::app_message { quick_rule_grade_intent { confidence::protected_ } });
        WSC_CHECK(driver.state().quick->grade == confidence::high);
        driver.handle(luil::app_message { quick_rule_grade_intent { confidence::medium } });
        WSC_CHECK(driver.state().quick->grade == confidence::medium);

        // 취소는 아무것도 남기지 않는다.
        driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::cancel } });
        WSC_CHECK(driver.state().modal == modal_kind::none);
        WSC_CHECK(driver.state().quick.has_value() == false);
        WSC_CHECK(driver.state().settings.user_rules.rules.empty());
        WSC_CHECK(load_settings(options.settings_path).settings.user_rules.rules.empty());
        driver.stop_workers();
    }

    WSC_TEST("quick rule: making a condition reclassifies, names the new places in the toast, and undo restores")
    {
        const quick_scratch folder { L"wsc-quick-save" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const std::shared_ptr<const scan_result> scanned { driver.state().result };
        // 같은 이름 모두 정리 후보로…: gen-out 두 곳을 모두 잡는다.
        driver.handle(luil::app_message { select_node_intent { u8"gen-out" } });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_same_name } } });
        WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
        WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->choice == quick_rule_choice::same_name);
        WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->this_workspace == false);
        type_into(driver, target_quick_name, u8"생성 출력");

        const std::shared_ptr<const classification> before { driver.state().classes };
        driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::save } });
        WSC_CHECK(driver.state().modal == modal_kind::none);
        WSC_CHECK(driver.state().quick.has_value() == false);
        WSC_CHECK(driver.state().settings.user_rules.rules.size() == 1);
        const saved_settings stored { load_settings(options.settings_path).settings };
        WSC_CHECK(stored.user_rules.rules.size() == 1);
        if (stored.user_rules.rules.size() == 1)
        {
            const user_artifact_rule& rule { stored.user_rules.rules.front() };
            WSC_CHECK(rule.id == u8"US-1" && rule.name == u8"생성 출력");
            WSC_CHECK(rule.kind == user_match_kind::folder_name && rule.pattern == u8"gen-out");
            WSC_CHECK(rule.workspace.empty());
            WSC_CHECK(rule.default_checked && rule.category == artifact_category::intermediate);
        }
        WSC_CHECK(settle(driver, [&before](const app_state& state) { return state.classes != before && state.stage == app_stage::main; }));
        WSC_CHECK(driver.state().result == scanned);
        const verdict* const caught { verdict_at(driver.state(), u8"gen-out") };
        WSC_CHECK(caught != nullptr && caught->rule_id == u8"US-1");
        WSC_CHECK(verdict_at(driver.state(), u8"tools\\gen-out") != nullptr);
        // 처음부터 체크해 둔다를 켰으니 새 후보는 체크된다.
        WSC_CHECK(driver.state().checked.contains(u8"gen-out"));
        const app_toast* const made { toast_with(driver.state(), toast_action::undo_rules_save) };
        WSC_CHECK(made != nullptr);
        WSC_CHECK(made != nullptr && made->text == u8"조건 US-1을 만들었습니다 — 2곳이 새로 잡혔습니다");
        WSC_CHECK(made != nullptr && made->action_label == u8"되돌리기");
        // 다시 판정만 했으니 "스캔을 마쳤습니다"는 뜨지 않는다.
        WSC_CHECK(std::ranges::none_of(driver.state().toasts, [](const app_toast& toast) { return toast.text.starts_with(u8"스캔을 마쳤습니다"); }));

        // 되돌리면 조건과 파일, 판정이 저장 전으로 돌아간다.
        const std::shared_ptr<const classification> after { driver.state().classes };
        driver.handle(luil::app_message { toast_action_intent { made == nullptr ? 0 : made->id } });
        WSC_CHECK(settle(driver, [&after](const app_state& state) { return state.classes != after && state.stage == app_stage::main; }));
        WSC_CHECK(driver.state().settings.user_rules.rules.empty());
        WSC_CHECK(load_settings(options.settings_path).settings.user_rules.rules.empty());
        WSC_CHECK(verdict_at(driver.state(), u8"gen-out") == nullptr);
        WSC_CHECK(driver.state().checked.contains(u8"gen-out") == false);
        WSC_CHECK(std::ranges::any_of(driver.state().toasts, [](const app_toast& toast) { return toast.text == u8"조건 US-1을 만들기 전으로 되돌렸습니다"; }));

        // 연달아 두 번 지정하면 앞 알림의 [되돌리기]를 거둔다. 앞 사본으로 되돌리면 뒤 지정까지 말없이 지워진다.
        driver.handle(luil::app_message { select_node_intent { u8"gen-out" } });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_artifact } } });
        driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::save } });
        const std::uint64_t first_toast { driver.state().rule_undos.empty() ? 0 : driver.state().rule_undos.back().toast };
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && verdict_at(state, u8"gen-out") != nullptr; }));
        driver.handle(luil::app_message { select_node_intent { u8".vs" } });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_exclusion } } });
        driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::save } });
        WSC_CHECK(driver.state().rule_undos.size() == 1);
        const auto first { std::ranges::find_if(driver.state().toasts, [first_toast](const app_toast& toast) { return toast.id == first_toast; }) };
        WSC_CHECK(first != driver.state().toasts.end() && first->action == toast_action::none && first->action_label.empty());
        WSC_CHECK(first != driver.state().toasts.end() && first->text.starts_with(u8"조건 US-1을 만들었습니다"));
        driver.stop_workers();
    }

    WSC_TEST("quick rule: marking an exclusion protects the folder, drops its check, and undo brings both back")
    {
        const quick_scratch folder { L"wsc-quick-exclusion" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const std::u8string root { driver.state().workspace_path };
        // .vs(VS-03)는 처음부터 체크된 후보다.
        WSC_CHECK(driver.state().checked.contains(u8".vs"));
        driver.handle(luil::app_message { select_node_intent { u8".vs" } });
        WSC_CHECK(evaluate_command(driver.state(), command_ids::mark_exclusion).enabled);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_exclusion }, true } });
        WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
        if (driver.state().quick.has_value() == false)
        {
            driver.stop_workers();
            return;
        }
        {
            const quick_rule_state& quick { *driver.state().quick };
            WSC_CHECK(quick.kind == quick_rule_kind::exclusion);
            WSC_CHECK(quick.target_state == quick_rule_target_state::candidate);
            WSC_CHECK(quick.verdict_rule == u8"VS-03");
            WSC_CHECK(quick.checked);
            WSC_CHECK(quick.item_id == u8"EX-1");
            const std::optional<quick_rule_notice> notice { quick_rule_notice_of(quick) };
            WSC_CHECK(notice.has_value() && notice->title == u8"이 항목은 더 이상 지울 후보로 나오지 않습니다");
            WSC_CHECK(notice.has_value() && notice->body.starts_with(u8"체크도 풀립니다. "));
        }
        // 예외는 열 때 메모 칸에 선다.
        WSC_CHECK(driver.state().focus_target == u8"quick-note");
        // 예외 쪽에는 직접 입력이 없다.
        driver.handle(luil::app_message { quick_rule_choice_intent { quick_rule_choice::custom } });
        WSC_CHECK(driver.state().quick->choice == quick_rule_choice::this_folder);
        type_into(driver, target_quick_note, u8"IDE 색인을 지키기");
        WSC_CHECK(settle(driver, quick_preview_ready));
        if (quick_preview_ready(driver.state()))
        {
            const quick_rule_preview_line line { quick_rule_preview_text(*driver.state().quick) };
            WSC_CHECK(line.headline.starts_with(u8"보호하는 폴더 1개 · "));
            WSC_CHECK(line.detail == u8"후보 1개가 목록에서 빠집니다");
        }

        const std::shared_ptr<const classification> before { driver.state().classes };
        driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::save } });
        WSC_CHECK(driver.state().modal == modal_kind::none);
        const saved_settings stored { load_settings(options.settings_path).settings };
        WSC_CHECK(stored.user_rules.exclusions.size() == 1);
        if (stored.user_rules.exclusions.size() == 1)
        {
            const user_exclusion& item { stored.user_rules.exclusions.front() };
            WSC_CHECK(item.id == u8"EX-1" && item.kind == user_match_kind::relative_path && item.pattern == u8".vs");
            WSC_CHECK(same_path(to_wide(item.workspace), to_wide(root)));
            WSC_CHECK(item.note == u8"IDE 색인을 지키기");
        }
        const app_toast* const made { toast_with(driver.state(), toast_action::undo_rules_save) };
        WSC_CHECK(made != nullptr && made->text == u8"예외로 지정했습니다 — .vs");
        WSC_CHECK(settle(driver, [&before](const app_state& state) { return state.classes != before && state.stage == app_stage::main; }));
        const verdict* const guarded { verdict_at(driver.state(), u8".vs") };
        WSC_CHECK(guarded != nullptr && guarded->grade == confidence::protected_ && guarded->rule_id == u8"EX-1");
        WSC_CHECK(driver.state().checked.contains(u8".vs") == false);
        // 이미 보호하는 폴더라 다시 지정할 수 없다. 꺼진 이유가 그 예외를 말한다.
        WSC_CHECK(evaluate_command(driver.state(), command_ids::mark_exclusion).enabled == false);
        WSC_CHECK(evaluate_command(driver.state(), command_ids::mark_exclusion).reason == u8"이미 보호하는 폴더입니다 — EX-1");

        const app_toast* const again { toast_with(driver.state(), toast_action::undo_rules_save) };
        const std::shared_ptr<const classification> after { driver.state().classes };
        driver.handle(luil::app_message { toast_action_intent { again == nullptr ? 0 : again->id } });
        WSC_CHECK(settle(driver, [&after](const app_state& state) { return state.classes != after && state.stage == app_stage::main; }));
        WSC_CHECK(driver.state().settings.user_rules.exclusions.empty());
        WSC_CHECK(verdict_at(driver.state(), u8".vs") != nullptr && verdict_at(driver.state(), u8".vs")->rule_id == u8"VS-03");
        WSC_CHECK(driver.state().checked.contains(u8".vs"));
        WSC_CHECK(std::ranges::any_of(driver.state().toasts, [](const app_toast& toast) { return toast.text == u8"예외 지정을 되돌렸습니다 — .vs"; }));
        driver.stop_workers();
    }

    WSC_TEST("quick rule: details hands the current values to the rules dialog without saving")
    {
        const quick_scratch folder { L"wsc-quick-details" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        // CM-06 짐작(out\gen)도 정리 후보로 지정할 수 있다. 정리 조건이 짐작을 이긴다.
        driver.handle(luil::app_message { select_node_intent { u8"out\\gen" } });
        WSC_CHECK(evaluate_command(driver.state(), command_ids::mark_artifact).enabled);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_artifact } } });
        WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->facts.find(u8"CM-06 짐작") != std::u8string::npos);
        driver.handle(luil::app_message { quick_rule_cost_intent { regen_cost::r2_redownload } });
        driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::details } });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        WSC_CHECK(driver.state().quick.has_value() == false);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::conditions);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->selected_rule == u8"US-1");
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->pattern.text == u8"out\\gen");
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->draft.rules.size() == 1 && driver.state().rules->draft.rules.front().cost == regen_cost::r2_redownload);
        WSC_CHECK(driver.state().settings.user_rules.rules.empty());
        WSC_CHECK(load_settings(options.settings_path).settings.user_rules.rules.empty());
        driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });

        // 예외 쪽은 예외 탭으로 넘긴다.
        driver.handle(luil::app_message { select_node_intent { u8"src" } });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_exclusion } } });
        WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
        driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::details } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::exclusions);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->pattern.text == u8"src");
        driver.stop_workers();
    }

    WSC_TEST("quick rule: the dialog frame names its controls and Enter makes, window shortcuts stay inside")
    {
        const quick_scratch folder { L"wsc-quick-frame" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        driver.handle(luil::app_message { select_node_intent { u8"gen-out" } });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_artifact } } });
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        WSC_CHECK(frame != nullptr && frame->tree != nullptr);
        if (frame == nullptr || frame->tree == nullptr)
        {
            driver.stop_workers();
            return;
        }
        WSC_CHECK(frame->tree->find({ luil::ui_element_kind::check, u8"quick-this" }) != nullptr);
        WSC_CHECK(frame->tree->find({ luil::ui_element_kind::check, u8"quick-same" }) != nullptr);
        WSC_CHECK(frame->tree->find({ luil::ui_element_kind::check, u8"quick-custom" }) != nullptr);
        WSC_CHECK(frame->tree->find({ kind_quick_name, std::u8string { quick_name_owner } }) != nullptr);
        WSC_CHECK(frame->tree->find({ kind_quick_pattern, std::u8string { quick_pattern_owner } }) != nullptr);
        WSC_CHECK(frame->tree->find({ kind_button, u8"quick-save" }) != nullptr);
        WSC_CHECK(frame->tree->find({ kind_button, u8"quick-details" }) != nullptr);
        // 켜진 "이 폴더만"은 손 모양이고, 직접 입력을 고르지 않아 꺼진 "맞출 것" 드롭다운은 화살표다(luil은 지을 때 손 모양을 건다).
        const std::pair<luil::ui_element_id, bool> pointer_cases[] {
            { luil::ui_element_id { luil::ui_element_kind::check, u8"quick-this" }, true }
            , { luil::ui_element_id { luil::ui_element_kind::dropdown, u8"quick-kind" }, false }
        };
        for (const auto& [id, enabled] : pointer_cases)
        {
            const luil::ui_element* const control { frame->tree->find(id) };
            WSC_CHECK(control != nullptr && control->enabled() == enabled);
            if (control == nullptr)
                continue;
            const luil::rect_f box { control->bounds() };
            const float x { box.x + box.width / 2.0f };
            const float y { box.y + box.height / 2.0f };
            WSC_CHECK(frame->tree->hit_test(x, y) == control);
            WSC_CHECK(frame->tree->cursor_at(x, y, {}) == (enabled ? luil::ui_cursor::hand : luil::ui_cursor::arrow));
        }

        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        controller.set_tree(frame->tree);
        const auto key = [&controller](const luil::key_code code, const bool control = false)
        {
            luil::key_pressed_event event {};
            event.key = code;
            event.control = control;
            return controller.process(event);
        };
        const auto has_save = [](const std::vector<luil::input_action>& actions)
        {
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                {
                    if (const quick_rule_close_intent* const close { message->get<quick_rule_close_intent>() }; close != nullptr && close->close == quick_rule_close::save)
                        return true;
                }
            }
            return false;
        };
        const auto has_command = [](const std::vector<luil::input_action>& actions)
        {
            return std::ranges::any_of(actions, [](const luil::input_action& action)
            {
                const luil::app_message* const message { std::get_if<luil::app_message>(&action) };
                return message != nullptr && message->get<run_command_intent>() != nullptr;
            });
        };
        // 이름 칸을 눌러 초점을 두고 Enter를 누른다. 한 줄 칸은 Enter를 쓰지 않고 흘린다.
        const auto press = [&controller, &frame](const luil::ui_element_id& id)
        {
            const luil::ui_element* const element { frame->tree->find(id) };
            WSC_CHECK(element != nullptr);
            if (element == nullptr)
                return;
            const luil::rect_f box { element->bounds() };
            const float x { box.x + box.width / 2.0f };
            const float y { box.y + box.height / 2.0f };
            const std::chrono::steady_clock::time_point start {};
            static_cast<void>(controller.process(luil::pointer_pressed_event { x, y, luil::pointer_button::left, start }));
            static_cast<void>(controller.process(luil::pointer_released_event { x, y, luil::pointer_button::left, start + std::chrono::milliseconds { 40 } }));
        };
        // 열 때 초점은 이름 칸에 선다(Ctrl+M → Enter가 바로 만든다). 라디오에 서면 luil이 Enter를 라디오 실행으로 먹는다.
        const luil::ui_element* const host { frame->tree->find({ luil::ui_element_kind::modal_host, std::u8string { quick_rule_dialog_owner } }) };
        WSC_CHECK(host != nullptr && host->focus_entry() == luil::ui_element_id(kind_quick_name, std::u8string { quick_name_owner }));
        press({ kind_quick_name, std::u8string { quick_name_owner } });
        WSC_CHECK(controller.snapshot().focused == luil::ui_element_id(kind_quick_name, std::u8string { quick_name_owner }));
        WSC_CHECK(has_save(key(luil::key_code::enter)));
        press({ luil::ui_element_kind::check, u8"quick-this" });
        WSC_CHECK(controller.snapshot().focused == luil::ui_element_id(luil::ui_element_kind::check, u8"quick-this"));
        WSC_CHECK(has_save(key(luil::key_code::enter)) == false);
        // F5(다시 스캔)·Ctrl+E(예외로 지정)는 대화상자 밖으로 새지 않는다.
        WSC_CHECK(has_command(key(luil::key_code::f5)) == false);
        WSC_CHECK(has_command(key(luil::key_code::key_e, true)) == false);

        // 예외 대화상자는 메모 칸에서 연다. Enter는 줄 바꿈이고 Ctrl+Enter가 기본 단추다.
        driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::cancel } });
        driver.handle(luil::app_message { select_node_intent { u8".vs" } });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_exclusion } } });
        const std::shared_ptr<const luil::ui_frame> exclusion_frame { driver.make_frame() };
        WSC_CHECK(exclusion_frame != nullptr && exclusion_frame->tree != nullptr);
        if (exclusion_frame != nullptr && exclusion_frame->tree != nullptr)
        {
            WSC_CHECK(exclusion_frame->focus.has_value() && exclusion_frame->focus->target == luil::ui_element_id(kind_quick_note, std::u8string { quick_note_owner }));
            luil::interaction_controller note_controller { &policy };
            note_controller.set_tree(exclusion_frame->tree);
            const luil::ui_element* const note { exclusion_frame->tree->find({ kind_quick_note, std::u8string { quick_note_owner } }) };
            WSC_CHECK(note != nullptr);
            if (note != nullptr)
            {
                const luil::rect_f box { note->bounds() };
                const std::chrono::steady_clock::time_point start {};
                static_cast<void>(note_controller.process(luil::pointer_pressed_event { box.x + 4.0f, box.y + 4.0f, luil::pointer_button::left, start }));
                static_cast<void>(note_controller.process(luil::pointer_released_event { box.x + 4.0f, box.y + 4.0f, luil::pointer_button::left, start + std::chrono::milliseconds { 40 } }));
                luil::key_pressed_event enter {};
                enter.key = luil::key_code::enter;
                WSC_CHECK(has_save(note_controller.process(enter)) == false);
                enter.control = true;
                WSC_CHECK(has_save(note_controller.process(enter)));
            }
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 드롭다운은 보조 기술에 라벨을 이름으로 한 번만 읽고 같은 말을 도움말로 다시 읽지 않는다")
    {
        const quick_scratch folder { L"wsc-quick-dropdown-name" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        // 지금 frame에서 그 드롭다운의 접근 정보다. 도움말은 luil이 툴팁으로 채우는 것까지 본다(access_info_of).
        const auto dropdown_info = [&driver](const std::u8string_view owner) -> std::optional<luil::access_info>
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const element { frame->tree->find({ luil::ui_element_kind::dropdown, std::u8string { owner } }) };
            if (element == nullptr)
                return std::nullopt;
            return luil::access_info_of(*element);
        };

        // 빠른 지정의 "맞출 것": 이름은 라벨, 값은 고른 종류이고 도움말은 없다.
        driver.handle(luil::app_message { select_node_intent { u8"gen-out" } });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_artifact } } });
        WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
        {
            const std::optional<luil::access_info> kind { dropdown_info(u8"quick-kind") };
            WSC_CHECK(kind.has_value());
            if (kind.has_value())
            {
                WSC_CHECK(kind->name == u8"맞출 것");
                WSC_CHECK(kind->value.empty() == false);
                WSC_CHECK(kind->help.empty());
            }
        }

        // 규칙·예외 관리의 "분류": 상세로 넘긴 조건의 폼이다.
        driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::details } });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        {
            const std::optional<luil::access_info> category { dropdown_info(u8"rules-category") };
            WSC_CHECK(category.has_value());
            if (category.has_value())
            {
                WSC_CHECK(category->name == u8"분류");
                WSC_CHECK(category->value.empty() == false);
                WSC_CHECK(category->help.empty());
            }
        }
        driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });

        // 설정의 "AI에게 판정 묻기": 꺼진 까닭(툴팁)이 도움말이다.
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::settings } } });
        WSC_CHECK(driver.state().modal == modal_kind::settings);
        driver.handle(luil::app_message { settings_category_intent { settings_category::ai } });
        {
            const std::optional<luil::access_info> ai { dropdown_info(u8"settings-ai-mode") };
            WSC_CHECK(ai.has_value());
            if (ai.has_value())
            {
                WSC_CHECK(ai->name == u8"AI에게 판정 묻기");
                WSC_CHECK(ai->value == u8"사용 안 함");
                WSC_CHECK(ai->help == u8"다음 판에서 켭니다");
            }
        }
        driver.stop_workers();
    }

    WSC_TEST("toasts: bulk checks offer undo that restores the previous checks")
    {
        const quick_scratch folder { L"wsc-bulk-undo" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const std::set<std::u8string> first { driver.state().checked };
        WSC_CHECK(first.empty() == false);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::uncheck_all } } });
        WSC_CHECK(driver.state().checked.empty());
        const app_toast* const cleared { toast_with(driver.state(), toast_action::undo_checks) };
        WSC_CHECK(cleared != nullptr && cleared->text == format_count(first.size()) + u8"개의 체크를 풀었습니다");
        driver.handle(luil::app_message { toast_action_intent { cleared == nullptr ? 0 : cleared->id } });
        WSC_CHECK(driver.state().checked == first);

        // 다시 스캔이 끝나면 걸린 시간을 알린다. 다시 판정만 한 것(규칙 저장)은 알리지 않는다(위 test).
        const std::shared_ptr<const scan_result> before_scan { driver.state().result };
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::rescan } } });
        WSC_CHECK(settle(driver, [&before_scan](const app_state& state) { return state.stage == app_stage::main && state.result != before_scan; }));
        WSC_CHECK(std::ranges::any_of(driver.state().toasts, [](const app_toast& toast) { return toast.text.starts_with(u8"스캔을 마쳤습니다 — ") && toast.text.ends_with(u8"초"); }));

        // 모두 체크는 늘어난 수를 말한다. 바뀐 것이 없으면 알림도 없다.
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::check_all } } });
        const std::size_t added { driver.state().checked.size() - first.size() };
        if (added > 0)
        {
            const app_toast* const checked { toast_with(driver.state(), toast_action::undo_checks) };
            WSC_CHECK(checked != nullptr && checked->text == format_count(added) + u8"개를 체크했습니다");
        }
        driver.stop_workers();
    }

    WSC_TEST("quick rule: in folder-of-workspaces mode the pattern and scope follow the workspace that holds the folder")
    {
        const quick_scratch folder { L"wsc-quick-multi" };
        const std::filesystem::path root { folder.path() / L"many" };
        // a는 CMake 작업 영역, b는 git 작업 영역이다. loose는 어느 작업 영역에도 들지 않는다.
        put_file(root / L"a" / L"CMakeLists.txt", "project(a)");
        put_file(root / L"a" / L"gen-out" / L"x.bin", std::string(3000, 'x'));
        put_file(root / L"b" / L".git" / L"HEAD", "ref: refs/heads/main");
        put_file(root / L"b" / L"gen-out" / L"y.bin", std::string(3000, 'y'));
        put_file(root / L"loose" / L"gen-out" / L"z.bin", std::string(3000, 'z'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), open_mode::folder_of_workspaces } });
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        WSC_CHECK(driver.state().mode == open_mode::folder_of_workspaces);

        // 작업 영역 안: 패턴은 그 작업 영역 기준 상대 경로이고 "이 작업 영역"은 a다.
        driver.handle(luil::app_message { select_node_intent { u8"a\\gen-out" } });
        const quick_rule_availability inside { assess_quick_rules(driver.state()) };
        WSC_CHECK(inside.mark_artifact && inside.mark_same_name && inside.mark_exclusion);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_artifact } } });
        WSC_CHECK(driver.state().quick.has_value());
        if (driver.state().quick.has_value())
        {
            const quick_rule_state& quick { *driver.state().quick };
            WSC_CHECK(quick.relative == u8"gen-out");
            WSC_CHECK(quick.workspace == to_utf8((root / L"a").native()));
        }
        WSC_CHECK(settle(driver, quick_preview_ready));
        WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->counts_ready);
        if (driver.state().quick.has_value())
            WSC_CHECK(driver.state().quick->this_count == 1 && driver.state().quick->same_count == 2);
        if (driver.state().quick.has_value() && driver.state().quick->preview != nullptr)
            WSC_CHECK(quick_rule_preview_text(*driver.state().quick).headline.starts_with(u8"맞는 폴더 1개"));
        driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::cancel } });

        // 찾은 작업 영역의 루트 자신은 판정 대상이 아니다(PR-07). 작업 영역 밖 폴더는 정리 조건이 닿지 않는다.
        for (const std::u8string_view key : { std::u8string_view { u8"a" }, std::u8string_view { u8"loose\\gen-out" } })
        {
            driver.handle(luil::app_message { select_node_intent { std::u8string { key } } });
            const quick_rule_availability outside { assess_quick_rules(driver.state()) };
            WSC_CHECK(outside.mark_artifact == false);
            WSC_CHECK(outside.mark_artifact_reason.empty() == false);
            driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_artifact } } });
            WSC_CHECK(driver.state().quick.has_value() == false);
        }
        driver.stop_workers();
    }

    WSC_TEST("detail card: check box, four numbers, button order, advice, and edit buttons for conditions and exclusions")
    {
        const quick_scratch folder { L"wsc-detail-card" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        {
            // tools\gen-out은 조건 US-1이, src는 예외 EX-1이 판정한다.
            saved_settings settings {};
            user_artifact_rule rule {};
            rule.id = u8"US-1";
            rule.name = u8"도구 출력";
            rule.kind = user_match_kind::relative_path;
            rule.pattern = u8"tools\\gen-out";
            settings.user_rules.rules.push_back(rule);
            user_exclusion keep {};
            keep.id = u8"EX-1";
            keep.kind = user_match_kind::relative_path;
            keep.pattern = u8"src";
            keep.note = u8"소스";
            settings.user_rules.exclusions.push_back(keep);
            WSC_CHECK(save_settings(options.settings_path, settings, nullptr));
        }
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const auto frame_now = [&driver]()
        {
            return driver.make_frame();
        };
        const auto find = [](const std::shared_ptr<const luil::ui_frame>& frame, const luil::ui_element_id& id) -> const luil::ui_element*
        {
            if (frame == nullptr || frame->tree == nullptr)
                return nullptr;
            return frame->tree->find(id);
        };
        const auto label_text = [&find](const std::shared_ptr<const luil::ui_frame>& frame, const std::u8string_view owner)
        {
            const luil::ui_element* const element { find(frame, { kind_label, std::u8string { owner } }) };
            return element != nullptr ? element->accessibility().name : std::u8string {};
        };

        // 판정 없는 폴더: 체크 상자 없음, 안내 줄, "예외로 지정…"이 "정리 후보로 지정…"보다 앞, 오른쪽 끝 "여기로 확대".
        driver.handle(luil::app_message { select_node_intent { u8"gen-out" } });
        {
            const std::shared_ptr<const luil::ui_frame> frame { frame_now() };
            WSC_CHECK(find(frame, { luil::ui_element_kind::check, u8"detail-check" }) == nullptr);
            WSC_CHECK(label_text(frame, u8"detail-advice-text") == u8"다음 스캔에서도 이 폴더를 찾으려면 정리 후보로 지정하세요.");
            WSC_CHECK(label_text(frame, u8"detail-logical-label") == u8"논리 크기");
            const luil::ui_element* const exclusion { find(frame, { kind_button, u8"detail-mark-exclusion" }) };
            const luil::ui_element* const artifact { find(frame, { kind_button, u8"detail-mark-artifact" }) };
            const luil::ui_element* const zoom { find(frame, { kind_button, u8"detail-zoom" }) };
            WSC_CHECK(exclusion != nullptr && artifact != nullptr && zoom != nullptr);
            if (exclusion != nullptr && artifact != nullptr && zoom != nullptr)
            {
                WSC_CHECK(exclusion->bounds().x < artifact->bounds().x);
                WSC_CHECK(artifact->bounds().x < zoom->bounds().x);
                WSC_CHECK(exclusion->enabled() && artifact->enabled());
                WSC_CHECK(exclusion->accessibility().name == u8"예외로 지정…");
                WSC_CHECK(artifact->accessibility().name == u8"정리 후보로 지정…");
            }
        }

        // 후보 행(.vs): 체크 상자가 서고 표의 체크와 같은 값이다. 누르면 그 행 체크가 바뀐다.
        driver.handle(luil::app_message { select_node_intent { u8".vs" } });
        {
            const std::shared_ptr<const luil::ui_frame> frame { frame_now() };
            const luil::ui_element* const check { find(frame, { luil::ui_element_kind::check, u8"detail-check" }) };
            WSC_CHECK(check != nullptr);
            WSC_CHECK(check != nullptr && check->accessibility().checked == std::optional<bool> { true });
        }
        driver.handle(luil::app_message { toggle_check_intent { u8".vs" } });
        WSC_CHECK(driver.state().checked.contains(u8".vs") == false);
        {
            const std::shared_ptr<const luil::ui_frame> frame { frame_now() };
            const luil::ui_element* const check { find(frame, { luil::ui_element_kind::check, u8"detail-check" }) };
            WSC_CHECK(check != nullptr && check->accessibility().checked == std::optional<bool> { false });
        }

        // 조건이 판정한 곳: "정리 후보로 지정…" 자리에 "조건 편집…"이 그 조건을 연다.
        driver.handle(luil::app_message { select_node_intent { u8"tools\\gen-out" } });
        {
            const std::shared_ptr<const luil::ui_frame> frame { frame_now() };
            WSC_CHECK(find(frame, { kind_button, u8"detail-mark-artifact" }) == nullptr);
            WSC_CHECK(find(frame, { kind_button, u8"detail-edit-condition" }) != nullptr);
        }
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, u8"US-1" } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->selected_rule == u8"US-1");
        driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });

        // 예외가 판정한 곳: "예외로 지정…" 자리에 "예외 편집…"이 서고 정리 후보로 지정 단추는 없다.
        driver.handle(luil::app_message { select_node_intent { u8"src" } });
        {
            const std::shared_ptr<const luil::ui_frame> frame { frame_now() };
            WSC_CHECK(find(frame, { kind_button, u8"detail-mark-exclusion" }) == nullptr);
            WSC_CHECK(find(frame, { kind_button, u8"detail-edit-exclusion" }) != nullptr);
            WSC_CHECK(find(frame, { kind_button, u8"detail-mark-artifact" }) == nullptr);
        }

        // 선택 없음: 연 곳의 요약과 안내다.
        driver.handle(luil::app_message { select_node_intent { u8"" } });
        {
            const std::shared_ptr<const luil::ui_frame> frame { frame_now() };
            WSC_CHECK(label_text(frame, u8"detail-empty-hint") == u8"칸이나 행을 누르면 판정 근거가 보입니다.");
            WSC_CHECK(label_text(frame, u8"detail-candidates-label") == u8"후보");
        }
        driver.stop_workers();
    }

    WSC_TEST("artifact table: the rule column shows the rule ID, sorts by rule, and the head badge counts filtered rows")
    {
        const quick_scratch folder { L"wsc-table-rule" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        {
            // tools\gen-out은 조건 US-1이 판정한다.
            saved_settings settings {};
            user_artifact_rule rule {};
            rule.id = u8"US-1";
            rule.name = u8"도구 출력";
            rule.kind = user_match_kind::relative_path;
            rule.pattern = u8"tools\\gen-out";
            settings.user_rules.rules.push_back(rule);
            WSC_CHECK(save_settings(options.settings_path, settings, nullptr));
        }
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().classes == nullptr || driver.state().rows == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        WSC_CHECK(frame != nullptr && frame->tree != nullptr);
        if (frame != nullptr && frame->tree != nullptr)
        {
            const luil::ui_element* const builtin_cell { frame->tree->find({ kind_cell, u8"rule:.vs" }) };
            WSC_CHECK(builtin_cell != nullptr && builtin_cell->accessibility().name == u8"VS-03");
            WSC_CHECK(builtin_cell != nullptr && builtin_cell->has_tooltip() == false);
            const luil::ui_element* const cell { frame->tree->find({ kind_cell, u8"rule:tools\\gen-out" }) };
            WSC_CHECK(cell != nullptr && cell->accessibility().name == u8"US-1");
            // 규칙 칸에는 툴팁을 달지 않는다(시안의 규칙 칸에 없다). 툴팁만 달면 luil이 칸을 hit 대상으로 삼아 행 누름을 가로챈다(기본) —
            // 달게 되면 이름 칸처럼 누름을 넘기는 툴팁(`set_tooltip_passthrough`)이어야 한다.
            WSC_CHECK(cell != nullptr && cell->has_tooltip() == false);
            // 조건이 판정한 행의 규칙 칸을 눌러도 행 고르기가 그대로 산다.
            if (cell != nullptr)
            {
                cleaner_policy policy {};
                luil::interaction_controller controller { &policy };
                controller.set_tree(frame->tree);
                const luil::rect_f box { cell->bounds() };
                const float x { box.x + box.width / 2.0f };
                const float y { box.y + box.height / 2.0f };
                const std::chrono::steady_clock::time_point start {};
                std::vector<luil::input_action> actions { controller.process(luil::pointer_pressed_event { x, y, luil::pointer_button::left, start }) };
                for (luil::input_action& action : controller.process(luil::pointer_released_event { x, y, luil::pointer_button::left, start + std::chrono::milliseconds { 40 } }))
                    actions.push_back(std::move(action));
                const bool selects {
                    std::ranges::any_of(actions, [](const luil::input_action& action)
                    {
                        const luil::app_message* const message { std::get_if<luil::app_message>(&action) };
                        // 표는 여러 행 선택이라 누름이 table_pick_intent(수식 키 없음)로 온다.
                        return message != nullptr && message->get<table_pick_intent>() != nullptr && message->get<table_pick_intent>()->key == u8"tools\\gen-out";
                    })
                };
                WSC_CHECK(selects);
            }
            const luil::ui_element* const placeholder { frame->tree->find({ kind_search_input, u8"artifact-search" }) };
            WSC_CHECK(placeholder != nullptr);
        }
        driver.handle(luil::app_message { table_sort_intent { u8"rule" } });
        WSC_CHECK(driver.state().settings.sort_column == u8"rule");
        // 정렬된 보이는 행은 규칙 ID 순이다(보호 행은 맨 아래 묶음).
        std::vector<std::u8string> ids {};
        for (const luil::virtual_list_item& item : *driver.state().row_items)
        {
            const artifact_row* const row { find_row(*driver.state().rows, item.key) };
            if (row != nullptr && row->checkable)
                ids.push_back(row->rule_id);
        }
        WSC_CHECK(std::ranges::is_sorted(ids) || std::ranges::is_sorted(ids, std::greater<> {}));

        // 거르지 않으면 후보 수, 검색으로 거르면 "보이는 / 전체"다.
        const std::u8string total { format_count(driver.state().totals.candidate_count) };
        WSC_CHECK(artifact_count_text(driver.state()) == total);
        luil::text_edit_request insert {};
        insert.target = target_search;
        insert.command = luil::text::text_edit_command::insert;
        insert.text = u8".vs";
        driver.handle(luil::app_message { text_edit_intent { insert } });
        WSC_CHECK(artifact_count_text(driver.state()) == u8"1 / " + total);
        driver.stop_workers();
    }

    WSC_TEST("menus: protected note, palette parents, log icon, theme names, and long recent paths stay short")
    {
        app_state state {};
        // 기본 규칙 하위 메뉴의 안내 줄과 도움말의 로그 폴더 열기(아이콘 없음)다.
        const auto find_item = [](const std::vector<luil::menu_item_config>& items, const std::u8string_view key) -> const luil::menu_item_config*
        {
            for (const luil::menu_item_config& item : items)
            {
                if (item.key == key)
                    return &item;
                for (const luil::menu_item_config& child : item.children)
                {
                    if (child.key == key)
                        return &child;
                }
            }
            return nullptr;
        };
        const std::vector<luil::menu_item_config> rules { menu_items(state, menu_rules) };
        const luil::menu_item_config* const note { find_item(rules, command_ids::builtin_note) };
        WSC_CHECK(note != nullptr && note->label == u8"보호(P) 규칙은 끌 수 없습니다");
        const std::vector<luil::menu_item_config> help { menu_items(state, menu_help) };
        const luil::menu_item_config* const logs { find_item(help, command_ids::open_logs) };
        WSC_CHECK(logs != nullptr && logs->icon == 0);

        // 테마 이름은 메뉴와 설정이 같다.
        const std::vector<luil::menu_item_config> view { menu_items(state, menu_view) };
        const luil::menu_item_config* const system { find_item(view, command_ids::theme_system) };
        const luil::menu_item_config* const light { find_item(view, command_ids::theme_light) };
        const luil::menu_item_config* const dark { find_item(view, command_ids::theme_dark) };
        WSC_CHECK(system != nullptr && system->label == u8"시스템 설정");
        WSC_CHECK(light != nullptr && light->label == u8"라이트");
        WSC_CHECK(dark != nullptr && dark->label == u8"다크");

        // 팔레트의 "목록 지우기"는 부모를 붙인다.
        recent_workspace recent {};
        recent.path = u8"S:\\" + std::u8string(140, u8'a') + u8"\\" + std::u8string(120, u8'b') + u8"\\" + std::u8string(20, u8'c');
        state.settings.recents.push_back(recent);
        const std::vector<luil::app_command> commands { palette_commands(state) };
        WSC_CHECK(std::ranges::any_of(commands, [](const luil::app_command& command) { return command.label == u8"최근 폴더 ▸ 목록 지우기"; }));
        WSC_CHECK(std::ranges::none_of(commands, [](const luil::app_command& command) { return command.label == u8"목록 지우기"; }));

        // 280자 경로도 하위 메뉴 글은 가운데를 줄여 짧다.
        const std::vector<luil::menu_item_config> file { menu_items(state, menu_file) };
        const luil::menu_item_config* const first { find_item(file, std::u8string { command_ids::recent_prefix } + u8"0") };
        WSC_CHECK(first != nullptr);
        if (first != nullptr)
        {
            WSC_CHECK(first->label.size() <= 22);
            WSC_CHECK(first->shortcut_text.size() <= 20);
            WSC_CHECK(first->shortcut_text.starts_with(u8"S:\\"));
            WSC_CHECK(first->shortcut_text.find(u8"…") != std::u8string::npos);
        }
        WSC_CHECK(elide_middle(u8"short", 10) == u8"short");
        WSC_CHECK(elide_middle(u8"abcdefghij", 5) == u8"ab…ij");
        WSC_CHECK(elide_middle(u8"가나다라마바사", 5) == u8"가나…바사");
    }

    WSC_TEST("toasts: undo after opening another workspace restores the rules but never carries checks there")
    {
        // 체크 키는 작업 영역 루트 기준 상대 경로다. a와 b에 같은 키 out\gen이 있다. a에서 손으로 체크하고 규칙을 저장한 뒤
        // b를 열고 [되돌리기]를 누르면 규칙만 되돌아가고 b의 out\gen은 체크되지 않아야 한다(b에서 체크한 적이 없다).
        const quick_scratch folder { L"wsc-undo-switch" };
        const std::filesystem::path first { folder.path() / L"a" };
        const std::filesystem::path second { folder.path() / L"b" };
        make_workspace(first);
        make_workspace(second);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, first));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        WSC_CHECK(driver.state().checked.contains(u8"out\\gen") == false);
        driver.handle(luil::app_message { toggle_check_intent { u8"out\\gen" } });
        WSC_CHECK(driver.state().checked.contains(u8"out\\gen"));

        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::add_rule } } });
        type_into(driver, target_rules_pattern, u8"gen-out");
        const std::shared_ptr<const classification> before_save { driver.state().classes };
        driver.handle(luil::app_message { rules_close_intent { rules_close::save } });
        WSC_CHECK(settle(driver, [&before_save](const app_state& state) { return state.stage == app_stage::main && state.classes != before_save; }));
        const app_toast* const saved { toast_with(driver.state(), toast_action::undo_rules_save) };
        WSC_CHECK(saved != nullptr);
        const std::uint64_t saved_id { saved == nullptr ? 0 : saved->id };

        WSC_CHECK(open_and_wait(driver, second));
        WSC_CHECK(driver.state().workspace_path == to_utf8(second.native()));
        WSC_CHECK(driver.state().checked.contains(u8"out\\gen") == false);
        const std::shared_ptr<const classification> opened { driver.state().classes };
        driver.handle(luil::app_message { toast_action_intent { saved_id } });
        WSC_CHECK(settle(driver, [&opened](const app_state& state) { return state.stage == app_stage::main && state.classes != opened; }));
        // 설정은 되돌아갔다.
        WSC_CHECK(driver.state().settings.user_rules.rules.empty());
        WSC_CHECK(load_settings(options.settings_path).settings.user_rules.rules.empty());
        // a의 체크는 b로 새지 않았다.
        WSC_CHECK(driver.state().checked.contains(u8"out\\gen") == false);
        WSC_CHECK(driver.state().checked == default_checked_keys(*driver.state().rows, *driver.state().classes));

        // 묶음 체크의 되돌리기는 다른 곳을 열면 거둔다(설정이 없는 체크뿐이라 되살릴 것이 없다).
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::uncheck_all } } });
        WSC_CHECK(toast_with(driver.state(), toast_action::undo_checks) != nullptr);
        WSC_CHECK(open_and_wait(driver, first));
        WSC_CHECK(toast_with(driver.state(), toast_action::undo_checks) == nullptr);
        WSC_CHECK(driver.state().check_undos.empty());
        driver.stop_workers();
    }

    WSC_TEST("toasts: a newer change retires the older undo so it cannot overwrite what came after")
    {
        const quick_scratch folder { L"wsc-undo-retire" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        // CM-06을 품은 기본 규칙 묶음을 끈다(알림 A).
        const builtin_rule_group* group { nullptr };
        for (const builtin_rule_group& candidate : builtin_rule_groups())
        {
            if (std::ranges::find(candidate.rules, std::u8string_view { u8"CM-06" }) != candidate.rules.end())
                group = &candidate;
        }
        WSC_CHECK(group != nullptr);
        if (group == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const std::shared_ptr<const classification> before_toggle { driver.state().classes };
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::builtin_prefix } + std::u8string { group->key } } });
        WSC_CHECK(settle(driver, [&before_toggle](const app_state& state) { return state.stage == app_stage::main && state.classes != before_toggle; }));
        const app_toast* const toggled { toast_with(driver.state(), toast_action::undo_builtin_rules) };
        WSC_CHECK(toggled != nullptr);
        const std::uint64_t toggled_id { toggled == nullptr ? 0 : toggled->id };
        const std::vector<std::u8string> disabled { driver.state().settings.user_rules.disabled_rules };
        WSC_CHECK(std::ranges::find(disabled, std::u8string { u8"CM-06" }) != disabled.end());

        // 곧바로 규칙을 저장한다(알림 B). A의 [되돌리기]는 거둬져 글만 남는다.
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::add_rule } } });
        type_into(driver, target_rules_pattern, u8"gen-out");
        const std::shared_ptr<const classification> before_save { driver.state().classes };
        driver.handle(luil::app_message { rules_close_intent { rules_close::save } });
        WSC_CHECK(settle(driver, [&before_save](const app_state& state) { return state.stage == app_stage::main && state.classes != before_save; }));
        const auto old_toast { std::ranges::find_if(driver.state().toasts, [toggled_id](const app_toast& toast) { return toast.id == toggled_id; }) };
        WSC_CHECK(old_toast == driver.state().toasts.end() || old_toast->action == toast_action::none);
        WSC_CHECK(toast_with(driver.state(), toast_action::undo_rules_save) != nullptr);
        WSC_CHECK_EQ(std::size_t { 1 }, driver.state().rule_undos.size());

        // 낡은 frame에서 A의 단추가 와도 아무것도 되돌리지 않는다. 저장한 조건과 끈 묶음이 그대로다.
        driver.handle(luil::app_message { toast_action_intent { toggled_id } });
        WSC_CHECK(driver.state().settings.user_rules.rules.size() == 1);
        WSC_CHECK(driver.state().settings.user_rules.disabled_rules == disabled);

        // 묶음 체크도 앞선 되돌리기를 거둔다. 되돌리기는 한 번에 하나만 산다.
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::uncheck_all } } });
        WSC_CHECK(toast_with(driver.state(), toast_action::undo_rules_save) == nullptr);
        WSC_CHECK(driver.state().rule_undos.empty());
        WSC_CHECK_EQ(std::size_t { 1 }, driver.state().check_undos.size());
        driver.stop_workers();
    }

    WSC_TEST("toasts: undo after a rescan does not check a row whose handwritten-file warning is new")
    {
        const quick_scratch folder { L"wsc-undo-suspect" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, workspace));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        driver.handle(luil::app_message { toggle_check_intent { u8"out\\gen" } });
        WSC_CHECK(driver.state().checked.contains(u8"out\\gen"));
        const std::set<std::u8string> before { driver.state().checked };
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::uncheck_all } } });
        WSC_CHECK(driver.state().checked.empty());
        const app_toast* const cleared { toast_with(driver.state(), toast_action::undo_checks) };
        WSC_CHECK(cleared != nullptr);
        const std::uint64_t cleared_id { cleared == nullptr ? 0 : cleared->id };

        // 다시 스캔하는 사이 out\gen 안에 손으로 쓴 메모가 생겼다. 이제 수동 파일 의심 행이다.
        put_file(workspace / L"out" / L"gen" / L"notes.md", "# 손으로 쓴 메모");
        const std::shared_ptr<const scan_result> before_scan { driver.state().result };
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::rescan } } });
        WSC_CHECK(settle(driver, [&before_scan](const app_state& state) { return state.stage == app_stage::main && state.result != before_scan; }));
        const verdict* const suspect { verdict_at(driver.state(), u8"out\\gen") };
        WSC_CHECK(suspect != nullptr && suspect->handwritten_suspect);

        // 되돌리기는 다른 행의 체크를 되살리되, 체크할 때는 없던 경고가 선 행은 체크하지 않는다.
        driver.handle(luil::app_message { toast_action_intent { cleared_id } });
        WSC_CHECK(driver.state().checked.contains(u8"out\\gen") == false);
        for (const std::u8string& key : before)
        {
            if (key != u8"out\\gen")
                WSC_CHECK(driver.state().checked.contains(key));
        }
        driver.stop_workers();
    }

    WSC_TEST("quick rule: outside every workspace the condition offers only same name in all workspaces")
    {
        const quick_scratch folder { L"wsc-quick-outside" };
        const std::filesystem::path root { folder.path() / L"many" };
        put_file(root / L"a" / L"CMakeLists.txt", "project(a)");
        put_file(root / L"a" / L"gen-out" / L"x.bin", std::string(3000, 'x'));
        put_file(root / L"b" / L".git" / L"HEAD", "ref: refs/heads/main");
        put_file(root / L"b" / L"gen-out" / L"y.bin", std::string(3000, 'y'));
        put_file(root / L"loose" / L"gen-out" / L"z.bin", std::string(3000, 'z'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), open_mode::folder_of_workspaces } });
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        // 작업 영역 루트(a)와 밖(loose\gen-out)에서 "같은 이름 모두 정리 후보로…"를 연다.
        for (const std::u8string_view key : { std::u8string_view { u8"a" }, std::u8string_view { u8"loose\\gen-out" } })
        {
            driver.handle(luil::app_message { select_node_intent { std::u8string { key } } });
            driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_same_name } } });
            WSC_CHECK(driver.state().quick.has_value());
            if (driver.state().quick.has_value() == false)
                continue;
            WSC_CHECK(driver.state().quick->outside_workspaces);
            WSC_CHECK(driver.state().quick->choice == quick_rule_choice::same_name);
            WSC_CHECK(driver.state().quick->this_workspace == false);
            WSC_CHECK(quick_rule_error(*driver.state().quick).empty());
            // 꺼진 "이 폴더만"과 "이 작업 영역"이 UIA·낡은 frame으로 와도 받지 않는다.
            driver.handle(luil::app_message { quick_rule_choice_intent { quick_rule_choice::this_folder } });
            driver.handle(luil::app_message { quick_rule_scope_intent { true } });
            WSC_CHECK(driver.state().quick->choice == quick_rule_choice::same_name);
            WSC_CHECK(driver.state().quick->this_workspace == false);
            // 직접 입력으로 가도 "이 작업 영역"은 켜지지 않는다.
            driver.handle(luil::app_message { quick_rule_choice_intent { quick_rule_choice::custom } });
            WSC_CHECK(driver.state().quick->this_workspace == false);
            // 상태를 억지로 "이 폴더만"으로 두면 만들 수 없다고 말한다.
            quick_rule_state forced { *driver.state().quick };
            forced.choice = quick_rule_choice::this_folder;
            WSC_CHECK(quick_rule_error(forced).empty() == false);
            // 화면: "이 폴더만" 라디오와 적용 범위 묶음이 꺼져 있다.
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            if (frame != nullptr && frame->tree != nullptr)
            {
                const luil::ui_element* const this_option { frame->tree->find(luil::ui_element_id { luil::ui_element_kind::check, u8"quick-this" }) };
                WSC_CHECK(this_option != nullptr && this_option->enabled() == false);
                // 꺼진 라디오 위의 포인터는 화살표다.
                if (this_option != nullptr)
                {
                    const luil::rect_f box { this_option->bounds() };
                    const float x { box.x + box.width / 2.0f };
                    const float y { box.y + box.height / 2.0f };
                    WSC_CHECK(frame->tree->hit_test(x, y) == this_option);
                    WSC_CHECK(frame->tree->cursor_at(x, y, {}) == luil::ui_cursor::arrow);
                }
                // 꺼진 적용 범위 묶음은 칸도 꺼져 고른 칸과 다른 칸 모두 화살표다.
                const luil::ui_element* const scope { frame->tree->find(luil::ui_element_id { luil::ui_element_kind::choice_group, u8"quick-scope" }) };
                WSC_CHECK(scope != nullptr && scope->enabled() == false);
                check_cell_pointer(*frame, u8"quick-scope", u8"all", false);
                check_cell_pointer(*frame, u8"quick-scope", u8"this", false);
            }
            driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::cancel } });
        }

        // 상세 카드의 권고: 작업 영역 밖은 꺼진 "정리 후보로 지정…" 대신 "같은 이름 모두"를 가리킨다. 작업 영역 루트에는 권하지 않는다.
        const auto advice = [&driver](const std::u8string_view key)
        {
            driver.handle(luil::app_message { select_node_intent { std::u8string { key } } });
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            if (frame == nullptr || frame->tree == nullptr)
                return std::u8string {};
            const luil::ui_element* const text { frame->tree->find(luil::ui_element_id { kind_label, u8"detail-advice-text" }) };
            return text != nullptr ? text->accessibility().name : std::u8string {};
        };
        WSC_CHECK(advice(u8"loose") == u8"작업 영역 밖입니다 — 규칙 ▸ 같은 이름 모두 정리 후보로…");
        WSC_CHECK(advice(u8"a").empty());
        WSC_CHECK(advice(u8"a\\gen-out").starts_with(u8"다음 스캔에서도 이 폴더를"));

        // 작업 영역 안이면 그대로 "이 폴더만"이 된다.
        driver.handle(luil::app_message { select_node_intent { u8"a\\gen-out" } });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_artifact } } });
        WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->outside_workspaces == false);
        WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->choice == quick_rule_choice::this_folder && driver.state().quick->this_workspace);
        // 켜진 적용 범위 묶음의 칸은 그대로 손 모양이다.
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame != nullptr && frame->tree != nullptr);
            if (frame != nullptr && frame->tree != nullptr)
            {
                check_cell_pointer(*frame, u8"quick-scope", u8"all", true);
                check_cell_pointer(*frame, u8"quick-scope", u8"this", true);
            }
        }
        driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::cancel } });
        driver.stop_workers();
    }

    WSC_TEST("rules dialog: looking at the whole folder of workspaces leaves new exclusions unbound and protects what the table shows")
    {
        const quick_scratch folder { L"wsc-rules-whole" };
        const std::filesystem::path root { folder.path() / L"many" };
        put_file(root / L"a" / L"CMakeLists.txt", "project(a)");
        put_file(root / L"a" / L"gen-out" / L"x.bin", std::string(3000, 'x'));
        put_file(root / L"b" / L".git" / L"HEAD", "ref: refs/heads/main");
        put_file(root / L"b" / L"out" / L"y.bin", std::string(3000, 'y'));
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), open_mode::folder_of_workspaces } });
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        // 폴더 열기의 루트(전체)를 보고 있다. "이 작업 영역"이 가리킬 곳이 없다(첫 작업 영역으로 떨어지지 않는다).
        WSC_CHECK(driver.state().selected.empty());
        WSC_CHECK(scope_workspace_path(driver.state()).empty());
        // 규칙·예외 관리의 "예외 추가"다(편집 ▸ 예외 폴더 추가…는 폴더부터 고르는 다른 길이다).
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::manage_rules } } });
        driver.handle(luil::app_message { rules_add_intent { rules_tab::exclusions } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->draft.exclusions.size() == 1);
        if (driver.state().rules.has_value() == false || driver.state().rules->draft.exclusions.size() != 1)
        {
            driver.stop_workers();
            return;
        }
        WSC_CHECK(driver.state().rules->draft.exclusions.front().workspace.empty());
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const scope { frame != nullptr && frame->tree != nullptr ? frame->tree->find(luil::ui_element_id { luil::ui_element_kind::choice_group, u8"rules-scope" }) : nullptr };
            WSC_CHECK(scope != nullptr && scope->enabled() == false);
            // 꺼진 묶음의 칸도 꺼져 화살표다(UIA에서도 비활성으로 선다).
            if (scope != nullptr)
            {
                check_cell_pointer(*frame, u8"rules-scope", u8"all", false);
                check_cell_pointer(*frame, u8"rules-scope", u8"this", false);
            }
        }
        // 꺼진 "이 작업 영역"이 와도 묶지 않는다.
        driver.handle(luil::app_message { rules_set_scope_intent { true } });
        WSC_CHECK(driver.state().rules->draft.exclusions.front().workspace.empty());
        // 표에서 본 경로(연 폴더 기준)를 그대로 쓰면 그 폴더를 지킨다.
        type_into(driver, target_rules_pattern, u8"b\\out");
        const std::shared_ptr<const classification> before_save { driver.state().classes };
        driver.handle(luil::app_message { rules_close_intent { rules_close::save } });
        WSC_CHECK(settle(driver, [&before_save](const app_state& state) { return state.stage == app_stage::main && state.classes != before_save; }));
        const verdict* const kept { verdict_at(driver.state(), u8"b\\out") };
        WSC_CHECK(kept != nullptr && kept->rule_id == u8"EX-1" && kept->grade == confidence::protected_);

        // 작업 영역 안을 고르면 그 작업 영역으로 묶는다.
        driver.handle(luil::app_message { select_node_intent { u8"a\\gen-out" } });
        WSC_CHECK(scope_workspace_path(driver.state()) == to_utf8((root / L"a").native()));
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::manage_rules } } });
        driver.handle(luil::app_message { rules_add_intent { rules_tab::exclusions } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->draft.exclusions.size() == 2);
        if (driver.state().rules.has_value() && driver.state().rules->draft.exclusions.size() == 2)
            WSC_CHECK(driver.state().rules->draft.exclusions.back().workspace == to_utf8((root / L"a").native()));
        // 묶을 곳이 있으면 적용 범위 묶음과 칸이 켜져 손 모양이다.
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const scope { frame != nullptr && frame->tree != nullptr ? frame->tree->find(luil::ui_element_id { luil::ui_element_kind::choice_group, u8"rules-scope" }) : nullptr };
            WSC_CHECK(scope != nullptr && scope->enabled());
            if (scope != nullptr)
            {
                check_cell_pointer(*frame, u8"rules-scope", u8"all", true);
                check_cell_pointer(*frame, u8"rules-scope", u8"this", true);
            }
        }
        driver.stop_workers();
    }

    WSC_TEST("preview: a stop request ends the classifier walk part way, and a new request stops the running preview")
    {
        // 폴더 3,000개 아래마다 gen이 있다. 멈추라고 하지 않으면 3,000곳이 다 맞는다.
        classifier_test::tree_builder tree { L"C:\\wsc-fake\\ws" };
        tree.set_flags(0, node_flag::has_cmake_lists);
        const node_index build { tree.directory(0, u8"build", node_flag::has_cmake_cache | node_flag::has_cmake_files) };
        static_cast<void>(tree.file(build, u8"CMakeCache.txt"));
        static_cast<void>(tree.directory(build, u8"CMakeFiles"));
        for (int index { 0 }; index < 3000; ++index)
        {
            const node_index folder { tree.directory(0, u8"d" + std::u8string { reinterpret_cast<const char8_t*>(std::to_string(index).c_str()) }) };
            static_cast<void>(tree.file(tree.directory(folder, u8"gen"), u8"a.bin"));
        }
        const auto result { std::make_shared<const scan_result>(tree.build()) };
        user_artifact_rule rule {};
        rule.id = u8"US-1";
        rule.kind = user_match_kind::folder_name;
        rule.pattern = u8"gen";
        WSC_CHECK_EQ(std::size_t { 3000 }, user_rule_matches(*result, rule, open_mode::workspace).size());
        std::stop_source stopped {};
        static_cast<void>(stopped.request_stop());
        // 멈춤은 노드 1,024개마다 본다. 그 안에서 끊긴다.
        WSC_CHECK(user_rule_matches(*result, rule, open_mode::workspace, stopped.get_token()).size() < 1024);
        const std::string cache_text { "CMAKE_HOME_DIRECTORY:INTERNAL=C:/wsc-fake/ws\nCMAKE_CACHEFILE_DIR:INTERNAL=C:/wsc-fake/ws/build\n" };
        const read_text_file reader { [&cache_text](const std::wstring&) { return std::optional<std::string> { cache_text }; } };
        const classification full { classify(*result, classify_options {}, reader) };
        const classification cut { classify(*result, classify_options {}, reader, stopped.get_token()) };
        WSC_CHECK(cut.verdicts.size() <= full.verdicts.size());

        // 미리 보기 작업 스레드: 첫 요청이 마커를 읽는 사이 둘째 요청이 오면 첫 계산은 멈추고 결과를 보내지 않는다.
        std::mutex mutex {};
        std::condition_variable changed {};
        bool entered { false };
        bool release { false };
        int reads { 0 };
        std::vector<std::uint64_t> posted {};
        std::vector<std::size_t> posted_items {};
        rules_preview_controller controller {
            [&](luil::app_message message)
            {
                if (const auto* const finished { message.get<rules_preview_finished_intent>() }; finished != nullptr)
                {
                    const std::lock_guard lock { mutex };
                    posted.push_back(finished->generation);
                    posted_items.push_back(finished->preview != nullptr ? finished->preview->items.size() : 0);
                    changed.notify_all();
                }
            }
            , [&]() -> read_text_file
            {
                return [&](const std::wstring&) -> std::optional<std::string>
                {
                    std::unique_lock lock { mutex };
                    if (++reads == 1)
                    {
                        entered = true;
                        changed.notify_all();
                        changed.wait(lock, [&release]() { return release; });
                    }
                    return cache_text;
                };
            }
        };
        rules_preview_input input {};
        input.result = result;
        input.options.user_rules.rules.push_back(rule);
        controller.request({ .generation = 1, .input = input });
        {
            std::unique_lock lock { mutex };
            WSC_CHECK(changed.wait_for(lock, std::chrono::seconds { 5 }, [&entered]() { return entered; }));
        }
        controller.request({ .generation = 2, .input = input });
        {
            std::unique_lock lock { mutex };
            release = true;
            changed.notify_all();
            WSC_CHECK(changed.wait_for(lock, std::chrono::seconds { 5 }, [&posted]() { return std::ranges::find(posted, std::uint64_t { 2 }) != posted.end(); }));
        }
        controller.stop();
        const std::lock_guard lock { mutex };
        WSC_CHECK((posted == std::vector<std::uint64_t> { 2 }));
        WSC_CHECK((posted_items == std::vector<std::size_t> { 1 }));
    }

    WSC_TEST("fix: 빠른 지정 저장 거절 글은 까닭에 맞고, 스캔이 끝나 대상이 남았으면 걷힌다")
    {
        const quick_scratch folder { L"wsc-fix-quick-wait" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, workspace));
        // 열기 대화상자 요청을 둔 채 빠른 지정을 연다. 대화상자가 같은 곳을 돌려주면 빠른 지정이 떠 있는 채 다시 스캔한다.
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::open } } });
        WSC_CHECK(driver.state().file_dialog.has_value());
        driver.handle(luil::app_message { select_node_intent { u8"tools\\gen-out" } });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_artifact }, true } });
        WSC_CHECK(driver.state().quick.has_value());
        if (driver.state().quick.has_value() == false || driver.state().file_dialog.has_value() == false)
        {
            driver.stop_workers();
            return;
        }
        type_into(driver, target_quick_name, u8"생성 출력");
        luil::file_dialog_result result {};
        result.id = driver.state().file_dialog->id;
        result.status = luil::file_dialog_status::chosen;
        result.paths.push_back(to_utf8(workspace.native()));
        driver.handle(luil::app_message { std::move(result) });
        // 스캔 중의 저장은 "사라졌습니다"가 아니라 기다리라는 글이다. 쓴 글은 그대로다.
        WSC_CHECK(driver.state().stage != app_stage::main);
        if (driver.state().stage != app_stage::main && driver.state().quick.has_value())
        {
            driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::save } });
            WSC_CHECK(driver.state().quick.has_value());
            if (driver.state().quick.has_value())
            {
                WSC_CHECK(driver.state().quick->save_error == quick_wait_scan_text());
                WSC_CHECK(driver.state().quick->name.text == u8"생성 출력");
            }
        }
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        // 스캔이 끝나 대상이 남았으면 글을 걷고, 다시 누르면 저장된다.
        WSC_CHECK(driver.state().quick.has_value());
        if (driver.state().quick.has_value())
        {
            WSC_CHECK(driver.state().quick->save_error.empty());
            driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::save } });
            WSC_CHECK(driver.state().settings.user_rules.rules.size() == 1);
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 빠른 지정 직접 입력이 거의 모든 곳에 맞으면 센 뒤에 규칙 창과 같은 글로 경고한다")
    {
        const quick_scratch folder { L"wsc-fix-quick-broad" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, workspace));
        driver.handle(luil::app_message { select_node_intent { u8"tools\\gen-out" } });
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::mark_artifact }, true } });
        WSC_CHECK(driver.state().quick.has_value());
        if (driver.state().quick.has_value() == false)
        {
            driver.stop_workers();
            return;
        }
        const auto hint = [&driver]() -> std::u8string
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const label { frame->tree->find({ kind_label, u8"quick-pattern-hint" }) };
            return label == nullptr ? std::u8string {} : label->accessibility().name;
        };
        driver.handle(luil::app_message { quick_rule_choice_intent { quick_rule_choice::custom } });
        driver.handle(luil::app_message { quick_rule_kind_intent { user_match_kind::folder_name } });
        // "*"는 빠른 지정이 받지 않는다(오류). "?*"처럼 사실상 모두에 맞는 패턴은 받고 센 수로 경고한다.
        type_into(driver, target_quick_pattern, u8"?*");
        WSC_CHECK(quick_rule_error(*driver.state().quick).empty());
        // 세기 전에는 경고가 없다(옛 수로 경고하지 않는다).
        WSC_CHECK(hint().empty());
        WSC_CHECK(settle(driver, quick_preview_ready));
        const std::u8string broad { hint() };
        WSC_CHECK(broad.starts_with(u8"모든 폴더가 맞습니다 — ") || broad.starts_with(u8"폴더 대부분이 맞습니다 — "));
        // 같은 문턱·같은 글이다(규칙 창이 쓰는 broad_pattern_warning).
        if (quick_preview_ready(driver.state()))
        {
            const quick_rule_state& quick { *driver.state().quick };
            const auto found { quick.preview->items.find(quick.item_id) };
            WSC_CHECK(found != quick.preview->items.end() && broad == broad_pattern_warning(quick.custom_kind, u8"?*", found->second));
        }
        // 좁은 패턴으로 고치면 다시 센 뒤에도 경고가 없다. 다시 세기 전에도 옛 경고가 남지 않는다.
        type_into(driver, target_quick_pattern, u8"gen-out");
        WSC_CHECK(hint().empty());
        WSC_CHECK(settle(driver, quick_preview_ready));
        WSC_CHECK(hint().empty());
        driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::cancel } });
        driver.stop_workers();
    }
}
