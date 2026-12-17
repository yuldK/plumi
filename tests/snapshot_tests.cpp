#include "test_support.h"
#include "domain/cleanup_location.h"
#include "domain/text_catalog.h"

#include "infrastructure/win32/workspace_scanner.h"
#include "presentation/app_state.h"
#include "presentation/cleaner_driver.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/ui/app_icon.h"
#include "presentation/views/app_caption.h"
#include "presentation/views/main_view.h"

#include "luil/text/fonts.h"
#include "luil/ui/breadcrumb_element.h"
#include "luil/ui/check_element.h"
#include "luil/ui/draw_primitives.h"
#include "luil/ui/image_encode.h"
#include "luil/ui/ui_image.h"
#include "luil/ui/ui_interaction.h"
#include "luil/ui/ui_tree.h"

// 앞 판 luil의 화면 밖 그리기는 공개 API에 없었다. 주 tree와 팝업(우클릭 메뉴)을 창과 같은 차례로 그리는 길은
// 비공개 `draw_frame`뿐이라 그 헤더를 읽는다(앱 시험만 쓴다. luil은 고치지 않는다).
//  - luil 7695e7d에 공개 `render_frame`(luil/app/frame_render.h)이 생겼으나 코드 글꼴을 정하는 `set_configured_fonts`는 여전히
//    비공개다. 앱은 아직 쓰지 않는다 — 시안·결정이 먼저다.
#include "host/font_registry.h"
#include "host/frame_state.h"

#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkImageInfo.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <process.h>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

// 화면 밖 그리기 test다. 환경 변수 WSC_SNAPSHOT_DIR이 가리키는 폴더에 화면마다 PNG를 쓴다(값이 없으면 바로 끝난다).
// 배율 1.0·1.5·2.0, 창 1280×800·960×600, 다크·라이트로 시작 화면·메인·정리 후보 안쪽·대화상자·우클릭 메뉴를 그린다.
// 사람이 눈으로 잘림·겹침을 보는 장치다. 픽셀을 단언하지 않는다(글꼴·OS 대체 글꼴에 매이기 때문이다).
namespace wsc {
    namespace {
        [[nodiscard]] std::filesystem::path snapshot_folder()
        {
            wchar_t* raw { nullptr };
            std::size_t length { 0 };
            if (_wdupenv_s(&raw, &length, L"WSC_SNAPSHOT_DIR") != 0 || raw == nullptr)
                return {};
            std::filesystem::path folder { raw };
            std::free(raw);
            return active_ui_language() == ui_language::english && !folder.empty() ? folder / L"en" : folder;
        }

        class snapshot_scratch
        {
        public:
            explicit snapshot_scratch(const std::wstring_view name)
            {
                path_ = std::filesystem::temp_directory_path() / (std::wstring { name } + L"-" + std::to_wstring(_getpid()));
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
                std::filesystem::create_directories(path_, error);
            }

            snapshot_scratch(const snapshot_scratch&) = delete;
            snapshot_scratch& operator=(const snapshot_scratch&) = delete;

            ~snapshot_scratch()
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

        [[nodiscard]] std::string slashed(const std::filesystem::path& path)
        {
            std::string text { reinterpret_cast<const char*>(to_utf8(path.native()).c_str()) };
            for (char& unit : text)
            {
                if (unit == '\\')
                    unit = '/';
            }
            return text;
        }

