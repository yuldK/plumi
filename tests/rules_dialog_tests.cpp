#include "test_support.h"
#include "domain/korean_josa.h"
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
#include "presentation/rules_editor.h"
#include "presentation/views/artifact_table.h"
#include "presentation/views/rules_dialog.h"
#include "presentation/views/toasts.h"

#include "luil/app/file_dialog.h"
#include "luil/ui/ui_interaction.h"
#include "luil/ui/ui_tree.h"
#include "luil/ui/virtual_list_element.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <process.h>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>

// 규칙·예외 관리 대화상자(S10)의 test다: 사본의 변경 세기와 꼬리 글, 패턴 검사, 폴더 고르기의 상대 경로,
// 실제 분류기로 센 미리 보기 묶음, driver의 저장·취소·되돌리기, 대화상자 안의 키가 창 단축키로 새지 않는 것.
namespace wsc {
    namespace {
        using classifier_test::tree_builder;

        [[nodiscard]] user_artifact_rule condition(const std::u8string_view id, const user_match_kind kind, const std::u8string_view pattern)
        {
            user_artifact_rule rule {};
            rule.id = std::u8string { id };
            rule.kind = kind;
            rule.pattern = std::u8string { pattern };
            rule.default_checked = true;
            return rule;
        }

        [[nodiscard]] user_exclusion exclusion(const std::u8string_view id, const user_match_kind kind, const std::u8string_view pattern)
        {
            user_exclusion item {};
            item.id = std::u8string { id };
            item.kind = kind;
            item.pattern = std::u8string { pattern };
            return item;
        }

        [[nodiscard]] const rules_preview_group_view* group_of(const rules_item_preview& item, const std::u8string_view title)
        {
            const auto found { std::ranges::find_if(item.groups, [title](const rules_preview_group_view& group) { return group.title == title; }) };
            return found == item.groups.end() ? nullptr : &*found;
        }

        [[nodiscard]] const rules_preview_row* row_of(const rules_preview_group_view& group, const std::u8string_view key)
        {
            const auto found { std::ranges::find_if(group.rows, [key](const rules_preview_row& row) { return row.key == key; }) };
            return found == group.rows.end() ? nullptr : &*found;
        }

        // 설정·작업 영역을 test마다 따로 둔다. 사용자 설정(%LOCALAPPDATA%)을 건드리지 않는다.
        class rules_scratch
        {
        public:
            explicit rules_scratch(const std::wstring_view name)
            {
                static int counter { 0 };
                path_ = std::filesystem::temp_directory_path()
                    / (std::wstring { name } + L"-" + std::to_wstring(_getpid()) + L"-" + std::to_wstring(++counter));
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
                std::filesystem::create_directories(path_, error);
            }

            rules_scratch(const rules_scratch&) = delete;
            rules_scratch& operator=(const rules_scratch&) = delete;

            ~rules_scratch()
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

        // relay를 비우고 미리 보기의 150ms를 tick으로 넘기며 조건이 설 때까지 기다린다.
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

        [[nodiscard]] bool preview_ready(const app_state& state)
        {
            return state.rules.has_value()
                && state.rules->preview != nullptr
                && state.rules->preview_revision == state.rules->draft_revision
                ;
        }

        // 패턴 칸에 글을 통째로 넣는다(칸의 전체 선택 뒤 입력과 같다).
        void type_pattern(cleaner_driver& driver, const std::u8string_view text)
        {
            luil::text_edit_request select_all {};
            select_all.target = target_rules_pattern;
            select_all.command = luil::text::text_edit_command::select_all;
            driver.handle(luil::app_message { text_edit_intent { select_all } });
            luil::text_edit_request insert {};
            insert.target = target_rules_pattern;
            insert.command = luil::text::text_edit_command::insert;
            insert.text = std::u8string { text };
            driver.handle(luil::app_message { text_edit_intent { insert } });
        }

        // 작은 작업 영역이다. gen-out은 어떤 규칙도 잡지 않고 안 깊이 손으로 쓴 메모가 있다. out\gen은 CM-06 짐작이다.
        void make_rules_workspace(const std::filesystem::path& workspace)
        {
            put_file(workspace / L".vs" / L"Browse.VC.db", std::string(9000, 'v'));
            put_file(workspace / L"out" / L"gen" / L"app.bin", std::string(6000, 'a'));
            put_file(workspace / L"out" / L"logs" / L"run.log", std::string(3000, 'l'));
            put_file(workspace / L"gen-out" / L"data.bin", std::string(5000, 'd'));
            put_file(workspace / L"gen-out" / L"sub" / L"notes" / L"todo.md", "# 손으로 쓴 메모");
            put_file(workspace / L"src" / L"main.cpp", "int main() {}");
        }
    }

    WSC_TEST("rules editor: changes count once per item, reorder counts once, and the footer says what changed")
    {
        user_rule_set saved {};
        saved.rules = { condition(u8"US-1", user_match_kind::folder_name, u8"out"), condition(u8"US-2", user_match_kind::folder_name, u8"dist") };
        user_rule_set draft { saved };
        WSC_CHECK_EQ(std::size_t { 0 }, count_rule_changes(saved, draft));
        WSC_CHECK(rules_footer_text(saved, draft, rules_tab::conditions) == u8"바꾼 내용이 없습니다.");

        // 맨 위는 더 올라가지 않는다. 아래 것을 올리면 순서 바꿈 하나이고, 옮긴 행에는 바뀜 점이 없다.
        WSC_CHECK(move_user_rule(draft, u8"US-1", -1) == false);
        WSC_CHECK(move_user_rule(draft, u8"US-2", -1));
        WSC_CHECK(move_user_rule(draft, u8"US-2", -1) == false);
        WSC_CHECK(draft.rules.front().id == u8"US-2");
        WSC_CHECK(rules_reordered(saved, draft));
        WSC_CHECK_EQ(std::size_t { 1 }, count_rule_changes(saved, draft));
        WSC_CHECK(rule_item_dirty(saved, draft, u8"US-2") == false);
        WSC_CHECK(rules_footer_text(saved, draft, rules_tab::conditions) == u8"저장하지 않은 변경 1개 — 조건의 순서를 바꿨습니다. 저장하면 다시 판정합니다.");

        // 내용을 바꾸면 그 항목이 하나 더이고 점이 선다. 몇 번 옮겨도 순서는 하나다.
        draft.rules.back().pattern = u8"bin";
        WSC_CHECK(rule_item_dirty(saved, draft, u8"US-1"));
        WSC_CHECK_EQ(std::size_t { 2 }, count_rule_changes(saved, draft));
        WSC_CHECK(rules_footer_text(saved, draft, rules_tab::conditions) == u8"저장하지 않은 변경 2개 — 저장하면 다시 판정합니다. 다시 스캔하지 않습니다.");

        // 기본 규칙 하나를 끄면 이름으로 말하고, 이 탭에서만 보호(P) 줄을 붙인다. 조사는 받침을 따른다.
        user_rule_set builtin { saved };
        builtin.disabled_rules.push_back(u8"CM-07");
        WSC_CHECK_EQ(std::size_t { 1 }, count_rule_changes(saved, builtin));
        WSC_CHECK(rules_footer_text(saved, builtin, rules_tab::builtin) == u8"저장하지 않은 변경 1개 — CM-07 설치 위치를 껐습니다. 보호(P) 규칙은 끌 수 없습니다.");
        WSC_CHECK(rules_footer_text(saved, saved, rules_tab::builtin) == u8"바꾼 내용이 없습니다. 보호(P) 규칙은 끌 수 없습니다.");
        WSC_CHECK(ends_with_batchim(u8"US-3"));
        WSC_CHECK(ends_with_batchim(u8"EX-2") == false);
        WSC_CHECK(ends_with_batchim(u8"설치 위치") == false);
        WSC_CHECK(ends_with_batchim(u8"검토") == false);
        WSC_CHECK(ends_with_batchim(u8"빌드 트리") == false);
        WSC_CHECK(ends_with_batchim(u8"수동 파일 의심"));
    }

    WSC_TEST("rules editor: pattern errors block saving and the footer names the first one")
    {
        WSC_CHECK(pattern_error(user_match_kind::folder_name, u8"", false) == u8"패턴을 입력해 주세요");
        WSC_CHECK(pattern_error(user_match_kind::folder_name, u8"tools\\dist", false) == u8"이름에는 \\ 를 쓸 수 없습니다");
        WSC_CHECK(pattern_error(user_match_kind::file_name, u8"a/b.pdb", false) == u8"이름에는 \\ 를 쓸 수 없습니다");
        WSC_CHECK(pattern_error(user_match_kind::relative_path, u8"S:\\Lusain\\luil\\dist", false) == u8"작업 영역 기준 상대 경로로 써 주세요");
        WSC_CHECK(pattern_error(user_match_kind::relative_path, u8"..\\dist", false) == u8"..은 쓸 수 없습니다");
        WSC_CHECK(pattern_error(user_match_kind::relative_path, u8"tools\\*\\bin", false).empty());
        WSC_CHECK(pattern_error(user_match_kind::relative_path, u8"**\\generated", false).empty());
        WSC_CHECK(pattern_matches_everything(u8"*"));
        WSC_CHECK(pattern_matches_everything(u8"out") == false);

        user_rule_set saved {};
        user_rule_set draft {};
        draft.rules = { condition(u8"US-1", user_match_kind::folder_name, u8"out"), condition(u8"US-2", user_match_kind::folder_name, u8"") };
        draft.rules.back().name = u8"배포 출력";
        std::u8string first {};
        WSC_CHECK_EQ(std::size_t { 1 }, count_pattern_errors(draft, &first));
        WSC_CHECK(first == u8"US-2");
        WSC_CHECK(rules_footer_text(saved, draft, rules_tab::conditions) == u8"고칠 곳이 1개 있습니다 — 배포 출력의 패턴");

        // 같은 종류·패턴·범위면 주의다(저장은 된다).
        draft.rules.back().pattern = u8"OUT";
        WSC_CHECK_EQ(std::size_t { 0 }, count_pattern_errors(draft, nullptr));
        WSC_CHECK(duplicate_rule_of(draft, u8"US-2") == u8"US-1");
    }

