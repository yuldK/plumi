#include "test_support.h"

#include "infrastructure/win32/settings_store.h"
#include "presentation/app_state.h"
#include "presentation/cleaner_driver.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/views/view_parts.h"

#include "luil/text/fonts.h"
#include "luil/ui/draw_primitives.h"
#include "luil/ui/ui_tree.h"

// 앞 판 luil의 화면 밖 그리기는 공개 API에 없었다. snapshot_tests.cpp처럼 비공개 `draw_frame`과 글꼴 등록을 읽는다(앱 시험만 쓴다).
//  - luil 7695e7d에 공개 `render_frame`(luil/app/frame_render.h)이 생겼으나 코드 글꼴을 정하는 `set_configured_fonts`는 여전히
//    비공개다. 앱은 아직 쓰지 않는다 — 시안·결정이 먼저다.
#include "host/font_registry.h"
#include "host/frame_state.h"

#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"

#include <algorithm>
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

        // tree를 창과 같은 차례로 화면 밖에 그리고(width·height는 물리 픽셀), element 자리의 픽셀을 돌려준다.
        [[nodiscard]] drawn_region capture(
            const luil::ui_tree& tree
            , const luil::ui_style* const style
            , const int width
            , const int height
            , const float scale
            , const luil::ui_element& element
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
            region.bounds = element.bounds();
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
}
