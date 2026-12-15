#include "test_support.h"
#include "classifier_test_tree.h"

#include "domain/classifier.h"
#include "domain/delete_plan.h"
#include "infrastructure/win32/settings_store.h"
#include "presentation/app_state.h"
#include "presentation/cleaner_driver.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/quick_rule.h"
#include "presentation/treemap_model.h"
#include "presentation/ui/treemap_element.h"
#include "presentation/views/delete_dialogs.h"
#include "presentation/views/quick_rule_dialog.h"
#include "presentation/views/result_card.h"
#include "presentation/views/rules_dialog.h"
#include "presentation/views/settings_dialog.h"
#include "presentation/views/toasts.h"
#include "presentation/views/view_parts.h"

#include "luil/text/fonts.h"
#include "luil/theme/ui_style.h"
#include "luil/ui/draw_primitives.h"
#include "luil/ui/text_block.h"
#include "luil/ui/ui_interaction.h"
#include "luil/ui/ui_tree.h"
#include "luil/ui/virtual_list_element.h"

// 앞 판 luil의 화면 밖 그리기는 공개 API에 없었다. snapshot_tests.cpp처럼 비공개 `draw_frame`과 글꼴 등록을 읽는다(앱 시험만 쓴다).
//  - luil 7695e7d에 공개 `render_frame`(luil/app/frame_render.h)이 생겼으나 코드 글꼴을 정하는 `set_configured_fonts`는 여전히
//    비공개다. 앱은 아직 쓰지 않는다 — 시안·결정이 먼저다.
#include "host/font_registry.h"
#include "host/frame_state.h"

#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <process.h>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>

// 적용 범위 줄의 긴 경로 test다. 경로가 길면 가운데를 줄여 끝 이름(작업 영역·연 폴더)이 보여야 한다.
//  - 끝 이름의 마지막 한 글자만 다른 두 경로로 같은 화면을 짓고 화면 밖에 그려, 경로 글 자리의 픽셀을 견준다.
//    끝을 줄이면 두 경로가 같은 앞부분과 "…"로 그려져 픽셀이 같다. 끝 이름이 남으면 마지막 글자가 달라 픽셀이 다르다.
//  - 경로가 자리에 다 들어가면 어느 쪽으로 줄여도 끝이 보여 견주기가 헛돈다. 그래서 경로가 자리보다 긴지 먼저 본다.
//  - 끝 이름이 보이는 것만으로는 가운데 줄임과 앞 줄임이 갈리지 않는다. 그래서 요소를 따로 그려 앞·가운데·끝의 한 글자만 다른
//    경로를 견준다(앞과 끝은 보이고 가운데는 줄어야 한다).
//  - 글꼴은 이 실행이 이미 쓰는 것이다(배치가 잰 것과 같다). 전역 글꼴 목록·대체 글꼴을 바꾸면 뒤 test의 재기가 달라진다.
//    그래서 글자 폭이 앱과 다르다. 한글 대체 글꼴이 없어 머리글은 .notdef 폭이고, 고정폭 글도 UI 글꼴로 그린다.
//    앱 글꼴에서 경로 자리에 몇 글자가 남는지(긴 머리글의 잠긴 안내 등)는 이 test가 아니라 실제 앱 화면으로 본다.
//  - 알림은 줄이지 않고 줄을 바꿔 끝을 남긴다(세 줄까지, 높이는 줄 수만큼). 같은 견주기로 끝 이름이 그려졌는지 보고, 두 줄에
//    드는 경로를 써서 세 줄 상한의 끝 줄임이 견주기를 헛돌게 하지 않는다.
namespace wsc {
    namespace {
        class elision_scratch
        {
        public:
            explicit elision_scratch(const std::wstring_view name)
            {
                static int counter { 0 };
                path_ = std::filesystem::temp_directory_path()
                    / (std::wstring { name } + L"-" + std::to_wstring(_getpid()) + L"-" + std::to_wstring(++counter))
                ;
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
                std::filesystem::create_directories(path_, error);
            }

            elision_scratch(const elision_scratch&) = delete;
            elision_scratch& operator=(const elision_scratch&) = delete;

            ~elision_scratch()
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

        // 경로를 길게 하는 부모 폴더 둘이다. 디스크에 만드는 경로는 파일까지 MAX_PATH(260) 안에 든다.
        [[nodiscard]] std::filesystem::path long_parent(const std::filesystem::path& base)
        {
            return base / L"a-long-parent-folder-name-that-pushes-the-path-past-the-hint" / L"another-deeply-nested-folder-with-a-long-name";
        }

        // CMake 작업 영역 하나다. .vs는 예외로 지정할 수 있는 후보다.
        void make_workspace(const std::filesystem::path& root)
        {
            put_file(root / L"CMakeLists.txt", "project(app)");
            put_file(root / L".vs" / L"Browse.VC.db", std::string(9000, 'v'));
            put_file(root / L"out" / L"gen" / L"app.bin", std::string(6000, 'a'));
            put_file(root / L"src" / L"main.cpp", "int main() {}");
        }

        [[nodiscard]] bool settle(cleaner_driver& driver, const std::function<bool(const app_state&)>& done)
        {
            for (int round { 0 }; round < 1000; ++round)
            {
                driver.handle(luil::app_message { relay_drain_intent {} });
                driver.tick(std::chrono::steady_clock::now());
                if (done(driver.state()))
                    return true;
                std::this_thread::sleep_for(std::chrono::milliseconds { 10 });
            }
            return false;
        }

