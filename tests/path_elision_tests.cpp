#include "test_support.h"
#include "classifier_test_tree.h"

#include "domain/classifier.h"
#include "domain/delete_plan.h"
#include "domain/size_format.h"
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
#include "presentation/views/help_dialog.h"
#include "presentation/views/quick_rule_dialog.h"
#include "presentation/views/result_card.h"
#include "presentation/views/rules_dialog.h"
#include "presentation/views/scan_errors_dialog.h"
#include "presentation/views/settings_dialog.h"
#include "presentation/views/toasts.h"
#include "presentation/views/view_parts.h"
#include "presentation/views/welcome_view.h"
#include "presentation/views/workspace_sidebar.h"
#include "presentation/workspace_groups.h"

#include "luil/generated/codicons.h"
#include "luil/text/fonts.h"
#include "luil/theme/ui_style.h"
#include "luil/ui/accessibility.h"
#include "luil/ui/dialog_elements.h"
#include "luil/ui/draw_primitives.h"
#include "luil/ui/font_scale.h"
#include "luil/ui/panel_element.h"
#include "luil/ui/selection_model.h"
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
#include <limits>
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
//    규칙 미리 보기의 두 줄 문장 test만 그 test 안에서 앱과 같은 글자 대체(`scoped_registry_font_fallback`)와 글자 크기 표를 세우고
//    끝에 되돌린다 — 문장이 두 줄이 되는 것은 한글 폭이 앱과 같을 때다.
//  - 알림은 줄이지 않고 줄을 바꿔 끝을 남긴다(세 줄까지, 높이는 줄 수만큼). 같은 견주기로 끝 이름이 그려졌는지 보고, 두 줄에
//    드는 경로를 써서 세 줄 상한의 끝 줄임이 견주기를 헛돌게 하지 않는다.
//  - 행 툴팁(사이드바·최근 목록의 행, 표의 이름 칸·묶음 이름)은 시안의 전체 글이다. 툴팁이 누름을 가로채지 않는지는 실제 입력
//    제어기로 누르기·두 번 누르기·우클릭을 보내 행의 메시지가 나오는지, 포인터를 올려 hover가 행에 서는지로 본다.
//  - 대화상자 머리의 글리프도 같은 그리기로 본다. 앱이 지은 머리와, 같은 자리에 시안대로 손으로 지은 머리의 픽셀을 견준다.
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

        // 이 수명 동안 시스템 글자 크기를 키운다(1sp가 factor dp — Windows의 텍스트 크기 150%면 1.5). 사라지면 표를 비워 기본으로
        // 되돌린다. 다른 test의 재기가 달라지지 않게 test 안에서만 쓴다.
        class text_scale_scope
        {
        public:
            explicit text_scale_scope(const float factor)
            {
                static_cast<void>(luil::set_system_font_sizes({ 0.0f, factor }));
            }

            text_scale_scope(const text_scale_scope&) = delete;
            text_scale_scope& operator=(const text_scale_scope&) = delete;

            ~text_scale_scope()
            {
                static_cast<void>(luil::set_system_font_sizes({}));
            }
        };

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

        // 대화상자 머리의 앞부분(제목 앞 글리프 칸과 제목 첫머리)이다. 창 테, 둥근 모서리, 아래 구분선은 빼고 본다.
        [[nodiscard]] luil::rect_f caption_start(const luil::rect_f& caption, const float scale)
        {
            return { caption.x + 12.0f * scale, caption.y + 4.0f * scale, 64.0f * scale, caption.height - 8.0f * scale };
        }

        // 같은 자리(물리 픽셀)에 손으로 지은 머리의 앞부분이다. 바탕은 대화상자 표면과 같다. dim이면 글리프가 보조 글자색이다.
        [[nodiscard]] drawn_region draw_caption_by_hand(const luil::rect_f& box, const float scale, const std::u8string_view title, const char32_t glyph, const bool dim)
        {
            luil::dialog_caption_config caption {};
            caption.owner = u8"t-caption";
            caption.title = title;
            caption.title_font_size = 13.0f;
            caption.close = luil::make_message_action(close_help_intent {});
            caption.glyph = glyph;
            if (dim)
                caption.glyph_color = [](const luil::ui_color_palette& palette) { return palette.secondary_foreground; };
            luil::panel_config surface {};
            surface.background = [](const luil::ui_color_palette& palette) { return palette.surface_background; };
            auto panel { std::make_unique<luil::panel_element>(luil::ui_element_id { kind_panel, u8"t-caption-surface" }, std::move(surface)) };
            panel->set_content(std::make_unique<luil::dialog_caption_element>(std::move(caption)));
            const luil::ui_tree tree { luil::make_arranged_tree(std::move(panel), box, scale) };
            return capture(tree, nullptr, static_cast<int>(1280.0f * scale), static_cast<int>(800.0f * scale), scale, caption_start(box, scale));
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
            confirm.targets.assign({ std::move(row) });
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
            result.outcomes.assign({ std::move(row) });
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
        //  - artifact면 예외 대신 기본으로 고르지 않는 정리 조건 US-1이 같은 폴더를 잡는다
        //    ("US-1 정리 조건 · 손으로 둔 출력 · 상대 경로 = <경로> — 기본으로 고르지 않습니다").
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

        // 크기 지도 칸 툴팁의 한 줄(line: 0이 첫 줄)을 그린다. name은 "top" 아래 폴더의 이름이고 그 안에 "inner\data.bin"(bytes)이 있다.
        //  - inner가 거짓이면 그 폴더 칸(판정 없음)의 툴팁이다. 첫 줄은 "<이름> · <크기>"다.
        //  - inner가 참이면 그 폴더를 정리 조건(US-1, 처음 체크)으로 잡고 그 안쪽 칸("inner")의 툴팁이다. 둘째 줄은
        //    "정리 후보 안쪽 — <이름>(후보(H))에 포함 · 후보 체크됨"이다(품은 후보가 체크되었다).
        [[nodiscard]] std::optional<drawn_region> draw_tooltip_line(const std::u8string_view name, const std::uint64_t bytes, const bool inner, const int line)
        {
            classifier_test::tree_builder tree { L"C:\\ws\\proj" };
            tree.set_flags(0, node_flag::has_cmake_lists);
            const node_index top { tree.directory(0, u8"top") };
            const node_index folder { tree.directory(top, name) };
            const node_index under { tree.directory(folder, u8"inner") };
            tree.file(under, u8"data.bin", bytes);
            const scan_result result { tree.build() };
            const std::u8string key { u8"top\\" + std::u8string { name } };
            classify_options options {};
            if (inner)
            {
                user_artifact_rule rule {};
                rule.id = u8"US-1";
                rule.name = u8"손으로 둔 출력";
                rule.kind = user_match_kind::relative_path;
                rule.pattern = key;
                options.user_rules.rules = { rule };
            }
            const classification classes { classify(result, options, read_text_file {}) };
            treemap_view view {};
            view.model = build_treemap_model(result, classes, inner ? key : std::u8string { u8"top" }, 1200.0f, 800.0f);
            view.tooltip_owner = inner ? key + u8"\\inner" : key;
            const auto cell { std::ranges::find_if(view.model->cells, [&view](const treemap_cell& item) { return item.owner == view.tooltip_owner; }) };
            WSC_CHECK(cell != view.model->cells.end());
            view.checked.assign(view.model->cells.size(), 0);
            if (inner && cell != view.model->cells.end())
                view.checked[static_cast<std::size_t>(cell - view.model->cells.begin())] = treemap_container_checked;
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
            WSC_CHECK(std::abs(box.width - 248.0f) < 0.01f);
            WSC_CHECK(box.height >= 16.0f * static_cast<float>(line + 1) - 0.01f);
            return capture(*content, nullptr, static_cast<int>(std::ceil(box.width)), static_cast<int>(std::ceil(box.height)), 1.0f
                , luil::rect_f { box.x, box.y + 16.0f * static_cast<float>(line), box.width, 16.0f }
            );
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

        // 행 툴팁 시험의 폴더 열기 자리다. CMake 둘(alpha, 이름이 긴 작업 영역), Visual Studio 하나(gamma), 후보가 없는 저장소 하나(delta).
        //  - 이름이 긴 작업 영역은 가장 커서 표의 맨 위 묶음이고, 묶음 행의 이름 열에 다 들지 않아 이름이 줄어 그려진다.
        //  - delta는 .git(보호 행)뿐이라 후보가 0개다. 그 보호 행에 자물쇠가 선다.
        constexpr std::u8string_view wide_workspace { u8"a-workspace-folder-whose-name-is-long-enough-to-be-shortened-in-the-table" };

        void make_many(const std::filesystem::path& root)
        {
            make_workspace(root / L"alpha");
            put_file(root / L"gamma" / L"gamma.sln", "Microsoft Visual Studio Solution File");
            put_file(root / L"gamma" / L".vs" / L"Browse.VC.db", std::string(5000, 'g'));
            put_file(root / L"delta" / L".git" / L"HEAD", "ref: refs/heads/main");
            put_file(root / L"delta" / L"src" / L"main.cpp", "int main() {}");
            const std::filesystem::path wide { root / std::filesystem::path { std::u8string { wide_workspace } } };
            put_file(wide / L"CMakeLists.txt", "project(wide)");
            put_file(wide / L".vs" / L"Browse.VC.db", std::string(60000, 'w'));
        }

        [[nodiscard]] std::vector<luil::app_message> messages_of(const std::vector<luil::input_action>& actions)
        {
            std::vector<luil::app_message> messages {};
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                    messages.push_back(*message);
            }
            return messages;
        }

        template<typename intent_type>
        [[nodiscard]] const intent_type* find_intent(const std::vector<luil::app_message>& messages)
        {
            for (const luil::app_message& message : messages)
            {
                if (const intent_type* const intent { message.get<intent_type>() }; intent != nullptr)
                    return intent;
            }
            return nullptr;
        }

        // 그 요소의 가운데를 button으로 presses번 눌렀다 떼고 나온 앱 메시지를 누를 때마다 driver에 넣는다. 돌려주는 것은 나온 메시지 전부다.
        //  - 제어기 하나가 누름을 이어 받는다. 두 번 누르기는 같은 대상·같은 자리(거리 4 안)·500ms 안의 두 누름이라, click처럼
        //    누를 때마다 제어기를 새로 지으면 한 번 누르기 둘이 된다.
        //  - 누름 사이에 새 frame을 받는다. 창이 첫 누름의 메시지로 다시 그린 뒤 둘째 누름이 오는 것과 같다.
        [[nodiscard]] std::vector<luil::app_message> press(cleaner_driver& driver, const luil::ui_element_id& id, const luil::pointer_button button = luil::pointer_button::left, const int presses = 1)
        {
            std::vector<luil::app_message> sent {};
            std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const element { frame != nullptr && frame->tree != nullptr ? frame->tree->find(id) : nullptr };
            if (element == nullptr)
                return sent;
            const luil::rect_f box { element->bounds() };
            const float x { box.x + box.width / 2.0f };
            const float y { box.y + box.height / 2.0f };
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            std::chrono::steady_clock::time_point at {};
            for (int round { 0 }; round < presses; ++round)
            {
                if (round > 0)
                    frame = driver.make_frame();
                if (frame == nullptr || frame->tree == nullptr)
                    break;
                controller.set_tree(frame->tree);
                std::vector<luil::input_action> actions { controller.process(luil::pointer_pressed_event { x, y, button, at }) };
                at += std::chrono::milliseconds { 40 };
                for (luil::input_action& action : controller.process(luil::pointer_released_event { x, y, button, at }))
                    actions.push_back(std::move(action));
                at += std::chrono::milliseconds { 60 };
                for (luil::app_message& message : messages_of(actions))
                    sent.push_back(std::move(message));
                deliver(driver, actions);
            }
            return sent;
        }

        // driver 없이 지은 tree에서 그 요소의 가운데를 왼쪽으로 한 번 눌렀다 떼고 나온 앱 메시지다.
        [[nodiscard]] std::vector<luil::app_message> press(const std::shared_ptr<const luil::ui_tree>& tree, const luil::ui_element_id& id)
        {
            const luil::ui_element* const element { tree != nullptr ? tree->find(id) : nullptr };
            if (element == nullptr)
                return {};
            const luil::rect_f box { element->bounds() };
            const float x { box.x + box.width / 2.0f };
            const float y { box.y + box.height / 2.0f };
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(tree);
            const std::chrono::steady_clock::time_point start {};
            std::vector<luil::input_action> actions { controller.process(luil::pointer_pressed_event { x, y, luil::pointer_button::left, start }) };
            for (luil::input_action& action : controller.process(luil::pointer_released_event { x, y, luil::pointer_button::left, start + std::chrono::milliseconds { 40 } }))
                actions.push_back(std::move(action));
            return messages_of(actions);
        }

        // 포인터를 그 요소의 가운데로 옮겨 온 뒤의 hover다. target·tooltip은 그 자리에 설 툴팁의 임자와 글이다(`ui_tree::tooltip_target`).
        //  - 툴팁 시계는 포인터가 움직여 들어와야 선다. 그래서 이동 사건 하나를 보낸다.
        struct hover_view
        {
            luil::ui_element_id hovered {};
            luil::ui_element_id tooltip_owner {};
            luil::ui_element_id target {};
            std::u8string tooltip {};
        };

        [[nodiscard]] hover_view hover(const std::shared_ptr<const luil::ui_tree>& tree, const luil::ui_element_id& id)
        {
            hover_view view {};
            const luil::ui_element* const element { tree != nullptr ? tree->find(id) : nullptr };
            if (element == nullptr)
                return view;
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(tree);
            const luil::rect_f box { element->bounds() };
            static_cast<void>(controller.process(luil::pointer_moved_event { box.x + box.width / 2.0f, box.y + box.height / 2.0f, std::chrono::steady_clock::time_point {} }));
            const luil::interaction_snapshot& snapshot { controller.snapshot() };
            view.hovered = snapshot.hovered;
            view.tooltip_owner = snapshot.tooltip_owner;
            if (const luil::ui_element* const target { tree->tooltip_target(snapshot) }; target != nullptr)
            {
                view.target = target->id();
                view.tooltip = target->tooltip();
            }
            return view;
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
                state.confirm->suspects.assign({ { .path = text, .names = { name, u8"notes.txt" } } });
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
        suspected.confirm->suspects.assign({ { .path = path, .names = { u8"main.cpp", u8"notes.txt", u8"a.h", u8"b.h" } } });
        const luil::ui_tree suspect_tree { arranged(build_confirm_dialog(suspected, 1280.0f, 800.0f), 1280.0f, 800.0f) };
        const luil::ui_element* const suspect { find_owner(suspect_tree, u8"confirm-suspect-0") };
        const std::u8string suspect_text { path + u8" — main.cpp, notes.txt, a.h, b.h" };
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
        //  - "앞이 보인다"는 이 시험 글꼴(한글이 .notdef 폭)에서다. 가운데 줄임은 앞뒤를 글자 수로 반씩 나누므로, 앱 글꼴에서는 넓은
        //    한글 머리 글("EX-1 예외 폴더 · …")이 앞 몫을 써 경로의 앞이 보이지 않을 수 있다. 끝 이름은 앱 글꼴에서도 보인다.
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
        // 기본으로 고르지 않는 정리 조건은 근거 뒤에 " — 기본으로 고르지 않습니다"가 붙는다. 그 꼬리를 남기고 근거만 줄여 끝의
        // 폴더 이름이 보인다. 줄 전체를 가운데 줄이면 꼬리가 뒤 몫을 다 써 이름이 하나도 남지 않았다.
        //  - 이름이 첫 글자부터 보이는 것(첫 글자만 다른 두 이름이 갈린다)은 이 시험 글꼴(한글이 .notdef 폭)에서다. 앱 글꼴에서는
        //    가운데 줄임이 앞뒤를 글자 수로 반씩 나눠 넓은 한글 규칙 이름 글이 앞 몫을 다 쓰고, 뒤에는 끝 몇 글자만 남아 이름의 앞이
        //    잘린다("US-1 산출…out-x64"). design.md 크기 지도 툴팁의 [ ] 항목이다.
        //  - 근거의 앞 몫은 규칙 이름 글("US-1 정리 조건 · …")이 쓰므로 패턴의 앞은 어느 쪽이든 보이지 않는다(보지 않는다).
        check_tail_drawn(draw_tooltip_note(first, u8"a-out-x64", false, true), draw_tooltip_note(first, u8"b-out-x64", false, true));
    }

    WSC_TEST("fix: 크기 지도 툴팁의 긴 칸 이름은 크기를 남기고 가운데를 줄이며, 안쪽 칸의 후보 이름도 끝이 보인다")
    {
        // pnpm 폴더처럼 라틴 글자 40여 자를 넘는 이름이다. 첫 줄의 굵은 이름이 폭(248)을 다 쓰면 끝이 "…"로 줄고 " · 크기"가
        // 그려지지 않았다(S2). 끝 한 글자만 다른 두 이름(끝이 보인다)과 크기만 다른 둘(크기가 그려진다)을 견준다.
        const std::u8string name_a { u8"typescript-eslint+typescript-estree@6.21.0_typescript@5.3.3-a" };
        const std::u8string name_b { name_a.substr(0, name_a.size() - 1) + u8"b" };
        const std::optional<drawn_region> first { draw_tooltip_line(name_a, 400000, false, 0) };
        if (first.has_value())
            check_overflows(name_a, 11.0f, 1.0f, first->bounds);
        check_tail_drawn(first, draw_tooltip_line(name_b, 400000, false, 0));
        check_pixels(first, draw_tooltip_line(name_a, 900000000, false, 0), true);
        // 안쪽 칸의 둘째 줄 "정리 후보 안쪽 — <후보>(후보(H))에 포함 · 후보 체크됨"은 줄 전체를 가운데에서 줄여, 뒤 몫을 꼬리 글이
        // 거의 다 쓰고 후보 이름은 끝 한두 글자만 남았다(S3). 후보 이름만 가운데를 줄이면 이름의 끝 몇 글자가 남는다. 그래서 끝에서
        // 셋째 글자만 다른 두 이름("…5.3.3-a"·"…5.3.4-a")을 견준다 — 고치기 전에는 그 글자가 그려지지 않아 픽셀이 같았다.
        const std::u8string name_c { name_a.substr(0, name_a.size() - 3) + u8"4-a" };
        check_tail_drawn(draw_tooltip_line(name_a, 400000, true, 1), draw_tooltip_line(name_c, 400000, true, 1));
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

    WSC_TEST("fix: 글자 크기를 키워 규칙 미리 보기의 문장이 두 줄이 되어도 범위 줄은 문장 아래에 선다")
    {
        // 조건 US-1이 다른 작업 영역에 묶였다. 미리 보기는 "이 작업 영역에는 쓰이지 않습니다"와 그 아래 범위 줄을 보인다.
        //  - 앱과 같은 글자 대체(한글은 맑은 고딕)와 시스템 글자 크기 표를 이 test 안에서만 세운다. 대체가 없으면 한글이 .notdef 폭이라
        //    문장이 짧아져 좁은 열에서도 한 줄이다 — 두 줄 문장을 만들지 못한다.
        //  - 라벨은 줄을 상자로 자르지 않는다. 그래서 문장 상자가 아니라 문장이 바란 줄들의 아래 끝을 범위 줄 위 끝과 견준다.
        const elision_scratch folder { L"wsc-fix-preview-scope-text-scale" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        {
            saved_settings settings {};
            user_artifact_rule rule {};
            rule.id = u8"US-1";
            rule.kind = user_match_kind::folder_name;
            rule.pattern = u8"out";
            rule.workspace = u8"D:\\projects\\clients\\northwind\\another-workspace";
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
        bool wrapped { false };
        {
            const luil::scoped_registry_font_fallback fallback {};
            for (const float text_scale : { 1.0f, 1.5f, 2.0f })
            {
                const text_scale_scope sizes { text_scale };
                for (const window_case value : { window_case { 1280.0f, 800.0f, 1.0f }, window_case { 960.0f, 600.0f, 1.0f } })
                {
                    set_window(driver, value);
                    const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                    const luil::ui_element* const message { frame != nullptr ? find_owner(*frame, u8"rules-preview-message") : nullptr };
                    const luil::ui_element* const scope { frame != nullptr ? find_owner(*frame, u8"rules-preview-scope") : nullptr };
                    WSC_CHECK(message != nullptr && scope != nullptr);
                    if (message == nullptr || scope == nullptr)
                        continue;
                    const luil::measure_context measure { .scale = value.scale };
                    const luil::rect_f box { message->bounds() };
                    const std::optional<luil::size_f> wanted { message->preferred_size(measure, box.width / value.scale) };
                    const std::optional<luil::size_f> one_line { message->preferred_size(measure, std::numeric_limits<float>::infinity()) };
                    WSC_CHECK(wanted.has_value() && one_line.has_value());
                    if (wanted.has_value() == false || one_line.has_value() == false)
                        continue;
                    const float bottom { box.y + wanted->height * value.scale };
                    std::printf("  preview %.0fx%.0f text %.1f: message box %.1f wanted %.1f (one line %.1f), bottom %.1f, scope top %.1f\n"
                        , value.width, value.height, text_scale, box.height, wanted->height * value.scale, one_line->height * value.scale, bottom, scope->bounds().y
                    );
                    wrapped = wrapped || wanted->height > one_line->height + 0.5f;
                    WSC_CHECK(bottom <= scope->bounds().y + 0.5f);
                }
            }
        }
        // 두 줄 문장이 한 번도 나오지 않으면 견주기가 헛돈다.
        WSC_CHECK(wrapped);
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
        driver.stop_workers();
    }

    WSC_TEST("fix: 좁은 규칙 미리 보기의 묶음 머리는 오른쪽 글을 자르지 않고 두 줄이 겹치지 않는다")
    {
        // 창 최소(960×600)의 미리 보기 열은 좁아 묶음 머리를 두 줄로 쌓는다. 앞 판은 위 줄에 제목과 오른쪽 글 "처음 체크"를
        // 함께 두어 글이 열 끝에서 말줄임 없이 잘렸고("처음 ㅊ"), 줄 높이 14가 11px 라벨(18)보다 낮아 둘째 줄이 제목과 겹치고
        // 아래 구분선에 붙었다(BUG-1). 앱과 같은 한글 폭이어야 겹침이 나므로 글자 대체를 이 test 안에서만 세운다.
        const elision_scratch folder { L"wsc-fix-preview-group-narrow" };
        const std::filesystem::path workspace { folder.path() / L"ws" };
        make_workspace(workspace);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        {
            saved_settings settings {};
            user_artifact_rule rule {};
            rule.id = u8"US-1";
            rule.kind = user_match_kind::folder_name;
            rule.pattern = u8"gen";
            settings.user_rules.rules = { rule };
            WSC_CHECK(save_settings(options.settings_path, settings, nullptr));
        }
        cleaner_driver driver { options };
        set_window(driver, window_cases[0]);
        WSC_CHECK(open_and_wait(driver, workspace, open_mode::workspace));
        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, u8"US-1" } });
        WSC_CHECK(settle(driver, [](const app_state& state)
            {
                return state.rules.has_value() && state.rules->preview != nullptr && state.rules->preview_revision == state.rules->draft_revision
                    && state.rules->preview->items.contains(u8"US-1")
                ;
            }
        ));
        // 글자 크기(OS 텍스트 크기)를 키워도 같다. 앞 판은 줄 높이를 상수 18로 박아 125%부터 두 줄이 겹치고, 150%부터 둘째 줄의
        // 수치와 "처음 체크"가 열 끝을 넘었으며, 200%부터 둘째 줄이 아래 구분선을 넘었다.
        const luil::scoped_registry_font_fallback fallback {};
        for (const float text_scale : { 1.0f, 1.25f, 1.5f, 2.0f, 2.25f })
        {
            const text_scale_scope sizes { text_scale };
            for (const window_case value : { window_case { 960.0f, 600.0f, 1.0f }, window_case { 960.0f, 600.0f, 1.5f }, window_case { 960.0f, 600.0f, 2.0f } })
            {
                set_window(driver, value);
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                WSC_CHECK(frame != nullptr);
                if (frame == nullptr)
                    continue;
                bool seen { false };
                for (std::size_t index { 0 }; index < 4; ++index)
                {
                    const std::u8string owner { u8"rules-preview-group-" + format_count(index) };
                    const luil::ui_element* const trailing { find_owner(*frame, owner + u8"-trailing") };
                    if (trailing == nullptr)
                        continue;
                    const luil::ui_element* const title { find_owner(*frame, owner + u8"-title") };
                    const luil::ui_element* const count { find_owner(*frame, owner + u8"-count") };
                    const luil::ui_element* const panel { find_owner(*frame, owner + u8"-panel") };
                    WSC_CHECK(title != nullptr && count != nullptr && panel != nullptr);
                    if (title == nullptr || count == nullptr || panel == nullptr)
                        continue;
                    // 좁은 갈래(수치가 둘째 줄)만 본다.
                    if (count->bounds().y < title->bounds().y + 1.0f)
                        continue;
                    seen = true;
                    const luil::measure_context measure { .scale = value.scale };
                    const float unbounded { std::numeric_limits<float>::infinity() };
                    const std::optional<luil::size_f> wanted { trailing->preferred_size(measure, unbounded) };
                    const std::optional<luil::size_f> title_wanted { title->preferred_size(measure, unbounded) };
                    const std::optional<luil::size_f> count_wanted { count->preferred_size(measure, unbounded) };
                    WSC_CHECK(wanted.has_value() && title_wanted.has_value() && count_wanted.has_value());
                    if (wanted.has_value() == false || title_wanted.has_value() == false || count_wanted.has_value() == false)
                        continue;
                    const luil::rect_f t { title->bounds() };
                    const luil::rect_f c { count->bounds() };
                    const luil::rect_f r { trailing->bounds() };
                    const luil::rect_f p { panel->bounds() };
                    std::printf("  group %zu %.0fx%.0f@%.1f text %.2f: title %.1f+%.1f (wants %.1f) right %.1f, count %.1f+%.1f right %.1f, trailing x %.1f w %.1f of %.1f, panel right %.1f bottom %.1f\n"
                        , index, value.width, value.height, value.scale, text_scale, t.y, t.height, title_wanted->height * value.scale, t.x + t.width, c.y, c.height, c.x + c.width
                        , r.x, r.width, wanted->width * value.scale, p.x + p.width, p.y + p.height
                    );
                    // 오른쪽 글은 줄지 않고 열 안에 선다. 제목과 수치도 열 끝을 넘지 않고, 수치는 오른쪽 글과 겹치지 않는다.
                    WSC_CHECK(r.width + 0.5f >= wanted->width * value.scale);
                    WSC_CHECK(r.x + r.width <= p.x + p.width + 0.5f);
                    WSC_CHECK(t.x + t.width <= p.x + p.width + 0.5f);
                    WSC_CHECK(c.x + c.width <= r.x + 0.5f);
                    // 두 줄은 각자 라벨이 바라는 높이를 받고 겹치지 않는다.
                    WSC_CHECK(t.height + 0.5f >= title_wanted->height * value.scale);
                    WSC_CHECK(c.height + 0.5f >= count_wanted->height * value.scale);
                    WSC_CHECK(c.y + 0.5f >= t.y + t.height);
                    // 아래 구분선(1px)과 둘째 줄 사이에 틈이 있다.
                    WSC_CHECK(c.y + c.height + value.scale <= p.y + p.height - value.scale + 0.5f);
                }
                // 글자 크기와 배율마다 좁은 갈래가 섰다. 서지 않으면 견주기가 헛돈다.
                WSC_CHECK(seen);
            }
        }
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
        driver.stop_workers();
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

    WSC_TEST("presentation: the sidebar rows carry the workspace path, kind and candidate count in a row tooltip and still take presses")
    {
        // 시안(WorkspacesV2)의 행 툴팁이다. 작업 영역 행은 "<절대 경로> — <종류 전체 이름> · 후보 N개", "전체"는 "<연 폴더> — 모든
        // 작업 영역의 후보를 함께 봅니다"다. 행 자신의 툴팁(virtual_list_item::tooltip)이라 누르기·두 번 누르기는 그대로 행의 것이다.
        const elision_scratch folder { L"wsc-row-tips-sidebar" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_many(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root, open_mode::folder_of_workspaces));
        set_window(driver, window_cases[0]);
        const std::u8string base { to_utf8(root.native()) };
        const workspace_summary* const alpha { find_workspace(driver.state(), u8"alpha") };
        const workspace_summary* const gamma { find_workspace(driver.state(), u8"gamma") };
        const workspace_summary* const delta { find_workspace(driver.state(), u8"delta") };
        WSC_CHECK(alpha != nullptr && alpha->kind == workspace_kind::cmake && alpha->candidate_count > 0);
        WSC_CHECK(gamma != nullptr && gamma->kind == workspace_kind::visual_studio);
        WSC_CHECK(delta != nullptr && delta->kind == workspace_kind::repository && delta->candidate_count == 0);
        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
        WSC_CHECK(frame != nullptr && frame->tree != nullptr);
        if (frame == nullptr || frame->tree == nullptr || alpha == nullptr || gamma == nullptr || delta == nullptr)
        {
            driver.stop_workers();
            return;
        }
        const auto row_id = [](const std::u8string_view key) { return luil::virtual_list_row_id(sidebar_list_owner, key); };
        const auto tooltip_of = [&frame](const luil::ui_element_id& id) -> std::u8string
        {
            const luil::ui_element* const row { frame->tree->find(id) };
            return row != nullptr ? row->tooltip() : std::u8string { u8"(행 없음)" };
        };
        // 종류는 접근 이름과 같은 긴 이름이고, 후보 수는 상세 카드의 "후보 N개"와 같은 값이다.
        const std::u8string alpha_tip { base + u8"\\alpha — CMake 작업 영역 · 후보 " + format_count(alpha->candidate_count) + u8"개" };
        const std::u8string gamma_tip { base + u8"\\gamma — Visual Studio 작업 영역 · 후보 " + format_count(gamma->candidate_count) + u8"개" };
        WSC_CHECK(tooltip_of(row_id(u8"alpha")) == alpha_tip);
        WSC_CHECK(tooltip_of(row_id(u8"gamma")) == gamma_tip);
        // 후보가 없는 작업 영역도 수를 말한다(시안의 "후보 0개").
        WSC_CHECK(tooltip_of(row_id(u8"delta")) == base + u8"\\delta — 저장소 · 후보 0개");
        WSC_CHECK(tooltip_of(row_id(sidebar_all_key)) == base + u8" — 모든 작업 영역의 후보를 함께 봅니다");
        const luil::ui_element* const separator { frame->tree->find(row_id(sidebar_separator_key)) };
        WSC_CHECK(separator == nullptr || separator->has_tooltip() == false);
        // 보조 기술 이름은 그대로이고, 툴팁은 도움말로 함께 실린다.
        if (const luil::ui_element* const row { frame->tree->find(row_id(u8"alpha")) }; row != nullptr)
        {
            WSC_CHECK(row->accessibility().name == workspace_access_name(*alpha));
            WSC_CHECK(luil::access_info_of(*row).help == alpha_tip);
        }
        // 포인터를 올리면 hover도 툴팁도 행이다.
        const hover_view over { hover(frame->tree, row_id(u8"gamma")) };
        WSC_CHECK(over.hovered == row_id(u8"gamma"));
        WSC_CHECK(over.tooltip_owner == luil::ui_element_id {});
        WSC_CHECK(over.target == row_id(u8"gamma") && over.tooltip == gamma_tip);

        // 누르면 고르고, 두 번 누르면 그 작업 영역으로 확대하고, "전체"를 누르면 거르기·확대를 푼다.
        {
            const std::vector<luil::app_message> sent { press(driver, row_id(u8"gamma")) };
            const select_workspace_intent* const pick { find_intent<select_workspace_intent>(sent) };
            WSC_CHECK(pick != nullptr && pick->key == u8"gamma");
            WSC_CHECK(driver.state().workspace_filter == u8"gamma");
        }
        {
            const std::vector<luil::app_message> sent { press(driver, row_id(u8"alpha"), luil::pointer_button::left, 2) };
            const zoom_workspace_intent* const zoom { find_intent<zoom_workspace_intent>(sent) };
            WSC_CHECK(zoom != nullptr && zoom->key == u8"alpha");
            WSC_CHECK(driver.state().zoom == u8"alpha");
        }
        {
            const std::vector<luil::app_message> sent { press(driver, row_id(sidebar_all_key)) };
            WSC_CHECK(find_intent<select_workspace_intent>(sent) != nullptr);
            WSC_CHECK(driver.state().workspace_filter.empty() && driver.state().zoom.empty());
        }
        driver.stop_workers();
    }

    WSC_TEST("presentation: the table name cell and an elided group name carry the full name in a tooltip that passes presses to the row")
    {
        // 시안(MainV2·WorkspacesV2)의 이름 칸 툴팁은 줄이지 않은 이름(작업 영역 루트 기준 상대 경로)이고 꼬리는 넣지 않는다.
        // 칸 툴팁은 누름을 행으로 넘긴다: 칸 위의 누르기·두 번 누르기·우클릭이 행의 것이고 hover 바탕도 행에 선다. 묶음 행의
        // 이름·개수 글과 보호 행 자물쇠의 툴팁도 같다 — 툴팁만 달면 luil이 그 요소를 hit로 삼아(ui_element::interactive) 행 누름을
        // 가로챈다.
        const elision_scratch folder { L"wsc-row-tips-table" };
        const std::filesystem::path root { folder.path() / L"many" };
        make_many(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root, open_mode::folder_of_workspaces));
        set_window(driver, { 1600.0f, 1000.0f, 1.0f });
        const std::u8string wide { wide_workspace };
        const std::u8string child { wide + u8"\\.vs" };
        const std::u8string group { group_row_key(wide) };
        const std::u8string kept { u8"delta\\.git" };
        const luil::ui_element_id child_row { luil::virtual_list_row_id(u8"artifacts", child) };
        const luil::ui_element_id child_name { kind_cell, u8"name:" + child };
        const luil::ui_element_id group_row { luil::virtual_list_row_id(u8"artifacts", group) };
        const luil::ui_element_id lock_id { kind_mark, u8"artifact-lock:" + kept };
        luil::ui_element_id title_id {};
        luil::ui_element_id plain_id {};
        luil::ui_element_id count_id {};
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame != nullptr && frame->tree != nullptr);
            if (frame == nullptr || frame->tree == nullptr)
            {
                driver.stop_workers();
                return;
            }
            // 묶음 안 행의 이름 칸: 툴팁은 작업 영역 루트 기준 이름이고 누름을 넘긴다. 접근 이름은 그대로다.
            const luil::ui_element* const name { frame->tree->find(child_name) };
            WSC_CHECK(name != nullptr && name->tooltip() == u8".vs" && name->tooltip_passthrough());
            WSC_CHECK(name != nullptr && name->accessibility().name == u8".vs");
            // 보호 행은 꼬리(보호 이유)를 그리지만 툴팁은 이름뿐이다(시안 protected_row의 title).
            const luil::ui_element* const kept_name { frame->tree->find({ kind_cell, u8"name:" + kept }) };
            WSC_CHECK(kept_name != nullptr && kept_name->tooltip() == u8".git" && kept_name->tooltip_passthrough());
            WSC_CHECK(kept_name != nullptr && kept_name->accessibility().name.starts_with(u8".git — "));
            const luil::ui_element* const lock { frame->tree->find(lock_id) };
            WSC_CHECK(lock != nullptr && lock->tooltip() == u8"보호 — 체크할 수 없습니다" && lock->tooltip_passthrough());
            // 묶음 이름: 긴 이름은 줄어 그려지고 툴팁이 전체 이름이다. 줄지 않은 이름·개수 글도 make_label이 단 툴팁(제 글)이
            // 있어, 둘 다 누름을 넘겨야 묶음 행이 누름을 받는다.
            const luil::ui_element* const title { find_owner(*frame, u8"artifact-group-title:" + group) };
            WSC_CHECK(title != nullptr && title->accessibility().name != wide);
            WSC_CHECK(title != nullptr && title->tooltip() == wide && title->tooltip_passthrough());
            if (title != nullptr)
                title_id = title->id();
            const luil::ui_element* const plain { find_owner(*frame, u8"artifact-group-title:" + group_row_key(u8"alpha")) };
            WSC_CHECK(plain != nullptr && plain->accessibility().name == u8"alpha");
            WSC_CHECK(plain != nullptr && plain->tooltip() == u8"alpha" && plain->tooltip_passthrough());
            if (plain != nullptr)
                plain_id = plain->id();
            const luil::ui_element* const count { find_owner(*frame, u8"artifact-group-count:" + group) };
            WSC_CHECK(count != nullptr && count->has_tooltip() && count->tooltip_passthrough());
            if (count != nullptr)
                count_id = count->id();
            // 포인터를 올리면 hover는 행에, 툴팁은 칸에 선다.
            const hover_view over_name { hover(frame->tree, child_name) };
            WSC_CHECK(over_name.hovered == child_row);
            WSC_CHECK(over_name.tooltip_owner == child_name);
            WSC_CHECK(over_name.target == child_name && over_name.tooltip == u8".vs");
            const hover_view over_title { hover(frame->tree, title_id) };
            WSC_CHECK(over_title.hovered == group_row);
            WSC_CHECK(over_title.target == title_id && over_title.tooltip == wide);
            const hover_view over_lock { hover(frame->tree, lock_id) };
            WSC_CHECK(over_lock.hovered == luil::virtual_list_row_id(u8"artifacts", kept));
            WSC_CHECK(over_lock.target == lock_id);
        }

        // 이름 칸·묶음 이름(줄였든 아니든)·개수 글·자물쇠를 누르면 그 행을 고른다.
        {
            const std::vector<luil::app_message> sent { press(driver, child_name) };
            const table_pick_intent* const pick { find_intent<table_pick_intent>(sent) };
            WSC_CHECK(pick != nullptr && pick->key == child);
            WSC_CHECK(luil::selection_contains(driver.state().table_selection, child));
        }
        {
            const std::vector<luil::app_message> sent { press(driver, title_id) };
            const table_pick_intent* const pick { find_intent<table_pick_intent>(sent) };
            WSC_CHECK(pick != nullptr && pick->key == group);
            WSC_CHECK(luil::selection_contains(driver.state().table_selection, group));
            WSC_CHECK(driver.state().selected == wide);
        }
        {
            const std::vector<luil::app_message> sent { press(driver, plain_id) };
            const table_pick_intent* const pick { find_intent<table_pick_intent>(sent) };
            WSC_CHECK(pick != nullptr && pick->key == group_row_key(u8"alpha"));
            WSC_CHECK(driver.state().selected == u8"alpha");
        }
        {
            const std::vector<luil::app_message> sent { press(driver, count_id) };
            const table_pick_intent* const pick { find_intent<table_pick_intent>(sent) };
            WSC_CHECK(pick != nullptr && pick->key == group);
            WSC_CHECK(driver.state().selected == wide);
        }
        {
            const std::vector<luil::app_message> sent { press(driver, lock_id) };
            const table_pick_intent* const pick { find_intent<table_pick_intent>(sent) };
            WSC_CHECK(pick != nullptr && pick->key == kept);
            WSC_CHECK(luil::selection_contains(driver.state().table_selection, kept));
        }
        // 이름 칸의 우클릭은 그 행의 메뉴를, 묶음 이름의 우클릭은 그 작업 영역의 메뉴를 연다.
        {
            const std::vector<luil::app_message> sent { press(driver, child_name, luil::pointer_button::right) };
            const open_node_menu_intent* const menu { find_intent<open_node_menu_intent>(sent) };
            WSC_CHECK(menu != nullptr && menu->row == child);
            WSC_CHECK(driver.state().menu.has_value() && driver.state().menu->key == child);
            driver.handle(luil::app_message { close_node_menu_intent {} });
            WSC_CHECK(driver.state().menu.has_value() == false);
        }
        {
            const std::vector<luil::app_message> sent { press(driver, title_id, luil::pointer_button::right) };
            const open_node_menu_intent* const menu { find_intent<open_node_menu_intent>(sent) };
            WSC_CHECK(menu != nullptr && menu->row == group && menu->key == wide);
            WSC_CHECK(driver.state().menu.has_value() && driver.state().menu->key == wide);
            driver.handle(luil::app_message { close_node_menu_intent {} });
            WSC_CHECK(driver.state().menu.has_value() == false);
        }
        // 이름 칸을 두 번 누르면 그 항목의 부모(여기서는 작업 영역 루트)로 확대하고 그 행을 고른다.
        //  - 행을 먼저 골라 둔다. 고르는 누름이 상세 카드의 높이를 바꾸면(이 창에서 작업 영역 요약 154 → 항목 210) 표가 내려가 둘째 누름이
        //    다른 행에 떨어진다 — 툴팁과 무관한 배치 문제라 여기서는 그 누름을 빼고 툴팁이 두 번 누르기를 넘기는지만 본다.
        static_cast<void>(press(driver, child_name));
        {
            const std::vector<luil::app_message> sent { press(driver, child_name, luil::pointer_button::left, 2) };
            const table_double_click_intent* const twice { find_intent<table_double_click_intent>(sent) };
            WSC_CHECK(twice != nullptr && twice->key == child);
            WSC_CHECK(driver.state().zoom == wide);
            WSC_CHECK(luil::selection_contains(driver.state().table_selection, child));
        }
        // 묶음 이름을 두 번 누르면 그 작업 영역으로 확대한다. 확대를 풀고 다른 묶음(alpha)을 눌러 앞의 확대와 섞이지 않게 한다.
        // 위와 같은 까닭으로 묶음 행을 먼저 골라 둔다.
        driver.handle(luil::app_message { select_workspace_intent {} });
        WSC_CHECK(driver.state().zoom.empty());
        static_cast<void>(press(driver, plain_id));
        WSC_CHECK(driver.state().selected == u8"alpha");
        {
            const std::vector<luil::app_message> sent { press(driver, plain_id, luil::pointer_button::left, 2) };
            const table_double_click_intent* const twice { find_intent<table_double_click_intent>(sent) };
            WSC_CHECK(twice != nullptr && twice->key == group_row_key(u8"alpha"));
            WSC_CHECK(driver.state().zoom == u8"alpha");
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 기본 규칙 표의 이름·짐작 배지·설명 칸·자물쇠와 못 연 폴더 목록의 까닭 줄을 눌러도 그 행을 고른다")
    {
        // 이 칸들은 툴팁을 단다(make_label은 제 글을 툴팁으로 단다). 툴팁이 누름을 넘기지 않으면 luil이 칸을 hit로 보아
        // (ui_element::interactive) 그 위의 누름이 행에 닿지 않고 행을 고르지 못했다. 산출물 표의 이름 칸·자물쇠와 같은 결함이다.
        const elision_scratch folder { L"wsc-elide-builtin-press" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        set_window(driver, window_cases[0]);
        driver.handle(luil::app_message { open_rules_intent { rules_tab::builtin, {} } });
        WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->tab == rules_tab::builtin);
        // 누를 칸의 owner와 그 행이다. 누르기 전마다 다른 행(CM-02)을 골라 두어 고른 행이 바뀌는지 본다.
        const std::pair<std::u8string_view, std::u8string_view> cells[] {
            { u8"name:CM-01", u8"CM-01" }
            , { u8"rules-builtin-guess:CM-06", u8"CM-06" }
            , { u8"summary:CM-01", u8"CM-01" }
            , { u8"rules-builtin-lock:CM-04", u8"CM-04" }
        };
        for (const auto& [owner, key] : cells)
        {
            driver.handle(luil::app_message { rules_select_intent { rules_tab::builtin, u8"CM-02" } });
            WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->selected_builtin == u8"CM-02");
            luil::ui_element_id id {};
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                const luil::ui_element* const cell { frame != nullptr && frame->tree != nullptr ? find_owner(*frame, owner) : nullptr };
                WSC_CHECK(cell != nullptr && cell->has_tooltip() && cell->tooltip_passthrough());
                if (cell == nullptr)
                    continue;
                id = cell->id();
                // 툴팁은 그대로 그 칸에 선다.
                const hover_view over { hover(frame->tree, id) };
                WSC_CHECK(over.target == id && over.tooltip.empty() == false);
            }
            const std::vector<luil::app_message> sent { press(driver, id) };
            const rules_select_intent* const pick { find_intent<rules_select_intent>(sent) };
            WSC_CHECK(pick != nullptr && pick->tab == rules_tab::builtin && pick->id == key);
            WSC_CHECK(driver.state().rules.has_value() && driver.state().rules->selected_builtin == key);
        }
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
        driver.stop_workers();

        // 못 연 폴더 목록: 커서는 첫 행이고, 셋째 행의 까닭 줄을 누르면 그 행 경로로 고르는 의도가 나온다.
        app_state state {};
        state.stage = app_stage::main;
        state.modal = modal_kind::scan_errors;
        scan_errors_view view {};
        for (const std::u8string_view name : { u8"alpha", u8"beta", u8"gamma", u8"delta" })
            view.rows.push_back({ .path = u8"C:\\locked\\" + std::u8string { name }, .reason = u8"권한이 없습니다" });
        view.cursor = view.rows.front().path;
        state.scan_errors = view;
        const auto tree { std::make_shared<const luil::ui_tree>(luil::make_arranged_tree(build_scan_errors_dialog(state, 1280.0f, 800.0f), { 0.0f, 0.0f, 1280.0f, 800.0f }, 1.0f)) };
        const std::u8string target { view.rows[2].path };
        const luil::ui_element* const reason { tree->root() != nullptr ? find_owner(*tree->root(), u8"scan-errors-reason:" + target) : nullptr };
        WSC_CHECK(reason != nullptr && reason->tooltip() == u8"권한이 없습니다" && reason->tooltip_passthrough());
        if (reason != nullptr)
        {
            const std::vector<luil::app_message> sent { press(tree, reason->id()) };
            const scan_errors_pick_intent* const pick { find_intent<scan_errors_pick_intent>(sent) };
            WSC_CHECK(pick != nullptr && pick->path == target);
        }
    }

    WSC_TEST("presentation: 대화상자 머리는 제목 앞에 제 글리프를 보조색으로 그리고, 열지 못한 폴더 목록의 머리에는 글리프가 없다")
    {
        app_state help {};
        help.modal = modal_kind::help;
        help.help = help_view_state {};
        app_state rules {};
        rules.modal = modal_kind::rules;
        rules.rules = rules_editor_state {};
        app_state settings {};
        settings.modal = modal_kind::settings;
        const app_state exclusion { quick_state(u8"src", {}) };
        app_state artifact { exclusion };
        artifact.quick->kind = quick_rule_kind::artifact;
        app_state errors {};
        errors.modal = modal_kind::scan_errors;
        errors.scan_errors = scan_errors_view {};
        errors.scan_errors->rows.push_back({ .path = u8"C:\\locked\\alpha", .reason = u8"권한이 없습니다" });
        errors.scan_errors->cursor = errors.scan_errors->rows.front().path;

        struct caption_case
        {
            const char* name;
            const app_state& state;
            std::unique_ptr<luil::ui_element> (*build)(const app_state&, float, float);
            std::u8string_view owner;
            std::u8string_view title;
            // 0이면 글리프가 없어야 한다.
            char32_t glyph;
        };
        const caption_case cases[] {
            { "help", help, build_help_dialog, u8"help-caption", u8"도움말", luil::codicons::icon_question }
            , { "rules", rules, build_rules_dialog, u8"rules-caption", u8"규칙·예외 관리", luil::codicons::icon_law }
            , { "settings", settings, build_settings_dialog, u8"settings-caption", u8"설정", luil::codicons::icon_settings_gear }
            , { "quick artifact", artifact, build_quick_rule_dialog, u8"quick-caption", u8"정리 후보로 지정", luil::codicons::icon_add }
            , { "quick exclusion", exclusion, build_quick_rule_dialog, u8"quick-caption", u8"예외로 지정", luil::codicons::icon_shield }
            , { "scan errors", errors, build_scan_errors_dialog, u8"scan-errors-caption", u8"열지 못한 폴더 1개", 0 }
        };
        for (const float scale : { 1.0f, 1.5f })
        {
            for (const caption_case& item : cases)
            {
                const luil::ui_tree tree { arranged(item.build(item.state, 1280.0f, 800.0f), 1280.0f, 800.0f, scale) };
                const luil::ui_element* const caption { tree.find({ luil::ui_element_kind::dialog_caption, std::u8string { item.owner } }) };
                WSC_CHECK(caption != nullptr);
                if (caption == nullptr)
                    continue;
                const luil::rect_f box { caption->bounds() };
                const drawn_region drawn { capture(tree, nullptr, static_cast<int>(1280.0f * scale), static_cast<int>(800.0f * scale), scale, caption_start(box, scale)) };
                const bool same { drawn.pixels == draw_caption_by_hand(box, scale, item.title, item.glyph, true).pixels };
                if (same == false)
                    std::printf("    caption differs: %s @%.1f\n", item.name, scale);
                check_pixels(drawn, draw_caption_by_hand(box, scale, item.title, item.glyph, true), false);
                // 견주기가 헛돌지 않는다: 글리프가 없거나 있는 머리, 본문 색 글리프의 머리와는 다르다.
                check_pixels(drawn, draw_caption_by_hand(box, scale, item.title, item.glyph == 0 ? luil::codicons::icon_question : char32_t { 0 }, true), true);
                if (item.glyph != 0)
                    check_pixels(drawn, draw_caption_by_hand(box, scale, item.title, item.glyph, false), true);
                // 글리프는 꾸밈이라 접근 이름은 제목 그대로다.
                WSC_CHECK(luil::access_info_of(*caption).name == item.title);
            }
        }
    }

    WSC_TEST("presentation: the recent rows carry an open tooltip with the whole path and the row buttons keep their own")
    {
        // 시안(WelcomeV2)의 최근 행 툴팁은 "<경로> 열기"다. 고정한 행·여러 작업 영역 폴더·폴더가 없어진 행도 같고 묶음 머리에는 없다.
        // 행 끝의 고정·빼기 단추는 자기 툴팁을 그대로 쓴다(단추 위에서는 단추의 툴팁이 선다).
        app_state state {};
        state.stage = app_stage::welcome;
        const std::u8string first { u8"D:\\work\\products\\desktop-suite" };
        const std::u8string second { u8"D:\\work\\many-places" };
        const std::u8string third { u8"D:\\work\\gone-place" };
        state.settings.recents.push_back({ .path = first, .total_bytes = 1000, .artifact_bytes = 810, .pinned = true });
        state.settings.recents.push_back({ .path = second, .mode = open_mode::folder_of_workspaces, .workspace_count = 4 });
        state.settings.recents.push_back({ .path = third });
        state.missing_recents.insert(third);
        const auto tree { std::make_shared<const luil::ui_tree>(arranged(build_welcome_view(state, 1280.0f, 760.0f, std::chrono::system_clock::now()), 1280.0f, 760.0f)) };
        const auto row_id = [](const std::u8string_view path) { return luil::virtual_list_row_id(recent_list_owner, path); };
        for (const std::u8string& path : { first, second, third })
        {
            const luil::ui_element* const row { tree->find(row_id(path)) };
            WSC_CHECK(row != nullptr && row->tooltip() == path + u8" 열기");
        }
        const luil::ui_element* const gone { tree->find(row_id(third)) };
        WSC_CHECK(gone != nullptr && gone->tooltip() == u8"D:\\work\\gone-place 열기");
        for (const std::u8string_view key : { recent_group_pinned_key, recent_group_recent_key })
        {
            const luil::ui_element* const head { tree->find(row_id(key)) };
            WSC_CHECK(head != nullptr && head->has_tooltip() == false);
        }
        const luil::ui_element_id unpin { kind_button, u8"welcome-recent-pin:" + first };
        const luil::ui_element* const unpin_button { tree->find(unpin) };
        WSC_CHECK(unpin_button != nullptr && unpin_button->tooltip() == u8"고정 풀기");
        const luil::ui_element* const pin_button { tree->find({ kind_button, u8"welcome-recent-pin:" + second }) };
        WSC_CHECK(pin_button != nullptr && pin_button->tooltip() == u8"고정");
        const luil::ui_element* const forget_button { tree->find({ kind_button, u8"welcome-recent-forget:" + third }) };
        // 빼기 단추의 툴팁은 시안대로 키(Delete)를 함께 알린다. 접근 이름은 단추 이름 그대로다.
        WSC_CHECK(forget_button != nullptr && forget_button->tooltip() == u8"목록에서 빼기 (Delete)");
        WSC_CHECK(forget_button != nullptr && forget_button->accessibility().name == u8"목록에서 빼기");

        // 행 위에서는 행의 툴팁이, 단추 위에서는 단추의 툴팁이 선다.
        const hover_view over_row { hover(tree, row_id(second)) };
        WSC_CHECK(over_row.hovered == row_id(second));
        WSC_CHECK(over_row.tooltip_owner == luil::ui_element_id {});
        WSC_CHECK(over_row.target == row_id(second) && over_row.tooltip == second + u8" 열기");
        const hover_view over_button { hover(tree, unpin) };
        WSC_CHECK(over_button.hovered == unpin);
        WSC_CHECK(over_button.target == unpin && over_button.tooltip == u8"고정 풀기");

        // 행을 누르면 연다. 단추를 누르면 단추의 일이다.
        const std::vector<luil::app_message> opened { press(tree, row_id(second)) };
        const open_recent_intent* const open { find_intent<open_recent_intent>(opened) };
        WSC_CHECK(open != nullptr && open->path == second);
        const std::vector<luil::app_message> unpinned { press(tree, unpin) };
        const pin_recent_intent* const pin { find_intent<pin_recent_intent>(unpinned) };
        WSC_CHECK(pin != nullptr && pin->path == first);
        WSC_CHECK(find_intent<open_recent_intent>(unpinned) == nullptr);
    }
}