    WSC_TEST("rules editor: a picked folder becomes a pattern relative to the workspace that holds it")
    {
        // 작업 영역 하나를 열었으면 그 루트 기준이고 범위는 그 작업 영역이다.
        const relative_pick inside { pick_relative_path(u8"C:\\ws\\proj\\tests\\golden", u8"C:\\ws\\proj", open_mode::workspace, nullptr, nullptr) };
        WSC_CHECK(inside.ok);
        WSC_CHECK(inside.pattern == u8"tests\\golden");
        WSC_CHECK(inside.workspace == u8"C:\\ws\\proj");
        // 대소문자·끝 구분자가 달라도 같은 곳이다.
        const relative_pick folded { pick_relative_path(u8"c:\\WS\\proj\\Tests\\", u8"C:\\ws\\proj\\", open_mode::workspace, nullptr, nullptr) };
        WSC_CHECK(folded.ok && folded.pattern == u8"Tests");
        // 밖은 고를 수 없다. 이름이 루트로 시작할 뿐인 형제(proj2)도 밖이다.
        WSC_CHECK(pick_relative_path(u8"C:\\other\\x", u8"C:\\ws\\proj", open_mode::workspace, nullptr, nullptr).ok == false);
        WSC_CHECK(pick_relative_path(u8"C:\\ws\\proj2\\x", u8"C:\\ws\\proj", open_mode::workspace, nullptr, nullptr).ok == false);

        // 여러 작업 영역 폴더면 고른 폴더를 품은 작업 영역이 범위이고 패턴은 그 루트 기준이다.
        tree_builder tree { L"C:\\ws" };
        const node_index luil { tree.directory(0, u8"luil") };
        tree.file(tree.directory(luil, u8"tools"), u8"a.txt");
        const node_index cyella { tree.directory(0, u8"cyella") };
        tree.file(cyella, u8"b.txt");
        const scan_result result { tree.build() };
        classification classes {};
        classes.workspaces.push_back({ .node = find_node_by_relative_path(result, u8"luil") });
        classes.workspaces.push_back({ .node = find_node_by_relative_path(result, u8"cyella") });
        const relative_pick many { pick_relative_path(u8"C:\\ws\\luil\\tools\\packager\\dist", u8"C:\\ws", open_mode::folder_of_workspaces, &result, &classes) };
        WSC_CHECK(many.ok);
        WSC_CHECK(many.pattern == u8"tools\\packager\\dist");
        WSC_CHECK(many.workspace == u8"C:\\ws\\luil");
    }

    WSC_TEST("rules preview: the real classifier sorts matches into new, replaced guess, other rule first, and suspect")
    {
        tree_builder tree { L"C:\\ws\\proj" };
        const node_index vs { tree.directory(0, u8".vs") };
        tree.file(vs, u8"Browse.VC.db", 900000);
        const node_index out { tree.directory(0, u8"out") };
        tree.file(tree.directory(out, u8"gen"), u8"app.bin", 600000);
        tree.file(tree.directory(out, u8"logs"), u8"run.log", 300000);
        const node_index gen_out { tree.directory(0, u8"gen-out") };
        tree.file(gen_out, u8"data.bin", 500000);
        tree.file(tree.directory(tree.directory(gen_out, u8"sub"), u8"notes"), u8"todo.md", 4000);
        tree.file(tree.directory(0, u8"src"), u8"main.cpp", 1000);
        const auto result { std::make_shared<const scan_result>(tree.build()) };
        const auto saved { std::make_shared<const classification>(classify(*result, {}, read_text_file {})) };

        rules_preview_input input {};
        input.result = result;
        input.saved = saved;
        input.options.user_rules.rules = {
            condition(u8"US-1", user_match_kind::folder_name, u8"gen-out")
            , condition(u8"US-2", user_match_kind::folder_name, u8"gen")
            , condition(u8"US-3", user_match_kind::folder_name, u8".vs")
            , condition(u8"US-4", user_match_kind::folder_name, u8"logs")
            , condition(u8"US-5", user_match_kind::folder_name, u8"nothing-here")
        };
        input.options.user_rules.rules[3].enabled = true;
        // US-4(logs)보다 위에 같은 곳을 잡는 조건을 두면 "US-x 먼저"다. 여기서는 US-2가 gen만 잡으므로 logs는 CM-06 대신이다.
        const rules_preview_result preview { compute_rules_preview(input, read_text_file {}) };

        // 새로 후보가 되는 곳: gen-out. 안 깊이 손으로 쓴 메모가 있어 저장 전부터 "수동 파일 의심"이 보인다.
        const rules_item_preview& fresh { preview.items.at(u8"US-1") };
        WSC_CHECK_EQ(std::size_t { 1 }, fresh.count);
        const rules_preview_group_view* const fresh_group { group_of(fresh, u8"새로 후보가 됩니다") };
        WSC_CHECK(fresh_group != nullptr);
        if (fresh_group != nullptr)
        {
            const rules_preview_row* const row { row_of(*fresh_group, u8"gen-out") };
            WSC_CHECK(row != nullptr && row->mark == rules_preview_mark::suspect);
            WSC_CHECK(row != nullptr && row->tag == u8"수동 파일 의심");
            WSC_CHECK(row != nullptr && row->tooltip.find(u8"todo.md") != std::u8string::npos);
        }
        WSC_CHECK_EQ(std::size_t { 1 }, fresh.suspects);

        // 짐작 판정(CM-06)을 대신하는 곳: out\gen. 산출물 표에 이미 있던 행이라 새 후보와 가른다.
        const rules_item_preview& guess { preview.items.at(u8"US-2") };
        const rules_preview_group_view* const guess_group { group_of(guess, u8"짐작 판정을 대신합니다") };
        WSC_CHECK(guess_group != nullptr);
        WSC_CHECK(group_of(guess, u8"새로 후보가 됩니다") == nullptr);
        if (guess_group != nullptr)
        {
            const rules_preview_row* const row { row_of(*guess_group, u8"out\\gen") };
            WSC_CHECK(row != nullptr && row->tag == u8"CM-06 대신");
        }
        WSC_CHECK(guess.fraction > 0.99);

        // 기본 규칙이 확인해 판정한 곳(.vs = VS-03)은 다른 규칙이 먼저이고 비율 막대에 들지 않는다.
        const rules_item_preview& other { preview.items.at(u8"US-3") };
        const rules_preview_group_view* const other_group { group_of(other, u8"다른 규칙이 먼저입니다") };
        WSC_CHECK(other_group != nullptr && other_group->dim);
        if (other_group != nullptr)
        {
            const rules_preview_row* const row { row_of(*other_group, u8".vs") };
            WSC_CHECK(row != nullptr && row->tag == u8"VS-03");
            WSC_CHECK(row != nullptr && row->mark == rules_preview_mark::other_rule);
        }
        WSC_CHECK(other.fraction < 0.01);

        // 아무 데도 맞지 않으면 0이고 안내 줄이 선다.
        const rules_item_preview& none { preview.items.at(u8"US-5") };
        WSC_CHECK_EQ(std::size_t { 0 }, none.count);
        WSC_CHECK(none.groups.empty());
        WSC_CHECK(none.note == u8"이 작업 영역에서는 아무것도 잡지 않습니다. 다른 작업 영역에서는 맞을 수 있습니다.");

        // 다른 작업 영역으로 묶인 조건은 세지 않고 범위를 말한다.
        input.options.user_rules.rules[0].workspace = u8"C:\\ws\\elsewhere";
        const rules_preview_result scoped { compute_rules_preview(input, read_text_file {}) };
        WSC_CHECK(scoped.items.at(u8"US-1").out_of_scope);
        WSC_CHECK_EQ(std::size_t { 0 }, scoped.items.at(u8"US-1").count);

        // 기본 규칙 표의 "지금 잡은 것"도 같은 판정으로 센다.
        WSC_CHECK(preview.builtin.contains(u8"VS-03"));
        WSC_CHECK(preview.builtin.contains(u8"VS-03") && preview.builtin.at(u8"VS-03").count == 1);
    }