        // CMake 작업 영역 하나다. 빌드 트리(확실)와 그 안의 여러 단계, .vs(후보), 손으로 쓴 파일이 든 out\gen(의심), .git(보호)이 있다.
        void make_workspace(const std::filesystem::path& root, const int weight)
        {
            put_file(root / L"CMakeLists.txt", "project(app)");
            put_file(root / L".git" / L"HEAD", "ref: refs/heads/main");
            put_file(root / L".git" / L"objects" / L"pack" / L"p.pack", std::string(static_cast<std::size_t>(5000 * weight), 'g'));
            put_file(root / L"src" / L"main.cpp", std::string(3000, 's'));
            put_file(root / L"src" / L"detail" / L"util.cpp", std::string(2000, 's'));
            const std::filesystem::path build { root / L"build" / L"vs2026" };
            std::string cache {};
            cache += "# This is the CMakeCache file.\r\n";
            cache += "CMAKE_CACHEFILE_DIR:INTERNAL=" + slashed(build) + "\r\n";
            cache += "CMAKE_GENERATOR:INTERNAL=Visual Studio 18 2026\r\n";
            cache += "CMAKE_HOME_DIRECTORY:INTERNAL=" + slashed(root) + "\r\n";
            put_file(build / L"CMakeCache.txt", cache);
            put_file(build / L"CMakeFiles" / L"cmake.check_cache", "x");
            put_file(build / L"CMakeFiles" / L"app.dir" / L"main.obj", std::string(static_cast<std::size_t>(9000 * weight), 'o'));
            put_file(build / L"Debug" / L"app.exe", std::string(static_cast<std::size_t>(16000 * weight), 'e'));
            put_file(build / L"Debug" / L"app.pdb", std::string(static_cast<std::size_t>(24000 * weight), 'p'));
            put_file(build / L"luil" / L"luil.dir" / L"Debug" / L"ui.obj", std::string(static_cast<std::size_t>(20000 * weight), 'l'));
            put_file(build / L"luil" / L"luil.dir" / L"Debug" / L"text.obj", std::string(static_cast<std::size_t>(12000 * weight), 'l'));
            put_file(build / L"_deps" / L"skia-build" / L"skia.lib", std::string(static_cast<std::size_t>(14000 * weight), 'k'));
            put_file(root / L".vs" / L"app" / L"Browse.VC.db", std::string(static_cast<std::size_t>(11000 * weight), 'v'));
            put_file(root / L"out" / L"gen" / L"app.bin", std::string(static_cast<std::size_t>(7000 * weight), 'a'));
            put_file(root / L"out" / L"gen" / L"notes.md", "# 손으로 쓴 메모");
            put_file(root / L"tools" / L"__pycache__" / L"x.pyc", std::string(4000, 'y'));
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
                    return state.stage == app_stage::main && state.classes != nullptr && state.row_items != nullptr
                        && (mode == open_mode::workspace || state.overview != nullptr);
                }
            );
        }

        void run(cleaner_driver& driver, const std::u8string_view id)
        {
            driver.handle(luil::app_message { run_command_intent { std::u8string { id } } });
        }