        [[nodiscard]] bool open_and_wait(cleaner_driver& driver, const std::filesystem::path& root, const open_mode mode)
        {
            driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), mode } });
            return settle(driver, [mode](const app_state& state)
                {
                    return state.stage == app_stage::main
                        && state.classes != nullptr
                        && state.row_items != nullptr
                        && (mode == open_mode::workspace || state.overview != nullptr)
                    ;
                }
            );
        }

        void run(cleaner_driver& driver, const std::u8string_view id)
        {
            driver.handle(luil::app_message { run_command_intent { std::u8string { id } } });
        }

        // 창 크기(논리 픽셀)와 배율이다. 넓은 창의 1배와 좁은 창의 1.5배를 본다.
        struct window_case
        {
            float width { 1280.0f };
            float height { 800.0f };
            float scale { 1.0f };
        };

        constexpr window_case window_cases[] {
            { 1280.0f, 800.0f, 1.0f }
            , { 960.0f, 600.0f, 1.5f }
        };

        void set_window(cleaner_driver& driver, const window_case& value)
        {
            driver.handle(luil::app_message { metrics_intent { value.width * value.scale, value.height * value.scale, value.scale } });
        }

        // owner가 같은 첫 요소다(종류와 상관없이). 고치기 전에는 글 한 줄, 고친 뒤에는 머리글과 경로를 담은 줄이다.
        [[nodiscard]] const luil::ui_element* find_owner(const luil::ui_element& element, const std::u8string_view owner)
        {
            if (element.id().owner == owner)
                return &element;
            for (const std::unique_ptr<luil::ui_element>& child : element.children())
            {
                if (const luil::ui_element* const found { find_owner(*child, owner) }; found != nullptr)
                    return found;
            }
            return nullptr;
        }

        [[nodiscard]] const luil::ui_element* find_owner(const luil::ui_frame& frame, const std::u8string_view owner)
        {
            if (frame.tree == nullptr || frame.tree->root() == nullptr)
                return nullptr;
            return find_owner(*frame.tree->root(), owner);
        }

        [[nodiscard]] SkTypeface* codicon_typeface()
        {
            static const sk_sp<SkTypeface> face { luil::load_typeface_file(std::filesystem::path { WSC_CODICON_FONT }) };
            return face.get();
        }

        // 그린 요소 자리와 그 픽셀이다(물리 픽셀).
        struct drawn_region
        {
            luil::rect_f bounds {};
            std::vector<std::uint32_t> pixels {};
        };

        // tree를 창과 같은 차례로 화면 밖에 그리고(width·height는 물리 픽셀), box 자리(물리 픽셀)의 픽셀을 돌려준다.
        [[nodiscard]] drawn_region capture(
            const luil::ui_tree& tree
            , const luil::ui_style* const style
            , const int width
            , const int height
            , const float scale
            , const luil::rect_f& box
        )
        {
            const sk_sp<SkTypeface> ui { luil::configured_ui_typeface() };
            const sk_sp<SkTypeface> code { luil::configured_code_typeface() };
            luil::frame_state state {};
            state.width = width;
            state.height = height;
            state.dpi_scale = scale;
            state.theme = luil::color_theme::dark;
            state.style = style;
            state.tree = &tree;
            state.code_typeface = code.get();

            SkBitmap bitmap {};
            bitmap.allocN32Pixels(width, height);
            SkCanvas canvas { bitmap };
            luil::draw_frame(canvas, codicon_typeface(), ui.get(), state);

            drawn_region region {};
            region.bounds = box;
            const int left { std::max(0, static_cast<int>(std::floor(region.bounds.x))) };
            const int top { std::max(0, static_cast<int>(std::floor(region.bounds.y))) };
            const int right { std::min(width, static_cast<int>(std::ceil(region.bounds.x + region.bounds.width))) };
            const int bottom { std::min(height, static_cast<int>(std::ceil(region.bounds.y + region.bounds.height))) };
            for (int y { top }; y < bottom; ++y)
            {
                for (int x { left }; x < right; ++x)
                    region.pixels.push_back(*bitmap.getAddr32(x, y));
            }
            return region;
        }

        [[nodiscard]] drawn_region capture(
            const luil::ui_tree& tree
            , const luil::ui_style* const style
            , const int width
            , const int height
            , const float scale
            , const luil::ui_element& element
        )
        {
            return capture(tree, style, width, height, scale, element.bounds());
        }

        // 지금 frame의 주 tree를 그리고 owner 요소 자리의 픽셀을 돌려준다. 요소가 없으면 빈 값이다.
        [[nodiscard]] std::optional<drawn_region> draw_region(cleaner_driver& driver, const window_case& value, const std::u8string_view owner)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            if (frame == nullptr || frame->tree == nullptr)
                return std::nullopt;
            const luil::ui_element* const element { find_owner(*frame, owner) };
            if (element == nullptr)
                return std::nullopt;
            const int width { static_cast<int>(value.width * value.scale + 0.5f) };
            const int height { static_cast<int>(value.height * value.scale + 0.5f) };
            return capture(*frame->tree, frame->style.get(), width, height, value.scale, *element);
        }

        // 요소 하나를 width×height(논리 픽셀) 자리에 내장 스타일로 배치해 그리고, owner 요소 자리의 픽셀을 돌려준다.
        [[nodiscard]] std::optional<drawn_region> draw_alone(
            std::unique_ptr<luil::ui_element> root
            , const float width
            , const float height
            , const float scale
            , const std::u8string_view owner
        )
        {
            const luil::ui_tree tree { luil::make_arranged_tree(std::move(root), { 0.0f, 0.0f, width * scale, height * scale }, scale) };
            if (tree.root() == nullptr)
                return std::nullopt;
            const luil::ui_element* const element { find_owner(*tree.root(), owner) };
            if (element == nullptr)
                return std::nullopt;
            return capture(tree, nullptr, static_cast<int>(std::ceil(width * scale)), static_cast<int>(std::ceil(height * scale)), scale, *element);
        }

        // 한 곳만 다른 두 그림이다. 자리가 같고(같은 배치) 비지 않았는지 본다. different면 픽셀이 달라야 하고(다른 곳이 그려졌다),
        // 아니면 같아야 한다(다른 곳이 줄어 그려지지 않았다).
        void check_pixels(const std::optional<drawn_region>& first, const std::optional<drawn_region>& second, const bool different)
        {
            WSC_CHECK(first.has_value() && second.has_value());
            if (first.has_value() == false || second.has_value() == false)
                return;
            WSC_CHECK(std::abs(first->bounds.x - second->bounds.x) < 0.01f);
            WSC_CHECK(std::abs(first->bounds.y - second->bounds.y) < 0.01f);
            WSC_CHECK(std::abs(first->bounds.width - second->bounds.width) < 0.01f);
            WSC_CHECK(std::abs(first->bounds.height - second->bounds.height) < 0.01f);
            WSC_CHECK(first->pixels.empty() == false);
            WSC_CHECK((first->pixels != second->pixels) == different);
        }

        // 끝 이름만 다른 두 그림이다. 픽셀이 달라야 끝 이름이 그려진 것이다.
        void check_tail_drawn(const std::optional<drawn_region>& first, const std::optional<drawn_region>& second)
        {
            check_pixels(first, second, true);
        }

        // 경로가 그 자리에 다 들어가지 않는지 본다. 들어가면 견주기가 줄임을 시험하지 못한다.
        //  - 시험 실행의 UI 글꼴로 잰다. 이 실행은 code 면을 정하지 않아 고정폭 글도 같은 글꼴로 그리므로 그리는 폭과 같다
        //    (앱의 고정폭 글꼴은 더 넓다). 자리보다 1.2배 넘게 길면 끝을 줄일 때 끝 이름 몇 글자가 반드시 지워진다.
        void check_overflows(const std::u8string_view path, const float size, const float scale, const luil::rect_f& box)
        {
            const SkFont font { luil::configured_ui_typeface(), size * scale };
            WSC_CHECK(luil::measure_text(path, font) > box.width * 1.2f);
        }

        // 머리글과 경로를 담은 안내 줄의 짜임이다. 경로는 제 이름과 툴팁이 전체 경로이고 머리글 뒤, 줄 안에서 끝난다.
        // 머리글의 툴팁은 안내 전체이고, 머리글은 줄 높이에 맞춰 선다(큰 글자 크기에서도 위 줄을 덮지 않는다).
        void check_path_hint(const luil::ui_element& root, const std::u8string_view owner, const std::u8string_view prefix, const std::u8string_view path)
        {
            const std::u8string head { std::u8string { owner } + u8"-prefix" };
            const std::u8string tail { std::u8string { owner } + u8"-path" };
            const luil::ui_element* const row { find_owner(root, owner) };
            const luil::ui_element* const label { find_owner(root, head) };
            const luil::ui_element* const text { find_owner(root, tail) };
            WSC_CHECK(row != nullptr && label != nullptr && text != nullptr);
            if (row == nullptr || label == nullptr || text == nullptr)
                return;
            WSC_CHECK(label->accessibility().name == prefix);
            WSC_CHECK(text->accessibility().name == path);
            WSC_CHECK(label->tooltip() == std::u8string { prefix } + u8" " + std::u8string { path });
            WSC_CHECK(text->tooltip() == path);
            WSC_CHECK(label->bounds().width > 0.0f);
            WSC_CHECK(text->bounds().width > 0.0f);
            WSC_CHECK(std::abs(label->bounds().y - row->bounds().y) < 0.01f);
            WSC_CHECK(std::abs(label->bounds().height - row->bounds().height) < 0.01f);
            WSC_CHECK(text->bounds().x >= label->bounds().x + label->bounds().width);
            WSC_CHECK(text->bounds().x + text->bounds().width <= row->bounds().x + row->bounds().width + 0.5f);
        }

        void check_path_hint(const luil::ui_frame& frame, const std::u8string_view owner, const std::u8string_view prefix, const std::u8string_view path)
        {
            WSC_CHECK(frame.tree != nullptr && frame.tree->root() != nullptr);
            if (frame.tree != nullptr && frame.tree->root() != nullptr)
                check_path_hint(*frame.tree->root(), owner, prefix, path);
        }

        // 작업 영역 기준 상대 경로를 길게 하는 두 폴더다(long_parent와 같은 이름). 뒤에 끝 이름을 붙여 쓴다.
        constexpr std::u8string_view long_relative { u8"a-long-parent-folder-name-that-pushes-the-path-past-the-hint\\another-deeply-nested-folder-with-a-long-name" };

        // 요소 하나를 width×height(논리 픽셀) 자리에 배치한 tree다. 툴팁·보조 기술 이름을 본다.
        [[nodiscard]] luil::ui_tree arranged(std::unique_ptr<luil::ui_element> root, const float width, const float height, const float scale = 1.0f)
        {
            return luil::make_arranged_tree(std::move(root), { 0.0f, 0.0f, width * scale, height * scale }, scale);
        }

        [[nodiscard]] const luil::ui_element* find_owner(const luil::ui_tree& tree, const std::u8string_view owner)
        {
            return tree.root() == nullptr ? nullptr : find_owner(*tree.root(), owner);
        }

        // 빠른 지정(예외로 지정) 대화상자의 상태다. covering이 비지 않으면 대상이 그 후보의 안쪽이라 안내 상자가 선다.
        [[nodiscard]] app_state quick_state(const std::u8string& relative, const std::u8string& covering, const std::u8string& save_error = {})
        {
            quick_rule_state quick {};
            quick.kind = quick_rule_kind::exclusion;
            quick.target = relative;
            quick.absolute = u8"D:\\ws\\" + relative;
            quick.workspace = u8"D:\\ws";
            quick.relative = relative;
            quick.leaf = relative.substr(relative.rfind(u8'\\') + 1);
            quick.facts = u8"310 MB · 파일 212개";
            if (covering.empty() == false)
            {
                quick.target_state = quick_rule_target_state::inside_candidate;
                quick.verdict_rule = u8"US-1";
                quick.verdict_grade = confidence::high;
                quick.verdict_class = u8"후보";
                quick.covering = covering;
            }
            quick.counts_ready = true;
            quick.item_id = u8"EX-1";
            quick.save_error = save_error;
            app_state state {};
            state.quick = std::move(quick);
            state.modal = modal_kind::quick_rule;
            return state;
        }

        [[nodiscard]] std::optional<drawn_region> draw_quick(const app_state& state, const window_case& value, const std::u8string_view owner)
        {
            return draw_alone(build_quick_rule_dialog(state, value.width, value.height), value.width, value.height, value.scale, owner);
        }

        // 휴지통으로 이동 확인 창의 상태다. 계획 표의 첫 줄이 path다.
        [[nodiscard]] app_state confirm_state(const std::u8string& path)
        {
            delete_confirm_view confirm {};
            confirm.plan = std::make_shared<const delete_plan>();
            confirm_row row {};
            row.path = path;
            row.bytes = 310ULL * 1024ULL * 1024ULL;
            row.grade = confidence::high;
            confirm.rows.push_back(std::move(row));
            app_state state {};
            state.confirm = std::move(confirm);
            state.modal = modal_kind::confirm_delete;
            return state;
        }

        // 정리 결과 카드의 상태다. 옮긴 항목 하나가 path이고 작업 영역이 workspace다.
        [[nodiscard]] app_state result_state(const std::u8string& path, const std::u8string& workspace)
        {
            delete_result_view result {};
            result_row row {};
            row.path = path;
            row.bytes = 310ULL * 1024ULL * 1024ULL;
            row.outcome = delete_outcome::recycled;
            result.rows.push_back(std::move(row));
            result.moved_count = 1;
            result.moved_bytes = 310ULL * 1024ULL * 1024ULL;
            result.workspace_path = workspace;
            app_state state {};
            state.delete_result = std::move(result);
            return state;
        }

        // 규칙·예외 목록 행 두 줄의 자리(물리 픽셀)마다 픽셀이다. 줄은 18이고 두 줄이 행 가운데에 선다(rules_dialog.cpp list_row_view).
        [[nodiscard]] std::array<std::optional<drawn_region>, 2> draw_row_lines(cleaner_driver& driver, const window_case& value, const std::u8string_view owner)
        {
            std::array<std::optional<drawn_region>, 2> lines {};
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            if (frame == nullptr || frame->tree == nullptr)
                return lines;
            const luil::ui_element* const element { find_owner(*frame, owner) };
            if (element == nullptr)
                return lines;
            const luil::rect_f box { element->bounds() };
            const float line { 18.0f * value.scale };
            const float top { box.y + (box.height - line * 2.0f) / 2.0f };
            const int width { static_cast<int>(value.width * value.scale + 0.5f) };
            const int height { static_cast<int>(value.height * value.scale + 0.5f) };
            lines[0] = capture(*frame->tree, frame->style.get(), width, height, value.scale, luil::rect_f { box.x, top, box.width, line });
            lines[1] = capture(*frame->tree, frame->style.get(), width, height, value.scale, luil::rect_f { box.x, top + line, box.width, line });
            return lines;
        }

        void deliver(cleaner_driver& driver, const std::vector<luil::input_action>& actions)
        {
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                    driver.handle(*message);
            }
        }

        // 그 요소의 가운데를 눌렀다 떼고 나온 앱 메시지를 driver에 넣는다(access_tests.cpp의 click과 같다).
        [[nodiscard]] bool click(cleaner_driver& driver, const luil::ui_element_id& id)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            if (frame == nullptr || frame->tree == nullptr)
                return false;
            const luil::ui_element* const element { frame->tree->find(id) };
            if (element == nullptr)
                return false;
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(frame->tree);
            const luil::rect_f box { element->bounds() };
            const float x { box.x + box.width / 2.0f };
            const float y { box.y + box.height / 2.0f };
            const std::chrono::steady_clock::time_point start {};
            std::vector<luil::input_action> actions { controller.process(luil::pointer_pressed_event { x, y, luil::pointer_button::left, start }) };
            for (luil::input_action& action : controller.process(luil::pointer_released_event { x, y, luil::pointer_button::left, start + std::chrono::milliseconds { 40 } }))
                actions.push_back(std::move(action));
            const bool sent { std::ranges::any_of(actions, [](const luil::input_action& action) { return std::holds_alternative<luil::app_message>(action); }) };
            deliver(driver, actions);
            return sent;
        }

        // 사용자 예외 EX-1이 지키는 깊은 폴더(<first>\another-…\<leaf>, 그 안에 inner)를 손으로 지은 트리에서 칸 하나의 여러 줄
        // 툴팁을 그리고, 셋째 줄(근거·상위 판정) 자리의 픽셀을 돌려준다. 툴팁 내용은 배율 1로 배치된다(make_tile_tooltip).
        //  - inner면 지킨 폴더로 확대해 그 안쪽 칸("상위 <경로>의 판정을 따릅니다")을 보고, 아니면 부모로 확대해 예외 칸 자신
        //    ("EX-1 예외 폴더 · 상대 경로 = <경로>")을 본다.
        //  - artifact면 예외 대신 기본으로 고르지 않는 산출물 조건 US-1이 같은 폴더를 잡는다
        //    ("US-1 산출물 조건 · 손으로 둔 출력 · 상대 경로 = <경로> — 기본으로 고르지 않습니다").
        [[nodiscard]] std::optional<drawn_region> draw_tooltip_note(const std::u8string_view first, const std::u8string_view leaf, const bool inner, const bool artifact = false)
        {
            const std::u8string_view second { u8"another-deeply-nested-folder-with-a-long-name" };
            classifier_test::tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index top { tree.directory(0, first) };
            const node_index middle { tree.directory(top, second) };
            const node_index kept { tree.directory(middle, leaf) };
            const node_index under { tree.directory(kept, u8"inner") };
            tree.file(under, u8"data.bin", 400000);
            const scan_result result { tree.build() };
            const std::u8string parent { std::u8string { first } + u8"\\" + std::u8string { second } };
            const std::u8string key { parent + u8"\\" + std::u8string { leaf } };
            classify_options options {};
            if (artifact)
            {
                user_artifact_rule rule {};
                rule.id = u8"US-1";
                rule.name = u8"손으로 둔 출력";
                rule.kind = user_match_kind::relative_path;
                rule.pattern = key;
                rule.default_checked = false;
                options.user_rules.rules = { rule };
            }
            else
            {
                user_exclusion exclusion {};
                exclusion.id = u8"EX-1";
                exclusion.kind = user_match_kind::relative_path;
                exclusion.pattern = key;
                options.user_rules.exclusions = { exclusion };
            }
            const classification classes { classify(result, options, read_text_file {}) };
            treemap_view view {};
            view.model = build_treemap_model(result, classes, inner ? key : parent, 1200.0f, 800.0f);
            view.tooltip_owner = inner ? key + u8"\\inner" : key;
            const std::u8string owner { view.tooltip_owner };
            const treemap_element map { std::move(view) };
            const luil::ui_element* const tile { find_owner(map, owner) };
            WSC_CHECK(tile != nullptr && tile->tooltip_content() != nullptr && tile->tooltip_content()->content != nullptr);
            if (tile == nullptr || tile->tooltip_content() == nullptr || tile->tooltip_content()->content == nullptr)
                return std::nullopt;
            const std::shared_ptr<const luil::ui_tree> content { tile->tooltip_content()->content };
            if (content->root() == nullptr)
                return std::nullopt;
            const luil::rect_f box { content->root()->bounds() };
            // 툴팁의 폭(248)과 줄 수(셋)는 그대로다.
            WSC_CHECK(std::abs(box.width - 248.0f) < 0.01f);
            WSC_CHECK(std::abs(box.height - 48.0f) < 0.01f);
            return capture(*content, nullptr, static_cast<int>(std::ceil(box.width)), static_cast<int>(std::ceil(box.height)), 1.0f, luil::rect_f { box.x, box.y + 32.0f, box.width, 16.0f });
        }

        // 알림 하나만 든 상태다. action이면 최근 목록의 [빼기]처럼 단추를 단다(글 자리 306, 없으면 376).
        //  - 흐려지지 않게 머무는 시간을 두지 않는다. 0이면 늘 다 보인다(`toast_element::opacity_at`).
        [[nodiscard]] app_state toast_state(const std::u8string_view text, const bool action)
        {
            app_toast toast {};
            toast.id = 7;
            toast.text = std::u8string { text };
            toast.severity = luil::ui_severity::warning;
            if (action)
            {
                toast.action_label = u8"빼기";
                toast.action = toast_action::forget_recent;
            }
            toast.shown_at = std::chrono::steady_clock::now();
            toast.duration = std::chrono::milliseconds { 0 };
            app_state state {};
            state.toasts.push_back(std::move(toast));
            return state;
        }

        // 앱이 짓는 쌓음을 폭 420의 이 높이(논리 픽셀) 자리에 세운다. 세 줄 알림보다 넉넉하다.
        constexpr float toast_room { 240.0f };

        // 쌓음이 세운 알림 요소의 높이다(논리 픽셀).
        [[nodiscard]] float arranged_toast_height(const app_state& state, const float scale)
        {
            const luil::ui_tree tree { arranged(build_toast_stack(state), toast_stack_width, toast_room, scale) };
            const luil::ui_element* const toast { find_owner(tree, u8"toast-7") };
            WSC_CHECK(toast != nullptr);
            return toast != nullptr ? toast->bounds().height / scale : 0.0f;
        }

        [[nodiscard]] std::optional<drawn_region> draw_toast(const app_state& state, const float scale)
        {
            return draw_alone(build_toast_stack(state), toast_stack_width, toast_room, scale, u8"toast-7");
        }

        // 세 줄 알림의 높이다(논리 픽셀): 위아래 여백 10(luil `toast_element.cpp`의 `toast_vertical_padding`)과 본문 글 줄 셋이다.
        [[nodiscard]] float three_line_toast_height()
        {
            const luil::text_block_style body { .font = { .size = luil::default_ui_style().metrics.body_font_size } };
            return std::ceil(luil::text_block_line_height(body) * 3.0f) + 2.0f * 10.0f;
        }
    }

    WSC_TEST("presentation: the scope hints of the rules and quick dialogs keep the workspace name at the end of a long path")
    {
        // 끝 이름이 ws-a·ws-b인 작업 영역을 하나씩 연다. 규칙·예외 관리의 새 조건과 빠른 지정(예외로 지정)의 적용 범위 안내를 그린다.
        const elision_scratch folder { L"wsc-elide-hint" };
        std::vector<std::optional<drawn_region>> rules_hints[2] {};
        std::vector<std::optional<drawn_region>> quick_hints[2] {};
        const wchar_t* const leaves[2] { L"ws-a", L"ws-b" };
        for (int index { 0 }; index < 2; ++index)
        {
            const std::filesystem::path workspace { long_parent(folder.path()) / leaves[index] };
            make_workspace(workspace);
            cleaner_options options {};
            options.settings_path = (folder.path() / (std::wstring { L"settings-" } + leaves[index] + L".json")).native();
            cleaner_driver driver { options };
            set_window(driver, window_cases[0]);
            WSC_CHECK(open_and_wait(driver, workspace, open_mode::workspace));
            const std::u8string root { driver.state().workspace_path };
            WSC_CHECK(root.ends_with(index == 0 ? u8"ws-a" : u8"ws-b"));

            run(driver, command_ids::manage_rules);
            driver.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });
            WSC_CHECK(driver.state().rules.has_value());
            for (const window_case& value : window_cases)
            {
                set_window(driver, value);
                rules_hints[index].push_back(draw_region(driver, value, u8"rules-scope-hint"));
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                if (index == 0 && frame != nullptr)
                {
                    check_path_hint(*frame, u8"rules-scope-hint", u8"이 작업 영역 =", root);
                    if (const luil::ui_element* const text { find_owner(*frame, u8"rules-scope-hint-path") }; text != nullptr)
                        check_overflows(root, 11.0f, value.scale, text->bounds());
                }
            }
            driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
            WSC_CHECK(driver.state().rules.has_value() == false);

            set_window(driver, window_cases[0]);
            driver.handle(luil::app_message { select_node_intent { u8".vs" } });
            run(driver, command_ids::mark_exclusion);
            WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->scope_locked == false);
            for (const window_case& value : window_cases)
            {
                set_window(driver, value);
                quick_hints[index].push_back(draw_region(driver, value, u8"quick-scope-hint"));
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                if (index == 0 && frame != nullptr)
                {
                    check_path_hint(*frame, u8"quick-scope-hint", u8"이 작업 영역 =", root);
                    if (const luil::ui_element* const text { find_owner(*frame, u8"quick-scope-hint-path") }; text != nullptr)
                        check_overflows(root, 11.0f, value.scale, text->bounds());
                }
            }
            driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::cancel } });
            driver.stop_workers();
        }
        for (std::size_t at { 0 }; at < std::size(window_cases); ++at)
        {
            WSC_CHECK(rules_hints[0].size() == std::size(window_cases) && rules_hints[1].size() == std::size(window_cases));
            WSC_CHECK(quick_hints[0].size() == std::size(window_cases) && quick_hints[1].size() == std::size(window_cases));
            if (at < rules_hints[0].size() && at < rules_hints[1].size())
                check_tail_drawn(rules_hints[0][at], rules_hints[1][at]);
            if (at < quick_hints[0].size() && at < quick_hints[1].size())
                check_tail_drawn(quick_hints[0][at], quick_hints[1][at]);
        }
    }

    WSC_TEST("presentation: the locked quick scope hint keeps the opened folder name at the end of a long path")
    {
        // 여러 작업 영역 폴더(끝 이름 many-a·many-b)를 열고 작업 영역 루트 alpha를 예외로 지정한다. 범위는 연 폴더에 묶여 안내가
        // "연 폴더 기준 경로입니다 — 연 폴더 = <경로>"다. 머리글이 길어도 연 폴더 이름이 보여야 한다.
        const elision_scratch folder { L"wsc-elide-locked" };
        std::vector<std::optional<drawn_region>> hints[2] {};
        const wchar_t* const leaves[2] { L"many-a", L"many-b" };
        for (int index { 0 }; index < 2; ++index)
        {
            const std::filesystem::path many { long_parent(folder.path()) / leaves[index] };
            make_workspace(many / L"alpha");
            make_workspace(many / L"beta");
            cleaner_options options {};
            options.settings_path = (folder.path() / (std::wstring { L"settings-" } + leaves[index] + L".json")).native();
            cleaner_driver driver { options };
            set_window(driver, window_cases[0]);
            WSC_CHECK(open_and_wait(driver, many, open_mode::folder_of_workspaces));
            const std::u8string opened { driver.state().workspace_path };
            driver.handle(luil::app_message { select_node_intent { u8"alpha" } });
            run(driver, command_ids::mark_exclusion);
            WSC_CHECK(driver.state().quick.has_value() && driver.state().quick->scope_locked);
            for (const window_case& value : window_cases)
            {
                set_window(driver, value);
                hints[index].push_back(draw_region(driver, value, u8"quick-scope-hint"));
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                if (index == 0 && frame != nullptr)
                {
                    check_path_hint(*frame, u8"quick-scope-hint", u8"연 폴더 기준 경로입니다 — 연 폴더 =", opened);
                    if (const luil::ui_element* const text { find_owner(*frame, u8"quick-scope-hint-path") }; text != nullptr)
                        check_overflows(opened, 11.0f, value.scale, text->bounds());
                }
            }
            driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::cancel } });
            driver.stop_workers();
        }
        for (std::size_t at { 0 }; at < std::size(window_cases); ++at)
        {
            WSC_CHECK(hints[0].size() == std::size(window_cases) && hints[1].size() == std::size(window_cases));
            if (at < hints[0].size() && at < hints[1].size())
                check_tail_drawn(hints[0][at], hints[1][at]);
        }
    }

    WSC_TEST("presentation: a scope bound to another workspace or locked to a folder keeps the folder name at the end of a long path")
    {
        // 연 곳 없이 설정만으로 띄운다. 조건 US-1은 다른 작업 영역에 묶였고, 예외 EX-1은 기준 폴더에 묶였다(locked_base).
        // 둘 다 적용 범위 줄이 선택 묶음 대신 "범위: <경로>"다.
        const elision_scratch folder { L"wsc-elide-bound" };
        std::vector<std::optional<drawn_region>> others[2] {};
        std::vector<std::optional<drawn_region>> locks[2] {};
        const std::u8string base { u8"D:\\projects\\clients\\northwind\\archive\\2024\\a-very-long-workspace-folder-name-that-keeps-going\\and-going-even-further-down-the-tree\\" };
        const std::u8string_view leaves[2] { u8"leaf-a", u8"leaf-b" };
        for (int index { 0 }; index < 2; ++index)
        {
            const std::u8string bound { base + std::u8string { leaves[index] } };
            cleaner_options options {};
            options.settings_path = (folder.path() / (std::wstring { L"settings-" } + std::to_wstring(index) + L".json")).native();
            {
                saved_settings settings {};
                user_artifact_rule rule {};
                rule.id = u8"US-1";
                rule.kind = user_match_kind::folder_name;
                rule.pattern = u8"out";
                rule.workspace = bound;
                settings.user_rules.rules = { rule };
                user_exclusion kept {};
                kept.id = u8"EX-1";
                kept.kind = user_match_kind::folder_name;
                kept.pattern = u8".vs";
                kept.workspace = bound;
                kept.locked_base = bound;
                settings.user_rules.exclusions = { kept };
                WSC_CHECK(save_settings(options.settings_path, settings, nullptr));
            }
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings.user_rules.exclusions.size() == 1 && driver.state().settings.user_rules.exclusions.front().locked_base == bound);
            driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, u8"US-1" } });
            WSC_CHECK(driver.state().modal == modal_kind::rules);
            for (const window_case& value : window_cases)
            {
                set_window(driver, value);
                others[index].push_back(draw_region(driver, value, u8"rules-scope-bound"));
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                if (index == 0 && frame != nullptr)
                {
                    WSC_CHECK(frame->tree->find(luil::ui_element_id { kind_button, u8"rules-scope-all" }) != nullptr);
                    if (const luil::ui_element* const text { find_owner(*frame, u8"rules-scope-bound") }; text != nullptr)
                    {
                        WSC_CHECK(text->accessibility().name == u8"범위: " + bound);
                        check_overflows(u8"범위: " + bound, 12.0f, value.scale, text->bounds());
                    }
                }
            }
            driver.handle(luil::app_message { rules_tab_intent { rules_tab::exclusions } });
            driver.handle(luil::app_message { rules_select_intent { rules_tab::exclusions, u8"EX-1" } });
            WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::exclusions && driver.state().rules->selected_exclusion == u8"EX-1");
            for (const window_case& value : window_cases)
            {
                set_window(driver, value);
                locks[index].push_back(draw_region(driver, value, u8"rules-scope-bound"));
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                if (index == 0 && frame != nullptr)
                {
                    // 묶인 예외는 바꾸기 링크가 없다.
                    WSC_CHECK(frame->tree->find(luil::ui_element_id { kind_button, u8"rules-scope-all" }) == nullptr);
                    if (const luil::ui_element* const text { find_owner(*frame, u8"rules-scope-bound") }; text != nullptr)
                    {
                        WSC_CHECK(text->accessibility().name == u8"범위: " + bound);
                        check_overflows(u8"범위: " + bound, 12.0f, value.scale, text->bounds());
                    }
                }
            }
            driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
            driver.stop_workers();
        }
        for (std::size_t at { 0 }; at < std::size(window_cases); ++at)
        {
            WSC_CHECK(others[0].size() == std::size(window_cases) && others[1].size() == std::size(window_cases));
            WSC_CHECK(locks[0].size() == std::size(window_cases) && locks[1].size() == std::size(window_cases));
            if (at < others[0].size() && at < others[1].size())
                check_tail_drawn(others[0][at], others[1][at]);
            if (at < locks[0].size() && at < locks[1].size())
                check_tail_drawn(locks[0][at], locks[1][at]);
        }
    }

    WSC_TEST("presentation: a path hint and a path label shorten a long path in the middle and keep its front and end")
    {
        // 앞·가운데·끝에서 한 글자만 다른 경로로 같은 요소를 지어 따로 그린다. 앞이나 끝이 다르면 픽셀이 달라야 하고(둘 다 보인다),
        // 가운데가 다르면 같아야 한다(가운데가 줄었다). 끝 줄임·앞 줄임·줄이지 않음을 모두 가른다.
        //  - 바꾸는 가운데 글자는 같은 글자 160개의 한가운데다. 자리에 남는 앞뒤 몫(각각 수십 글자)보다 훨씬 안쪽이다.
        const std::u8string front { u8"D:\\projects\\clients\\northwind\\" };
        const std::u8string middle(160, u8'm');
        const std::u8string end { u8"\\and-going-further-down\\leaf-a" };
        const std::u8string base { front + middle + end };
        const auto changed = [&base](const std::size_t at, const char8_t letter)
        {
            std::u8string path { base };
            path[at] = letter;
            return path;
        };
        const std::u8string paths[] {
            base
            , changed(0, u8'E')
            , changed(front.size() + middle.size() / 2, u8'n')
            , changed(base.size() - 1, u8'b')
        };
        for (const float scale : { 1.0f, 1.5f })
        {
            // 경로 안내다. 빠른 지정 안내 자리(356×16)에 둔다.
            std::vector<std::optional<drawn_region>> hints {};
            for (const std::u8string& path : paths)
                hints.push_back(draw_alone(make_path_hint(u8"t-hint", u8"이 작업 영역 =", path), 356.0f, 16.0f, scale, u8"t-hint-path"));
            check_pixels(hints[0], hints[1], true);
            check_pixels(hints[0], hints[2], false);
            check_pixels(hints[0], hints[3], true);
            if (hints[0].has_value())
                check_overflows(base, 11.0f, scale, hints[0]->bounds);

            // "범위: <경로>" 글이다. 규칙 폼의 적용 범위 자리(428×24)에 둔다.
            std::vector<std::optional<drawn_region>> labels {};
            for (const std::u8string& path : paths)
                labels.push_back(draw_alone(make_path_label(u8"t-label", u8"범위: " + path), 428.0f, 24.0f, scale, u8"t-label"));
            check_pixels(labels[0], labels[1], true);
            check_pixels(labels[0], labels[2], false);
            check_pixels(labels[0], labels[3], true);
            if (labels[0].has_value())
                check_overflows(u8"범위: " + base, 12.0f, scale, labels[0]->bounds);
        }

        // 안내 줄의 짜임과 툴팁이다.
        const luil::ui_tree tree { luil::make_arranged_tree(make_path_hint(u8"t-hint", u8"이 작업 영역 =", base), { 0.0f, 0.0f, 356.0f, 16.0f }, 1.0f) };
        WSC_CHECK(tree.root() != nullptr);
        if (tree.root() != nullptr)
            check_path_hint(*tree.root(), u8"t-hint", u8"이 작업 영역 =", base);

        // 경로가 비면 머리글 글 하나다.
        const std::unique_ptr<luil::ui_element> alone { make_path_hint(u8"t-hint", u8"작업 영역을 열면 묶을 수 있습니다", u8"") };
        WSC_CHECK(alone->id().owner == u8"t-hint");
        WSC_CHECK(alone->children().empty());
        WSC_CHECK(alone->accessibility().name == u8"작업 영역을 열면 묶을 수 있습니다");
    }

    WSC_TEST("presentation: the quick dialog keeps the end of a long target and covering candidate and carries full texts in tooltips")
    {
        const std::u8string parent { long_relative };
        for (const window_case& value : window_cases)
        {
            // 대상 상자의 상대 경로다. 끝 이름만 다른 둘(끝이 보인다)과 첫 글자만 다른 하나(앞이 보인다)를 견준다.
            const auto target_of = [&value](const std::u8string& relative)
            {
                return draw_quick(quick_state(relative, {}), value, u8"quick-target-path");
            };
            const std::u8string target { parent + u8"\\leaf-a" };
            const std::optional<drawn_region> target_a { target_of(target) };
            check_tail_drawn(target_a, target_of(parent + u8"\\leaf-b"));
            check_pixels(target_a, target_of(u8"b" + target.substr(1)), true);
            if (target_a.has_value())
                check_overflows(target, 12.0f, value.scale, target_a->bounds);

            // 예외 안내 상자의 굵은 줄("<후보>는 이 폴더를 남기고 나눠 지웁니다")이다. 품은 후보의 끝 이름만 다르다(조사는 둘 다 "는").
            const auto notice_of = [&value](const std::u8string& covering)
            {
                return draw_quick(quick_state(covering + u8"\\inner", covering), value, u8"quick-notice-title");
            };
            check_tail_drawn(notice_of(parent + u8"\\cand-a"), notice_of(parent + u8"\\cand-b"));
        }

        // 툴팁과 보조 기술 이름은 전체 글이다. 대상 상자는 절대 경로를 툴팁으로, 칩은 패턴을, 안내 줄과 꼬리의 저장 실패 글은 그 글 전체를 보인다.
        const std::u8string covering { parent + u8"\\cand-a" };
        const std::u8string error { u8"설정 파일을 쓰지 못했습니다: D:\\settings\\" + parent + u8"\\settings.json" };
        const app_state state { quick_state(covering + u8"\\inner", covering, error) };
        const luil::ui_tree tree { arranged(build_quick_rule_dialog(state, 1280.0f, 800.0f), 1280.0f, 800.0f) };
        const luil::ui_element* const target { find_owner(tree, u8"quick-target-path") };
        WSC_CHECK(target != nullptr && target->tooltip() == state.quick->absolute && target->accessibility().name == state.quick->relative);
        const luil::ui_element* const chip { find_owner(tree, u8"quick-this-pattern") };
        WSC_CHECK(chip != nullptr && chip->tooltip() == state.quick->relative && chip->accessibility().name == state.quick->relative);
        const luil::ui_element* const same { find_owner(tree, u8"quick-same-pattern") };
        WSC_CHECK(same != nullptr && same->tooltip() == state.quick->leaf);
        const std::optional<quick_rule_notice> notice { quick_rule_notice_of(*state.quick) };
        const luil::ui_element* const title { find_owner(tree, u8"quick-notice-title") };
        WSC_CHECK(notice.has_value() && title != nullptr);
        if (notice.has_value() && title != nullptr)
        {
            WSC_CHECK(title->accessibility().name == notice->title);
            WSC_CHECK(title->tooltip() == notice->title);
        }
        const luil::ui_element* const status { find_owner(tree, u8"quick-footer-status") };
        WSC_CHECK(status != nullptr && status->tooltip() == error && status->accessibility().name == error);
    }

    WSC_TEST("presentation: the confirm table and the result card keep the folder name at the end of a long path")
    {
        const std::u8string parent { long_relative };
        const std::u8string workspace_base { u8"D:\\projects\\clients\\northwind\\archive\\2024\\a-very-long-workspace-folder-name-that-keeps-going\\" };
        const std::u8string path { parent + u8"\\leaf-a" };
        for (const window_case& value : window_cases)
        {
            // 확인 창 계획 표의 경로 칸이다.
            const auto cell_of = [&value](const std::u8string& text)
            {
                return draw_alone(build_confirm_dialog(confirm_state(text), value.width, value.height), value.width, value.height, value.scale, u8"confirm-row-0-path");
            };
            const std::optional<drawn_region> cell_a { cell_of(path) };
            check_tail_drawn(cell_a, cell_of(parent + u8"\\leaf-b"));
            check_pixels(cell_a, cell_of(u8"b" + path.substr(1)), true);
            if (cell_a.has_value())
                check_overflows(path, 12.0f, value.scale, cell_a->bounds);

            // 수동 파일 의심 줄("<경로> — 이름, 이름")이다. 후보 경로의 끝 이름과 의심한 파일 이름이 모두 보인다.
            const auto suspect_of = [&value](const std::u8string& text, const std::u8string& name)
            {
                app_state state { confirm_state(text) };
                state.confirm->suspects.push_back({ .path = text, .names = { name, u8"notes.txt" } });
                return draw_alone(build_confirm_dialog(state, value.width, value.height), value.width, value.height, value.scale, u8"confirm-suspect-0");
            };
            const std::optional<drawn_region> suspect_a { suspect_of(path, u8"main.cpp") };
            check_tail_drawn(suspect_a, suspect_of(parent + u8"\\leaf-b", u8"main.cpp"));
            check_pixels(suspect_a, suspect_of(path, u8"sub.cpp"), true);
            check_pixels(suspect_a, suspect_of(u8"b" + path.substr(1), u8"main.cpp"), true);
        }
        // 결과 카드는 오른쪽 패널 자리(420×360)에 선다. 항목 줄의 경로와 머리 아래 "휴지통으로 이동 · <작업 영역>"이다.
        for (const float scale : { 1.0f, 1.5f })
        {
            const auto card_of = [scale](const std::u8string& text, const std::u8string& workspace, const std::u8string_view owner)
            {
                return draw_alone(build_result_card(result_state(text, workspace)), 420.0f, 360.0f, scale, owner);
            };
            const std::u8string workspace { workspace_base + u8"ws-a" };
            const std::optional<drawn_region> row_a { card_of(path, workspace, u8"result-row-0-path") };
            check_tail_drawn(row_a, card_of(parent + u8"\\leaf-b", workspace, u8"result-row-0-path"));
            check_pixels(row_a, card_of(u8"b" + path.substr(1), workspace, u8"result-row-0-path"), true);
            if (row_a.has_value())
                check_overflows(path, 12.0f, scale, row_a->bounds);
            check_tail_drawn(card_of(path, workspace, u8"result-subtitle"), card_of(path, workspace_base + u8"ws-b", u8"result-subtitle"));
        }

        // 짜임: 툴팁과 보조 기술 이름은 전체 경로다.
        const luil::ui_tree confirm { arranged(build_confirm_dialog(confirm_state(path), 1280.0f, 800.0f), 1280.0f, 800.0f) };
        const luil::ui_element* const cell { find_owner(confirm, u8"confirm-row-0-path") };
        WSC_CHECK(cell != nullptr && cell->tooltip() == path && cell->accessibility().name == path);
        app_state suspected { confirm_state(path) };
        suspected.confirm->suspects.push_back({ .path = path, .names = { u8"main.cpp", u8"notes.txt", u8"a.h", u8"b.h" } });
        const luil::ui_tree suspect_tree { arranged(build_confirm_dialog(suspected, 1280.0f, 800.0f), 1280.0f, 800.0f) };
        const luil::ui_element* const suspect { find_owner(suspect_tree, u8"confirm-suspect-0") };
        const std::u8string suspect_text { path + u8" — main.cpp, notes.txt, a.h …" };
        WSC_CHECK(suspect != nullptr && suspect->tooltip() == suspect_text && suspect->accessibility().name == suspect_text);
        const luil::ui_tree card { arranged(build_result_card(result_state(path, workspace_base + u8"ws-a")), 420.0f, 360.0f) };
        WSC_CHECK(card.root() != nullptr);
        if (card.root() != nullptr)
            check_path_hint(*card.root(), u8"result-subtitle", u8"휴지통으로 이동 ·", workspace_base + u8"ws-a");
        const luil::ui_element* const row { find_owner(card, u8"result-row-0-path") };
        WSC_CHECK(row != nullptr && row->tooltip() == path && row->accessibility().name == path);
        // 작업 영역 경로가 비면 머리글 한 줄이고 끝에 "·"를 남기지 않는다.
        const luil::ui_tree bare { arranged(build_result_card(result_state(path, {})), 420.0f, 360.0f) };
        const luil::ui_element* const subtitle { find_owner(bare, u8"result-subtitle") };
        WSC_CHECK(subtitle != nullptr && subtitle->accessibility().name == u8"휴지통으로 이동");
    }

    WSC_TEST("presentation: the size map tooltip shortens a long path in the middle and keeps the folder name at the end")
    {
        // 셋째 줄이다. 예외 칸 자신은 근거("EX-1 예외 폴더 · 상대 경로 = <경로>"), 그 안쪽 칸은 "상위 <경로>의 판정을 따릅니다"다.
        // 끝 이름만 다른 둘(끝이 보인다)과 첫 글자만 다른 하나(앞이 보인다)를 견준다.
        const std::u8string first { u8"a-long-parent-folder-name-that-pushes-the-path-past-the-hint" };
        const std::u8string changed { u8"b" + first.substr(1) };
        const std::optional<drawn_region> inner_a { draw_tooltip_note(first, u8"leaf-a", true) };
        check_tail_drawn(inner_a, draw_tooltip_note(first, u8"leaf-b", true));
        check_pixels(inner_a, draw_tooltip_note(changed, u8"leaf-a", true), true);
        if (inner_a.has_value())
            check_overflows(first + u8"\\another-deeply-nested-folder-with-a-long-name\\leaf-a", 11.0f, 1.0f, inner_a->bounds);
        const std::optional<drawn_region> kept_a { draw_tooltip_note(first, u8"leaf-a", false) };
        check_tail_drawn(kept_a, draw_tooltip_note(first, u8"leaf-b", false));
        check_pixels(kept_a, draw_tooltip_note(changed, u8"leaf-a", false), true);
        // 기본으로 고르지 않는 산출물 조건은 근거 뒤에 " — 기본으로 고르지 않습니다"가 붙는다. 그 꼬리를 남기고도 근거 끝의 폴더
        // 이름이 첫 글자부터 보인다(첫 글자만 다른 두 이름). 줄 전체를 가운데 줄이면 꼬리가 뒤 몫을 거의 다 써 이름의 앞이 잘렸다.
        //  - 근거의 앞 몫은 규칙 이름 글("US-1 산출물 조건 · …")이 쓰므로 패턴의 앞은 어느 쪽이든 보이지 않는다(보지 않는다).
        check_tail_drawn(draw_tooltip_note(first, u8"a-out-x64", false, true), draw_tooltip_note(first, u8"b-out-x64", false, true));
    }

    WSC_TEST("presentation: the settings save failure bar and the rules footer carry the whole failure text")
    {
        // 설정 대화상자의 저장 실패 막대다. 제목은 한 줄이라 끝이 잘릴 수 있어 막대의 툴팁이 전체 제목이다.
        const std::u8string reason { u8"설정 폴더를 만들지 못했습니다: C:\\Users\\someone\\AppData\\Local\\" + std::u8string { long_relative } + u8"\\workspace-cleaner" };
        app_state settings {};
        settings.modal = modal_kind::settings;
        settings.settings_save_error = reason;
        const luil::ui_tree dialog { arranged(build_settings_dialog(settings, 1280.0f, 800.0f), 1280.0f, 800.0f) };
        const luil::ui_element* const bar { dialog.find({ luil::ui_element_kind::info_bar, u8"settings-save-error" }) };
        WSC_CHECK(bar != nullptr && bar->tooltip() == u8"설정을 저장하지 못했습니다 — " + reason);
        WSC_CHECK(bar != nullptr && bar->accessibility().name.ends_with(u8"설정을 저장하지 못했습니다 — " + reason));

        // 규칙·예외 관리 꼬리의 저장 실패 글이다(같은 kind_label owner를 지킨다).
        app_state rules {};
        rules.modal = modal_kind::rules;
        rules.rules = rules_editor_state {};
        rules.rules->save_error = u8"설정 파일을 쓰지 못했습니다: C:\\Users\\someone\\AppData\\Local\\" + std::u8string { long_relative } + u8"\\settings.json";
        const luil::ui_tree editor { arranged(build_rules_dialog(rules, 1280.0f, 800.0f), 1280.0f, 800.0f) };
        const luil::ui_element* const status { editor.find({ kind_label, u8"rules-footer-status" }) };
        WSC_CHECK(status != nullptr && status->tooltip() == rules.rules->save_error && status->accessibility().name == rules.rules->save_error);
    }

    WSC_TEST("presentation: the rules list rows and form title keep the end of a long pattern and carry the whole row in a tooltip")
    {
        // 조건 US-1(이름 있음)·US-2(이름 없음)와 예외 EX-1의 패턴이 끝 이름(leaf-a·leaf-b)만 다르다. US-1은 둘째 줄("상대 경로 · <패턴>"),
        // US-2는 두 줄(이름 자리의 패턴과 둘째 줄), EX-1은 첫 줄(패턴)에 끝 이름이 보여야 한다. 고른 항목 폼의 제목도 같다.
        const elision_scratch folder { L"wsc-elide-rows" };
        const std::u8string_view leaves[2] { u8"leaf-a", u8"leaf-b" };
        std::vector<std::optional<drawn_region>> named[2] {};
        std::vector<std::array<std::optional<drawn_region>, 2>> unnamed[2] {};
        std::vector<std::optional<drawn_region>> titles[2] {};
        std::vector<std::optional<drawn_region>> excluded[2] {};
        for (int index { 0 }; index < 2; ++index)
        {
            const std::u8string pattern { std::u8string { long_relative } + u8"\\" + std::u8string { leaves[index] } };
            cleaner_options options {};
            options.settings_path = (folder.path() / (std::wstring { L"settings-" } + std::to_wstring(index) + L".json")).native();
            {
                saved_settings settings {};
                user_artifact_rule first {};
                first.id = u8"US-1";
                first.name = u8"손으로 둔 출력";
                first.kind = user_match_kind::relative_path;
                first.pattern = pattern;
                user_artifact_rule second { first };
                second.id = u8"US-2";
                second.name.clear();
                settings.user_rules.rules = { first, second };
                user_exclusion kept {};
                kept.id = u8"EX-1";
                kept.kind = user_match_kind::relative_path;
                kept.pattern = pattern;
                settings.user_rules.exclusions = { kept };
                WSC_CHECK(save_settings(options.settings_path, settings, nullptr));
            }
            cleaner_driver driver { options };
            driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, u8"US-2" } });
            WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->selected_rule == u8"US-2");
            for (const window_case& value : window_cases)
            {
                set_window(driver, value);
                named[index].push_back(draw_region(driver, value, u8"rules-row-view:US-1"));
                unnamed[index].push_back(draw_row_lines(driver, value, u8"rules-row-view:US-2"));
                titles[index].push_back(draw_region(driver, value, u8"rules-form-title"));
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                if (index == 0 && frame != nullptr && frame->tree != nullptr)
                {
                    const luil::ui_element* const first_row { frame->tree->find(luil::virtual_list_row_id(rules_list_owner, u8"US-1")) };
                    WSC_CHECK(first_row != nullptr && first_row->tooltip() == u8"손으로 둔 출력 — 상대 경로 · " + pattern);
                    const luil::ui_element* const second_row { frame->tree->find(luil::virtual_list_row_id(rules_list_owner, u8"US-2")) };
                    WSC_CHECK(second_row != nullptr && second_row->tooltip() == u8"상대 경로 · " + pattern);
                    if (const luil::ui_element* const view { find_owner(*frame, u8"rules-row-view:US-2") }; view != nullptr)
                        check_overflows(pattern, 12.0f, value.scale, view->bounds());
                    const luil::ui_element* const title { find_owner(*frame, u8"rules-form-title") };
                    WSC_CHECK(title != nullptr && title->tooltip() == pattern);
                }
            }
            // 툴팁을 단 행도 누르면 그 항목을 고른다(툴팁이 누름을 가로채지 않는다).
            set_window(driver, window_cases[0]);
            WSC_CHECK(click(driver, luil::virtual_list_row_id(rules_list_owner, u8"US-1")));
            WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->selected_rule == u8"US-1");

            driver.handle(luil::app_message { rules_tab_intent { rules_tab::exclusions } });
            driver.handle(luil::app_message { rules_select_intent { rules_tab::exclusions, u8"EX-1" } });
            WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->selected_exclusion == u8"EX-1");
            for (const window_case& value : window_cases)
            {
                set_window(driver, value);
                excluded[index].push_back(draw_region(driver, value, u8"rules-row-view:EX-1"));
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                if (index == 0 && frame != nullptr && frame->tree != nullptr)
                {
                    const luil::ui_element* const row { frame->tree->find(luil::virtual_list_row_id(rules_exclusion_list_owner, u8"EX-1")) };
                    WSC_CHECK(row != nullptr && row->tooltip() == pattern + u8" — 상대 경로");
                    // 예외 폼의 제목(고정폭, 가운데 줄임)도 툴팁이 전체 패턴이다.
                    const luil::ui_element* const title { find_owner(*frame, u8"rules-form-title") };
                    WSC_CHECK(title != nullptr && title->tooltip() == pattern);
                }
            }
            driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
            driver.stop_workers();
        }
        for (std::size_t at { 0 }; at < std::size(window_cases); ++at)
        {
            WSC_CHECK(named[0].size() == std::size(window_cases) && named[1].size() == std::size(window_cases));
            WSC_CHECK(unnamed[0].size() == std::size(window_cases) && unnamed[1].size() == std::size(window_cases));
            WSC_CHECK(titles[0].size() == std::size(window_cases) && titles[1].size() == std::size(window_cases));
            WSC_CHECK(excluded[0].size() == std::size(window_cases) && excluded[1].size() == std::size(window_cases));
            if (at < named[0].size() && at < named[1].size())
                check_tail_drawn(named[0][at], named[1][at]);
            if (at < unnamed[0].size() && at < unnamed[1].size())
            {
                check_tail_drawn(unnamed[0][at][0], unnamed[1][at][0]);
                check_tail_drawn(unnamed[0][at][1], unnamed[1][at][1]);
            }
            if (at < titles[0].size() && at < titles[1].size())
                check_tail_drawn(titles[0][at], titles[1][at]);
            if (at < excluded[0].size() && at < excluded[1].size())
                check_tail_drawn(excluded[0][at], excluded[1][at]);
        }
    }

    WSC_TEST("presentation: the rules preview puts the scope of another workspace on its own line and keeps the folder name at the end")
    {
        // 조건 US-1이 다른 작업 영역(끝 이름 leaf-a·leaf-b)에 묶였다. 작업 영역 하나를 열면 미리 보기가 "쓰이지 않습니다"와 그 범위를 말한다.
        const elision_scratch folder { L"wsc-elide-preview" };
        const std::u8string base { u8"D:\\projects\\clients\\northwind\\archive\\2024\\a-very-long-workspace-folder-name-that-keeps-going\\and-going-even-further-down-the-tree\\" };
        const std::u8string_view leaves[2] { u8"leaf-a", u8"leaf-b" };
        std::vector<std::optional<drawn_region>> scopes[2] {};
        for (int index { 0 }; index < 2; ++index)
        {
            const std::u8string bound { base + std::u8string { leaves[index] } };
            // 연 작업 영역의 이름은 둘이 같다(미리 보기 머리의 배지가 같다).
            const std::filesystem::path workspace { folder.path() / std::to_wstring(index) / L"ws" };
            make_workspace(workspace);
            cleaner_options options {};
            options.settings_path = (folder.path() / (std::wstring { L"settings-" } + std::to_wstring(index) + L".json")).native();
            {
                saved_settings settings {};
                user_artifact_rule rule {};
                rule.id = u8"US-1";
                rule.kind = user_match_kind::folder_name;
                rule.pattern = u8"out";
                rule.workspace = bound;
                settings.user_rules.rules = { rule };
                WSC_CHECK(save_settings(options.settings_path, settings, nullptr));
            }
            cleaner_driver driver { options };
            set_window(driver, window_cases[0]);
            WSC_CHECK(open_and_wait(driver, workspace, open_mode::workspace));
            driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, u8"US-1" } });
            WSC_CHECK(settle(driver, [](const app_state& state)
                {
                    if (state.rules.has_value() == false || state.rules->preview == nullptr || state.rules->preview_revision != state.rules->draft_revision)
                        return false;
                    const auto found { state.rules->preview->items.find(u8"US-1") };
                    return found != state.rules->preview->items.end() && found->second.out_of_scope;
                }
            ));
            for (const window_case& value : window_cases)
            {
                set_window(driver, value);
                scopes[index].push_back(draw_region(driver, value, u8"rules-preview-scope"));
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                if (index == 0 && frame != nullptr)
                {
                    check_path_hint(*frame, u8"rules-preview-scope", u8"범위:", bound);
                    if (const luil::ui_element* const text { find_owner(*frame, u8"rules-preview-scope-path") }; text != nullptr)
                        check_overflows(bound, 12.0f, value.scale, text->bounds());
                    const luil::ui_element* const message { find_owner(*frame, u8"rules-preview-message") };
                    WSC_CHECK(message != nullptr && message->accessibility().name == u8"이 작업 영역에는 쓰이지 않습니다");
                }
            }
            driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
            driver.stop_workers();
        }
        for (std::size_t at { 0 }; at < std::size(window_cases); ++at)
        {
            WSC_CHECK(scopes[0].size() == std::size(window_cases) && scopes[1].size() == std::size(window_cases));
            if (at < scopes[0].size() && at < scopes[1].size())
                check_tail_drawn(scopes[0][at], scopes[1][at]);
        }
    }

    WSC_TEST("presentation: a toast with a long path wraps to at most three lines and a short toast stays one line high")
    {
        // 최근 목록의 없는 폴더 알림 꼴이다. 한 줄(글 자리 376, [빼기]가 있으면 306)에 들지 않는다.
        const std::u8string long_path { u8"폴더를 찾을 수 없습니다 — D:\\work\\example\\products\\desktop-suite\\build\\vs2026-x64-release" };
        // 세 줄에도 들지 않는 글이다. 넘친 끝을 마지막 줄에서 줄이고 높이는 세 줄에서 멈춘다.
        std::u8string very_long { long_path };
        for (int index { 0 }; index < 6; ++index)
            very_long += u8"\\desktop-suite\\build\\vs2026-x64-release";
        const float three_lines { three_line_toast_height() };
        for (const float scale : { 1.0f, 1.5f })
        {
            for (const bool action : { false, true })
            {
                const float wrapped { arranged_toast_height(toast_state(long_path, action), scale) };
                std::printf("  toast @%.1f %s: wrapped %.1f, three lines %.1f\n", static_cast<double>(scale), action ? "with action" : "plain", static_cast<double>(wrapped), static_cast<double>(three_lines));
                WSC_CHECK(wrapped > luil::toast_height + 0.5f);
                WSC_CHECK(wrapped <= three_lines + 0.01f);
                WSC_CHECK(std::abs(arranged_toast_height(toast_state(very_long, action), scale) - three_lines) < 0.01f);
                // 한 줄에 드는 알림은 높이 40 그대로다.
                WSC_CHECK(std::abs(arranged_toast_height(toast_state(u8"경로를 복사했습니다", action), scale) - luil::toast_height) < 0.01f);
            }
        }
    }

    WSC_TEST("presentation: a toast with a long path draws the folder name at its end")
    {
        // 끝 이름의 마지막 한 글자만 다른 두 알림이다. 글이 한 줄 자리보다 1.2배 넘게 길어 한 줄이면 끝 이름이 반드시 지워진다.
        // 두 줄에 들어 세 줄 상한의 끝 줄임에도 닿지 않는다(닿으면 고친 뒤에도 두 그림이 같다).
        const std::u8string head { u8"폴더를 찾을 수 없습니다 — D:\\work\\example\\products\\desktop-suite\\build\\vs2026-x64-release\\package-" };
        const std::u8string first { head + u8"a" };
        const std::u8string second { head + u8"b" };
        const float three_lines { three_line_toast_height() };
        for (const float scale : { 1.0f, 1.5f })
        {
            for (const bool action : { false, true })
            {
                // 글 자리는 폭 420에서 앞 여백·글리프·사이(10 + 16 + 8)와 뒤(단추 64 + 16, 단추가 없으면 10)를 뺀 폭이다
                // (luil `toast_element.cpp`의 `reserved_width`).
                const float room { toast_stack_width - (action ? 114.0f : 44.0f) };
                check_overflows(first, luil::default_ui_style().metrics.body_font_size, scale, luil::rect_f { 0.0f, 0.0f, room * scale, 0.0f });
                const app_state one { toast_state(first, action) };
                const app_state two { toast_state(second, action) };
                WSC_CHECK(arranged_toast_height(one, scale) < three_lines - 0.5f);
                check_tail_drawn(draw_toast(one, scale), draw_toast(two, scale));
            }
        }
    }
}