    WSC_TEST("rules preview: an exclusion protects, splits the candidate holding it, and releases a covered candidate")
    {
        tree_builder tree { L"C:\\ws\\proj" };
        const node_index vs { tree.directory(0, u8".vs") };
        tree.file(vs, u8"Browse.VC.db", 900000);
        tree.file(tree.directory(vs, u8"keep"), u8"golden.bin", 200000);
        const node_index pycache { tree.directory(0, u8"__pycache__") };
        tree.file(pycache, u8"a.pyc", 300000);
        tree.file(tree.directory(0, u8"src"), u8"main.cpp", 1000);
        const auto result { std::make_shared<const scan_result>(tree.build()) };
        const auto saved { std::make_shared<const classification>(classify(*result, {}, read_text_file {})) };

        rules_preview_input input {};
        input.result = result;
        input.saved = saved;
        input.checked = { u8"__pycache__" };
        input.options.user_rules.exclusions = {
            exclusion(u8"EX-1", user_match_kind::relative_path, u8".vs\\keep")
            , exclusion(u8"EX-2", user_match_kind::folder_name, u8"__pycache__")
        };
        const rules_preview_result preview { compute_rules_preview(input, read_text_file {}) };

        const rules_item_preview& keep { preview.items.at(u8"EX-1") };
        const rules_preview_group_view* const protect { group_of(keep, u8"보호합니다") };
        WSC_CHECK(protect != nullptr && row_of(*protect, u8".vs\\keep") != nullptr);
        const rules_preview_group_view* const split { group_of(keep, u8"이 예외를 품은 후보") };
        WSC_CHECK(split != nullptr && split->count_items);
        if (split != nullptr)
        {
            const rules_preview_row* const row { row_of(*split, u8".vs") };
            WSC_CHECK(row != nullptr && row->tag == u8"나눠 지움");
        }
        WSC_CHECK(keep.note.find(u8"줄어듭니다. 체크는 그대로 남습니다.") != std::u8string::npos);

        const rules_item_preview& covered { preview.items.at(u8"EX-2") };
        const rules_preview_group_view* const released { group_of(covered, u8"후보에서 빠집니다") };
        WSC_CHECK(released != nullptr);
        if (released != nullptr)
        {
            const rules_preview_row* const row { row_of(*released, u8"__pycache__") };
            WSC_CHECK(row != nullptr && row->tag == u8"후보 아님");
        }
        WSC_CHECK(covered.note.find(u8"체크 1개가 풀립니다.") != std::u8string::npos);
    }