        // 떠 있는 대화상자·메뉴를 Esc로 닫는다(사용자가 하는 길). 바꾼 것이 있어 묻는 상자는 버리기로 닫는다.
        void close_all(cleaner_driver& driver)
        {
            driver.handle(luil::app_message { close_node_menu_intent {} });
            for (int round { 0 }; round < 3 && driver.state().modal != modal_kind::none; ++round)
            {
                if (driver.state().rules.has_value() && driver.state().rules->confirm_close)
                    driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
                if (driver.state().quick.has_value() && driver.state().quick->confirm_close)
                    driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::discard } });
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                cleaner_policy policy {};
                luil::interaction_controller controller { &policy };
                controller.set_tree(frame->tree);
                luil::key_pressed_event event {};
                event.key = luil::key_code::escape;
                for (const luil::input_action& action : controller.process(event))
                {
                    if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                        driver.handle(*message);
                }
            }
        }

        // 창이 하는 것처럼 글자마다 대체 글꼴(한글 → 맑은 고딕)을 찾는다. 등록하지 않으면 한글이 빈 네모로 그려진다.
        struct registry_fallback final : luil::font_fallback
        {
            [[nodiscard]] sk_sp<SkTypeface> for_codepoint(const char32_t codepoint) const override
            {
                return luil::fallback_typeface(codepoint);
            }

            [[nodiscard]] sk_sp<SkTypeface> for_styled_codepoint(const char32_t codepoint, const luil::font_style style) const override
            {
                return luil::fallback_typeface(codepoint, style);
            }
        };

        // 이 test 동안만 대체 글꼴을 등록한다. 다른 test는 지금처럼 대체 없이 잰다.
        class fallback_scope
        {
        public:
            fallback_scope()
            {
                luil::set_font_fallback(&fallback_);
            }

            fallback_scope(const fallback_scope&) = delete;
            fallback_scope& operator=(const fallback_scope&) = delete;

            ~fallback_scope()
            {
                luil::set_font_fallback(nullptr);
            }

        private:
            registry_fallback fallback_ {};
        };

        struct snapshot_fonts
        {
            sk_sp<SkTypeface> ui {};
            sk_sp<SkTypeface> code {};
            sk_sp<SkTypeface> codicon {};
        };

        // 앱 main과 같은 글꼴 차례다(Segoe UI, 한글은 맑은 고딕 대체). 배치(재기)도 같은 전역 글꼴을 보므로 test 안에서만 정한다.
        [[nodiscard]] const snapshot_fonts& load_fonts()
        {
            static const snapshot_fonts fonts { []
                {
                    luil::set_ui_typeface_families({ u8"Segoe UI", u8"Malgun Gothic" });
                    luil::set_configured_fonts({}, u8"Consolas");
                    snapshot_fonts loaded {};
                    loaded.ui = luil::configured_ui_typeface();
                    loaded.code = luil::configured_code_typeface();
                    loaded.codicon = luil::load_typeface_file(std::filesystem::path { WSC_CODICON_FONT });
                    return loaded;
                }()
            };
            return fonts;
        }

        struct snapshot_case
        {
            float width { 1280.0f };
            float height { 800.0f };
            float scale { 1.0f };
            luil::color_theme theme { luil::color_theme::dark };
        };

        [[nodiscard]] std::string case_name(const snapshot_case& value)
        {
            char text[64] {};
            std::snprintf(text, sizeof(text), "%s-%dx%d-s%02d"
                , value.theme == luil::color_theme::light ? "light" : "dark"
                , static_cast<int>(value.width), static_cast<int>(value.height)
                , static_cast<int>(value.scale * 10.0f + 0.5f)
            );
            return text;
        }

        // 지금 frame을 창과 같은 차례로 그려 PNG로 쓴다. 팝업은 앵커 표면의 자리에 겹친다(물리 픽셀).
        [[nodiscard]] bool write_snapshot(cleaner_driver& driver, const snapshot_case& value, const std::filesystem::path& path, const luil::ui_element_id& hovered)
        {
            const snapshot_fonts& fonts { load_fonts() };
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            if (frame == nullptr || frame->tree == nullptr)
                return false;
            const int width { static_cast<int>(value.width * value.scale + 0.5f) };
            const int height { static_cast<int>(value.height * value.scale + 0.5f) };
            std::map<std::u8string, std::pair<float, float>, std::less<>> origins { { std::u8string {}, { 0.0f, 0.0f } } };
            std::vector<luil::overlay_layer> overlays {};
            for (const luil::ui_popup& popup : frame->popups)
            {
                const auto anchor { origins.find(popup.anchor) };
                const std::pair<float, float> base { anchor == origins.end() ? std::pair { 0.0f, 0.0f } : anchor->second };
                const float x { base.first + popup.x * value.scale };
                const float y { base.second + popup.y * value.scale };
                origins[popup.id] = { x, y };
                luil::overlay_layer layer {};
                layer.tree = popup.tree.get();
                layer.bounds = { static_cast<int>(x + 0.5f), static_cast<int>(y + 0.5f), static_cast<int>(popup.width * value.scale + 0.5f), static_cast<int>(popup.height * value.scale + 0.5f) };
                layer.border = popup.border;
                overlays.push_back(layer);
            }
            luil::frame_state state {};
            state.width = width;
            state.height = height;
            state.dpi_scale = value.scale;
            state.theme = value.theme;
            state.accent_id = frame->appearance.accent_id;
            state.style = frame->style.get();
            state.tree = frame->tree.get();
            state.interaction.hovered = hovered;
            state.code_typeface = fonts.code.get();
            state.overlays = overlays;

            SkBitmap bitmap {};
            bitmap.allocN32Pixels(width, height);
            SkCanvas canvas { bitmap };
            luil::draw_frame(canvas, fonts.codicon.get(), fonts.ui.get(), state);

            const SkImageInfo info { SkImageInfo::Make(width, height, kRGBA_8888_SkColorType, kUnpremul_SkAlphaType) };
            std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u);
            if (bitmap.readPixels(info, pixels.data(), static_cast<std::size_t>(width) * 4u, 0, 0) == false)
                return false;
            std::u8string error {};
            const std::vector<std::uint8_t> png { luil::encode_png(luil::make_rgba_image(width, height, pixels), error) };
            if (png.empty())
                return false;
            std::error_code made {};
            std::filesystem::create_directories(path.parent_path(), made);
            std::ofstream stream { path, std::ios::binary };
            stream.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
            return stream.good();
        }
    }

    WSC_TEST("presentation: the Plumi title fits between the system menu icon and workspace name at each scale")
    {
        WSC_CHECK(app_icon().valid());
        WSC_CHECK(app_icon().width() == app_icon().height());
        const luil::caption_config caption { make_app_caption() };
        WSC_CHECK(caption.title == u8"Plumi");
        WSC_CHECK(caption.application_icon == 0);
        app_state state {};
        state.workspace_name = u8"작업 영역 " + std::u8string(120, u8'x');
        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            auto root { std::make_unique<luil::root_element>() };
            root->arrange({ { 0.0f, 0.0f, 960.0f * scale, 600.0f * scale }, scale });
            const float height { add_app_caption(*root, state, 960.0f * scale, scale) };
            const luil::ui_tree tree { std::move(root) };
            const auto* const bar { dynamic_cast<const luil::caption_element*>(tree.find({ luil::ui_element_kind::caption })) };
            const auto* const icon { tree.find({ kind_mark, u8"caption-icon" }) };
            const auto* const title { tree.find({ kind_mark, u8"caption-title" }) };
            WSC_CHECK(bar != nullptr && icon != nullptr && title != nullptr);
            if (bar == nullptr || icon == nullptr || title == nullptr)
                continue;
            const luil::rect_f box { icon->bounds() };
            WSC_CHECK(box.width > 0.0f && box.width == box.height);
            WSC_CHECK(box.x >= 0.0f && box.y >= 0.0f);
            WSC_CHECK(2.0f * box.x + box.width == static_cast<float>(caption.metrics.application_icon_slot_width) * scale);
            WSC_CHECK(2.0f * box.y + box.height == static_cast<float>(caption.metrics.height) * scale);
            WSC_CHECK(icon->hit_opaque() == false);
            WSC_CHECK(title->hit_opaque() == false);
            WSC_CHECK(title->accessibility().name == u8"Plumi");
            const luil::rect_f script { title->bounds() };
            WSC_CHECK(script.width > 0.0f && script.height > 0.0f);
            WSC_CHECK(script.y >= 0.0f && script.y + script.height <= height);
            WSC_CHECK(box.x + box.width < script.x);
            WSC_CHECK(script.x + script.width < static_cast<float>(bar->config().metrics.title_left_padding) * scale);
            WSC_CHECK(bar->config().title == u8"— " + state.workspace_name);
            WSC_CHECK(tree.find({ kind_mark, u8"caption-shield" }) == nullptr);
        }
    }

    WSC_TEST("presentation: the administrator shield fits after Plumi and does not intercept caption drags")
    {
        app_state state {};
        state.is_elevated = true;
        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            for (const bool opened : { false, true })
            {
                state.workspace_name = opened ? u8"긴 이름 " + std::u8string(120, u8'x') : std::u8string {};
                auto root { std::make_unique<luil::root_element>() };
                root->arrange({ { 0.0f, 0.0f, 960.0f * scale, 600.0f * scale }, scale });
                const float height { add_app_caption(*root, state, 960.0f * scale, scale) };
                const luil::ui_tree tree { std::move(root) };
                const auto* const bar { dynamic_cast<const luil::caption_element*>(tree.find({ luil::ui_element_kind::caption })) };
                const auto* const title { tree.find({ kind_mark, u8"caption-title" }) };
                const auto* const shield { tree.find({ kind_mark, u8"caption-shield" }) };
                WSC_CHECK(bar != nullptr && title != nullptr && shield != nullptr);
                if (bar == nullptr || title == nullptr || shield == nullptr)
                    continue;
                const luil::rect_f box { shield->bounds() };
                WSC_CHECK(shield->hit_opaque() == false);
                WSC_CHECK(box.width > 0.0f && box.height == height);
                WSC_CHECK(title->bounds().x + title->bounds().width < box.x);
                WSC_CHECK(box.x + box.width < static_cast<float>(bar->config().metrics.title_left_padding) * scale);
                WSC_CHECK(bar->accessibility().name == (opened ? u8"관리자 — " + state.workspace_name : u8"관리자"));
            }
        }
    }

    WSC_TEST("snapshot: check labels and rule switches share their entire hover and click target")
    {
        const snapshot_scratch scratch { L"plumi-hover" };
        const auto root { scratch.path() / L"ws" };
        make_workspace(root, 1);
        cleaner_options options {};
        options.settings_path = (scratch.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root, open_mode::workspace));

        // 표시만 담으면 상자 오른쪽과 글이 호버 밖으로 나간다. 글을 포함한 기본 폭과 줄 안의 실제 입력 영역을 함께 본다.
        const auto verify = [&driver](const std::u8string& owner, const std::u8string& row, const luil::check_style style)
        {
            luil::check_config config {};
            config.style = style;
            if (style == luil::check_style::checkbox)
                config.label = tr(u8"detail.check");
            const luil::check_element expected { std::move(config) };
            for (const float scale : { 1.0f, 1.5f, 2.0f })
            {
                driver.handle(luil::app_message { metrics_intent { 960.0f * scale, 600.0f * scale, scale } });
                const auto frame { driver.make_frame() };
                const auto* const check { frame->tree->find({ luil::ui_element_kind::check, owner }) };
                const auto* const parent { frame->tree->find({ kind_layout, row }) };
                WSC_CHECK(check != nullptr && parent != nullptr);
                if (check == nullptr || parent == nullptr)
                    continue;
                const luil::rect_f box { check->bounds() };
                const luil::rect_f line { parent->bounds() };
                const auto size { expected.preferred_size({ .scale = scale }, line.width / scale) };
                WSC_CHECK(size.has_value() && box.width + 0.5f >= size->width * scale);
                WSC_CHECK(box.y >= line.y && box.y + box.height <= line.y + line.height + 0.5f);
                WSC_CHECK(frame->tree->hit_test(box.x + 6.0f * scale, box.y + box.height / 2.0f) == check);
                WSC_CHECK(frame->tree->hit_test(box.x + box.width - 6.0f * scale, box.y + box.height / 2.0f) == check);
            }
        };
        driver.handle(luil::app_message { select_node_intent { u8".vs" } });
        verify(u8"detail-check", u8"detail-title-row", luil::check_style::checkbox);
        run(driver, command_ids::select_all);
        WSC_CHECK(driver.state().table_selection.keys.size() > 1);
        verify(u8"detail-check", u8"detail-title-row", luil::check_style::checkbox);

        driver.handle(luil::app_message { open_rules_intent { rules_tab::conditions, {} } });
        driver.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });
        verify(u8"rules-enabled:US-1", u8"rules-row:US-1", luil::check_style::toggle_switch);
        verify(u8"rules-item-enabled", u8"rules-form-enabled-row", luil::check_style::toggle_switch);
        driver.handle(luil::app_message { rules_tab_intent { rules_tab::builtin } });
        verify(u8"rules-builtin-enabled:CM-01", u8"rules-builtin-on:CM-01", luil::check_style::toggle_switch);
        driver.stop_workers();
    }

    WSC_TEST("snapshot: draw every screen to PNG at scale 1.0, 1.5, 2.0 (WSC_SNAPSHOT_DIR)")
    {
        const std::filesystem::path folder { snapshot_folder() };
        if (folder.empty())
            return;
        static_cast<void>(load_fonts());
        const fallback_scope fallback {};
        const snapshot_scratch scratch { L"wsc-snapshot" };
        const std::filesystem::path root { scratch.path() / L"many" };
        make_workspace(root / L"ws-alpha", 3);
        make_workspace(root / L"ws-beta", 1);
        put_file(root / L"outside" / L"build" / L"cache.bin", std::string(6000, 'z'));

        std::size_t written { 0 };
        for (const luil::color_theme theme : { luil::color_theme::dark, luil::color_theme::light })
        {
            cleaner_options options {};
            options.settings_path = (scratch.path() / (theme == luil::color_theme::light ? L"settings-light.json" : L"settings-dark.json")).native();
            options.theme = theme == luil::color_theme::light ? theme_choice::light : theme_choice::dark;
            options.fixed_drive = [](const std::wstring&) { return true; };
            options.discover_locations = []()
            {
                return std::vector<cleanup_location> {
                    { cleanup_location_kind::user_temp, LR"(C:\Users\Plumi\AppData\Local\Temp)" }
                    , { cleanup_location_kind::windows_temp, LR"(C:\Windows\Temp)" }
                    , { cleanup_location_kind::chrome, LR"(C:\Users\Plumi\AppData\Local\Google\Chrome\User Data\Default\Cache\Cache_Data)", u8"Default" }
                    , { cleanup_location_kind::chrome, LR"(C:\Users\Plumi\AppData\Local\Google\Chrome\User Data\Profile 1\Cache\Cache_Data)", u8"Profile 1" }
                    , { cleanup_location_kind::edge, LR"(C:\Users\Plumi\AppData\Local\Microsoft\Edge\User Data\Default\Cache\Cache_Data)", u8"Default" }
                    , { cleanup_location_kind::brave, LR"(C:\Users\Plumi\AppData\Local\BraveSoftware\Brave-Browser\User Data\Default\Cache\Cache_Data)", u8"Default" }
                    , { cleanup_location_kind::firefox, LR"(C:\Users\Plumi\AppData\Local\Mozilla\Firefox\Profiles\ab123.default-release\cache2\entries)", u8"ab123.default-release" }
                };
            };
            options.drive_reader = [](const std::wstring&) { return std::optional<drive_space> { drive_space { .label = L"C:", .total_bytes = 500ULL << 30, .free_bytes = 120ULL << 30 } }; };

            for (const snapshot_case base : { snapshot_case { 1280.0f, 800.0f }, snapshot_case { 960.0f, 600.0f } })
            {
                for (const float scale : { 1.0f, 1.5f, 2.0f })
                {
                    snapshot_case value { base };
                    value.scale = scale;
                    value.theme = theme;
                    const std::string name { case_name(value) };
                    const auto shoot = [&](cleaner_driver& driver, const std::string_view scene, const luil::ui_element_id& hovered = {})
                    {
                        const bool ok { write_snapshot(driver, value, folder / (std::string { scene } + "-" + name + ".png"), hovered) };
                        WSC_CHECK(ok);
                        if (ok)
                            ++written;
                    };

                    const auto window = [&value](cleaner_driver& driver)
                    {
                        driver.handle(luil::app_message { metrics_intent { value.width * value.scale, value.height * value.scale, value.scale } });
                    };

                    // 작업 영역 하나: 메인, 정리 후보 안쪽, 검토 후보 카드, 우클릭 메뉴, 대화상자들, 닫은 뒤의 시작 화면.
                    {
                        cleaner_driver single { options };
                        window(single);
                        WSC_CHECK(open_and_wait(single, root / L"ws-alpha", open_mode::workspace));
                        single.handle(luil::app_message { select_node_intent { u8"build\\vs2026" } });
                        shoot(single, "02-main-single");
                        shoot(single, "02b-hover-check", { luil::ui_element_kind::check, u8"detail-check" });
                        run(single, command_ids::zoom);
                        single.handle(luil::app_message { select_node_intent { u8"build\\vs2026\\luil" } });
                        shoot(single, "03-inner");
                        shoot(single, "03b-hover-crumb", luil::breadcrumb_segment_id(path_bar_owner, u8"build"));
                        run(single, command_ids::home);
                        single.handle(luil::app_message { select_node_intent { u8"out\\gen" } });
                        shoot(single, "04-review-card");
                        single.handle(luil::app_message { open_node_menu_intent { u8".vs", 640.0f, 260.0f, u8".vs" } });
                        shoot(single, "05-menu-table-row");
                        close_all(single);
                        single.handle(luil::app_message { open_node_menu_intent { u8"build\\vs2026\\Debug", 220.0f, 260.0f } });
                        shoot(single, "06-menu-map-tile");
                        close_all(single);
                        run(single, command_ids::shortcuts);
                        shoot(single, "07-help-shortcuts");
                        single.handle(luil::app_message { help_tab_intent { help_tab::judgment } });
                        shoot(single, "08-help-judgment");
                        single.handle(luil::app_message { help_tab_intent { help_tab::about } });
                        shoot(single, "09-help-about");
                        close_all(single);
                        run(single, command_ids::settings);
                        shoot(single, "10-settings");
                        single.handle(luil::app_message { settings_category_intent { settings_category::display } });
                        shoot(single, "10b-settings-display");
                        close_all(single);
                        run(single, command_ids::candidate_tree);
                        shoot(single, "10c-candidate-tree");
                        run(single, command_ids::candidate_tree);
                        close_all(single);
                        run(single, command_ids::manage_rules);
                        shoot(single, "11-rules");
                        single.handle(luil::app_message { rules_add_intent { rules_tab::conditions } });
                        single.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_rules_pattern, .command = luil::text::text_edit_command::insert, .text = to_utf8((root / L"ws-alpha" / L"tools" / L"very-long-generated-output-folder-name").native()) } } });
                        static_cast<void>(settle(single, [](const app_state& state) { return state.rules.has_value() && state.rules->preview != nullptr && state.rules->preview_revision == state.rules->draft_revision; }));
                        shoot(single, "11b-rules-pasted-path");
                        shoot(single, "11c-hover-switch", { luil::ui_element_kind::check, u8"rules-item-enabled" });
                        close_all(single);
                        single.handle(luil::app_message { select_node_intent { u8"out\\gen" } });
                        run(single, command_ids::mark_artifact);
                        static_cast<void>(settle(single, [](const app_state& state) { return state.quick.has_value() && state.quick->counts_ready; }));
                        shoot(single, "12-quick-artifact");
                        close_all(single);
                        run(single, command_ids::mark_exclusion);
                        shoot(single, "12b-quick-exclusion");
                        close_all(single);
                        run(single, command_ids::recycle);
                        shoot(single, "13-confirm-delete");
                        close_all(single);
                        run(single, command_ids::close_workspace);
                        shoot(single, "01-welcome");
                        run(single, command_ids::cleanup_locations);
                        WSC_CHECK(single.state().modal == modal_kind::cleanup_locations);
                        shoot(single, "01a-quick-cleanup");
                        close_all(single);
                        WSC_CHECK(single.state().modal == modal_kind::none);
                        single.handle(luil::app_message { menu_bar_state_intent { luil::menu_bar_state { .current = std::u8string { menu_file }, .open = true } } });
                        shoot(single, "01b-menu-file");
                        single.stop_workers();
                    }

                    // 여러 작업 영역: 메인, 사이드바의 작업 영역·밖 폴더 우클릭 메뉴(크기 지도의 같은 칸이 여는 메뉴다).
                    {
                        cleaner_driver many { options };
                        window(many);
                        WSC_CHECK(open_and_wait(many, root, open_mode::folder_of_workspaces));
                        many.handle(luil::app_message { select_node_intent { u8"ws-alpha\\build\\vs2026" } });
                        shoot(many, "20-main-many");
                        many.handle(luil::app_message { open_node_menu_intent { u8"ws-beta", 300.0f, 300.0f } });
                        shoot(many, "21-menu-workspace");
                        close_all(many);
                        many.handle(luil::app_message { open_node_menu_intent { u8"outside", 300.0f, 300.0f } });
                        shoot(many, "22-menu-outside");
                        close_all(many);
                        many.stop_workers();
                    }

                    // 디스크 권한을 바꾸거나 UAC를 띄우지 않고 같은 폴더의 권한 오류와 관리자 화면을 비교한다.
                    {
                        cleaner_options denied { options };
                        denied.scan = [](const scan_options& request, scan_progress& progress, const std::stop_token stop)
                        {
                            scan_result result { scan_workspace(request, progress, stop) };
                            const node_index node { find_node_by_relative_path(result, u8"src\\detail") };
                            if (node != no_node)
                            {
                                result.nodes[node].flags |= node_flag::access_denied;
                                result.failures.push_back({ .node = node, .kind = scan_failure_kind::open_failed, .code = 5 });
                                ++result.error_count;
                            }
                            return result;
                        };
                        cleaner_driver limited { denied };
                        window(limited);
                        WSC_CHECK(open_and_wait(limited, root / L"ws-alpha", open_mode::workspace));
                        shoot(limited, "30-access-denied");
                        limited.handle(luil::app_message { notice_action_intent { u8"access-denied" } });
                        WSC_CHECK(limited.state().modal == modal_kind::scan_errors);
                        shoot(limited, "31-scan-errors");
                        limited.stop_workers();
                    }
                    {
                        cleaner_options admin { options };
                        admin.is_elevated = true;
                        cleaner_driver elevated { admin };
                        window(elevated);
                        WSC_CHECK(open_and_wait(elevated, root / L"ws-alpha", open_mode::workspace));
                        WSC_CHECK(elevated.state().checked.empty());
                        shoot(elevated, "32-elevated");
                        elevated.handle(luil::app_message { select_node_intent { u8"build\\vs2026" } });
                        elevated.handle(luil::app_message { toggle_check_intent { u8"build\\vs2026" } });
                        shoot(elevated, "32b-checked");
                        shoot(elevated, "32c-hover-checked", { luil::ui_element_kind::check, u8"detail-check" });
                        run(elevated, command_ids::recycle);
                        WSC_CHECK(elevated.state().modal == modal_kind::confirm_delete);
                        shoot(elevated, "33-elevated-confirm");
                        close_all(elevated);
                        elevated.stop_workers();
                    }
                }
            }
        }
        std::printf("    snapshots written: %zu\n", written);
    }
}