    WSC_TEST("driver: the rules dialog edits a draft, asks before discarding, saves once, and undo restores rules and checks")
    {
        const rules_scratch folder { L"wsc-rules-dialog" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_rules_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(workspace.native()) } });
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        if (driver.state().classes == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const std::shared_ptr<const scan_result> scanned { driver.state().result };
        // out\logs(CM-06 짐작, 처음에는 체크 안 함)를 손으로 체크해 둔다. 판정이 그대로면 저장 뒤에도 남아야 한다.
        WSC_CHECK(driver.state().checked.contains(u8"out\\logs") == false);
        driver.handle(luil::app_message { toggle_check_intent { u8"out\\logs" } });
        WSC_CHECK(driver.state().checked.contains(u8"out\\logs"));

        // 규칙 ▸ 정리 조건 추가…는 조건 탭과 새 조건(US-1)으로 연다. 파일은 아직 그대로다.
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::add_rule } } });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::conditions);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->selected_rule == u8"US-1");
        WSC_CHECK(driver.state().focus_target == u8"rules-pattern");
        type_pattern(driver, u8"gen-out");
        WSC_CHECK(driver.state().settings.user_rules.rules.empty());
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->draft.rules.front().pattern == u8"gen-out");

        // 미리 보기는 작업 스레드에서 사본으로 센다. 저장 전부터 gen-out이 새 후보로 보인다.
        WSC_CHECK(settle(driver, preview_ready));
        if (preview_ready(driver.state()))
        {
            const rules_item_preview& item { driver.state().rules->preview->items.at(u8"US-1") };
            WSC_CHECK_EQ(std::size_t { 1 }, item.count);
            WSC_CHECK(group_of(item, u8"새로 후보가 됩니다") != nullptr);
        }
        WSC_CHECK(driver.state().result == scanned);

        // 바꾼 것이 있으면 취소가 묻는다. 묻는 상자의 "취소"는 사본을 지키고, "저장 안 함"은 버린다.
        driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->confirm_close);
        WSC_CHECK(build_rules_close_confirm(driver.state()) != nullptr);
        driver.handle(luil::app_message { rules_close_intent { rules_close::keep } });
        WSC_CHECK(driver.state().modal == modal_kind::rules && driver.state().rules->confirm_close == false);
        driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
        WSC_CHECK(driver.state().modal == modal_kind::none);
        WSC_CHECK(driver.state().rules.has_value() == false);
        WSC_CHECK(driver.state().settings.user_rules.rules.empty());
        WSC_CHECK(load_settings(options.settings_path).settings.user_rules.rules.empty());

        // 다시 열어 같은 조건을 만들고 저장한다. 다시 스캔하지 않고 판정만 다시 한다.
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::add_rule } } });
        type_pattern(driver, u8"gen-out");
        const std::shared_ptr<const classification> before { driver.state().classes };
        driver.handle(luil::app_message { rules_close_intent { rules_close::save } });
        WSC_CHECK(driver.state().modal == modal_kind::none);
        WSC_CHECK(driver.state().settings.user_rules.rules.size() == 1);
        WSC_CHECK(load_settings(options.settings_path).settings.user_rules.rules.size() == 1);
        WSC_CHECK(settle(driver, [&before](const app_state& state) { return state.classes != before && state.stage == app_stage::main; }));
        WSC_CHECK(driver.state().result == scanned);
        const verdict* const caught { verdict_at(driver.state(), u8"gen-out") };
        WSC_CHECK(caught != nullptr && caught->rule_id == u8"US-1");
        WSC_CHECK(caught != nullptr && caught->handwritten_suspect);
        // 판정이 그대로인 행의 손 체크는 남는다.
        WSC_CHECK(driver.state().checked.contains(u8"out\\logs"));
        const auto saved_toast { std::ranges::find_if(driver.state().toasts, [](const app_toast& toast) { return toast.action == toast_action::undo_rules_save; }) };
        WSC_CHECK(saved_toast != driver.state().toasts.end());
        WSC_CHECK(saved_toast != driver.state().toasts.end() && saved_toast->text.starts_with(u8"규칙을 저장했습니다"));

        // 되돌리면 규칙과 파일, 체크가 저장 전으로 돌아간다.
        const std::shared_ptr<const classification> after { driver.state().classes };
        driver.handle(luil::app_message { toast_action_intent { saved_toast == driver.state().toasts.end() ? 0 : saved_toast->id } });
        WSC_CHECK(settle(driver, [&after](const app_state& state) { return state.classes != after && state.stage == app_stage::main; }));
        WSC_CHECK(driver.state().settings.user_rules.rules.empty());
        WSC_CHECK(load_settings(options.settings_path).settings.user_rules.rules.empty());
        WSC_CHECK(verdict_at(driver.state(), u8"gen-out") == nullptr);
        WSC_CHECK(driver.state().checked.contains(u8"out\\logs"));

        // 새 예외는 상대 경로이고 범위는 연 작업 영역이다(상대 경로가 그 루트 기준이라서).
        // 편집 ▸ 예외 폴더 추가…는 폴더부터 고른다. 고른 폴더가 그 상대 경로 예외로 예외 탭에 들어간다.
        const std::u8string root { driver.state().workspace_path };
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::add_exclusion } } });
        WSC_CHECK(driver.state().rules.has_value() == false && driver.state().file_dialog.has_value());
        if (driver.state().file_dialog.has_value())
        {
            luil::file_dialog_result result {};
            result.id = driver.state().file_dialog->id;
            result.status = luil::file_dialog_status::chosen;
            result.paths.push_back(to_utf8((workspace / L"src").native()));
            driver.handle(luil::app_message { result });
        }
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::exclusions);
        if (driver.state().rules.has_value() && driver.state().rules->draft.exclusions.size() == 1)
            WSC_CHECK(driver.state().rules->draft.exclusions.front().pattern == u8"src");
        if (driver.state().rules.has_value() && driver.state().rules->draft.exclusions.size() == 1)
        {
            const user_exclusion& fresh { driver.state().rules->draft.exclusions.front() };
            WSC_CHECK(fresh.kind == user_match_kind::relative_path);
            WSC_CHECK(fresh.workspace == root);
        }
        driver.handle(luil::app_message { rules_delete_intent {} });

        // "폴더 고르기…": 안쪽 폴더는 상대 경로가 되고, 밖은 빈 예외를 남기지 않고 알리며, 취소는 아무것도 하지 않는다.
        // 어느 쪽도 "작업 영역 열기"의 시작 폴더(last_browse_folder)를 고치지 않는다.
        const std::u8string browse_before { driver.state().settings.last_browse_folder };
        const auto pick = [&driver](const luil::file_dialog_status status, const std::u8string& path)
        {
            driver.handle(luil::app_message { rules_pick_folder_intent { true } });
            WSC_CHECK(driver.state().file_dialog.has_value());
            if (driver.state().file_dialog.has_value() == false)
                return;
            luil::file_dialog_result result {};
            result.id = driver.state().file_dialog->id;
            result.status = status;
            if (path.empty() == false)
                result.paths.push_back(path);
            driver.handle(luil::app_message { result });
        };
        pick(luil::file_dialog_status::chosen, to_utf8((workspace / L"out" / L"gen").native()));
        WSC_CHECK(driver.state().rules->draft.exclusions.size() == 1);
        if (driver.state().rules->draft.exclusions.size() == 1)
        {
            WSC_CHECK(driver.state().rules->draft.exclusions.front().pattern == u8"out\\gen");
            WSC_CHECK(driver.state().rules->draft.exclusions.front().kind == user_match_kind::relative_path);
            WSC_CHECK(driver.state().rules->draft.exclusions.front().workspace == root);
            WSC_CHECK(driver.state().rules->pattern.text == u8"out\\gen");
        }
        pick(luil::file_dialog_status::chosen, to_utf8(folder.path().native()));
        WSC_CHECK(driver.state().rules->draft.exclusions.size() == 1);
        WSC_CHECK(driver.state().rules->save_error == u8"작업 영역 안의 폴더만 예외로 둘 수 있습니다");
        pick(luil::file_dialog_status::cancelled, {});
        WSC_CHECK(driver.state().rules->draft.exclusions.size() == 1);
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        WSC_CHECK(driver.state().settings.last_browse_folder == browse_before);
        // 대화상자를 닫은 뒤의 폴더 고르기(작업 영역 열기)는 예외로 새지 않는다.
        driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
        WSC_CHECK(driver.state().modal == modal_kind::none);

        // 저장한 규칙만 있을 때 미리 보기 줄을 누르면 닫고 그 폴더를 고른다. 사본이 바뀌었으면 누르지 않는다.
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, {} } });
        driver.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });
        driver.handle(luil::app_message { rules_reveal_intent { u8"out\\gen" } });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        WSC_CHECK(driver.state().selected != u8"out\\gen");
        driver.handle(luil::app_message { rules_delete_intent {} });
        driver.handle(luil::app_message { rules_reveal_intent { u8"out\\gen" } });
        WSC_CHECK(driver.state().modal == modal_kind::none);
        WSC_CHECK(driver.state().rules.has_value() == false);
        WSC_CHECK(driver.state().selected == u8"out\\gen");
        driver.stop_workers();
    }

    WSC_TEST("driver: a rules save that cannot write keeps the dialog and the draft and says so")
    {
        const rules_scratch folder { L"wsc-rules-save-fail" };
        put_file(folder.path() / L"blocker", "x");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"blocker" / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::add_rule } } });
        type_pattern(driver, u8"out");
        driver.handle(luil::app_message { rules_close_intent { rules_close::save } });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->save_error.starts_with(u8"설정을 저장하지 못했습니다"));
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->draft.rules.size() == 1);
        WSC_CHECK(driver.state().settings.user_rules.rules.empty());
        WSC_CHECK(std::ranges::none_of(driver.state().toasts, [](const app_toast& toast) { return toast.action == toast_action::undo_rules_save; }));
        // 다시 고치면 오류 글은 사라진다(다음 저장에서 다시 알린다).
        type_pattern(driver, u8"dist");
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->save_error.empty());
        driver.stop_workers();
    }

    WSC_TEST("driver: quick-assign hands a draft item to the dialog and opens it with that item selected")
    {
        // 다음 담당(빠른 지정의 "자세히 편집…")이 쓰는 intent다. 받은 항목은 새 ID를 받아 사본에 들어가고 골라진다.
        const rules_scratch folder { L"wsc-rules-handoff" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        user_artifact_rule handed { condition(u8"", user_match_kind::folder_name, u8"tools-out") };
        handed.name = u8"도구 출력";
        driver.handle(luil::app_message { open_rules_with_draft_intent { handed, std::nullopt } });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::conditions);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->selected_rule == u8"US-1");
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->name.text == u8"도구 출력");
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->pattern.text == u8"tools-out");
        WSC_CHECK(driver.state().settings.user_rules.rules.empty());
        driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
        driver.handle(luil::app_message { open_rules_with_draft_intent { std::nullopt, exclusion(u8"", user_match_kind::relative_path, u8"tests\\golden") } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::exclusions);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->selected_exclusion == u8"EX-1");
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->pattern.text == u8"tests\\golden");
        driver.stop_workers();
    }

    WSC_TEST("rules dialog: the catalog drives the list and each switchable rule belongs to one menu group")
    {
        const std::vector<std::u8string>& ids { builtin_rule_ids() };
        WSC_CHECK(std::ranges::equal(ids, builtin_rules(), {}, {}, &artifact_rule::id));
        std::set<std::u8string_view> grouped {};
        std::set<char32_t> access_keys {};
        user_rule_set rules {};
        for (const builtin_rule_group& group : builtin_rule_groups())
        {
            WSC_CHECK(find_builtin_rule_group(group.key) == &group);
            WSC_CHECK(access_keys.insert(group.access_key).second);
            WSC_CHECK(group.rules.empty() == false);
            for (const std::u8string_view id : group.rules)
            {
                WSC_CHECK(can_disable_builtin_rule(id));
                WSC_CHECK(grouped.insert(id).second);
            }
            WSC_CHECK(toggle_builtin_group(rules, group) == false);
        }
        for (const artifact_rule& rule : builtin_rules())
            WSC_CHECK(grouped.contains(rule.id) == can_disable_builtin_rule(rule.id));
        WSC_CHECK_EQ(grouped.size(), summarize_rules(rules).builtin_off);
        for (const builtin_rule_group& group : builtin_rule_groups())
            WSC_CHECK(toggle_builtin_group(rules, group));
        WSC_CHECK(rules.disabled_rules.empty());
    }

    WSC_TEST("rules dialog: cleanup conditions can match cache and temporary items")
    {
        app_state state {};
        state.modal = modal_kind::rules;
        rules_editor_state& editor { state.rules.emplace() };
        editor.tab = rules_tab::conditions;
        editor.draft.rules.push_back(condition(u8"US-1", user_match_kind::folder_name, u8"scratch"));
        editor.selected_rule = u8"US-1";
        editor.category_open = true;
        constexpr luil::rect_f bounds { 0.0f, 0.0f, 1280.0f, 800.0f };
        const luil::ui_tree tree { luil::make_arranged_tree(build_rules_dialog(state, 1280.0f, 800.0f), bounds, 1.0f) };
        const std::vector<luil::ui_popup> popups { build_rules_popups(state, tree, 1.0f, bounds) };
        const auto menu { std::ranges::find(popups, u8"rules-category-popup", &luil::ui_popup::id) };
        WSC_CHECK(menu != popups.end() && menu->tree != nullptr);
        if (menu == popups.end() || menu->tree == nullptr)
            return;
        for (const artifact_category category : { artifact_category::cache, artifact_category::temporary })
        {
            const std::u8string key { format_count(static_cast<std::uint64_t>(category)) };
            const luil::ui_element* const item { menu->tree->find({ luil::ui_element_kind::menu_item, key }) };
            WSC_CHECK(item != nullptr && item->accessibility().name == category_name(category));
        }
    }

    WSC_TEST("driver: the rules dialog keeps protected built-in rules on, reorders, and undoes a delete")
    {
        const rules_scratch folder { L"wsc-rules-builtin" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };

        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::builtin_manage } } });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::builtin);
        if (driver.state().rules.has_value() == false)
            return;
        // 보호(P) 규칙은 UIA·키로 와도 끄지 않는다. 끌 수 있는 규칙은 사본에서만 꺼진다.
        driver.handle(luil::app_message { rules_set_enabled_intent { rules_tab::builtin, u8"PR-01", false } });
        driver.handle(luil::app_message { rules_set_enabled_intent { rules_tab::builtin, u8"CM-04", false } });
        WSC_CHECK(driver.state().rules->draft.disabled_rules.empty());
        driver.handle(luil::app_message { rules_set_enabled_intent { rules_tab::builtin, u8"CM-07", false } });
        WSC_CHECK(driver.state().rules->draft.disabled_rules == std::vector<std::u8string> { u8"CM-07" });
        WSC_CHECK(driver.state().settings.user_rules.disabled_rules.empty());
        driver.handle(luil::app_message { rules_enable_all_builtin_intent {} });
        WSC_CHECK(driver.state().rules->draft.disabled_rules.empty());
        WSC_CHECK(can_disable_builtin_rule(u8"PR-07") == false);
        WSC_CHECK(builtin_rule_is_guess(u8"CM-06") && builtin_rule_is_guess(u8"CM-07") && builtin_rule_is_guess(u8"CM-01") == false);

        // 조건 셋을 만들고 고른 것을 위로 옮긴다. 옮김은 변경 하나다.
        driver.handle(luil::app_message { rules_tab_intent { rules_tab::conditions } });
        for (const std::u8string_view pattern : { u8"out", u8"dist", u8"bin" })
        {
            driver.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });
            type_pattern(driver, pattern);
        }
        driver.handle(luil::app_message { rules_close_intent { rules_close::save } });
        WSC_CHECK(driver.state().settings.user_rules.rules.size() == 3);
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::manage_rules } } });
        // 마지막에 본 탭(조건)으로 연다.
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::conditions);
        driver.handle(luil::app_message { rules_select_intent { rules_tab::conditions, u8"US-3" } });
        driver.handle(luil::app_message { rules_move_intent { -1 } });
        driver.handle(luil::app_message { rules_move_intent { -1 } });
        driver.handle(luil::app_message { rules_move_intent { -1 } });
        const std::vector<user_artifact_rule>& moved { driver.state().rules->draft.rules };
        WSC_CHECK(moved.size() == 3 && moved[0].id == u8"US-3" && moved[1].id == u8"US-1" && moved[2].id == u8"US-2");
        WSC_CHECK_EQ(std::size_t { 1 }, count_rule_changes(driver.state().settings.user_rules, driver.state().rules->draft));

        // 지우기는 묻지 않고 사본에서 지우며 되돌릴 수 있다.
        driver.handle(luil::app_message { rules_select_intent { rules_tab::conditions, u8"US-1" } });
        driver.handle(luil::app_message { rules_delete_intent {} });
        WSC_CHECK(driver.state().rules->draft.rules.size() == 2);
        WSC_CHECK(driver.state().rules->deleted.has_value());
        WSC_CHECK(driver.state().rules->selected_rule == u8"US-2");
        driver.handle(luil::app_message { rules_undo_delete_intent {} });
        WSC_CHECK(driver.state().rules->draft.rules.size() == 3 && driver.state().rules->draft.rules[1].id == u8"US-1");
        WSC_CHECK(driver.state().rules->deleted.has_value() == false);
        // 6초가 지나면 상태 줄의 되돌리기가 사라진다.
        driver.handle(luil::app_message { rules_delete_intent {} });
        driver.tick(std::chrono::steady_clock::now() + std::chrono::seconds { 7 });
        WSC_CHECK(driver.state().rules->deleted.has_value() == false);

        // 새 예외는 상대 경로다. 작업 영역이 없으면 범위를 묶을 곳이 없다.
        driver.handle(luil::app_message { rules_add_intent { rules_tab::exclusions } });
        WSC_CHECK(driver.state().rules->tab == rules_tab::exclusions);
        WSC_CHECK(driver.state().rules->draft.exclusions.size() == 1 && driver.state().rules->draft.exclusions.front().kind == user_match_kind::relative_path);
        WSC_CHECK(driver.state().rules->draft.exclusions.front().id == u8"EX-1");
        // 빈 패턴은 저장을 눌러야 오류로 보이고, 저장은 되지 않고 그 항목으로 간다.
        WSC_CHECK(driver.state().rules->reveal_errors == false);
        driver.handle(luil::app_message { rules_close_intent { rules_close::save } });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        WSC_CHECK(driver.state().rules->reveal_errors);
        WSC_CHECK(driver.state().rules->selected_exclusion == u8"EX-1");
        driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
        WSC_CHECK(driver.state().settings.user_rules.rules.size() == 3);
        WSC_CHECK(driver.state().settings.user_rules.exclusions.empty());
        driver.stop_workers();
    }

    WSC_TEST("presentation: a condition bound to another workspace shows its path and a link that unbinds it")
    {
        // 긴 경로여도 "모든 작업 영역으로 바꾸기"가 폼 안에 남아야 한다. 경로 글이 남는 자리를 갖고 가운데를 줄인다
        // (끝 이름이 보이는지는 path_elision_tests.cpp가 그려서 본다).
        const rules_scratch folder { L"wsc-rules-other-scope" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        const std::u8string far_away { u8"D:\\projects\\clients\\northwind\\archive\\2024\\very-long-workspace-name-that-keeps-going\\and-going" };
        {
            saved_settings settings {};
            user_artifact_rule bound { condition(u8"US-1", user_match_kind::folder_name, u8"out") };
            bound.workspace = far_away;
            settings.user_rules.rules = { bound };
            WSC_CHECK(save_settings(options.settings_path, settings, nullptr));
        }
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, u8"US-1" } });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        WSC_CHECK(frame != nullptr && frame->tree != nullptr);
        if (frame == nullptr || frame->tree == nullptr)
            return;
        const luil::ui_element* const link { frame->tree->find(luil::ui_element_id { kind_button, u8"rules-scope-all" }) };
        const luil::ui_element* const path { frame->tree->find(luil::ui_element_id { kind_label, u8"rules-scope-bound" }) };
        const luil::ui_element* const name { frame->tree->find(luil::ui_element_id { kind_rules_name, u8"rules-name" }) };
        WSC_CHECK(link != nullptr && path != nullptr && name != nullptr);
        if (link == nullptr || path == nullptr || name == nullptr)
            return;
        // 링크는 이름 칸과 같은 열 안에서 끝나고, 경로 글은 그 앞에 자리를 갖는다.
        WSC_CHECK(link->bounds().width > 0.0f);
        WSC_CHECK(link->bounds().x + link->bounds().width <= name->bounds().x + name->bounds().width + 0.5f);
        WSC_CHECK(path->bounds().width > 0.0f);
        WSC_CHECK(path->bounds().x + path->bounds().width <= link->bounds().x + 0.5f);

        // 링크가 보내는 intent는 묶음을 푼다(모든 작업 영역).
        driver.handle(luil::app_message { rules_set_scope_intent { false } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->draft.rules.size() == 1 && driver.state().rules->draft.rules.front().workspace.empty());
        driver.stop_workers();
    }

    WSC_TEST("presentation: keys in the rules dialog move the condition and never reach the window's shortcuts")
    {
        // 조건 둘을 저장해 둔 설정으로 띄우고 대화상자를 연다. 실제 frame을 짓고 앱 정책을 끼운 입력 처리에 키를 넣는다.
        const rules_scratch folder { L"wsc-rules-keys" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        {
            saved_settings settings {};
            settings.user_rules.rules = { condition(u8"US-1", user_match_kind::folder_name, u8"out"), condition(u8"US-2", user_match_kind::folder_name, u8"dist") };
            WSC_CHECK(save_settings(options.settings_path, settings, nullptr));
        }
        cleaner_driver driver { options };
        WSC_CHECK(driver.state().settings.user_rules.rules.size() == 2);
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, u8"US-2" } });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->selected_rule == u8"US-2");

        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        WSC_CHECK(frame != nullptr && frame->tree != nullptr);
        if (frame == nullptr || frame->tree == nullptr)
            return;
        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        controller.set_tree(frame->tree);

        // 목록 행을 눌러 목록에 초점을 둔다.
        const luil::ui_element* const row { frame->tree->find(luil::virtual_list_row_id(std::u8string { rules_list_owner }, u8"US-2")) };
        WSC_CHECK(row != nullptr);
        if (row == nullptr)
            return;
        {
            const luil::rect_f box { row->bounds() };
            // 스위치(왼쪽)가 아닌 글 쪽을 누른다.
            const float x { box.x + box.width * 0.7f };
            const float y { box.y + box.height / 2.0f };
            const std::chrono::steady_clock::time_point start {};
            static_cast<void>(controller.process(luil::pointer_pressed_event { x, y, luil::pointer_button::left, start }));
            static_cast<void>(controller.process(luil::pointer_released_event { x, y, luil::pointer_button::left, start + std::chrono::milliseconds { 40 } }));
        }
        WSC_CHECK(controller.snapshot().focused == luil::ui_element_id(luil::ui_element_kind::virtual_list, std::u8string { rules_list_owner }));

        const auto key = [&controller](const luil::key_code code, const bool control = false, const bool alt = false)
        {
            luil::key_pressed_event event {};
            event.key = code;
            event.control = control;
            event.alt = alt;
            return controller.process(event);
        };
        const auto commands_in = [](const std::vector<luil::input_action>& actions)
        {
            std::size_t count { 0 };
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr && message->get<run_command_intent>() != nullptr)
                    ++count;
            }
            return count;
        };
        const auto move_in = [](const std::vector<luil::input_action>& actions) -> std::optional<int>
        {
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                {
                    if (const rules_move_intent* const move { message->get<rules_move_intent>() }; move != nullptr)
                        return move->delta;
                }
            }
            return std::nullopt;
        };
        const auto has = [](const std::vector<luil::input_action>& actions, const auto probe)
        {
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr && probe(*message))
                    return true;
            }
            return false;
        };

        // Alt+↑는 창의 "위로"(상위 폴더)가 아니라 고른 조건을 위로 옮긴다.
        const std::vector<luil::input_action> alt_up { key(luil::key_code::arrow_up, false, true) };
        WSC_CHECK(move_in(alt_up) == std::optional<int> { -1 });
        WSC_CHECK_EQ(std::size_t { 0 }, commands_in(alt_up));
        WSC_CHECK(move_in(key(luil::key_code::arrow_down, false, true)) == std::optional<int> { 1 });
        // 창 단축키(F5 다시 스캔, Ctrl+A 모두 체크, Ctrl+Shift+R은 이미 연 대화상자)는 새지 않는다.
        WSC_CHECK_EQ(std::size_t { 0 }, commands_in(key(luil::key_code::f5)));
        WSC_CHECK_EQ(std::size_t { 0 }, commands_in(key(luil::key_code::key_a, true)));
        WSC_CHECK_EQ(std::size_t { 0 }, commands_in(key(luil::key_code::backspace)));
        // Delete는 창의 삭제가 아니라 사본에서 그 조건을 지운다.
        const std::vector<luil::input_action> deleted { key(luil::key_code::delete_forward) };
        WSC_CHECK_EQ(std::size_t { 0 }, commands_in(deleted));
        WSC_CHECK(has(deleted, [](const luil::app_message& message) { return message.get<rules_delete_intent>() != nullptr; }));
        // Ctrl+Tab은 탭을 옮기고, Ctrl+Enter·Enter는 저장이다.
        WSC_CHECK(has(key(luil::key_code::tab, true), [](const luil::app_message& message) { return message.get<rules_tab_intent>() != nullptr; }));
        WSC_CHECK(has(key(luil::key_code::enter, true), [](const luil::app_message& message)
        {
            const rules_close_intent* const close { message.get<rules_close_intent>() };
            return close != nullptr && close->close == rules_close::save;
        }));

        // Esc는 대화상자를 닫자는 것(취소)이다. 창의 Esc 명령으로 가지 않는다.
        const std::vector<luil::input_action> escape { key(luil::key_code::escape) };
        WSC_CHECK_EQ(std::size_t { 0 }, commands_in(escape));
        WSC_CHECK(has(escape, [](const luil::app_message& message)
        {
            const rules_close_intent* const close { message.get<rules_close_intent>() };
            return close != nullptr && close->close == rules_close::cancel;
        }));

        // 패턴 칸에 초점이 있어도 같다. 정책은 칸 안의 Esc·기능 키·Alt 조합을 명령으로 보내려 하지만 대화상자가 먼저 삼킨다.
        const luil::ui_element* const pattern { frame->tree->find(luil::ui_element_id { kind_rules_pattern, std::u8string { rules_pattern_owner } }) };
        WSC_CHECK(pattern != nullptr);
        if (pattern != nullptr)
        {
            const luil::rect_f box { pattern->bounds() };
            const float x { box.x + box.width / 2.0f };
            const float y { box.y + box.height / 2.0f };
            const std::chrono::steady_clock::time_point start {};
            static_cast<void>(controller.process(luil::pointer_pressed_event { x, y, luil::pointer_button::left, start }));
            static_cast<void>(controller.process(luil::pointer_released_event { x, y, luil::pointer_button::left, start + std::chrono::milliseconds { 40 } }));
            WSC_CHECK(controller.snapshot().focused == luil::ui_element_id(kind_rules_pattern, std::u8string { rules_pattern_owner }));
            WSC_CHECK_EQ(std::size_t { 0 }, commands_in(key(luil::key_code::f5)));
            WSC_CHECK_EQ(std::size_t { 0 }, commands_in(key(luil::key_code::arrow_up, false, true)));
            WSC_CHECK_EQ(std::size_t { 0 }, commands_in(key(luil::key_code::delete_forward)));
            const std::vector<luil::input_action> field_escape { key(luil::key_code::escape) };
            WSC_CHECK_EQ(std::size_t { 0 }, commands_in(field_escape));
            WSC_CHECK(has(field_escape, [](const luil::app_message& message) { return message.get<rules_close_intent>() != nullptr; }));
        }

        // 옮김을 driver에 넣으면 순서가 바뀌고 미리 보기를 다시 센다(작업 영역이 없어 결과는 비어 있다).
        driver.handle(luil::app_message { rules_move_intent { -1 } });
        WSC_CHECK(driver.state().rules->draft.rules.front().id == u8"US-2");
        WSC_CHECK(rules_footer_text(driver.state().settings.user_rules, driver.state().rules->draft, rules_tab::conditions)
            == u8"저장하지 않은 변경 1개 — 조건의 순서를 바꿨습니다. 저장하면 다시 판정합니다."
        );
        // 대화상자가 떠 있는 동안 창 명령은 꺼져 있다(evaluate_command).
        WSC_CHECK(evaluate_command(driver.state(), command_ids::up).enabled == false);
        driver.stop_workers();
    }

    WSC_TEST("rules editor: a new item never reuses an ID that is saved, in the draft, or just deleted")
    {
        rules_editor_state editor {};
        user_rule_set saved {};
        saved.rules = { condition(u8"US-1", user_match_kind::folder_name, u8"out"), condition(u8"US-3", user_match_kind::folder_name, u8"dist") };
        saved.exclusions = { exclusion(u8"EX-2", user_match_kind::relative_path, u8"vendor") };
        // 사본에서 저장된 US-3을 지웠다. 사본 기준으로만 세면 US-2가 되겠지만, 저장본과 지운 항목도 본다.
        editor.draft.rules = { saved.rules.front() };
        editor.deleted = rules_deleted_item { .tab = rules_tab::conditions, .rule = saved.rules.back(), .index = 1 };
        WSC_CHECK(fresh_rule_id(saved, editor) == u8"US-4");
        // 새로 만든(저장 안 한) US-5를 지운 직후에도 그 ID를 다시 쓰지 않는다.
        editor.deleted = rules_deleted_item { .tab = rules_tab::conditions, .rule = condition(u8"US-5", user_match_kind::folder_name, u8"x"), .index = 1 };
        WSC_CHECK(fresh_rule_id(saved, editor) == u8"US-6");
        editor.deleted = rules_deleted_item { .tab = rules_tab::exclusions, .exclusion = saved.exclusions.front(), .index = 0 };
        WSC_CHECK(fresh_exclusion_id(saved, editor) == u8"EX-3");
        editor.deleted.reset();
        WSC_CHECK(fresh_exclusion_id({}, editor) == u8"EX-1");

        // 손대지 않은 새 빈 항목은 바뀐 것으로 세지 않는다(추가하자마자 닫으면 묻지 않는다).
        user_rule_set draft { saved };
        draft.rules.push_back(condition(u8"US-4", user_match_kind::folder_name, u8""));
        draft.exclusions.push_back(exclusion(u8"EX-3", user_match_kind::relative_path, u8""));
        WSC_CHECK(count_rule_changes(saved, draft) == 2);
        WSC_CHECK(count_rule_changes(saved, without_blank_new_items(saved, draft)) == 0);
        draft.rules.back().name = u8"이름만 씀";
        WSC_CHECK(count_rule_changes(saved, without_blank_new_items(saved, draft)) == 1);
    }

    WSC_TEST("driver: delete, add, then undo the delete keeps every ID unique")
    {
        const rules_scratch folder { L"wsc-rules-unique" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        {
            saved_settings settings {};
            settings.user_rules.rules = {
                condition(u8"US-1", user_match_kind::folder_name, u8"out")
                , condition(u8"US-2", user_match_kind::folder_name, u8"dist")
                , condition(u8"US-3", user_match_kind::folder_name, u8"bin")
            };
            settings.user_rules.exclusions = { exclusion(u8"EX-1", user_match_kind::relative_path, u8"vendor") };
            WSC_CHECK(save_settings(options.settings_path, settings, nullptr));
        }
        cleaner_driver driver { options };
        const auto unique_ids = [](const user_rule_set& rules)
        {
            std::set<std::u8string> ids {};
            for (const user_artifact_rule& rule : rules.rules)
                ids.insert(rule.id);
            for (const user_exclusion& item : rules.exclusions)
                ids.insert(item.id);
            return ids.size() == rules.rules.size() + rules.exclusions.size();
        };
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, u8"US-3" } });
        driver.handle(luil::app_message { rules_delete_intent {} });
        driver.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });
        WSC_CHECK(driver.state().rules->selected_rule == u8"US-4");
        driver.handle(luil::app_message { rules_duplicate_intent {} });
        WSC_CHECK(driver.state().rules->selected_rule == u8"US-5");
        driver.handle(luil::app_message { rules_undo_delete_intent {} });
        WSC_CHECK(driver.state().rules->draft.rules.size() == 5);
        WSC_CHECK(unique_ids(driver.state().rules->draft));
        WSC_CHECK(find_user_rule(driver.state().rules->draft, u8"US-3") != nullptr);

        // 예외도 같다.
        driver.handle(luil::app_message { rules_tab_intent { rules_tab::exclusions } });
        driver.handle(luil::app_message { rules_select_intent { rules_tab::exclusions, u8"EX-1" } });
        driver.handle(luil::app_message { rules_delete_intent {} });
        driver.handle(luil::app_message { rules_add_intent { rules_tab::exclusions } });
        WSC_CHECK(driver.state().rules->selected_exclusion == u8"EX-2");
        driver.handle(luil::app_message { rules_undo_delete_intent {} });
        WSC_CHECK(driver.state().rules->draft.exclusions.size() == 2);
        WSC_CHECK(unique_ids(driver.state().rules->draft));
        driver.stop_workers();
    }

    WSC_TEST("driver: closing the window with unsaved rules asks first and only then lets the app end")
    {
        const rules_scratch folder { L"wsc-rules-window-close" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        // 대화상자가 없으면 닫힘 훅이 없다(바로 끝난다).
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame != nullptr && static_cast<bool>(frame->close) == false);
        }
        // 추가하자마자 닫기는 묻지 않는다(손대지 않은 새 빈 항목).
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::add_rule } } });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame != nullptr && static_cast<bool>(frame->close) == false);
        }
        driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });
        WSC_CHECK(driver.state().modal == modal_kind::none);

        // 쓴 것이 있으면 frame이 닫힘 훅을 단다. 훅은 창 닫기 요청을 낸다.
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::add_rule } } });
        type_pattern(driver, u8"gen-out");
        const std::shared_ptr<const luil::ui_frame> dirty { driver.make_frame() };
        WSC_CHECK(dirty != nullptr && static_cast<bool>(dirty->close));
        if (dirty != nullptr && dirty->close)
        {
            const luil::input_action action { dirty->close() };
            const luil::app_message* const message { std::get_if<luil::app_message>(&action) };
            WSC_CHECK(message != nullptr && message->get<window_close_request_intent>() != nullptr);
        }
        // 요청은 묻는 상자를 띄우고 끝내지 않는다(종료 신호와 다르다).
        driver.handle(luil::app_message { window_close_request_intent {} });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->confirm_close);
        WSC_CHECK(driver.shutdown_completed() == false);
        // "취소"는 대화상자로 돌아가고 사본을 지킨다.
        driver.handle(luil::app_message { rules_close_intent { rules_close::keep } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->confirm_close == false);
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->draft.rules.size() == 1);
        // 다시 닫기 → "저장 안 함"은 사본을 버리고 대화상자를 닫는다(앱 끝내기는 UI 명령으로 나간다). 설정 파일은 그대로다.
        driver.handle(luil::app_message { window_close_request_intent {} });
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
        WSC_CHECK(driver.state().modal == modal_kind::none);
        WSC_CHECK(load_settings(options.settings_path).settings.user_rules.rules.empty());

        // 빠른 지정은 쓴 글이 없으면 묻지 않고, 직접 입력이나 이름이 있으면 묻는다.
        quick_rule_state quick {};
        WSC_CHECK(quick_rule_has_typed(quick) == false);
        quick.name.text = u8"내 산출물";
        WSC_CHECK(quick_rule_has_typed(quick));
        driver.stop_workers();
    }

    WSC_TEST("presentation: Enter in the built-in rule search stays in the field and does not save")
    {
        const rules_scratch folder { L"wsc-rules-search-enter" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_rules_intent { rules_tab::builtin, {} } });
        // 스위치 하나를 바꿔 사본을 더럽힌다.
        driver.handle(luil::app_message { rules_set_enabled_intent { rules_tab::builtin, u8"CM-06", false } });
        WSC_CHECK(count_rule_changes(driver.state().settings.user_rules, driver.state().rules->draft) == 1);
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        WSC_CHECK(frame != nullptr && frame->tree != nullptr);
        if (frame == nullptr || frame->tree == nullptr)
            return;
        cleaner_policy policy {};
        luil::interaction_controller controller { &policy };
        controller.set_tree(frame->tree);
        const luil::ui_element* const search { frame->tree->find(luil::ui_element_id { kind_rules_search, u8"rules-search" }) };
        WSC_CHECK(search != nullptr);
        if (search == nullptr)
            return;
        const luil::rect_f box { search->bounds() };
        const std::chrono::steady_clock::time_point start {};
        static_cast<void>(controller.process(luil::pointer_pressed_event { box.x + box.width / 2.0f, box.y + box.height / 2.0f, luil::pointer_button::left, start }));
        static_cast<void>(controller.process(luil::pointer_released_event { box.x + box.width / 2.0f, box.y + box.height / 2.0f, luil::pointer_button::left, start + std::chrono::milliseconds { 40 } }));
        WSC_CHECK(controller.snapshot().focused == luil::ui_element_id(kind_rules_search, u8"rules-search"));
        const auto saves = [](const std::vector<luil::input_action>& actions)
        {
            return std::ranges::any_of(actions, [](const luil::input_action& action)
            {
                const luil::app_message* const message { std::get_if<luil::app_message>(&action) };
                const rules_close_intent* const close { message != nullptr ? message->get<rules_close_intent>() : nullptr };
                return close != nullptr && close->close == rules_close::save;
            });
        };
        luil::key_pressed_event enter {};
        enter.key = luil::key_code::enter;
        WSC_CHECK(saves(controller.process(enter)) == false);
        // Ctrl+Enter는 그대로 저장이다.
        enter.control = true;
        WSC_CHECK(saves(controller.process(enter)));
        driver.stop_workers();
    }

    WSC_TEST("driver: Space flips the item selected now, not the one drawn in the last frame")
    {
        const rules_scratch folder { L"wsc-rules-space" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        {
            saved_settings settings {};
            settings.user_rules.rules = { condition(u8"US-1", user_match_kind::folder_name, u8"out"), condition(u8"US-2", user_match_kind::folder_name, u8"dist") };
            WSC_CHECK(save_settings(options.settings_path, settings, nullptr));
        }
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, u8"US-1" } });
        // 새 frame 전에 ↓와 Space가 잇달아 온다. Space는 옮긴 뒤의 US-2를 끈다.
        driver.handle(luil::app_message { rules_select_intent { rules_tab::conditions, u8"US-2" } });
        driver.handle(luil::app_message { rules_toggle_selected_intent { rules_tab::conditions } });
        WSC_CHECK(find_user_rule(driver.state().rules->draft, u8"US-1")->enabled);
        WSC_CHECK(find_user_rule(driver.state().rules->draft, u8"US-2")->enabled == false);
        // Space를 두 번 누르면 두 번 바뀐다(되돌아온다).
        driver.handle(luil::app_message { rules_toggle_selected_intent { rules_tab::conditions } });
        WSC_CHECK(find_user_rule(driver.state().rules->draft, u8"US-2")->enabled);
        // 기본 규칙 표도 같다. 보호(P) 규칙은 꺼지지 않는다.
        driver.handle(luil::app_message { rules_tab_intent { rules_tab::builtin } });
        driver.handle(luil::app_message { rules_select_intent { rules_tab::builtin, u8"CM-06" } });
        driver.handle(luil::app_message { rules_toggle_selected_intent { rules_tab::builtin } });
        driver.handle(luil::app_message { rules_toggle_selected_intent { rules_tab::builtin } });
        driver.handle(luil::app_message { rules_toggle_selected_intent { rules_tab::builtin } });
        WSC_CHECK(std::ranges::find(driver.state().rules->draft.disabled_rules, std::u8string { u8"CM-06" }) != driver.state().rules->draft.disabled_rules.end());
        driver.handle(luil::app_message { rules_select_intent { rules_tab::builtin, u8"PR-01" } });
        driver.handle(luil::app_message { rules_toggle_selected_intent { rules_tab::builtin } });
        WSC_CHECK(std::ranges::find(driver.state().rules->draft.disabled_rules, std::u8string { u8"PR-01" }) == driver.state().rules->draft.disabled_rules.end());
        driver.stop_workers();
    }

    WSC_TEST("driver: opening the rules dialog from settings hands a save failure to the retry toast")
    {
        const rules_scratch folder { L"wsc-rules-from-settings" };
        put_file(folder.path() / L"blocker", "x");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"blocker" / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::settings } } });
        WSC_CHECK(driver.state().modal == modal_kind::settings);
        driver.handle(luil::app_message { settings_switch_intent { settings_switch::hide_protected_rows, true } });
        WSC_CHECK(driver.state().settings_save_error.empty() == false);
        WSC_CHECK(std::ranges::none_of(driver.state().toasts, [](const app_toast& toast) { return toast.action == toast_action::retry_save; }));
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, {} } });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        WSC_CHECK(std::ranges::any_of(driver.state().toasts, [](const app_toast& toast) { return toast.action == toast_action::retry_save; }));
        driver.stop_workers();
    }

    WSC_TEST("driver: a folder pick answered after the rules dialog closed does not open a workspace")
    {
        const rules_scratch folder { L"wsc-rules-late-pick" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_rules_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(workspace.native()) } });
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        const std::u8string opened { driver.state().workspace_path };
        const std::u8string browse { driver.state().settings.last_browse_folder };
        driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::manage_rules } } });
        driver.handle(luil::app_message { rules_add_intent { rules_tab::exclusions } });
        driver.handle(luil::app_message { rules_pick_folder_intent { true } });
        WSC_CHECK(driver.state().file_dialog.has_value());
        const std::uint64_t id { driver.state().file_dialog.has_value() ? driver.state().file_dialog->id : 0 };
        // 고르는 사이 대화상자가 닫혔다(UIA Invoke). 요청도 거둔다.
        driver.handle(luil::app_message { rules_close_intent { rules_close::cancel } });
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
        WSC_CHECK(driver.state().modal == modal_kind::none);
        WSC_CHECK(driver.state().file_dialog.has_value() == false);
        luil::file_dialog_result result {};
        result.id = id;
        result.status = luil::file_dialog_status::chosen;
        result.paths.push_back(to_utf8((workspace / L"out").native()));
        driver.handle(luil::app_message { result });
        WSC_CHECK(driver.state().workspace_path == opened);
        WSC_CHECK(driver.state().stage == app_stage::main);
        WSC_CHECK(driver.state().settings.last_browse_folder == browse);
        driver.stop_workers();
    }

    WSC_TEST("rules dialog: at the smallest window the form keeps its room before the preview and list do")
    {
        const rules_scratch folder { L"wsc-rules-narrow" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        const auto measure = [&driver](const float width, const float height)
        {
            driver.handle(luil::app_message { metrics_intent { width, height, 1.0f } });
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            struct widths
            {
                float form { 0.0f };
                float list { 0.0f };
                float preview { 0.0f };
                float kind { 0.0f };
            };
            widths result {};
            if (frame == nullptr || frame->tree == nullptr)
                return result;
            const luil::ui_tree& tree { *frame->tree };
            if (const luil::ui_element* const form { tree.find(luil::ui_element_id { kind_layout, u8"rules-form" }) }; form != nullptr)
                result.form = form->bounds().width;
            if (const luil::ui_element* const list { tree.find(luil::ui_element_id { kind_panel, u8"rules-list-panel" }) }; list != nullptr)
                result.list = list->bounds().width;
            if (const luil::ui_element* const preview { tree.find(luil::ui_element_id { kind_panel, u8"rules-preview-panel" }) }; preview != nullptr)
                result.preview = preview->bounds().width;
            if (const luil::ui_element* const kind { tree.find(luil::ui_element_id { luil::ui_element_kind::choice_group, u8"rules-kind" }) }; kind != nullptr)
                result.kind = kind->bounds().width;
            return result;
        };
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, {} } });
        driver.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });

        // 넉넉한 창(대화상자 1080)은 목록 260을 지키고 미리 보기만 조금 내준다.
        const auto wide { measure(1600.0f, 900.0f) };
        WSC_CHECK(wide.list == 260.0f);
        WSC_CHECK(wide.preview >= 270.0f && wide.preview <= 320.0f);
        WSC_CHECK(wide.form >= 540.0f);
        // 최소 창(960×600)은 미리 보기, 그다음 목록을 줄여 폼 열에 자리를 남긴다.
        const auto narrow { measure(960.0f, 600.0f) };
        WSC_CHECK(narrow.preview >= 190.0f && narrow.preview < 320.0f);
        WSC_CHECK(narrow.list >= 200.0f && narrow.list < 260.0f);
        WSC_CHECK(narrow.form >= 520.0f);
        // 칸마다 좌우 14를 비우고도 "안에 든 파일"(12px 한글 다섯 자 + 공백 둘, 화면에서 잰 폭 약 66)이 드는 폭이다.
        WSC_CHECK(wide.kind >= 4.0f * (28.0f + 70.0f) + 10.0f);
        WSC_CHECK(narrow.kind >= 4.0f * (28.0f + 70.0f) + 10.0f);
        // 탭 줄 끝의 ⓘ와 기본 규칙 탭의 "모두 켜기"가 대화상자(창 960 − 여백 32 = 928, 왼쪽 16부터) 안에 든다.
        const auto right_of = [&driver](const luil::ui_element_id& id)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            if (frame == nullptr || frame->tree == nullptr)
                return 0.0f;
            const luil::ui_element* const element { frame->tree->find(id) };
            return element != nullptr ? element->bounds().x + element->bounds().width : 0.0f;
        };
        const float info_right { right_of(luil::ui_element_id { kind_mark, u8"rules-priority-info" }) };
        WSC_CHECK(info_right > 0.0f && info_right <= 16.0f + 928.0f);
        driver.handle(luil::app_message { rules_tab_intent { rules_tab::builtin } });
        const float enable_right { right_of(luil::ui_element_id { kind_button, u8"rules-enable-all" }) };
        WSC_CHECK(enable_right > 0.0f && enable_right <= 16.0f + 928.0f);
    }

    WSC_TEST("rules dialog: a path separator in a name pattern offers the switch to a relative path")
    {
        const rules_scratch folder { L"wsc-rules-relative-link" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, {} } });
        driver.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });
        type_pattern(driver, u8"out\\gen");
        const auto link_shown = [&driver]()
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            if (frame == nullptr || frame->tree == nullptr)
                return false;
            const luil::ui_element* const link { frame->tree->find(luil::ui_element_id { kind_button, u8"rules-to-relative" }) };
            return link != nullptr && link->accessibility().name == u8"상대 경로로 바꾸기";
        };
        WSC_CHECK(link_shown());
        // 링크가 내는 것과 같은 intent로 바꾸면 패턴은 그대로이고 오류와 링크가 사라진다.
        driver.handle(luil::app_message { rules_set_kind_intent { user_match_kind::relative_path } });
        const user_artifact_rule* const rule { find_user_rule(driver.state().rules->draft, driver.state().rules->selected_rule) };
        WSC_CHECK(rule != nullptr && rule->kind == user_match_kind::relative_path && rule->pattern == u8"out\\gen");
        WSC_CHECK(link_shown() == false);
        // 처음부터 체크는 켜진 채로 만든다(빠른 지정의 조건과 같은 기본값).
        WSC_CHECK(rule != nullptr && rule->default_checked);
    }

    WSC_TEST("presentation: a dialog's scrim covers the menu bar row and the dialog centers below the caption")
    {
        const rules_scratch folder { L"wsc-rules-scrim" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, {} } });
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        WSC_CHECK(frame != nullptr && frame->tree != nullptr);
        if (frame == nullptr || frame->tree == nullptr)
            return;
        const luil::ui_element* const bar { frame->tree->find(luil::ui_element_id { kind_panel, u8"menu-bar-panel" }) };
        const luil::ui_element* const host { frame->tree->find(luil::ui_element_id { luil::ui_element_kind::modal_host, u8"rules" }) };
        WSC_CHECK(bar != nullptr && host != nullptr);
        if (bar == nullptr || host == nullptr)
            return;
        WSC_CHECK(host->bounds().y <= bar->bounds().y);
        WSC_CHECK(host->bounds().y + host->bounds().height == 800.0f);
    }

    WSC_TEST("presentation: an empty table says why and offers the next step")
    {
        const rules_scratch folder { L"wsc-empty-table" };
        const std::filesystem::path workspace { folder.path() / L"proj" };
        make_rules_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(workspace.native()) } });
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        const auto label = [&driver](const std::u8string_view owner)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            if (frame == nullptr || frame->tree == nullptr)
                return std::u8string {};
            const luil::ui_element* const element { frame->tree->find(luil::ui_element_id { kind_label, std::u8string { owner } }) };
            return element != nullptr ? element->accessibility().name : std::u8string {};
        };
        WSC_CHECK(label(u8"artifact-empty-title").empty());

        // 검색으로 비면 "맞는 항목이 없습니다"와 검색어, "거르기 풀기"는 검색과 강조를 모두 푼다.
        luil::text_edit_request insert {};
        insert.target = target_search;
        insert.command = luil::text::text_edit_command::insert;
        insert.text = u8"zzz";
        driver.handle(luil::app_message { text_edit_intent { insert } });
        WSC_CHECK(label(u8"artifact-empty-title") == u8"맞는 항목이 없습니다");
        WSC_CHECK(label(u8"artifact-empty-text").find(u8"zzz") != std::u8string::npos);
        WSC_CHECK(artifact_count_text(driver.state()) == u8"0 / " + format_count(driver.state().totals.candidate_count));
        driver.handle(luil::app_message { clear_filters_intent {} });
        WSC_CHECK(driver.state().search.text.empty() && driver.state().highlight == 0);
        WSC_CHECK(label(u8"artifact-empty-title").empty());
        driver.stop_workers();

        // 후보가 아예 없으면 "정리 후보가 없습니다"와 "정리 조건 추가…"다.
        const std::filesystem::path bare { folder.path() / L"bare" };
        put_file(bare / L"src" / L"main.cpp", "int main() {}");
        cleaner_driver empty_driver { options };
        empty_driver.handle(luil::app_message { open_workspace_intent { to_utf8(bare.native()) } });
        WSC_CHECK(settle(empty_driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        const std::shared_ptr<const luil::ui_frame> frame { empty_driver.make_frame() };
        WSC_CHECK(frame != nullptr && frame->tree != nullptr);
        if (frame != nullptr && frame->tree != nullptr)
        {
            const luil::ui_element* const title { frame->tree->find(luil::ui_element_id { kind_label, u8"artifact-empty-title" }) };
            WSC_CHECK(title != nullptr && title->accessibility().name == u8"정리 후보가 없습니다");
            WSC_CHECK(frame->tree->find(luil::ui_element_id { kind_button, u8"artifact-empty-add" }) != nullptr);
        }
        empty_driver.stop_workers();
    }

    WSC_TEST("rules dialog: a built-in search with no match says so instead of an empty table")
    {
        const rules_scratch folder { L"wsc-builtin-empty" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_rules_intent { rules_tab::builtin, {} } });
        luil::text_edit_request insert {};
        insert.target = target_rules_search;
        insert.command = luil::text::text_edit_command::insert;
        insert.text = u8"없는규칙";
        driver.handle(luil::app_message { text_edit_intent { insert } });
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        WSC_CHECK(frame != nullptr && frame->tree != nullptr);
        if (frame == nullptr || frame->tree == nullptr)
            return;
        const luil::ui_element* const title { frame->tree->find(luil::ui_element_id { kind_label, u8"rules-builtin-empty-title" }) };
        WSC_CHECK(title != nullptr && title->accessibility().name == u8"맞는 기본 규칙이 없습니다");
        const luil::ui_element* const text { frame->tree->find(luil::ui_element_id { kind_label, u8"rules-builtin-empty-text" }) };
        WSC_CHECK(text != nullptr && text->accessibility().name.find(u8"없는규칙") != std::u8string::npos);
    }

    WSC_TEST("toasts: an undo a dialog would ignore shows no button until the dialog closes")
    {
        app_state state {};
        state.modal = modal_kind::none;
        WSC_CHECK(toast_action_blocked(state, toast_action::undo_rules_save) == false);
        state.modal = modal_kind::rules;
        WSC_CHECK(toast_action_blocked(state, toast_action::undo_rules_save));
        WSC_CHECK(toast_action_blocked(state, toast_action::undo_checks));
        WSC_CHECK(toast_action_blocked(state, toast_action::undo_judgment));
        WSC_CHECK(toast_action_blocked(state, toast_action::retry_save) == false);
        WSC_CHECK(toast_action_blocked(state, toast_action::forget_recent));
        // 설정 위에서는 설정의 되돌리기만 받는다.
        state.modal = modal_kind::settings;
        WSC_CHECK(toast_action_blocked(state, toast_action::undo_judgment) == false);
        WSC_CHECK(toast_action_blocked(state, toast_action::undo_recents_clear) == false);
        WSC_CHECK(toast_action_blocked(state, toast_action::undo_builtin_rules));

        // 화면: 막힌 동작의 단추는 세우지 않는다. 보조 기술에 "되돌리기"가 없다.
        const auto has_undo_button = [](const app_state& value)
        {
            const luil::ui_tree tree { luil::make_arranged_tree(build_toast_stack(value), { 0.0f, 0.0f, 420.0f, 200.0f }, 1.0f) };
            bool found { false };
            const std::function<void(const luil::ui_element&)> walk = [&](const luil::ui_element& element)
            {
                if (element.accessibility().name == u8"되돌리기")
                    found = true;
                for (const std::unique_ptr<luil::ui_element>& child : element.children())
                    walk(*child);
            };
            if (tree.root() != nullptr)
                walk(*tree.root());
            return found;
        };
        app_toast toast {};
        toast.id = 7;
        toast.text = u8"규칙을 저장했습니다";
        toast.action = toast_action::undo_rules_save;
        toast.action_label = u8"되돌리기";
        toast.shown_at = std::chrono::steady_clock::now();
        toast.duration = std::chrono::milliseconds { 8000 };
        state.toasts.push_back(toast);
        state.modal = modal_kind::rules;
        WSC_CHECK(has_undo_button(state) == false);
        state.modal = modal_kind::none;
        WSC_CHECK(has_undo_button(state));
    }

    WSC_TEST("driver: the recent list is not changed from under an open dialog")
    {
        const rules_scratch folder { L"wsc-recent-modal" };
        const std::filesystem::path workspace { folder.path() / L"proj" };
        make_rules_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { open_workspace_intent { to_utf8(workspace.native()) } });
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.classes != nullptr; }));
        WSC_CHECK(driver.state().settings.recents.size() == 1);
        if (driver.state().settings.recents.empty())
        {
            driver.stop_workers();
            return;
        }
        const std::u8string path { driver.state().settings.recents.front().path };
        driver.handle(luil::app_message { settings_intent {} });
        WSC_CHECK(driver.state().modal == modal_kind::settings);
        driver.handle(luil::app_message { pin_recent_intent { path, true } });
        driver.handle(luil::app_message { forget_recent_intent { path } });
        WSC_CHECK(driver.state().settings.recents.size() == 1);
        WSC_CHECK(driver.state().settings.recents.empty() == false && driver.state().settings.recents.front().pinned == false);
        // 대화상자를 닫으면 같은 누름이 듣는다.
        driver.handle(luil::app_message { close_settings_intent {} });
        driver.handle(luil::app_message { forget_recent_intent { path } });
        WSC_CHECK(driver.state().settings.recents.empty());
        driver.stop_workers();
    }
}
