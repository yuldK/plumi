#include "test_support.h"

#include "presentation/app_state.h"
#include "presentation/cleaner_driver.h"
#include "presentation/commands.h"
#include "presentation/element_kinds.h"
#include "presentation/intents.h"
#include "presentation/path_text.h"
#include "presentation/workspace_groups.h"
#include "presentation/workspace_view_model.h"
#include "presentation/views/main_view.h"
#include "presentation/views/menu_bar_row.h"
#include "presentation/views/scan_errors_dialog.h"
#include "presentation/views/scanning_view.h"
#include "presentation/views/summary_bar.h"
#include "presentation/views/toasts.h"
#include "presentation/views/welcome_view.h"
#include "infrastructure/win32/settings_store.h"
#include "infrastructure/win32/workspace_scanner.h"

#include "luil/theme/ui_style.h"
#include "luil/ui/accessibility.h"
#include "luil/ui/info_bar_element.h"
#include "luil/ui/message_box.h"
#include "luil/ui/modal_host_element.h"
#include "luil/ui/scroll_area_element.h"
#include "luil/ui/ui_interaction.h"
#include "luil/ui/ui_tree.h"

#include <windows.h>
#include <sddl.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <process.h>
#include <set>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

// 상태 화면·시작 화면·요약 막대·알림의 test다: 스캔 중 메뉴 막대 줄과 꺼진 탐색 단추·범례 칩, 정보 막대 셋과 열지 못한 폴더 목록,
// 드라이브 게이지(값·글·90% 경계·보조 기술 이름), 시작 화면의 없어진 행·고정 풀기·배지, 깨진 설정 알림의 파일 이름,
// 건너뛴 의심 행 알림의 [보기]와 거두기, "1% 미만", 대화상자 위 알림 자리, 배율 1.5·2.0.
namespace wsc {
    namespace {
        class states_scratch
        {
        public:
            explicit states_scratch(const std::wstring_view name)
            {
                static int counter { 0 };
                path_ = std::filesystem::temp_directory_path()
                    / (std::wstring { name } + L"-" + std::to_wstring(_getpid()) + L"-" + std::to_wstring(++counter));
                std::error_code error {};
                std::filesystem::remove_all(path_, error);
                std::filesystem::create_directories(path_, error);
            }

            states_scratch(const states_scratch&) = delete;
            states_scratch& operator=(const states_scratch&) = delete;

            ~states_scratch()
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

        bool apply_dacl(const std::wstring& path, const wchar_t* sddl)
        {
            PSECURITY_DESCRIPTOR descriptor { nullptr };
            if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, SDDL_REVISION_1, &descriptor, nullptr))
                return false;
            const bool applied { SetFileSecurityW(path.c_str(), DACL_SECURITY_INFORMATION, descriptor) != FALSE };
            LocalFree(descriptor);
            return applied;
        }

        // 잠근 폴더다. 모든 사람의 접근을 막고, 소멸할 때 되돌린다(소유자는 DACL과 무관하게 WRITE_DAC를 가진다).
        class locked_folder
        {
        public:
            explicit locked_folder(std::filesystem::path path)
                : path_ { std::move(path) }
            {
                std::error_code error {};
                std::filesystem::create_directories(path_, error);
                locked_ = apply_dacl(path_.native(), L"D:P(D;OICI;FA;;;WD)");
            }

            locked_folder(const locked_folder&) = delete;
            locked_folder& operator=(const locked_folder&) = delete;

            ~locked_folder()
            {
                static_cast<void>(apply_dacl(path_.native(), L"D:P(A;OICI;FA;;;WD)"));
            }

            [[nodiscard]] bool locked() const noexcept
            {
                return locked_;
            }

        private:
            std::filesystem::path path_ {};
            bool locked_ { false };
        };

        void put_file(const std::filesystem::path& path, const std::string_view text)
        {
            std::error_code error {};
            std::filesystem::create_directories(path.parent_path(), error);
            std::ofstream stream { path, std::ios::binary };
            stream << text;
        }

        // CMake 작업 영역 하나다. out\gen은 손으로 쓴 메모가 든 짐작 후보(수동 파일 의심 행)다.
        void make_workspace(const std::filesystem::path& root)
        {
            put_file(root / L"CMakeLists.txt", "project(app)");
            put_file(root / L".vs" / L"Browse.VC.db", std::string(9000, 'v'));
            put_file(root / L"a" / L"__pycache__" / L"x.pyc", std::string(4000, 'x'));
            put_file(root / L"b" / L"__pycache__" / L"y.pyc", std::string(3000, 'y'));
            put_file(root / L"out" / L"gen" / L"app.bin", std::string(6000, 'a'));
            put_file(root / L"out" / L"gen" / L"notes.md", "# 손으로 쓴 메모");
            put_file(root / L"src" / L"main.cpp", "int main() {}");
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

        [[nodiscard]] bool open_and_wait(cleaner_driver& driver, const std::filesystem::path& root, const open_mode mode = open_mode::workspace)
        {
            driver.handle(luil::app_message { open_workspace_intent { to_utf8(root.native()), mode } });
            return settle(driver, [mode](const app_state& state)
            {
                return state.stage == app_stage::main
                    && state.classes != nullptr
                    && state.row_items != nullptr
                    && (mode == open_mode::workspace || state.overview != nullptr);
            });
        }

        void run(cleaner_driver& driver, const std::u8string_view id)
        {
            driver.handle(luil::app_message { run_command_intent { std::u8string { id } } });
        }

        void forward(cleaner_driver& driver, const std::vector<luil::input_action>& actions)
        {
            for (const luil::input_action& action : actions)
            {
                if (const luil::app_message* const message { std::get_if<luil::app_message>(&action) }; message != nullptr)
                    driver.handle(*message);
            }
        }

        // 새 frame에 키 하나를 넣는다. 모달이 떠 있으면 초점은 그 대화상자에 있다(focus_entry).
        void press_key(cleaner_driver& driver, const luil::key_code key)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            cleaner_policy policy {};
            luil::interaction_controller controller { &policy };
            controller.set_tree(frame->tree);
            luil::key_pressed_event event {};
            event.key = key;
            forward(driver, controller.process(event));
        }

        void press_escape(cleaner_driver& driver)
        {
            press_key(driver, luil::key_code::escape);
        }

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
            return frame.tree == nullptr || frame.tree->root() == nullptr ? nullptr : find_owner(*frame.tree->root(), owner);
        }

        [[nodiscard]] bool has_text(const std::u8string& text, const std::u8string_view part)
        {
            return text.find(part) != std::u8string::npos;
        }

        [[nodiscard]] bool has_toast(const app_state& state, const std::u8string_view text)
        {
            return std::ranges::any_of(state.toasts, [text](const app_toast& toast) { return has_text(toast.text, text); });
        }

        [[nodiscard]] const app_toast* toast_with(const app_state& state, const toast_action action)
        {
            const auto found { std::ranges::find_if(state.toasts, [action](const app_toast& toast) { return toast.action == action; }) };
            return found == state.toasts.end() ? nullptr : &*found;
        }

        [[nodiscard]] const workspace_notice* notice_of(const app_state& state, const std::u8string_view key)
        {
            const auto found { std::ranges::find_if(state.notices, [key](const workspace_notice& notice) { return notice.key == key; }) };
            return found == state.notices.end() ? nullptr : &*found;
        }

        // 실제 UAC 창을 띄우지 않고 단추가 보조 기술에 내보내는 이름과 실행 명령까지 본다.
        void check_elevated_rescan(const luil::ui_frame& frame, const std::u8string_view owner)
        {
            const auto* const button { frame.tree->find({ kind_button, std::u8string { owner } }) };
            WSC_CHECK(button != nullptr && button->enabled());
            if (button == nullptr)
                return;
            WSC_CHECK(luil::access_info_of(*button).name == u8"관리자 권한으로 다시 스캔");
            const auto actions { button->access_actions({ .command = luil::access_command::invoke }) };
            WSC_CHECK(actions.has_value() && actions->size() == 1);
            if (actions.has_value() == false || actions->size() != 1)
                return;
            const auto* const message { std::get_if<luil::app_message>(&actions->front()) };
            const auto* const command { message == nullptr ? nullptr : message->get<run_command_intent>() };
            WSC_CHECK(command != nullptr && command->id == command_ids::restart_elevated && command->origin == button->id());
        }

        [[nodiscard]] const artifact_row* suspect_row(const app_state& state)
        {
            if (state.rows == nullptr)
                return nullptr;
            const auto found { std::ranges::find_if(*state.rows, [](const artifact_row& row) { return row.handwritten_suspect; }) };
            return found == state.rows->end() ? nullptr : &*found;
        }

        // 수동 파일 의심 행의 키다(행 순서).
        [[nodiscard]] std::vector<std::u8string> suspect_keys(const app_state& state)
        {
            std::vector<std::u8string> keys {};
            if (state.rows == nullptr)
                return keys;
            for (const artifact_row& row : *state.rows)
            {
                if (row.handwritten_suspect)
                    keys.push_back(row.key);
            }
            return keys;
        }

        void type_search(cleaner_driver& driver, const std::u8string_view text)
        {
            luil::text_edit_request insert {};
            insert.target = target_search;
            insert.command = luil::text::text_edit_command::insert;
            insert.text = std::u8string { text };
            driver.handle(luil::app_message { text_edit_intent { insert } });
        }

        [[nodiscard]] bool intersects(const luil::rect_f& left, const luil::rect_f& right)
        {
            return left.width > 0.0f && left.height > 0.0f && right.width > 0.0f && right.height > 0.0f
                && left.x < right.x + right.width - 0.5f && right.x < left.x + left.width - 0.5f
                && left.y < right.y + right.height - 0.5f && right.y < left.y + left.height - 0.5f
            ;
        }

        // 대화상자 몸 안의 컨트롤(초점을 받거나 누를 수 있는 것) 가운데 알림에 가린 것의 owner다. 없으면 빈 글이다.
        void collect_controls(const luil::ui_element& element, std::vector<const luil::ui_element*>& found)
        {
            if (element.visible() == false)
                return;
            if (element.tab_stop() || element.interactive())
                found.push_back(&element);
            for (const std::unique_ptr<luil::ui_element>& child : element.children())
                collect_controls(*child, found);
        }

        struct toast_cover
        {
            std::size_t shown { 0 };
            std::size_t dialogs { 0 };
            std::u8string covered {};
            bool outside_window { false };
            // 알림이 쌓음의 자리(앱이 `place_toasts`로 정한 slot) 밖에 섰다. 앱이 잰 장 높이와 luil 쌓음이 세운 높이가 어긋나면 생긴다.
            bool outside_slot { false };
            // 보이는 알림의 높이다(물리 픽셀). 첫 장이 가장 최근 것이다.
            std::vector<float> heights {};
        };

        [[nodiscard]] toast_cover check_toasts(const luil::ui_frame& frame, const float width, const float height)
        {
            toast_cover report {};
            const luil::ui_element* const root { frame.tree->root() };
            std::vector<luil::rect_f> toasts {};
            if (const luil::ui_element* const stack { find_owner(*root, u8"toasts") }; stack != nullptr)
            {
                const luil::rect_f slot { stack->bounds() };
                for (const std::unique_ptr<luil::ui_element>& toast : stack->children())
                {
                    if (toast->visible() && toast->bounds().width > 0.0f)
                    {
                        toasts.push_back(toast->bounds());
                        const luil::rect_f box { toast->bounds() };
                        report.heights.push_back(box.height);
                        if (box.x < -0.5f || box.y < -0.5f || box.x + box.width > width + 0.5f || box.y + box.height > height + 0.5f)
                            report.outside_window = true;
                        if (box.x < slot.x - 0.5f
                            || box.y < slot.y - 0.5f
                            || box.x + box.width > slot.x + slot.width + 0.5f
                            || box.y + box.height > slot.y + slot.height + 0.5f)
                            report.outside_slot = true;
                    }
                }
            }
            report.shown = toasts.size();
            for (const std::unique_ptr<luil::ui_element>& child : root->children())
            {
                if (dynamic_cast<const luil::modal_host_element*>(child.get()) == nullptr || child->children().empty())
                    continue;
                ++report.dialogs;
                std::vector<const luil::ui_element*> controls {};
                collect_controls(*child->children().back(), controls);
                for (const luil::ui_element* const control : controls)
                {
                    const std::optional<luil::rect_f> seen { frame.tree->visible_bounds(*control) };
                    if (seen.has_value() == false)
                        continue;
                    for (const luil::rect_f& toast : toasts)
                    {
                        if (intersects(*seen, toast) && report.covered.empty())
                            report.covered = control->id().owner;
                    }
                }
            }
            return report;
        }

        // 대화상자 하나를 띄운 frame의 알림 자리다. name은 "대화상자@창 폭x배율×10"이다.
        struct dialog_toasts
        {
            std::string name {};
            float scale { 1.0f };
            toast_cover cover {};
        };

        // 배율 1·1.5·2와 창 1280×800·960×600마다 대화상자 다섯을 하나씩 열어, 알림이 대화상자 안의 컨트롤을 가리지 않고 창과
        // 쌓음 자리 안에 서는지 본다. 대화상자가 없는 frame의 결과는 그 배율과 함께 plain에 먼저 넘긴다.
        //  - 열지 못한 폴더 대화상자는 작업 영역에 잠긴 폴더가 있어야 열린다(access-denied 막대).
        [[nodiscard]] std::vector<dialog_toasts> toasts_over_dialogs(cleaner_driver& driver, const std::function<void(const toast_cover&, float)>& plain)
        {
            struct opener
            {
                const char* name;
                std::function<void()> open;
                modal_kind kind;
            };
            const std::vector<opener> openers {
                { "settings", [&driver] { run(driver, command_ids::settings); }, modal_kind::settings }
                , { "rules", [&driver] { run(driver, command_ids::manage_rules); }, modal_kind::rules }
                , { "help", [&driver] { run(driver, command_ids::shortcuts); }, modal_kind::help }
                , { "scan-errors", [&driver] { driver.handle(luil::app_message { notice_action_intent { u8"access-denied" } }); }, modal_kind::scan_errors }
                , { "confirm-delete", [&driver] { run(driver, command_ids::recycle); }, modal_kind::confirm_delete }
            };
            std::vector<dialog_toasts> found {};
            for (const float scale : { 1.0f, 1.5f, 2.0f })
            {
                for (const auto& [width, height] : { std::pair { 1280.0f, 800.0f }, std::pair { 960.0f, 600.0f } })
                {
                    const float physical_width { width * scale };
                    const float physical_height { height * scale };
                    driver.handle(luil::app_message { metrics_intent { physical_width, physical_height, scale } });
                    {
                        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                        plain(check_toasts(*frame, physical_width, physical_height), scale);
                    }
                    for (const opener& item : openers)
                    {
                        item.open();
                        WSC_CHECK(driver.state().modal == item.kind);
                        if (driver.state().modal != item.kind)
                        {
                            std::printf("  dialog did not open: %s\n", item.name);
                            continue;
                        }
                        const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                        const toast_cover cover { check_toasts(*frame, physical_width, physical_height) };
                        WSC_CHECK(cover.dialogs >= 1);
                        WSC_CHECK(cover.covered.empty());
                        WSC_CHECK(cover.outside_window == false);
                        WSC_CHECK(cover.outside_slot == false);
                        if (cover.covered.empty() == false)
                            std::printf("  %s %.0fx%.0f @%.1f covers %s\n", item.name, width, height, scale, reinterpret_cast<const char*>(cover.covered.c_str()));
                        found.push_back({ std::string { item.name } + "@" + std::to_string(static_cast<int>(width)) + "x" + std::to_string(static_cast<int>(scale * 10.0f)), scale, cover });
                        press_escape(driver);
                        WSC_CHECK(driver.state().modal == modal_kind::none);
                    }
                }
            }
            return found;
        }

        [[nodiscard]] std::optional<drive_space> fake_drive(const std::uint64_t total, const std::uint64_t free)
        {
            return drive_space { .label = L"S:", .total_bytes = total, .free_bytes = free };
        }

        constexpr std::uint64_t gigabyte { 1024ull * 1024ull * 1024ull };

        // 한글이 든 한 줄 글의 폭을 넉넉히 센다(논리 픽셀). 한글 음절·자모는 한 자에 글자 크기(1em)로 세고, 나머지 글자는 잰다.
        //  - 시험 실행 파일은 한글 대체 글꼴을 찾지 못해(글꼴 관리자가 대체를 주지 않는다) 한글을 실제보다 좁게 잰다.
        //  - 맑은 고딕 한글의 너비는 1em 아래다. 그래서 이 값은 그린 폭의 위쪽 끝이다.
        [[nodiscard]] float hangul_safe_width(const luil::measure_context& measure, const std::u8string_view text, const float font_size, const luil::font_style style)
        {
            std::u8string rest {};
            float hangul { 0.0f };
            std::size_t index { 0 };
            while (index < text.size())
            {
                const unsigned char lead { static_cast<unsigned char>(text[index]) };
                const std::size_t length { lead < 0x80 ? 1u : (lead < 0xE0 ? 2u : (lead < 0xF0 ? 3u : 4u)) };
                char32_t code { 0 };
                if (length == 3 && index + 2 < text.size())
                {
                    code = (static_cast<char32_t>(lead & 0x0F) << 12)
                        | (static_cast<char32_t>(static_cast<unsigned char>(text[index + 1]) & 0x3F) << 6)
                        | static_cast<char32_t>(static_cast<unsigned char>(text[index + 2]) & 0x3F);
                }
                const bool korean { (code >= 0xAC00 && code <= 0xD7A3) || (code >= 0x1100 && code <= 0x11FF) || (code >= 0x3130 && code <= 0x318F) };
                if (korean)
                    hangul += font_size;
                else
                    rest.append(text.substr(index, length));
                index += length;
            }
            return hangul + measure.text_width(rest, font_size, style);
        }
    }

    WSC_TEST("states: percent text says under 1% for a non-zero share that rounds to zero")
    {
        WSC_CHECK(percent_text(0, 1000) == u8"0%");
        WSC_CHECK(percent_text(4, 1000) == u8"1% 미만");
        WSC_CHECK(percent_text(1, 1'000'000'000'000ull) == u8"1% 미만");
        WSC_CHECK(percent_text(5, 1000) == u8"1%");
        WSC_CHECK(percent_text(500, 1000) == u8"50%");
        WSC_CHECK(percent_text(1000, 1000) == u8"100%");
        // 위쪽도 같다. 남은 것이 있으면 100%로 올리지 않는다.
        WSC_CHECK(percent_text(996, 1000) == u8"99%");
        WSC_CHECK(percent_text(999'999'999'999ull, 1'000'000'000'000ull) == u8"99%");
        WSC_CHECK(percent_text(994, 1000) == u8"99%");
        WSC_CHECK(percent_text(7, 0) == u8"0%");
        // 아주 큰 몫도 넘치지 않는다.
        WSC_CHECK(has_text(percent_text(~0ull, 1), u8"%"));

        // 요약 막대의 산출물 비율도 같은 글이다.
        app_state state {};
        state.stage = app_stage::main;
        state.totals.total_bytes = 1'000'000;
        state.totals.artifact_bytes = 10;
        state.result = std::make_shared<const scan_result>();
        const auto tree { luil::make_arranged_tree(build_summary_bar(state, 1280.0f, 1.0f), { 0.0f, 0.0f, 1280.0f, 40.0f }, 1.0f) };
        const luil::ui_element* const ratio { find_owner(*tree.root(), u8"summary-artifact-ratio") };
        WSC_CHECK(ratio != nullptr && ratio->accessibility().name == u8"(1% 미만)");
    }

    WSC_TEST("states: scanning shows the timer in the menu row, swaps rescan for stop, and disables navigation and legend chips")
    {
        WSC_CHECK(scan_elapsed_text(0) == u8"0초");
        WSC_CHECK(scan_elapsed_text(12) == u8"12초");
        WSC_CHECK(scan_elapsed_text(65) == u8"1분 5초");

        // 메뉴 막대 줄: "N분 전 스캔" 자리에 도는 글리프 + "스캔하는 중… 12초"다.
        app_state state {};
        state.stage = app_stage::scanning;
        state.workspace_path = u8"C:\\ws";
        state.progress.elapsed_seconds = 12;
        {
            menu_bar_row row { build_menu_bar_row(state, u8"3분 전 스캔") };
            const auto tree { luil::make_arranged_tree(std::move(row.element), { 0.0f, 0.0f, 1280.0f, 28.0f }, 1.0f) };
            const luil::ui_element* const label { find_owner(*tree.root(), u8"menu-bar-scan-age") };
            WSC_CHECK(label != nullptr && label->accessibility().name == u8"스캔하는 중… 12초");
            WSC_CHECK(find_owner(*tree.root(), u8"menu-bar-scan-spinner") != nullptr);
            const luil::ui_element* const stop { find_owner(*tree.root(), u8"tool-rescan") };
            WSC_CHECK(stop != nullptr && stop->accessibility().name == command_label(state, command_ids::stop_scan));
            WSC_CHECK(stop != nullptr && stop->enabled());
        }
        // 큰 배율: 도는 글리프 · 경과 글 · 스캔 중지 단추가 줄 안에 서고 서로 겹치지 않는다.
        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            for (const float width : { 1280.0f, 960.0f })
            {
                menu_bar_row row { build_menu_bar_row(state, u8"3분 전 스캔") };
                const luil::rect_f slot { 0.0f, 0.0f, width * scale, 28.0f * scale };
                const auto tree { luil::make_arranged_tree(std::move(row.element), slot, scale) };
                const luil::ui_element* const spinner { find_owner(*tree.root(), u8"menu-bar-scan-spinner") };
                const luil::ui_element* const label { find_owner(*tree.root(), u8"menu-bar-scan-age") };
                const luil::ui_element* const stop { find_owner(*tree.root(), u8"tool-rescan") };
                WSC_CHECK(spinner != nullptr && label != nullptr && stop != nullptr);
                if (spinner == nullptr || label == nullptr || stop == nullptr)
                    continue;
                const luil::measure_context measure {};
                WSC_CHECK(label->bounds().width + 0.5f >= measure.text_width(u8"스캔하는 중… 12초", 11.0f) * scale);
                WSC_CHECK(spinner->bounds().x + spinner->bounds().width <= label->bounds().x + 0.5f);
                WSC_CHECK(intersects(label->bounds(), stop->bounds()) == false);
                WSC_CHECK(label->bounds().y >= -0.5f && label->bounds().y + label->bounds().height <= slot.height + 0.5f);
                WSC_CHECK(stop->bounds().x + stop->bounds().width <= slot.width + 0.5f);
            }
        }
        // 스캔이 끝나면 같은 자리가 "N분 전 스캔"과 다시 스캔이다.
        state.stage = app_stage::main;
        {
            menu_bar_row row { build_menu_bar_row(state, u8"3분 전 스캔") };
            const auto tree { luil::make_arranged_tree(std::move(row.element), { 0.0f, 0.0f, 1280.0f, 28.0f }, 1.0f) };
            const luil::ui_element* const label { find_owner(*tree.root(), u8"menu-bar-scan-age") };
            WSC_CHECK(label != nullptr && label->accessibility().name == u8"3분 전 스캔");
            WSC_CHECK(find_owner(*tree.root(), u8"menu-bar-scan-spinner") == nullptr);
        }

        // 실제 driver: 스캔을 맡긴 직후(결과를 아직 받지 않았다)의 화면이다.
        const states_scratch folder { L"wsc-states-scanning" };
        put_file(folder.path() / L"many" / L"alpha" / L"CMakeLists.txt", "project(alpha)");
        put_file(folder.path() / L"many" / L"beta" / L"CMakeLists.txt", "project(beta)");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        driver.handle(luil::app_message { open_workspace_intent { to_utf8((folder.path() / L"many").native()), open_mode::folder_of_workspaces } });
        WSC_CHECK(driver.state().stage == app_stage::scanning);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const label { find_owner(*frame, u8"menu-bar-scan-age") };
            WSC_CHECK(label != nullptr && has_text(label->accessibility().name, u8"스캔하는 중… "));
            // 탐색 막대는 자리를 지키고 단추는 꺼져 있다. 까닭은 "스캔하는 중입니다"다.
            for (const std::u8string_view owner : { u8"navigate-back", u8"navigate-forward", u8"navigate-up" })
            {
                const luil::ui_element* const button { find_owner(*frame, owner) };
                WSC_CHECK(button != nullptr && button->enabled() == false);
                WSC_CHECK(button != nullptr && button->bounds().width > 0.0f);
            }
            WSC_CHECK(has_text(evaluate_command(driver.state(), command_ids::back).reason, u8"스캔하는 중입니다"));
            WSC_CHECK(has_text(evaluate_command(driver.state(), command_ids::up).reason, u8"스캔하는 중입니다"));
            // 범례 칩 여섯: 꺼진 단추이고 크기는 "—", 툴팁이 왜 꺼졌는지 말한다.
            int chips { 0 };
            for (const std::u8string_view kind : { u8"확실", u8"산출물 후보", u8"검토", u8"의존성", u8"보호", u8"기타" })
            {
                const luil::ui_element* const chip { find_owner(*frame, u8"legend-" + std::u8string { kind }) };
                if (chip == nullptr)
                    continue;
                ++chips;
                const luil::access_info info { chip->accessibility() };
                WSC_CHECK(info.role == luil::access_role::button);
                WSC_CHECK(chip->enabled() == false);
                WSC_CHECK(has_text(chip->tooltip(), u8"스캔이 끝나면 크기가 보입니다"));
                if (kind != u8"기타")
                    WSC_CHECK(has_text(info.name, u8"—"));
            }
            WSC_CHECK(chips >= 5);
            // 결과가 있어야 하는 명령은 꺼지고 스캔 중지가 켜진다. 규칙·예외 관리와 설정은 열 수 있다.
            WSC_CHECK(evaluate_command(driver.state(), command_ids::stop_scan).enabled);
            WSC_CHECK(evaluate_command(driver.state(), command_ids::rescan).enabled == false);
            WSC_CHECK(evaluate_command(driver.state(), command_ids::recycle).enabled == false);
            WSC_CHECK(evaluate_command(driver.state(), command_ids::settings).enabled);
            WSC_CHECK(evaluate_command(driver.state(), command_ids::manage_rules).enabled);
            // 폴더 열기의 사이드바는 스캔 중에도 선다. 머리는 "찾는 중 N곳"이고 정렬 단추는 없다(찾은 차례로 선다).
            WSC_CHECK(find_owner(*frame, u8"sidebar-column") != nullptr);
            const luil::ui_element* const count { find_owner(*frame, u8"sidebar-count") };
            WSC_CHECK(count != nullptr && has_text(count->accessibility().name, u8"찾는 중 "));
            WSC_CHECK(find_owner(*frame, u8"sidebar-sort") == nullptr);
            // 요약 막대 수치는 "—"다.
            const luil::ui_element* const total { find_owner(*frame, u8"summary-total") };
            WSC_CHECK(total != nullptr && total->accessibility().name == u8"—");
        }
        // 끝나면 꺼진 것이 다시 켜지고 사이드바에 목록이 선다.
        WSC_CHECK(settle(driver, [](const app_state& current) { return current.stage == app_stage::main && current.overview != nullptr; }));
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(find_owner(*frame, u8"sidebar-column") != nullptr);
            const luil::ui_element* const chip { find_owner(*frame, u8"legend-확실") };
            WSC_CHECK(chip != nullptr && chip->enabled());
            WSC_CHECK(evaluate_command(driver.state(), command_ids::rescan).enabled);
        }
        driver.stop_workers();
    }

    WSC_TEST("states: info bars say not CMake, unreadable folders with a list, and not a fixed drive")
    {
        WSC_CHECK(scan_failure_reason(scan_failure_kind::open_failed, 5) == u8"권한이 없습니다");
        WSC_CHECK(scan_failure_reason(scan_failure_kind::open_failed, 3) == u8"스캔하는 사이 폴더가 사라졌습니다");
        WSC_CHECK(scan_failure_reason(scan_failure_kind::open_failed, 32) == u8"다른 프로그램이 쓰고 있습니다");
        WSC_CHECK(scan_failure_reason(scan_failure_kind::open_failed, 1921) == u8"링크를 따라갈 수 없습니다");
        WSC_CHECK(scan_failure_reason(scan_failure_kind::open_failed, 9999) == u8"열지 못했습니다 (오류 9,999)" || scan_failure_reason(scan_failure_kind::open_failed, 9999) == u8"열지 못했습니다 (오류 9999)");
        WSC_CHECK(has_text(scan_failure_reason(scan_failure_kind::enumeration_cut, 5), u8"목록을 끝까지 읽지 못했습니다"));
        WSC_CHECK(scan_failure_reason(scan_failure_kind::root_missing, 267) == u8"폴더가 아닙니다");

        const states_scratch folder { L"wsc-states-notices" };
        // CMake가 아닌 폴더 + 잠근 하위 폴더 둘이다.
        const std::filesystem::path root { folder.path() / L"plain" };
        put_file(root / L"readme.txt", "x");
        put_file(root / L"open" / L"a.bin", std::string(1000, 'a'));
        const locked_folder first { root / L"locked-a" };
        const locked_folder second { root / L"locked-b" };
        WSC_CHECK(first.locked() && second.locked());

        std::vector<std::u8string> copied {};
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.shell.copy = [&copied](const std::u8string& text)
        {
            copied.push_back(text);
            return true;
        };
        // 이동식 드라이브인 셈이다.
        options.fixed_drive = [](const std::wstring&) { return false; };
        options.drive_reader = [](const std::wstring&) { return fake_drive(100 * gigabyte, 50 * gigabyte); };
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, root));

        const workspace_notice* const plain { notice_of(driver.state(), u8"not-cmake") };
        WSC_CHECK(plain != nullptr && plain->severity == luil::ui_severity::info && plain->title == u8"폴더별 공간 사용량");
        const workspace_notice* const removable { notice_of(driver.state(), u8"not-fixed-drive") };
        WSC_CHECK(removable != nullptr && removable->severity == luil::ui_severity::warning && removable->title == u8"고정 드라이브가 아닙니다");
        WSC_CHECK(removable != nullptr && removable->message == u8"휴지통을 쓸 수 없는 드라이브라 \"휴지통으로 이동\"을 껐습니다.");
        WSC_CHECK(evaluate_command(driver.state(), command_ids::recycle).enabled == false);
        const workspace_notice* const denied { notice_of(driver.state(), u8"access-denied") };
        WSC_CHECK(denied != nullptr && denied->access_denied);
        WSC_CHECK(denied != nullptr && denied->severity == luil::ui_severity::warning && denied->title == u8"일부 폴더를 열지 못했습니다");
        WSC_CHECK(denied != nullptr && has_text(denied->message, u8"폴더 2개"));
        WSC_CHECK(denied != nullptr && denied->action == notice_action::show_unreadable && denied->action_label == u8"목록 보기");
        WSC_CHECK(denied != nullptr && denied->action_tooltip == u8"열지 못한 폴더와 이유를 봅니다");
        WSC_CHECK(driver.state().result != nullptr && driver.state().result->failures.size() == 2);

        // 막대 셋이 화면에 서고 [목록 보기] 단추가 있다. 단추의 툴팁은 보조 기술에 도움말로 읽히고 이름은 단추 글 그대로다.
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame->tree->find({ luil::ui_element_kind::info_bar, u8"notice-not-cmake" }) != nullptr);
            WSC_CHECK(frame->tree->find({ luil::ui_element_kind::info_bar, u8"notice-not-fixed-drive" }) != nullptr);
            check_elevated_rescan(*frame, u8"notice-rescan-elevated");
            const luil::ui_element* const list { frame->tree->find({ luil::ui_element_kind::info_bar_action, u8"notice-access-denied" }) };
            WSC_CHECK(list != nullptr && list->enabled());
            if (list != nullptr)
            {
                const luil::access_info info { luil::access_info_of(*list) };
                WSC_CHECK(list->tooltip() == u8"열지 못한 폴더와 이유를 봅니다");
                WSC_CHECK(info.name == u8"목록 보기" && info.help == u8"열지 못한 폴더와 이유를 봅니다");
            }
        }

        // [목록 보기]: 열지 못한 폴더와 까닭, 경로 복사.
        driver.handle(luil::app_message { notice_action_intent { u8"access-denied" } });
        WSC_CHECK(driver.state().modal == modal_kind::scan_errors);
        WSC_CHECK(driver.state().scan_errors.has_value() && driver.state().scan_errors->rows.size() == 2);
        const std::u8string locked_a { to_utf8((root / L"locked-a").native()) };
        const std::u8string locked_b { to_utf8((root / L"locked-b").native()) };
        if (driver.state().scan_errors.has_value() && driver.state().scan_errors->rows.size() == 2)
        {
            const std::vector<scan_error_row>& rows { driver.state().scan_errors->rows };
            WSC_CHECK(rows[0].path == locked_a && rows[1].path == locked_b);
            WSC_CHECK(rows[0].reason == u8"권한이 없습니다");
            WSC_CHECK(driver.state().scan_errors->cursor == locked_a);
        }
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const host { frame->tree->find({ luil::ui_element_kind::modal_host, std::u8string { scan_errors_dialog_owner } }) };
            WSC_CHECK(host != nullptr && host->accessibility().name == u8"열지 못한 폴더");
            WSC_CHECK(find_owner(*frame, u8"scan-errors-copy:" + locked_a) != nullptr);
            WSC_CHECK(find_owner(*frame, u8"scan-errors-copy-all") != nullptr);
            WSC_CHECK(find_owner(*frame, u8"scan-errors-close") != nullptr);
            check_elevated_rescan(*frame, u8"scan-errors-rescan-elevated");
            WSC_CHECK(frame->tree->focus_trap() != nullptr);
        }
        driver.handle(luil::app_message { scan_errors_copy_intent { locked_b, false } });
        WSC_CHECK(copied.size() == 1 && copied.back() == locked_b);
        WSC_CHECK(has_toast(driver.state(), u8"경로를 복사했습니다"));
        driver.handle(luil::app_message { scan_errors_copy_intent { {}, true } });
        WSC_CHECK(copied.size() == 2 && copied.back() == locked_a + u8"\r\n" + locked_b);
        WSC_CHECK(has_toast(driver.state(), u8"경로 2개를 복사했습니다"));
        // 대화상자 안에서 F5(창 명령)는 삼킨다 — 다시 스캔하지 않고 목록도 그대로다. Esc는 닫는다.
        press_key(driver, luil::key_code::f5);
        WSC_CHECK(driver.state().stage == app_stage::main);
        WSC_CHECK(driver.state().modal == modal_kind::scan_errors);
        press_escape(driver);
        WSC_CHECK(driver.state().modal == modal_kind::none);
        WSC_CHECK(driver.state().scan_errors.has_value() == false);

        // 닫은 막대는 닫힌 채다. 다시 스캔하면 새 결과가 막대를 다시 정한다(다시 판정만으로는 되살리지 않는다).
        driver.handle(luil::app_message { dismiss_notice_intent { u8"not-cmake" } });
        WSC_CHECK(notice_of(driver.state(), u8"not-cmake") == nullptr);
        run(driver, command_ids::rescan);
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.result != nullptr; }));
        WSC_CHECK(notice_of(driver.state(), u8"not-cmake") != nullptr);
        driver.stop_workers();
    }

    WSC_TEST("states: 이미 관리자이거나 공유 위반이면 권한 상승을 제안하지 않고 목록 보기는 유지한다")
    {
        const states_scratch folder { L"wsc-states-rescan" };
        const std::filesystem::path root { folder.path() / L"ws" };
        const locked_folder locked { root / L"locked" };
        WSC_CHECK(locked.locked());
        for (const auto& [elevated, code] : { std::pair { true, ERROR_ACCESS_DENIED }, std::pair { false, ERROR_SHARING_VIOLATION } })
        {
            cleaner_options options {};
            options.is_elevated = elevated;
            if (code == ERROR_SHARING_VIOLATION)
            {
                // 접근 거부와 공유 위반은 같은 막대에 담기므로 Win32 오류만 바꿔 구별하는지 본다.
                options.scan = [](const scan_options& request, scan_progress& progress, const std::stop_token stop)
                {
                    scan_result result { scan_workspace(request, progress, stop) };
                    for (scan_failure& failure : result.failures)
                        failure.code = ERROR_SHARING_VIOLATION;
                    return result;
                };
            }
            cleaner_driver driver { options };
            driver.handle(luil::app_message { metrics_intent { 960.0f, 600.0f, 1.0f } });
            WSC_CHECK(open_and_wait(driver, root));
            WSC_CHECK(driver.state().is_elevated == elevated);
            const auto* const notice { notice_of(driver.state(), u8"access-denied") };
            WSC_CHECK(notice != nullptr && notice->access_denied == (code == ERROR_ACCESS_DENIED));
            WSC_CHECK(find_owner(*driver.make_frame(), u8"notice-rescan-elevated") == nullptr);
            driver.handle(luil::app_message { notice_action_intent { u8"access-denied" } });
            WSC_CHECK(driver.state().modal == modal_kind::scan_errors);
            const auto frame { driver.make_frame() };
            WSC_CHECK(find_owner(*frame, u8"scan-errors-copy-all") != nullptr);
            WSC_CHECK(find_owner(*frame, u8"scan-errors-rescan-elevated") == nullptr);
            press_escape(driver);
            run(driver, command_ids::close_workspace);
            WSC_CHECK(driver.state().stage == app_stage::welcome && driver.state().is_elevated == elevated);
            driver.stop_workers();
        }
    }

    WSC_TEST("states: 정보 막대의 동작 툴팁은 luil 설정 칸으로 가고, 막은 단추는 꺼진 채 까닭을 툴팁으로 단다")
    {
        workspace_notice notice {};
        notice.key = u8"t";
        notice.title = u8"막대";
        notice.message = u8"본문";
        notice.action = notice_action::show_unreadable;
        notice.action_label = u8"목록 보기";
        notice.action_tooltip = u8"무엇을 하는 단추인가";
        notice.close_tooltip = u8"막대 닫기";
        const auto arranged = [](const workspace_notice& value)
        {
            return luil::make_arranged_tree(make_notice_bar(value), { 0.0f, 0.0f, 900.0f, 80.0f }, 1.0f);
        };
        const luil::ui_element_id action_id { luil::ui_element_kind::info_bar_action, u8"notice-t" };
        const luil::ui_element_id close_id { luil::ui_element_kind::info_bar_close, u8"notice-t" };
        WSC_CHECK(make_notice_config(notice).action_tooltip == u8"무엇을 하는 단추인가");
        {
            const luil::ui_tree tree { arranged(notice) };
            const luil::ui_element* const action { tree.find(action_id) };
            const luil::ui_element* const close { tree.find(close_id) };
            WSC_CHECK(action != nullptr && action->enabled() && action->tooltip() == u8"무엇을 하는 단추인가");
            WSC_CHECK(close != nullptr && close->enabled() && close->tooltip() == u8"막대 닫기");
        }
        // 막힌 단추다. 무엇을 하는지보다 왜 못 쓰는지가 먼저다. 닫기 단추의 이름은 그대로다.
        notice.action_blocked = u8"지금은 안 되는 까닭";
        notice.close_blocked = u8"못 닫는 까닭";
        {
            const luil::ui_tree tree { arranged(notice) };
            for (const auto& [id, reason, name] : { std::tuple { action_id, notice.action_blocked, std::u8string_view { u8"목록 보기" } }, std::tuple { close_id, notice.close_blocked, std::u8string_view { u8"막대 닫기" } } })
            {
                const luil::ui_element* const button { tree.find(id) };
                WSC_CHECK(button != nullptr && button->enabled() == false && button->tooltip() == reason);
                if (button == nullptr)
                    continue;
                WSC_CHECK(luil::access_info_of(*button).name == name);
                const luil::rect_f box { button->bounds() };
                WSC_CHECK(tree.cursor_at(box.x + box.width / 2.0f, box.y + box.height / 2.0f, {}) == luil::ui_cursor::arrow);
            }
        }
        // 동작이 없는 막대에는 단추도 툴팁도 없다.
        notice = {};
        notice.key = u8"t";
        notice.title = u8"막대";
        WSC_CHECK(make_notice_config(notice).action_tooltip.empty());
        WSC_CHECK(arranged(notice).find(action_id) == nullptr);
    }

    WSC_TEST("states: the drive gauge reads off the UI thread and shows free space, usage, the 90% line and an access name")
    {
        const states_scratch folder { L"wsc-states-drive" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        std::vector<std::wstring> asked {};
        // 읽은 스레드다. 이름대로 UI(=시험이 handle을 부르는) 스레드가 아니어야 한다(검토 1 8절 (a)).
        std::vector<std::thread::id> readers {};
        std::mutex asked_mutex {};
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        // 931 GB 가운데 41.2 GB 남음 → 96%.
        const std::uint64_t total { 931ull * gigabyte };
        const std::uint64_t free { static_cast<std::uint64_t>(41.2 * static_cast<double>(gigabyte)) };
        options.drive_reader = [&asked, &readers, &asked_mutex, total, free](const std::wstring& path)
        {
            const std::scoped_lock lock { asked_mutex };
            asked.push_back(path);
            readers.push_back(std::this_thread::get_id());
            return fake_drive(total, free);
        };
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, root));
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.drive.has_value(); }));
        {
            const std::scoped_lock lock { asked_mutex };
            WSC_CHECK(asked.empty() == false && asked.back() == root.native());
            WSC_CHECK(readers.empty() == false && std::ranges::none_of(readers, [](const std::thread::id id) { return id == std::this_thread::get_id(); }));
        }
        const std::optional<drive_summary> summary { make_drive_summary(driver.state()) };
        WSC_CHECK(summary.has_value());
        if (summary.has_value())
        {
            WSC_CHECK(summary->label == u8"S:");
            WSC_CHECK(summary->free_text == u8"41.2 GB");
            WSC_CHECK(summary->warning);
            WSC_CHECK(summary->access_name == u8"S: 드라이브 사용량 96%");
            WSC_CHECK(summary->tooltip_title == u8"S: 드라이브 · 전체 931 GB");
            // 크기 글은 유효 숫자 세 자리다(889.8 → 890).
            WSC_CHECK(summary->tooltip_lines.size() == 2 && summary->tooltip_lines[0] == u8"사용 890 GB (96%) · 남음 41.2 GB");
            WSC_CHECK(summary->tooltip_lines.size() == 2 && has_text(summary->tooltip_lines[1], u8"휴지통"));
        }
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const gauge { find_owner(*frame, u8"summary-drive") };
            WSC_CHECK(gauge != nullptr);
            if (gauge != nullptr)
            {
                const luil::access_info info { gauge->accessibility() };
                WSC_CHECK(info.role == luil::access_role::progress);
                WSC_CHECK(info.name == u8"S: 드라이브 사용량 96%");
                WSC_CHECK(gauge->tooltip_content() != nullptr);
                // 게이지는 휴지통 단추 왼쪽에 선다.
                const luil::ui_element* const trash { find_owner(*frame, u8"summary-trash") };
                WSC_CHECK(trash != nullptr && gauge->bounds().x + gauge->bounds().width <= trash->bounds().x + 0.5f);
            }
        }

        // 늦게 온 결과(앞 번호)는 버린다.
        drive_space_finished_intent stale {};
        stale.generation = 0;
        stale.space = drive_usage { .label = u8"X:", .total_bytes = 10, .free_bytes = 5 };
        driver.handle(luil::app_message { stale });
        WSC_CHECK(driver.state().drive.has_value() && driver.state().drive->label == u8"S:");

        // 다시 스캔(F5)이 끝나면 다시 읽는다.
        const auto asked_count = [&asked, &asked_mutex]
        {
            const std::scoped_lock lock { asked_mutex };
            return asked.size();
        };
        const std::size_t before_rescan { asked_count() };
        run(driver, command_ids::rescan);
        WSC_CHECK(settle(driver, [&asked_count, before_rescan](const app_state& state) { return state.stage == app_stage::main && asked_count() > before_rescan; }));

        // 다른 곳을 열면 앞 드라이브 값을 버리고 다시 읽는다.
        const std::size_t before { asked_count() };
        run(driver, command_ids::close_workspace);
        // 닫으면 시작 화면이고 게이지 값도 없다(둘 다 따로 본다 — 하나만 참이어도 지나던 검사였다).
        WSC_CHECK(driver.state().stage == app_stage::welcome);
        WSC_CHECK(driver.state().drive.has_value() == false);
        WSC_CHECK(open_and_wait(driver, root));
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.drive.has_value(); }));
        {
            const std::scoped_lock lock { asked_mutex };
            WSC_CHECK(asked.size() > before);
        }
        driver.stop_workers();

        // 90% 경계는 반올림한 값으로 본다. 색과 글이 같은 값이다.
        const auto warning_at = [](const std::uint64_t used_permille)
        {
            app_state state {};
            state.drive = drive_usage { .label = u8"C:", .total_bytes = 1000, .free_bytes = 1000 - used_permille };
            return make_drive_summary(state);
        };
        WSC_CHECK(warning_at(894).has_value() && warning_at(894)->warning == false && warning_at(894)->access_name == u8"C: 드라이브 사용량 89%");
        WSC_CHECK(warning_at(895).has_value() && warning_at(895)->warning && warning_at(895)->access_name == u8"C: 드라이브 사용량 90%");
        WSC_CHECK(warning_at(900)->warning);
        WSC_CHECK(warning_at(0)->warning == false && warning_at(0)->access_name == u8"C: 드라이브 사용량 0%");
        WSC_CHECK(warning_at(1000)->warning);
        // 읽은 값이 없거나 크기 0이면 게이지를 세우지 않는다.
        app_state none {};
        WSC_CHECK(make_drive_summary(none).has_value() == false);
        none.drive = drive_usage { .label = u8"C:", .total_bytes = 0, .free_bytes = 0 };
        WSC_CHECK(make_drive_summary(none).has_value() == false);
    }

    WSC_TEST("states: the summary bar folds the compact label, then the ratio bar, then the gauge as it narrows")
    {
        app_state state {};
        state.stage = app_stage::main;
        state.result = std::make_shared<const scan_result>();
        state.fixed_drive = true;
        state.totals.total_bytes = 20 * gigabyte;
        state.totals.artifact_bytes = 5 * gigabyte;
        state.totals.selected_bytes = 2 * gigabyte;
        state.totals.selected_count = 3;
        state.totals.total_files = 12345;
        state.drive = drive_usage { .label = u8"S:", .total_bytes = 931ull * gigabyte, .free_bytes = 41ull * gigabyte };
        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            float last_width { 0.0f };
            bool gauge_seen { false };
            bool gauge_lost { false };
            for (const float width : { 1600.0f, 1280.0f, 1100.0f, 960.0f, 860.0f, 760.0f })
            {
                const auto tree { luil::make_arranged_tree(build_summary_bar(state, width, scale), { 0.0f, 0.0f, width * scale, 40.0f * scale }, scale) };
                const luil::ui_element* const gauge { find_owner(*tree.root(), u8"summary-drive") };
                const luil::ui_element* const trash { find_owner(*tree.root(), u8"summary-trash") };
                WSC_CHECK(trash != nullptr);
                if (gauge != nullptr)
                {
                    gauge_seen = true;
                    // 접힌 뒤 다시 나타나지 않는다(좁아지는 차례).
                    WSC_CHECK(gauge_lost == false);
                    WSC_CHECK(trash == nullptr || gauge->bounds().x + gauge->bounds().width <= trash->bounds().x + 0.5f);
                    WSC_CHECK(gauge->bounds().x >= 0.0f);
                }
                else if (gauge_seen)
                {
                    gauge_lost = true;
                }
                // 휴지통 단추는 늘 막대 안이다.
                if (trash != nullptr)
                    WSC_CHECK(trash->bounds().x + trash->bounds().width <= width * scale + 0.5f);
                last_width = width;
            }
            WSC_CHECK(gauge_seen);
            static_cast<void>(last_width);
        }
    }

    WSC_TEST("states: welcome rows show missing folders with a warning, a dash and no bar, keep unpin, and put the badge by the name")
    {
        const states_scratch folder { L"wsc-states-welcome" };
        const std::u8string kept { to_utf8((folder.path() / L"kept").native()) };
        const std::u8string gone { to_utf8((folder.path() / L"gone").native()) };
        const std::u8string many { to_utf8((folder.path() / L"many").native()) };
        std::filesystem::create_directories(folder.path() / L"kept");
        std::filesystem::create_directories(folder.path() / L"many");

        const std::wstring settings_path { (folder.path() / L"settings.json").native() };
        saved_settings seed {};
        seed.recents.push_back({ .path = gone, .last_opened = 100, .total_bytes = 5000, .artifact_bytes = 4000, .pinned = true });
        seed.recents.push_back({ .path = kept, .last_opened = 90, .total_bytes = 1'000'000, .artifact_bytes = 3 });
        seed.recents.push_back({ .path = many, .mode = open_mode::folder_of_workspaces, .last_opened = 80, .total_bytes = 2000, .artifact_bytes = 1000, .workspace_count = 4 });
        WSC_CHECK(save_settings(settings_path, seed));
        cleaner_options options {};
        options.settings_path = settings_path;
        cleaner_driver driver { options };
        WSC_CHECK(driver.state().missing_recents.contains(gone));
        const auto now { std::chrono::system_clock::now() };

        const auto model_of = [&driver, now](const std::u8string& path)
        {
            const recent_workspace* const recent { find_recent(driver.state().settings, path) };
            return recent == nullptr ? recent_row_model {} : make_recent_row_model(driver.state(), *recent, now);
        };
        const recent_row_model missing { model_of(gone) };
        WSC_CHECK(missing.missing);
        WSC_CHECK(missing.size == u8"—");
        WSC_CHECK(missing.artifact == u8"폴더를 찾을 수 없습니다");
        WSC_CHECK(missing.shows_bar() == false);
        const recent_row_model small { model_of(kept) };
        WSC_CHECK(small.shows_bar());
        WSC_CHECK(has_text(small.artifact, u8"1% 미만"));
        const recent_row_model folder_row { model_of(many) };
        WSC_CHECK(folder_row.badge == u8"작업 영역 4개");
        WSC_CHECK(folder_row.name == u8"many");

        // 시작 화면의 오른쪽 패널 단추는 꺼져 있고 눌린 모양이 아니다.
        const command_status panel { evaluate_command(driver.state(), command_ids::panel) };
        WSC_CHECK(panel.enabled == false && panel.checked == false);
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const tool { find_owner(*frame, u8"tool-panel") };
            WSC_CHECK(tool != nullptr && tool->enabled() == false);
            WSC_CHECK(tool != nullptr && tool->accessibility().checked.value_or(false) == false);
            // 없어진 고정 행에도 고정 풀기와 빼기가 있다.
            WSC_CHECK(find_owner(*frame, u8"welcome-recent-pin:" + gone) != nullptr);
            WSC_CHECK(find_owner(*frame, u8"welcome-recent-forget:" + gone) != nullptr);
        }
        // 큰 배율: 없어진 행의 고정 풀기·빼기 단추가 창 안에 서고 겹치지 않는다. 패널 단추도 꺼진 채다.
        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            for (const auto [width, height] : { std::pair { 1280.0f, 800.0f }, std::pair { 960.0f, 600.0f } })
            {
                driver.handle(luil::app_message { metrics_intent { width * scale, height * scale, scale } });
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                const luil::ui_element* const pin { find_owner(*frame, u8"welcome-recent-pin:" + gone) };
                const luil::ui_element* const forget { find_owner(*frame, u8"welcome-recent-forget:" + gone) };
                WSC_CHECK(pin != nullptr && forget != nullptr);
                if (pin == nullptr || forget == nullptr)
                    continue;
                WSC_CHECK(pin->bounds().width >= 20.0f * scale && forget->bounds().width >= 20.0f * scale);
                WSC_CHECK(intersects(pin->bounds(), forget->bounds()) == false);
                WSC_CHECK(forget->bounds().x + forget->bounds().width <= width * scale + 0.5f);
                const luil::ui_element* const tool { find_owner(*frame, u8"tool-panel") };
                WSC_CHECK(tool != nullptr && tool->enabled() == false && tool->accessibility().checked.value_or(false) == false);
            }
        }
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });

        // 고정 풀기는 된다. 없어진 곳을 새로 고정하지는 않는다.
        driver.handle(luil::app_message { pin_recent_intent { gone, false } });
        WSC_CHECK(find_recent(driver.state().settings, gone) != nullptr && find_recent(driver.state().settings, gone)->pinned == false);
        WSC_CHECK(load_settings(settings_path).settings.recents.empty() == false);
        driver.handle(luil::app_message { pin_recent_intent { gone, true } });
        WSC_CHECK(find_recent(driver.state().settings, gone) != nullptr && find_recent(driver.state().settings, gone)->pinned == false);
        {
            // 고정이 풀린 없어진 행에는 고정 단추가 없고 빼기만 있다.
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(find_owner(*frame, u8"welcome-recent-pin:" + gone) == nullptr);
            WSC_CHECK(find_owner(*frame, u8"welcome-recent-forget:" + gone) != nullptr);
        }
        // 빼기도 된다.
        driver.handle(luil::app_message { forget_recent_intent { gone } });
        WSC_CHECK(find_recent(driver.state().settings, gone) == nullptr);
        driver.stop_workers();
    }

    WSC_TEST("states: a broken settings file names the real moved file, and an unmovable one says so")
    {
        const states_scratch folder { L"wsc-states-settings" };
        const std::filesystem::path path { folder.path() / L"my-settings.json" };
        put_file(path, "{ broken");
        cleaner_options options {};
        options.settings_path = path.native();
        // 시작 토스트 대신 경고 막대가 까닭을 말한다(fix_e 1-b).
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().toasts.empty());
            const std::optional<workspace_notice> notice { settings_trouble_notice(driver.state()) };
            WSC_CHECK(notice.has_value());
            if (notice.has_value())
            {
                WSC_CHECK(notice->title.empty());
                WSC_CHECK(notice->message == u8"설정 파일이 깨져 사용자 규칙·예외 없이 시작했습니다. 처음 체크를 껐고 원본은 my-settings.json.bad로 옮겼습니다.");
                WSC_CHECK(notice->severity == luil::ui_severity::warning);
                // 옮긴 막대는 X로 닫는다(확인 창을 거친다). 읽지 못했거나 못 옮긴 막대는 닫을 수 없는 그대로다.
                WSC_CHECK(notice->closable && notice->close_confirms);
                WSC_CHECK(notice->close_tooltip == u8"경고 닫기 — 처음 체크를 다시 켤지 묻습니다");
            }
            WSC_CHECK(std::filesystem::exists(folder.path() / L"my-settings.json.bad"));
            driver.stop_workers();
        }

        // 다른 프로그램이 지우기 공유 없이 열고 있으면 옮기지 못한다. 옮겼다고 말하지 않는다.
        std::filesystem::remove(folder.path() / L"my-settings.json.bad");
        put_file(path, "{ broken again");
        {
            const HANDLE held { CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
            WSC_CHECK(held != INVALID_HANDLE_VALUE);
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().toasts.empty());
            const std::optional<workspace_notice> notice { settings_trouble_notice(driver.state()) };
            WSC_CHECK(notice.has_value() && notice->message == u8"설정 파일이 깨져 사용자 규칙·예외 없이 시작했습니다. 처음 체크를 껐고 원본을 두려고 저장하지 않습니다.");
            WSC_CHECK(notice.has_value() && notice->closable == false);
            driver.stop_workers();
            if (held != INVALID_HANDLE_VALUE)
                CloseHandle(held);
        }

        // 막대 글은 960 폭에서 한 줄 막대(높이 40)에 든다 — 늘 서 있는 막대라 표 자리를 지킨다. 옮긴 막대와 unreviewed 막대는
        // X(24 + 8)까지 달고 잰다(글 자리 771). unreviewed는 긴 이름(.bad.99)과 이름 모름(T2′)도 잰다.
        {
            struct bar_case
            {
                settings_trouble trouble { settings_trouble::none };
                std::u8string_view name {};
                bool closable { false };
            };
            const bar_case cases[] {
                { settings_trouble::unreadable, u8"settings.json.bad", false }
                , { settings_trouble::damaged_moved, u8"settings.json.bad", true }
                , { settings_trouble::damaged_moved, u8"settings.json.bad.99", true }
                , { settings_trouble::damaged_kept, u8"settings.json.bad", false }
                , { settings_trouble::unreviewed, u8"settings.json.bad", true }
                , { settings_trouble::unreviewed, u8"settings.json.bad.99", true }
                , { settings_trouble::unreviewed, u8"", true }
            };
            for (const bar_case& item : cases)
            {
                app_state probe {};
                probe.settings_issue = item.trouble;
                probe.settings_bad_name = std::u8string { item.name };
                const std::optional<workspace_notice> bar { settings_trouble_notice(probe) };
                WSC_CHECK(bar.has_value());
                // 한글을 넉넉히 세는 측정기로도 한 줄이다(시험의 기본 측정기는 한글을 좁게 잰다 — hangul_safe_width).
                const luil::text_measurer safe { [](const std::u8string_view text, const float size) { return hangul_safe_width(luil::measure_context {}, text, size, luil::font_style {}); } };
                if (bar.has_value())
                {
                    const luil::info_bar_config config { make_notice_config(*bar) };
                    WSC_CHECK((config.close != nullptr) == item.closable);
                    const float height { luil::info_bar_element::measure(config, luil::measure_context {}, 960.0f).height };
                    const float safe_height { luil::info_bar_element::measure(config, luil::measure_context { .measurer = &safe }, 960.0f).height };
                    std::printf("    bar %d '%s' %.1f / %.1f: %s\n", static_cast<int>(item.trouble), reinterpret_cast<const char*>(std::u8string { item.name }.c_str())
                        , static_cast<double>(height), static_cast<double>(safe_height), reinterpret_cast<const char*>(bar->message.c_str())
                    );
                    WSC_CHECK(height <= luil::info_bar_minimum_height + 0.5f);
                    WSC_CHECK(safe_height <= luil::info_bar_minimum_height + 0.5f);
                }
            }
        }

        // 이 실행들이 띄우는 알림은 한 줄(폭 420, 글 자리 376)에 든다. 고정 글은 줄을 바꾸지 않게 짧게 쓴다.
        //  - luil 알림은 본문 글자(12, 보통 굵기)로 그리고, 넘치면 줄을 바꿔 세 줄까지 쓴다(toast_element.cpp, `toast_max_lines`).
        //  - 시험 실행 파일의 글꼴 관리자는 한글 대체 글꼴을 찾지 못해 한글을 실제(맑은 고딕)보다 좁게 잰다. 그래서 잰 폭이 258인
        //    글이 화면에서는 376을 넘어 잘렸다(s3o verify_2 발견 1). 한글 음절은 한 자에 글자 크기(1em)로 셈하고 나머지만 잰다
        //    (hangul_safe_width). 배율 1·1.25·1.5·2에서 재고 글 자리의 90%까지만 쓴다.
        const std::vector<std::u8string_view> texts {
            settings_unsaved_toast_text()
            , u8"설정 파일을 아직 읽지 못했습니다 — 막대를 그대로 둡니다"
            , u8"설정 파일이 깨져 원본을 settings.json.bad로 옮겼습니다"
            , u8"설정 파일이 깨졌습니다 — 원본을 두려고 저장하지 않습니다"
            , settings_reloaded_toast_text()
            , u8"스캔하는 동안에는 다시 읽을 수 없습니다"
            , judging_delete_text()
            , stale_judgment_delete_text()
            , stale_confirm_text()
            // 깨진 설정을 옮긴 뒤 경고를 닫는 길의 알림이다(T5 · T6 셋 · T7 · T10).
            , settings_warning_closed_toast_text()
            , settings_close_scanning_text()
            , settings_close_judging_text()
            , settings_close_deleting_text()
            , settings_reloaded_unreviewed_toast_text()
            , settings_warning_close_failed_text()
        };
        const luil::font_style body { .weight = luil::default_ui_style().metrics.font_weights.body_text };
        for (const std::u8string_view text : texts)
        {
            for (const float scale : { 1.0f, 1.25f, 1.5f, 2.0f })
            {
                const luil::measure_context measure { .scale = scale };
                const float width { hangul_safe_width(measure, text, luil::default_ui_style().metrics.body_font_size, body) };
                std::printf("    toast %.2fx %.1f: %s\n", static_cast<double>(scale), static_cast<double>(width), reinterpret_cast<const char*>(std::u8string { text }.c_str()));
                // 실제 글꼴로 잰다(0이면 잰 것이 아니다).
                WSC_CHECK(width > 100.0f);
                WSC_CHECK(width <= 376.0f * 0.9f);
            }
        }
    }

    WSC_TEST("states: the held-back toast is one line with [보기] that selects the skipped rows, and it goes away when they do")
    {
        const states_scratch folder { L"wsc-states-held" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        // 두 번째 의심 행이다(손으로 쓴 메모가 든 짐작 후보).
        put_file(root / L"tools" / L"out" / L"gen" / L"tool.bin", std::string(5000, 't'));
        put_file(root / L"tools" / L"out" / L"gen" / L"readme.md", "# 손으로 쓴 안내");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1600.0f, 900.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, root));
        const std::vector<std::u8string> suspects { suspect_keys(driver.state()) };
        WSC_CHECK(suspects.size() == 2);
        if (suspects.size() != 2)
        {
            driver.stop_workers();
            return;
        }

        // 한 줄에 든다(폭 420, [보기] 단추를 빼고 글 자리 306).
        const luil::measure_context measure {};
        WSC_CHECK(held_back_toast_text(2) == u8"수동 파일 의심 항목 2개는 체크하지 않았습니다");
        WSC_CHECK(measure.text_width(held_back_toast_text(1), 12.0f) > 100.0f);
        WSC_CHECK(measure.text_width(held_back_toast_text(1), 12.0f) <= 306.0f);
        WSC_CHECK(measure.text_width(held_back_toast_text(12345), 12.0f) <= 306.0f);

        // 모두 체크한다. 의심 행 둘은 건너뛴다(새로 체크하지 않는다).
        run(driver, command_ids::uncheck_all);
        driver.handle(luil::app_message { table_header_check_intent {} });
        for (const std::u8string& key : suspects)
            WSC_CHECK(driver.state().checked.contains(key) == false);
        const app_toast* const toast { toast_with(driver.state(), toast_action::reveal_held_back) };
        WSC_CHECK(toast != nullptr);
        if (toast == nullptr)
        {
            driver.stop_workers();
            return;
        }
        WSC_CHECK(toast->action_label == u8"보기");
        WSC_CHECK(toast->text == held_back_toast_text(2));
        const std::uint64_t toast_id { toast->id };

        // 대화상자가 떠 있으면 [보기]를 받지 않는다.
        app_state modal_state { driver.state() };
        modal_state.modal = modal_kind::settings;
        WSC_CHECK(toast_action_blocked(modal_state, toast_action::reveal_held_back));
        modal_state.modal = modal_kind::none;
        WSC_CHECK(toast_action_blocked(modal_state, toast_action::reveal_held_back) == false);
        WSC_CHECK(toast_action_blocked(modal_state, toast_action::undo_checks) == false);
        modal_state.stage = app_stage::scanning;
        WSC_CHECK(toast_action_blocked(modal_state, toast_action::undo_checks));

        // 찾기로 의심 행을 가리고 패널을 접은 뒤 [보기]를 누른다: 찾기를 풀고 패널을 펴서 두 행을 표 순서로 고르고
        // 첫 행으로 흐른다. 체크는 바뀌지 않는다.
        type_search(driver, u8"pycache");
        WSC_CHECK(std::ranges::none_of(*driver.state().row_items, [&suspects](const luil::virtual_list_item& item) { return item.key == suspects[0]; }));
        run(driver, command_ids::panel);
        WSC_CHECK(driver.state().settings.panel_visible == false);
        const std::set<std::u8string> checked_before { driver.state().checked };
        driver.handle(luil::app_message { toast_action_intent { toast_id } });
        WSC_CHECK(driver.state().settings.panel_visible);
        WSC_CHECK(search_query(driver.state()).empty());
        std::vector<std::u8string> in_order {};
        std::optional<std::size_t> first_index {};
        for (std::size_t index { 0 }; index < driver.state().row_items->size(); ++index)
        {
            const std::u8string& key { (*driver.state().row_items)[index].key };
            if (std::ranges::find(suspects, key) == suspects.end())
                continue;
            if (first_index.has_value() == false)
                first_index = index;
            in_order.push_back(key);
        }
        WSC_CHECK(in_order.size() == 2);
        WSC_CHECK(driver.state().table_selection.keys == in_order);
        WSC_CHECK(in_order.empty() == false && driver.state().table_selection.cursor == in_order.front());
        WSC_CHECK(in_order.empty() == false && driver.state().table_selection.anchor == in_order.front());
        WSC_CHECK(driver.state().checked == checked_before);
        if (first_index.has_value())
        {
            const float index { static_cast<float>(*first_index) };
            WSC_CHECK(driver.state().table_scroll <= index * 24.0f + 0.5f);
            WSC_CHECK(driver.state().table_scroll >= std::max(0.0f, index * 24.0f - 24.0f) - 0.5f);
        }

        // 고른 두 행에 체크(Space)를 해도 의심 행은 체크되지 않는다. 행 하나씩 체크해야 한다.
        run(driver, command_ids::check_selected);
        run(driver, command_ids::check_selection);
        for (const std::u8string& key : suspects)
            WSC_CHECK(driver.state().checked.contains(key) == false);

        // 누른 알림은 닫히고 기록도 끝난다. 눌러도 아무 일이 없는 단추가 남지 않는다.
        WSC_CHECK(std::ranges::none_of(driver.state().toasts, [toast_id](const app_toast& item) { return item.id == toast_id; }));
        WSC_CHECK(std::ranges::none_of(driver.state().held_back_reveals, [toast_id](const held_back_reveal& item) { return item.toast == toast_id; }));
        // 다시 모두 체크하면 [보기]가 든 새 알림이 선다.
        run(driver, command_ids::uncheck_all);
        driver.handle(luil::app_message { table_header_check_intent {} });
        WSC_CHECK(toast_with(driver.state(), toast_action::reveal_held_back) != nullptr);

        // 작업 영역을 닫으면 단추를 거둔다(글은 남는다).
        run(driver, command_ids::close_workspace);
        WSC_CHECK(toast_with(driver.state(), toast_action::reveal_held_back) == nullptr);
        WSC_CHECK(has_toast(driver.state(), held_back_toast_text(2)));
        WSC_CHECK(driver.state().held_back_reveals.empty());

        // 다시 열고 체크한 뒤, 의심 행이 모두 의심 행이 아니게(메모를 치우고) 다시 스캔하면 단추를 거둔다.
        WSC_CHECK(open_and_wait(driver, root));
        run(driver, command_ids::uncheck_all);
        driver.handle(luil::app_message { table_header_check_intent {} });
        WSC_CHECK(toast_with(driver.state(), toast_action::reveal_held_back) != nullptr);
        std::error_code error {};
        std::filesystem::remove(root / L"out" / L"gen" / L"notes.md", error);
        run(driver, command_ids::rescan);
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.rows != nullptr; }));
        // 하나가 남아 있으면 단추도 남는다.
        WSC_CHECK(suspect_keys(driver.state()).size() == 1);
        WSC_CHECK(toast_with(driver.state(), toast_action::reveal_held_back) != nullptr);
        std::filesystem::remove(root / L"tools" / L"out" / L"gen" / L"readme.md", error);
        run(driver, command_ids::rescan);
        WSC_CHECK(settle(driver, [](const app_state& state) { return state.stage == app_stage::main && state.rows != nullptr; }));
        WSC_CHECK(suspect_keys(driver.state()).empty());
        WSC_CHECK(toast_with(driver.state(), toast_action::reveal_held_back) == nullptr);
        driver.stop_workers();
    }

    WSC_TEST("states: toasts move off the controls of every dialog at 1280x800 and 960x600, scale 1, 1.5 and 2")
    {
        const states_scratch folder { L"wsc-states-toasts" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        const locked_folder locked { root / L"locked" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        options.drive_reader = [](const std::wstring&) { return fake_drive(100 * gigabyte, 50 * gigabyte); };
        options.shell.copy = [](const std::u8string&) { return true; };
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, root));
        // 알림 둘(의심 행 건너뜀 + 되돌리기)이다. 만료되지 않게 tick을 하지 않는다.
        run(driver, command_ids::uncheck_all);
        driver.handle(luil::app_message { table_header_check_intent {} });
        WSC_CHECK(driver.state().toasts.size() >= 2);
        WSC_CHECK(driver.state().checked.empty() == false);

        // 대화상자가 없으면 평소 자리에 모두 선다.
        const auto check_plain = [&driver](const toast_cover& plain, float)
        {
            WSC_CHECK(plain.shown == std::min(driver.state().toasts.size(), toast_stack_limit));
            WSC_CHECK(plain.outside_window == false);
            WSC_CHECK(plain.outside_slot == false);
        };
        const std::vector<dialog_toasts> found { toasts_over_dialogs(driver, check_plain) };
        std::string summary {};
        for (const dialog_toasts& item : found)
            summary += item.name + "=" + std::to_string(item.cover.shown) + " ";
        std::printf("  toast counts over dialogs: %s\n", summary.c_str());
        driver.stop_workers();
    }

    WSC_TEST("states: a long path toast wraps, and still keeps off the controls of every dialog at 1280x800 and 960x600, scale 1, 1.5 and 2")
    {
        const states_scratch folder { L"wsc-states-long-toast" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        const locked_folder locked { root / L"locked" };
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        options.drive_reader = [](const std::wstring&) { return fake_drive(100 * gigabyte, 50 * gigabyte); };
        options.shell.copy = [](const std::u8string&) { return true; };
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, root));
        // 알림 둘(의심 행 건너뜀 + 되돌리기) 위에 끌어 놓은 파일의 경로 알림(경고, 단추 없음)이 가장 최근 장으로 선다.
        // 없는 파일이라 열지 않고 알림만 띄운다. 이름이 길어 임시 폴더 경로가 짧아도 한 줄(글 자리 376)을 넘는다 — 줄 수는 보지 않는다.
        run(driver, command_ids::uncheck_all);
        driver.handle(luil::app_message { table_header_check_intent {} });
        const std::u8string dropped { to_utf8((folder.path() / L"dropped-setup-package-for-the-desktop-suite-x64-release-build-with-symbols.msi").native()) };
        driver.handle(luil::app_message { drop_folder_intent { dropped } });
        WSC_CHECK(driver.state().toasts.size() == toast_stack_limit);
        WSC_CHECK(driver.state().toasts.empty() == false && driver.state().toasts.back().text == u8"폴더만 열 수 있습니다 — " + dropped);

        // 대화상자가 없으면 세 장이 평소 자리에 서고, 맨 아래(가장 최근) 경로 알림은 줄을 바꿔 한 줄 40보다 높다.
        const auto check_plain = [](const toast_cover& plain, const float scale)
        {
            WSC_CHECK(plain.shown == toast_stack_limit);
            WSC_CHECK(plain.outside_window == false);
            WSC_CHECK(plain.outside_slot == false);
            WSC_CHECK(plain.heights.empty() == false && plain.heights.front() > luil::toast_height * scale + 0.5f);
        };
        const std::vector<dialog_toasts> found { toasts_over_dialogs(driver, check_plain) };
        // 대화상자 위에서도 가장 최근 장부터 선다. 여러 줄로 선 경우를 센다 — 하나도 없으면 겹침 견주기가 한 줄 알림만 본 것이다.
        std::size_t wrapped { 0 };
        std::string summary {};
        for (const dialog_toasts& item : found)
        {
            const bool tall { item.cover.heights.empty() == false && item.cover.heights.front() > luil::toast_height * item.scale + 0.5f };
            if (tall)
                ++wrapped;
            summary += item.name + "=" + std::to_string(item.cover.shown) + (tall ? "w " : " ");
        }
        std::printf("  toast counts over dialogs (w: wrapped newest): %s\n", summary.c_str());
        WSC_CHECK(wrapped > 0);
        driver.stop_workers();
    }

    WSC_TEST("states: the toast stack keeps the newest toasts that fit under the menu bar, each at its measured height")
    {
        // 세 장 모두 세 줄에도 넘치는 글이다. 가장 최근 것(id 3)이 첫 장이다.
        app_state state {};
        for (std::uint64_t id { 1 }; id <= 3; ++id)
        {
            app_toast toast {};
            toast.id = id;
            toast.text = u8"폴더를 찾을 수 없습니다 — D:\\work\\example\\products\\desktop-suite\\build\\vs2026-x64-release";
            for (int index { 0 }; index < 6; ++index)
                toast.text += u8"\\desktop-suite\\build\\vs2026-x64-release";
            toast.severity = luil::ui_severity::warning;
            toast.duration = std::chrono::milliseconds { 0 };
            state.toasts.push_back(std::move(toast));
        }
        const std::vector<luil::toast_config> toasts { make_toast_configs(state) };
        WSC_CHECK(toasts.size() == 3 && toasts.front().id == u8"toast-3" && toasts.front().max_lines == toast_max_lines);
        // 오래된 두 장만 한 줄로 짧다. 가장 최근 장은 그대로 세 줄이다.
        app_state mixed { state };
        mixed.toasts[0].text = u8"경로를 복사했습니다";
        mixed.toasts[1].text = u8"경로를 복사했습니다";
        const std::vector<luil::toast_config> mixed_toasts { make_toast_configs(mixed) };
        for (const float scale : { 1.0f, 1.5f })
        {
            const float tall { luil::toast_element::height_for(toasts.front(), luil::measure_context { .scale = scale }, toast_stack_width) * scale };
            WSC_CHECK(tall > luil::toast_height * scale + 0.5f);
            const luil::rect_f window { 0.0f, 0.0f, 1280.0f * scale, 800.0f * scale };
            const float caption { 36.0f * scale };
            const float bottom { (800.0f - 52.0f) * scale };

            // 본문이 넉넉하면 세 장이 모두 선다. 쌓음 높이는 장마다 잰 높이와 틈의 합이고, 쌓음이 세운 장은 모두 그 자리 안이다.
            const toast_placement roomy { place_toasts({}, window, 64.0f * scale, caption, bottom, scale, toasts) };
            WSC_CHECK(roomy.count == toast_stack_limit);
            WSC_CHECK(std::abs(roomy.slot.height - (tall * 3.0f + 16.0f * scale)) < 0.5f);
            WSC_CHECK(std::abs(roomy.slot.y + roomy.slot.height - bottom) < 0.5f);
            const std::unique_ptr<luil::ui_element> stack { build_toast_stack(toasts, roomy) };
            stack->arrange({ roomy.slot, scale });
            WSC_CHECK(stack->children().size() == toast_stack_limit);
            for (const std::unique_ptr<luil::ui_element>& child : stack->children())
            {
                const luil::rect_f box { child->bounds() };
                WSC_CHECK(std::abs(box.height - tall) < 0.5f);
                WSC_CHECK(box.y >= roomy.slot.y - 0.5f && box.y + box.height <= roomy.slot.y + roomy.slot.height + 0.5f);
            }

            // 본문이 두 장보다 낮으면 최근 한 장만 선다. 쌓음이 메뉴 막대(본문 위)로 올라가지 않는다.
            const float short_top { bottom - tall * 2.0f };
            const toast_placement tight { place_toasts({}, window, short_top, caption, bottom, scale, toasts) };
            WSC_CHECK(tight.count == 1);
            WSC_CHECK(tight.slot.y >= short_top - 0.5f);

            // 가장 최근 장이 들지 않으면 그 뒤의 짧은 옛 장만 세우지 않는다.
            const float one_line_top { bottom - (luil::toast_height + 10.0f) * scale };
            WSC_CHECK(place_toasts({}, window, one_line_top, caption, bottom, scale, mixed_toasts).count == 0);
        }
    }

    WSC_TEST("states: the scan errors dialog fits the window and keeps its buttons inside at scale 1.5 and 2")
    {
        app_state state {};
        state.stage = app_stage::main;
        state.modal = modal_kind::scan_errors;
        state.notices.push_back({ .key = u8"access-denied", .access_denied = true });
        scan_errors_view view {};
        for (int index { 0 }; index < 30; ++index)
            view.rows.push_back({ .path = u8"C:\\very\\long\\path\\segment\\to\\folder-" + std::u8string(reinterpret_cast<const char8_t*>(std::to_string(index).c_str())), .reason = u8"권한이 없습니다" });
        view.cursor = view.rows.front().path;
        state.scan_errors = view;
        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            for (const auto& [width, height] : { std::pair { 1280.0f, 800.0f }, std::pair { 960.0f, 600.0f }, std::pair { 640.0f, 420.0f } })
            {
                const auto tree { luil::make_arranged_tree(build_scan_errors_dialog(state, width, height), { 0.0f, 0.0f, width * scale, height * scale }, scale) };
                const luil::ui_element* const host { tree.root() };
                WSC_CHECK(host != nullptr && host->children().empty() == false);
                if (host == nullptr || host->children().empty())
                    continue;
                const luil::rect_f surface { host->children().back()->bounds() };
                WSC_CHECK(surface.x >= -0.5f && surface.y >= -0.5f);
                WSC_CHECK(surface.x + surface.width <= width * scale + 0.5f && surface.y + surface.height <= height * scale + 0.5f);
                for (const std::u8string_view owner : { u8"scan-errors-copy-all", u8"scan-errors-rescan-elevated", u8"scan-errors-close", u8"scan-errors-caption" })
                {
                    const luil::ui_element* const element { find_owner(*host, owner) };
                    WSC_CHECK(element != nullptr);
                    if (element == nullptr)
                        continue;
                    const luil::rect_f box { element->bounds() };
                    WSC_CHECK(box.x >= surface.x - 0.5f && box.x + box.width <= surface.x + surface.width + 0.5f);
                    WSC_CHECK(box.y >= surface.y - 0.5f && box.y + box.height <= surface.y + surface.height + 0.5f);
                }
                // 다시 스캔이 경로 모두 복사와 닫기 사이에 들어간다.
                const luil::ui_element* const copy_all { find_owner(*host, u8"scan-errors-copy-all") };
                const luil::ui_element* const rescan { find_owner(*host, u8"scan-errors-rescan-elevated") };
                const luil::ui_element* const close { find_owner(*host, u8"scan-errors-close") };
                if (copy_all != nullptr && rescan != nullptr && close != nullptr)
                {
                    WSC_CHECK(intersects(copy_all->bounds(), rescan->bounds()) == false);
                    WSC_CHECK(intersects(rescan->bounds(), close->bounds()) == false);
                    WSC_CHECK(intersects(copy_all->bounds(), close->bounds()) == false);
                }
            }
        }
    }

    WSC_TEST("fix: 읽지 못했거나 옮기지 못한 설정 파일은 그 실행의 저장이 기본값으로 덮지 않는다")
    {
        const states_scratch folder { L"wsc-fix-settings-locked" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        {
            saved_settings kept {};
            kept.user_rules.exclusions.push_back(user_exclusion { .id = u8"EX-1", .kind = user_match_kind::folder_name, .pattern = u8".vs" });
            WSC_CHECK(save_settings(path.native(), kept));
        }
        cleaner_options options {};
        options.settings_path = path.native();

        // (가) 다른 프로그램이 공유 없이 열고 있어 읽지 못한다(백업·동기화·다른 인스턴스). 기본값으로 시작하지만, 잠금이 풀린 뒤
        // 작업 영역을 열어도(최근 목록 저장) 원본의 예외가 디스크에 남아야 한다(s3n 검토 1 F1).
        {
            const HANDLE held { CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
            WSC_CHECK(held != INVALID_HANDLE_VALUE);
            cleaner_driver driver { options };
            if (held != INVALID_HANDLE_VALUE)
                CloseHandle(held);
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreadable);
            WSC_CHECK(settings_trouble_notice(driver.state()).has_value());
            WSC_CHECK(driver.state().settings.user_rules.exclusions.empty());
            WSC_CHECK(open_and_wait(driver, root));
            driver.stop_workers();
        }
        {
            const settings_load_result after { load_settings(path.native()) };
            WSC_CHECK(after.ok);
            WSC_CHECK(after.settings.user_rules.exclusions.size() == 1);
            WSC_CHECK(after.settings.recents.empty());
        }

        // (나) 깨졌는데 .bad로 옮기지 못했다(지우기 공유 없이 열림). 사용자가 손으로 고칠 수 있는 원본을 덮지 않는다.
        put_file(path, "{ broken again");
        {
            const HANDLE held { CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
            WSC_CHECK(held != INVALID_HANDLE_VALUE);
            cleaner_driver driver { options };
            if (held != INVALID_HANDLE_VALUE)
                CloseHandle(held);
            WSC_CHECK(open_and_wait(driver, root));
            driver.stop_workers();
        }
        {
            std::ifstream stream { path, std::ios::binary };
            const std::string text { std::istreambuf_iterator<char> { stream }, std::istreambuf_iterator<char> {} };
            WSC_CHECK(text == "{ broken again");
        }

        // (다) 깨진 파일을 옮겼으면 원본은 .bad에 있다. 그때는 새 파일을 써도 된다(지금 동작 그대로).
        {
            cleaner_driver driver { options };
            WSC_CHECK(std::filesystem::exists(folder.path() / L"settings.json.bad"));
            WSC_CHECK(open_and_wait(driver, root));
            driver.stop_workers();
        }
        WSC_CHECK(load_settings(path.native()).ok);
        WSC_CHECK(load_settings(path.native()).settings.recents.empty() == false);
    }

    namespace {
        // 사용자 규칙·예외 없이 시작한 실행 셋이다(설정 파일이 잠김, 깨져서 옮김, 깨졌는데 못 옮김).
        enum class trouble_case
        {
            locked,
            damaged_moved,
            damaged_kept,
        };

        [[nodiscard]] const artifact_row* row_of(const app_state& state, const std::u8string_view key)
        {
            if (state.rows == nullptr)
                return nullptr;
            const auto found { std::ranges::find_if(*state.rows, [key](const artifact_row& row) { return row.key == key; }) };
            return found == state.rows->end() ? nullptr : &*found;
        }

        // 그 frame에 설정 경고 막대가 섰는가. 닫기 단추(X)는 깨져서 옮긴 막대(damaged_moved·unreviewed)에만 있어야 한다.
        [[nodiscard]] bool settings_bar_shown(cleaner_driver& driver)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const std::u8string owner { u8"notice-" + std::u8string { settings_notice_key } };
            const bool bar { frame->tree->find({ luil::ui_element_kind::info_bar, owner }) != nullptr };
            const bool action { frame->tree->find({ luil::ui_element_kind::info_bar_action, owner }) != nullptr };
            const bool close { frame->tree->find({ luil::ui_element_kind::info_bar_close, owner }) != nullptr };
            const settings_trouble issue { driver.state().settings_issue };
            const bool closable { issue == settings_trouble::damaged_moved || issue == settings_trouble::unreviewed };
            return bar && action && close == closable;
        }

        // 스캔이 눈에 띄게 걸리도록 작은 파일을 많이 둔다(스캔 중 상태를 보려고).
        void add_bulk(const std::filesystem::path& folder, const int count)
        {
            std::error_code error {};
            std::filesystem::create_directories(folder, error);
            for (int index { 0 }; index < count; ++index)
            {
                std::ofstream stream { folder / (L"f" + std::to_wstring(index) + L".txt"), std::ios::binary };
                stream << "x";
            }
        }

        [[nodiscard]] bool wait_classes(cleaner_driver& driver, const std::shared_ptr<const classification>& before)
        {
            return settle(driver, [&before](const app_state& state) { return state.classes != before && state.stage == app_stage::main && state.row_items != nullptr; });
        }

        // 빠른 지정으로 그 행을 예외로 저장한다(commit_rules를 탄다).
        void save_quick_exclusion(cleaner_driver& driver, const std::u8string_view key)
        {
            driver.handle(luil::app_message { select_node_intent { std::u8string { key } } });
            run(driver, command_ids::mark_exclusion);
            WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
            if (driver.state().modal != modal_kind::quick_rule)
                return;
            const std::shared_ptr<const classification> before { driver.state().classes };
            driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::save } });
            WSC_CHECK(driver.state().modal == modal_kind::none);
            WSC_CHECK(wait_classes(driver, before));
        }
    }

    WSC_TEST("fix: 설정 파일을 읽지 못하거나 깨진 실행은 처음 체크를 모두 끄고 경고 막대(옮긴 막대만 X)·확인 창 경고·저장 막힘 알림을 둔다")
    {
        for (const trouble_case kind : { trouble_case::locked, trouble_case::damaged_moved, trouble_case::damaged_kept })
        {
            const states_scratch folder { L"wsc-fix-settings-trouble" };
            const std::filesystem::path path { folder.path() / L"settings.json" };
            const std::filesystem::path root { folder.path() / L"ws" };
            make_workspace(root);
            if (kind == trouble_case::locked)
            {
                // 원본에는 .vs를 지키는 예외가 있다. 이 실행은 그것을 읽지 못한다.
                saved_settings kept {};
                kept.user_rules.exclusions.push_back(user_exclusion { .id = u8"EX-1", .kind = user_match_kind::folder_name, .pattern = u8".vs" });
                WSC_CHECK(save_settings(path.native(), kept));
            }
            else
            {
                put_file(path, "{ broken");
            }
            // 잠김은 공유 없이, 못 옮김은 지우기 공유 없이 연다.
            HANDLE held { INVALID_HANDLE_VALUE };
            if (kind == trouble_case::locked)
                held = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            else if (kind == trouble_case::damaged_kept)
                held = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            WSC_CHECK(kind == trouble_case::damaged_moved || held != INVALID_HANDLE_VALUE);

            cleaner_options options {};
            options.settings_path = path.native();
            std::vector<std::u8string> revealed {};
            options.shell.reveal = [&revealed](const std::u8string& target) { revealed.push_back(target); return true; };
            options.shell.open_folder = [&revealed](const std::u8string& target) { revealed.push_back(target); return true; };
            cleaner_driver driver { options };
            const settings_trouble expected {
                kind == trouble_case::locked ? settings_trouble::unreadable
                    : (kind == trouble_case::damaged_moved ? settings_trouble::damaged_moved : settings_trouble::damaged_kept)
            };
            WSC_CHECK(driver.state().settings_issue == expected);
            const bool blocked { kind != trouble_case::damaged_moved };

            // (가) 시작 화면에도 막대가 선다. 막대를 바로 닫는 길(dismiss_notice)은 받지 않는다 — 옮긴 막대의 X는 확인 창을 거친다.
            // 시작 토스트는 없다.
            WSC_CHECK(driver.state().toasts.empty());
            WSC_CHECK(settings_bar_shown(driver));
            driver.handle(luil::app_message { dismiss_notice_intent { std::u8string { settings_notice_key } } });
            WSC_CHECK(settings_bar_shown(driver));

            // (나) 첫 스캔·F5·처음 체크로는 아무것도 체크하지 않는다. 후보와 등급은 그대로 보인다.
            WSC_CHECK(open_and_wait(driver, root));
            WSC_CHECK(driver.state().checked.empty());
            const artifact_row* const vs { row_of(driver.state(), u8".vs") };
            WSC_CHECK(vs != nullptr && vs->checkable);
            WSC_CHECK(settings_bar_shown(driver));
            {
                const std::shared_ptr<const classification> before { driver.state().classes };
                run(driver, command_ids::rescan);
                WSC_CHECK(wait_classes(driver, before));
            }
            WSC_CHECK(driver.state().checked.empty());
            run(driver, command_ids::reset_checks);
            WSC_CHECK(driver.state().checked.empty());

            // (다) 일괄 체크는 된다(의심 행은 그대로 빠진다).
            run(driver, command_ids::check_all);
            WSC_CHECK(driver.state().checked.contains(u8".vs"));
            const artifact_row* const suspect { suspect_row(driver.state()) };
            WSC_CHECK(suspect != nullptr);
            if (suspect != nullptr)
                WSC_CHECK(driver.state().checked.contains(suspect->key) == false);

            // (라) 확인 창: 경고 절 맨 앞 줄과 "목록을 확인했습니다"를 켜야 실행된다. 실행은 하지 않고 취소한다.
            driver.handle(luil::app_message { request_delete_intent {} });
            WSC_CHECK(driver.state().modal == modal_kind::confirm_delete && driver.state().confirm.has_value());
            if (driver.state().confirm.has_value())
            {
                const delete_confirm_view& confirm { *driver.state().confirm };
                WSC_CHECK(confirm.warnings.empty() == false
                    && confirm.warnings.front() == u8"사용자 규칙·예외를 읽지 못한 실행입니다 — 예외로 지키던 폴더가 목록에 없는지 확인하세요");
                WSC_CHECK(confirm.settings_missing && confirm.can_confirm() == false);
                {
                    const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                    WSC_CHECK(find_owner(*frame, u8"confirm-acknowledge") != nullptr);
                }
                // 꺼진 단추라도 intent가 바로 오면 driver가 막는다.
                driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::recycle } });
                WSC_CHECK(driver.state().modal == modal_kind::confirm_delete);
                driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::toggle_acknowledged } });
                WSC_CHECK(driver.state().confirm.has_value() && driver.state().confirm->can_confirm());
                driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::cancel } });
                WSC_CHECK(driver.state().modal == modal_kind::none);
            }

            // (마) 규칙 저장: 저장이 막힌 실행은 알리고, 규칙·예외 관리와 설정 대화상자의 머리 아래에 한 줄을 둔다.
            run(driver, command_ids::uncheck_all);
            save_quick_exclusion(driver, u8"a\\__pycache__");
            WSC_CHECK(driver.state().settings.user_rules.exclusions.size() == 1);
            WSC_CHECK(has_toast(driver.state(), settings_unsaved_toast_text()) == blocked);
            // 다시 판정해도 처음 체크는 꺼진 채다.
            WSC_CHECK(driver.state().checked.empty());
            driver.handle(luil::app_message { open_rules_intent { rules_tab::exclusions, {} } });
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                WSC_CHECK((find_owner(*frame, u8"rules-unsaved") != nullptr) == blocked);
            }
            driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
            run(driver, command_ids::settings);
            WSC_CHECK(driver.state().modal == modal_kind::settings);
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                WSC_CHECK((find_owner(*frame, u8"settings-unsaved") != nullptr) == blocked);
            }
            driver.handle(luil::app_message { close_settings_intent {} });
            WSC_CHECK(driver.state().modal == modal_kind::none);

            // (바) 깨진 실행의 [설정 폴더 열기]는 옮긴 .bad(못 옮겼으면 그 자리의 원본)를 고른다.
            if (kind != trouble_case::locked)
            {
                driver.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
                const std::filesystem::path chosen { kind == trouble_case::damaged_moved ? folder.path() / L"settings.json.bad" : path };
                WSC_CHECK(revealed.size() == 1 && revealed.back() == to_utf8(chosen.native()));
                WSC_CHECK(driver.state().settings_issue == expected);
            }
            driver.stop_workers();
            if (held != INVALID_HANDLE_VALUE)
                CloseHandle(held);
        }
    }

    WSC_TEST("fix: 사용자 규칙 없이 시작한 실행은 작업 영역을 닫고 다시 열어도 처음 체크를 끄고 막대·확인 게이트·다시 읽기를 지킨다")
    {
        for (const trouble_case kind : { trouble_case::locked, trouble_case::damaged_moved, trouble_case::damaged_kept })
        {
            const states_scratch folder { L"wsc-fix-settings-close" };
            const std::filesystem::path path { folder.path() / L"settings.json" };
            const std::filesystem::path root { folder.path() / L"ws" };
            make_workspace(root);
            if (kind == trouble_case::locked)
            {
                saved_settings kept {};
                kept.user_rules.exclusions.push_back(user_exclusion { .id = u8"EX-1", .kind = user_match_kind::folder_name, .pattern = u8".vs" });
                WSC_CHECK(save_settings(path.native(), kept));
            }
            else
            {
                put_file(path, "{ broken");
            }
            HANDLE held { INVALID_HANDLE_VALUE };
            if (kind == trouble_case::locked)
                held = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            else if (kind == trouble_case::damaged_kept)
                held = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            WSC_CHECK(kind == trouble_case::damaged_moved || held != INVALID_HANDLE_VALUE);

            cleaner_options options {};
            options.settings_path = path.native();
            cleaner_driver driver { options };
            const settings_trouble expected { driver.state().settings_issue };
            WSC_CHECK(expected != settings_trouble::none);
            WSC_CHECK(open_and_wait(driver, root));
            WSC_CHECK(driver.state().checked.empty());

            // 닫으면 시작 화면에도 막대가 그대로 선다.
            run(driver, command_ids::close_workspace);
            WSC_CHECK(driver.state().stage == app_stage::welcome);
            WSC_CHECK(driver.state().settings_issue == expected);
            WSC_CHECK(settings_trouble_notice(driver.state()).has_value());
            WSC_CHECK(settings_bar_shown(driver));

            // 다시 열어도 처음 체크는 꺼진 채다(사용자 예외가 없는 판정이다).
            WSC_CHECK(open_and_wait(driver, root));
            WSC_CHECK(driver.state().checked.empty());
            WSC_CHECK(settings_bar_shown(driver));

            // 확인 창은 경고 줄과 "목록을 확인했습니다"를 요구한다.
            run(driver, command_ids::check_all);
            WSC_CHECK(driver.state().checked.contains(u8".vs"));
            driver.handle(luil::app_message { request_delete_intent {} });
            WSC_CHECK(driver.state().modal == modal_kind::confirm_delete && driver.state().confirm.has_value());
            if (driver.state().confirm.has_value())
                WSC_CHECK(driver.state().confirm->settings_missing && driver.state().confirm->can_confirm() == false);
            driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::cancel } });
            WSC_CHECK(driver.state().modal == modal_kind::none);

            // 읽지 못한 실행은 [다시 읽기]를 그대로 받는다(아직 잠겨 있어 실패를 알린다).
            if (kind == trouble_case::locked)
            {
                driver.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
                WSC_CHECK(has_toast(driver.state(), u8"설정 파일을 아직 읽지 못했습니다"));
                WSC_CHECK(driver.state().settings_issue == settings_trouble::unreadable);
            }
            driver.stop_workers();
            if (held != INVALID_HANDLE_VALUE)
                CloseHandle(held);
            // 저장이 막힌 실행은 닫고 다시 열어도 원본을 덮지 않는다.
            if (kind == trouble_case::locked)
            {
                const settings_load_result after { load_settings(path.native()) };
                WSC_CHECK(after.ok && after.settings.user_rules.exclusions.size() == 1);
            }
        }
    }

    WSC_TEST("fix: 설정 [다시 읽기]는 스캔 중에 꺼지고, 실패하면 막대를 두며, 성공하면 사용자 예외로 지키고 처음 체크와 저장을 되살린다")
    {
        const states_scratch folder { L"wsc-fix-settings-reload" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        add_bulk(root / L"src" / L"bulk", 3000);
        {
            saved_settings kept {};
            kept.user_rules.exclusions.push_back(user_exclusion { .id = u8"EX-1", .kind = user_match_kind::folder_name, .pattern = u8".vs" });
            WSC_CHECK(save_settings(path.native(), kept));
        }
        HANDLE held { CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
        WSC_CHECK(held != INVALID_HANDLE_VALUE);
        cleaner_options options {};
        options.settings_path = path.native();
        cleaner_driver driver { options };
        WSC_CHECK(driver.state().settings_issue == settings_trouble::unreadable);
        WSC_CHECK(open_and_wait(driver, root));
        WSC_CHECK(driver.state().checked.empty());
        // 예외가 지킬 .vs를 손으로 체크해 둔다. 다시 읽으면 빠져야 한다.
        driver.handle(luil::app_message { toggle_check_intent { u8".vs" } });
        driver.handle(luil::app_message { toggle_check_intent { u8"a\\__pycache__" } });
        WSC_CHECK(driver.state().checked.contains(u8".vs") && driver.state().checked.contains(u8"a\\__pycache__"));
        const std::u8string action_owner { u8"notice-" + std::u8string { settings_notice_key } };

        // (가) 스캔하는 동안 단추가 꺼지고 툴팁이 까닭을 말한다. 와도 받지 않는다.
        {
            const std::shared_ptr<const classification> before { driver.state().classes };
            run(driver, command_ids::rescan);
            WSC_CHECK(driver.state().stage == app_stage::scanning);
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                const luil::ui_element* const action { frame->tree->find({ luil::ui_element_kind::info_bar_action, action_owner }) };
                WSC_CHECK(action != nullptr && action->enabled() == false);
                if (action != nullptr)
                {
                    WSC_CHECK(action->tooltip() == u8"스캔하는 동안에는 다시 읽을 수 없습니다");
                    // 꺼진 단추도 포인터를 받아 툴팁 대상이 된다.
                    cleaner_policy policy {};
                    luil::interaction_controller controller { &policy };
                    controller.set_tree(frame->tree);
                    const luil::rect_f box { action->bounds() };
                    const auto now { std::chrono::steady_clock::now() };
                    static_cast<void>(controller.process(luil::pointer_moved_event { .x = box.x + box.width / 2.0f, .y = box.y + box.height / 2.0f, .time = now }));
                    static_cast<void>(controller.process(luil::pointer_moved_event { .x = box.x + box.width / 2.0f + 1.0f, .y = box.y + box.height / 2.0f, .time = now + std::chrono::seconds { 2 } }));
                    // 글 툴팁은 tree가 hover 대상(툴팁이 있는 것)의 글을 머무름 지연 뒤에 그린다(ui_tree::draw_tooltip). 그 대상이 꺼진 단추다.
                    WSC_CHECK(controller.snapshot().hovered == action->id() && controller.snapshot().hover_started_at.has_value());
                    WSC_CHECK(action->has_tooltip());
                    // 툴팁·커서·액션이 있으면 꺼져도 포인터를 받지만 모양은 화살표다. 손 모양이면 누를 수 있는 것처럼 보인다.
                    WSC_CHECK(frame->tree->hit_test(box.x + box.width / 2.0f, box.y + box.height / 2.0f) == action);
                    WSC_CHECK(frame->tree->cursor_at(box.x + box.width / 2.0f, box.y + box.height / 2.0f, {}) == luil::ui_cursor::arrow);
                }
            }
            driver.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreadable && driver.state().modal == modal_kind::none);
            WSC_CHECK(wait_classes(driver, before));
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const action { frame->tree->find({ luil::ui_element_kind::info_bar_action, action_owner }) };
            WSC_CHECK(action != nullptr && action->enabled());
            if (action != nullptr)
            {
                // 켜진 단추는 luil이 지은 손 모양 그대로다.
                const luil::rect_f box { action->bounds() };
                WSC_CHECK(frame->tree->hit_test(box.x + box.width / 2.0f, box.y + box.height / 2.0f) == action);
                WSC_CHECK(frame->tree->cursor_at(box.x + box.width / 2.0f, box.y + box.height / 2.0f, {}) == luil::ui_cursor::hand);
            }
        }

        // (나) 아직 잠겨 있으면 실패한다. 막대와 체크는 그대로이고 알림이 까닭을 말한다.
        driver.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
        WSC_CHECK(driver.state().settings_issue == settings_trouble::unreadable);
        WSC_CHECK(has_toast(driver.state(), u8"설정 파일을 아직 읽지 못했습니다"));
        WSC_CHECK(settings_bar_shown(driver));
        WSC_CHECK(driver.state().checked.contains(u8".vs"));

        // (다) 이번 실행에서 바꾼 규칙이 있으면 먼저 묻는다. 취소하면 그대로다.
        save_quick_exclusion(driver, u8"b\\__pycache__");
        WSC_CHECK(driver.state().settings.user_rules.exclusions.size() == 1);
        if (held != INVALID_HANDLE_VALUE)
            CloseHandle(held);
        driver.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
        WSC_CHECK(driver.state().modal == modal_kind::settings_reload && driver.state().settings_reload_changes == 1);
        {
            // 첫 초점과 Enter는 [취소]다. 한 번의 Enter가 이번 실행의 규칙을 버리지 않는다.
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const host { frame->tree->find({ luil::ui_element_kind::modal_host, u8"settings-reload-confirm" }) };
            WSC_CHECK(host != nullptr);
            if (host != nullptr)
                WSC_CHECK(host->focus_entry() == luil::message_box_button_id(u8"settings-reload-confirm", u8"keep"));
            // 넣는 차례는 [취소] → [다시 읽기]다(luil "거절, 긍정 순", 시안 SettingsTrouble). 본문은 T11이다.
            const luil::ui_element* const keep { frame->tree->find(luil::message_box_button_id(u8"settings-reload-confirm", u8"keep")) };
            const luil::ui_element* const reload { frame->tree->find(luil::message_box_button_id(u8"settings-reload-confirm", u8"reload")) };
            WSC_CHECK(keep != nullptr && reload != nullptr);
            if (keep != nullptr && reload != nullptr)
                WSC_CHECK(keep->bounds().x < reload->bounds().x);
            WSC_CHECK(settings_reload_body(2) == u8"이번 실행에서 바꾼 규칙 2개는 버려집니다. 파일의 사용자 규칙·예외로 다시 판정하고 저장을 되살립니다.");
        }
        driver.handle(luil::app_message { settings_reload_answer_intent { false } });
        WSC_CHECK(driver.state().modal == modal_kind::none && driver.state().settings_issue == settings_trouble::unreadable);

        // (라) 다시 읽기: 파일의 예외가 .vs를 지켜 체크가 빠지고, 처음 체크가 돌아오며, 막대가 걷히고 저장이 되살아난다.
        {
            driver.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
            WSC_CHECK(driver.state().modal == modal_kind::settings_reload);
            const std::shared_ptr<const classification> before { driver.state().classes };
            driver.handle(luil::app_message { settings_reload_answer_intent { true } });
            WSC_CHECK(driver.state().modal == modal_kind::none);
            WSC_CHECK(driver.state().settings_issue == settings_trouble::none);
            WSC_CHECK(wait_classes(driver, before));
        }
        WSC_CHECK(has_toast(driver.state(), settings_reloaded_toast_text()));
        WSC_CHECK(driver.state().settings.user_rules.exclusions.size() == 1);
        // 이 실행의 빠른 지정 예외도 id가 EX-1이라 패턴으로 가른다.
        if (driver.state().settings.user_rules.exclusions.empty() == false)
            WSC_CHECK(driver.state().settings.user_rules.exclusions.front().pattern == u8".vs");
        WSC_CHECK(driver.state().checked.contains(u8".vs") == false);
        {
            const artifact_row* const vs { row_of(driver.state(), u8".vs") };
            WSC_CHECK(vs == nullptr || vs->checkable == false);
        }
        // 손으로 고른 행은 판정이 그대로라 남고, 이 실행의 예외를 버린 b\__pycache__는 처음 체크로 돌아온다.
        WSC_CHECK(driver.state().checked.contains(u8"a\\__pycache__"));
        WSC_CHECK(driver.state().checked.contains(u8"b\\__pycache__"));
        WSC_CHECK(settings_trouble_notice(driver.state()).has_value() == false);
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame->tree->find({ luil::ui_element_kind::info_bar, action_owner }) == nullptr);
        }
        // 확인 창도 이제 경고와 확인 체크를 요구하지 않는다(의심 행이 없을 때).
        driver.handle(luil::app_message { request_delete_intent {} });
        WSC_CHECK(driver.state().modal == modal_kind::confirm_delete && driver.state().confirm.has_value());
        if (driver.state().confirm.has_value())
            WSC_CHECK(driver.state().confirm->settings_missing == false);
        driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::cancel } });
        // 저장이 되살아났다: 이 실행에 연 곳이 최근 목록에 적히고 파일의 예외는 그대로 남는다.
        driver.stop_workers();
        const settings_load_result after { load_settings(path.native()) };
        WSC_CHECK(after.ok && after.settings.user_rules.exclusions.size() == 1);
        WSC_CHECK(after.settings.recents.empty() == false);
    }

    WSC_TEST("fix: 설정 경고 막대가 선 960×600, 배율 1·1.5·2에서 표가 6행 이상 보이고 확인 창의 경고·확인 체크·단추가 창 안에 든다")
    {
        const states_scratch folder { L"wsc-fix-settings-trouble-fit" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        put_file(path, "{ broken");
        cleaner_options options {};
        options.settings_path = path.native();
        cleaner_driver driver { options };
        WSC_CHECK(driver.state().settings_issue == settings_trouble::damaged_moved);
        WSC_CHECK(open_and_wait(driver, root));
        // 의심 행(out\gen)과 다른 행을 손으로 체크한다. 확인 창에 의심 묶음·경고 맨 앞 줄·확인 체크가 모두 선다.
        driver.handle(luil::app_message { toggle_check_intent { u8".vs" } });
        if (const artifact_row* const suspect { suspect_row(driver.state()) }; suspect != nullptr)
            driver.handle(luil::app_message { toggle_check_intent { suspect->key } });
        const auto inside = [](const luil::ui_element* const element, const float width, const float height)
        {
            if (element == nullptr)
                return false;
            const luil::rect_f box { element->bounds() };
            return box.width > 0.0f && box.height > 0.0f
                && box.x >= -0.5f && box.y >= -0.5f
                && box.x + box.width <= width + 0.5f && box.y + box.height <= height + 0.5f;
        };
        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            const float width { 960.0f * scale };
            const float height { 600.0f * scale };
            driver.handle(luil::app_message { metrics_intent { width, height, scale } });
            WSC_CHECK(settings_bar_shown(driver));
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                const luil::ui_element* const table { frame->tree->find({ luil::ui_element_kind::virtual_list, u8"artifacts" }) };
                WSC_CHECK(table != nullptr);
                if (table != nullptr)
                {
                    const float rows { table->bounds().height / (24.0f * scale) };
                    std::printf("    table rows at %.1fx: %.1f\n", static_cast<double>(scale), static_cast<double>(rows));
                    WSC_CHECK(rows >= 6.0f);
                }
            }
            driver.handle(luil::app_message { request_delete_intent {} });
            WSC_CHECK(driver.state().modal == modal_kind::confirm_delete);
            if (driver.state().confirm.has_value())
                WSC_CHECK(driver.state().confirm->suspects.rows().empty() == false && driver.state().confirm->settings_missing);
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                WSC_CHECK(inside(find_owner(*frame, u8"confirm-acknowledge"), width, height));
                WSC_CHECK(inside(find_owner(*frame, u8"confirm-warning-0"), width, height));
                WSC_CHECK(inside(find_owner(*frame, u8"confirm-recycle"), width, height));
                WSC_CHECK(inside(find_owner(*frame, u8"confirm-cancel"), width, height));
            }
            driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::cancel } });
            WSC_CHECK(driver.state().modal == modal_kind::none);
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 960×600에서 어느 후보를 골라도 표가 6행 넘게 보이고, 넘치는 근거는 상자 안에서 흘린다(배율 1·1.5·2, 설정 경고 막대 있고 없고)")
    {
        const states_scratch folder { L"wsc-fix-evidence-fit" };
        const std::filesystem::path root { folder.path() / L"ws-alpha" };
        make_workspace(root);
        // CMake 빌드 트리다. 근거가 캐시의 경로 줄들로 길어(패널 폭 420에서 10줄 안팎) 960×600에서 넘친다.
        const std::filesystem::path build { root / L"build" / L"vs2026" };
        const auto slashed = [](const std::filesystem::path& path)
        {
            std::string text { reinterpret_cast<const char*>(path.generic_u8string().c_str()) };
            return text;
        };
        put_file(build / L"CMakeCache.txt"
            , "# This is the CMakeCache file.\r\nCMAKE_CACHEFILE_DIR:INTERNAL=" + slashed(build)
                + "\r\nCMAKE_GENERATOR:INTERNAL=Visual Studio 18 2026\r\nCMAKE_HOME_DIRECTORY:INTERNAL=" + slashed(root) + "\r\n"
        );
        put_file(build / L"CMakeFiles" / L"cmake.check_cache", "x");
        put_file(build / L"Debug" / L"app.exe", std::string(16000, 'e'));
        put_file(build / L"_deps" / L"skia-build" / L"skia.lib", std::string(14000, 'k'));
        const std::u8string tree_key { u8"build\\vs2026" };

        const auto inside_card = [](const luil::ui_frame& frame, const float scale) -> std::u8string
        {
            // 카드 안 줄들이 차례로 서고 서로 겹치지 않으며, 카드가 표 머리 위에서 끝나는지 본다. 어긋난 곳을 글로 돌려준다.
            const luil::ui_element* const card { find_owner(frame, u8"detail-card") };
            const luil::ui_element* const divider { find_owner(frame, u8"side-divider") };
            const luil::ui_element* const numbers { find_owner(frame, u8"detail-numbers") };
            const luil::ui_element* const evidence_frame { find_owner(frame, u8"detail-evidence-frame") };
            const luil::ui_element* const evidence { evidence_frame != nullptr ? evidence_frame : find_owner(frame, u8"detail-evidence") };
            const luil::ui_element* const actions { find_owner(frame, u8"detail-actions") };
            if (card == nullptr || divider == nullptr || numbers == nullptr || evidence == nullptr || actions == nullptr)
                return u8"missing";
            const float tolerance { 0.5f * scale };
            const auto bottom = [](const luil::ui_element* const element) { return element->bounds().y + element->bounds().height; };
            std::u8string problems {};
            if (bottom(numbers) > evidence->bounds().y + tolerance)
                problems += u8"numbers/evidence ";
            if (bottom(evidence) > actions->bounds().y + tolerance)
                problems += u8"evidence/actions ";
            if (bottom(actions) > bottom(card) + tolerance)
                problems += u8"actions/card ";
            if (bottom(card) > divider->bounds().y + tolerance)
                problems += u8"card/divider ";
            if (evidence->bounds().height < 30.0f * scale)
                problems += u8"evidence-height ";
            return problems;
        };

        for (const bool broken : { false, true })
        {
            const std::filesystem::path settings { folder.path() / (broken ? L"settings-broken.json" : L"settings.json") };
            if (broken)
                put_file(settings, "{ broken");
            cleaner_options options {};
            options.settings_path = settings.native();
            cleaner_driver driver { options };
            WSC_CHECK(open_and_wait(driver, root));
            WSC_CHECK(driver.state().rows != nullptr && driver.state().rows->size() >= 4);
            if (driver.state().rows == nullptr)
                continue;
            std::vector<std::u8string> keys {};
            for (const artifact_row& row : *driver.state().rows)
                keys.push_back(row.key);
            WSC_CHECK(std::ranges::find(keys, tree_key) != keys.end());
            for (const float scale : { 1.0f, 1.5f, 2.0f })
            {
                driver.handle(luil::app_message { metrics_intent { 960.0f * scale, 600.0f * scale, scale } });
                WSC_CHECK(settings_bar_shown(driver) == broken);
                float fewest { 1000.0f };
                for (const std::u8string& key : keys)
                {
                    driver.handle(luil::app_message { select_node_intent { key } });
                    const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                    const luil::ui_element* const table { frame->tree->find({ luil::ui_element_kind::virtual_list, u8"artifacts" }) };
                    WSC_CHECK(table != nullptr);
                    if (table == nullptr)
                        continue;
                    const float rows { table->bounds().height / (24.0f * scale) };
                    const std::u8string problems { inside_card(*frame, scale) };
                    if (rows < 6.0f || problems.empty() == false)
                        std::printf("    %s bar=%d %.1fx rows=%.2f %s\n", reinterpret_cast<const char*>(key.c_str()), broken ? 1 : 0, static_cast<double>(scale), static_cast<double>(rows), reinterpret_cast<const char*>(problems.c_str()));
                    WSC_CHECK(rows >= 6.0f);
                    WSC_CHECK(problems.empty());
                    fewest = std::min(fewest, rows);
                }
                std::printf("    bar=%d %.1fx fewest table rows: %.2f\n", broken ? 1 : 0, static_cast<double>(scale), static_cast<double>(fewest));
            }

            // 빌드 트리를 고르면 근거가 상자 안에서 흐른다. 막대 없는 실행만 본다(막대가 서면 상자가 한 줄로 더 낮다).
            if (broken)
                continue;
            driver.handle(luil::app_message { metrics_intent { 960.0f, 600.0f, 1.0f } });
            driver.handle(luil::app_message { select_node_intent { tree_key } });
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                const auto* const area { dynamic_cast<const luil::scroll_area_element*>(frame->tree->find({ luil::ui_element_kind::scroll_area, u8"detail-evidence-scroll" })) };
                WSC_CHECK(area != nullptr && area->metrics().overflowing());
                const luil::ui_element* const box { find_owner(*frame, u8"detail-evidence") };
                WSC_CHECK(box != nullptr);
                if (area == nullptr || box == nullptr)
                    continue;
                // 보조 기술: 흘리는 창 "판정 근거"(Scroll 패턴) 안에 근거 전체가 한 글로 있다(잘린 줄 없음).
                const luil::access_info pane { area->accessibility() };
                WSC_CHECK(pane.name == u8"판정 근거");
                WSC_CHECK(pane.scroll.has_value());
                const std::u8string name { box->accessibility().name };
                WSC_CHECK(has_text(name, u8"CM-01") && has_text(name, u8"CMAKE_CACHEFILE_DIR") && has_text(name, u8"CMAKE_HOME_DIRECTORY"));
                WSC_CHECK(has_text(name, u8"줄 더") == false);
                // UIA SetScrollPercent(100)이 끝까지 흘린다.
                const std::optional<std::vector<luil::input_action>> actions {
                    area->access_actions({ .command = luil::access_command::set_scroll_percent, .vertical_percent = 100.0f })
                };
                WSC_CHECK(actions.has_value());
                if (actions.has_value())
                    forward(driver, *actions);
                WSC_CHECK(driver.state().evidence_scroll > 0.0f);
                WSC_CHECK(std::abs(driver.state().evidence_scroll - area->metrics().maximum_scroll) < 0.5f);
            }
            {
                // 흘린 만큼 글이 위로 간다. 카드 높이는 그대로다.
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                const auto* const area { dynamic_cast<const luil::scroll_area_element*>(frame->tree->find({ luil::ui_element_kind::scroll_area, u8"detail-evidence-scroll" })) };
                const luil::ui_element* const box { find_owner(*frame, u8"detail-evidence") };
                WSC_CHECK(area != nullptr && box != nullptr);
                if (area != nullptr && box != nullptr)
                {
                    WSC_CHECK(area->metrics().scroll_offset > 0.0f);
                    WSC_CHECK(box->bounds().y < area->viewport().y - 1.0f);
                }
                // 휠(변화량)은 끝에서 더 가지 않고, 위로는 돌아온다.
                driver.handle(luil::app_message { evidence_scroll_intent { tree_key, 400.0f, false, area != nullptr ? area->metrics().maximum_scroll : 0.0f } });
                WSC_CHECK(area == nullptr || std::abs(driver.state().evidence_scroll - area->metrics().maximum_scroll) < 0.5f);
                driver.handle(luil::app_message { evidence_scroll_intent { tree_key, -17.0f, false, area != nullptr ? area->metrics().maximum_scroll : 0.0f } });
                WSC_CHECK(area == nullptr || std::abs(driver.state().evidence_scroll - (area->metrics().maximum_scroll - 17.0f)) < 0.5f);
            }
            // 다른 행을 고르면 흘린 자리를 버린다. 앞 카드의 늦은 메시지는 새 카드를 흘리지 않는다.
            driver.handle(luil::app_message { select_node_intent { u8".vs" } });
            WSC_CHECK(driver.state().evidence_scroll == 0.0f);
            driver.handle(luil::app_message { evidence_scroll_intent { tree_key, 30.0f, true, 100.0f } });
            WSC_CHECK(driver.state().evidence_scroll == 0.0f);
            driver.handle(luil::app_message { select_node_intent { tree_key } });
            WSC_CHECK(driver.state().evidence_scroll == 0.0f);

            // Tab: 경로 복사 → 탐색기에서 보기 → 근거 흘림 막대 → 예외로 지정… → 여기로 확대. 막대는 넘칠 때만 자리다.
            const auto walk = [&driver]()
            {
                std::vector<luil::ui_element_id> order {};
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                cleaner_policy policy {};
                luil::interaction_controller controller { &policy };
                controller.set_tree(frame->tree);
                const luil::ui_element* const copy { find_owner(*frame, u8"detail-copy") };
                if (copy == nullptr)
                    return order;
                static_cast<void>(controller.process(luil::access_focus_event { .target = copy->id() }));
                order.push_back(controller.snapshot().focused);
                for (int step { 0 }; step < 6; ++step)
                {
                    luil::key_pressed_event event {};
                    event.key = luil::key_code::tab;
                    static_cast<void>(controller.process(event));
                    order.push_back(controller.snapshot().focused);
                }
                return order;
            };
            const std::vector<luil::ui_element_id> order { walk() };
            for (const luil::ui_element_id& id : order)
                std::printf("    tab: %d %s\n", static_cast<int>(id.kind), reinterpret_cast<const char*>(id.owner.c_str()));
            WSC_CHECK(order.size() >= 5);
            if (order.size() >= 5)
            {
                WSC_CHECK(order[0].owner == u8"detail-copy");
                WSC_CHECK(order[1].owner == u8"detail-reveal");
                WSC_CHECK(order[2].kind == luil::ui_element_kind::scroll_area_bar);
                WSC_CHECK(order[3].owner == u8"detail-mark-exclusion");
            }

            // 1280×800에서는 같은 근거가 흘리지 않고 다 보인다(지금까지의 모습). 막대가 없으니 Tab 자리도 늘지 않는다.
            driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                WSC_CHECK(frame->tree->find({ luil::ui_element_kind::scroll_area, u8"detail-evidence-scroll" }) == nullptr);
                WSC_CHECK(find_owner(*frame, u8"detail-evidence") != nullptr);
            }
            driver.stop_workers();
        }
    }

    WSC_TEST("fix: 저장이 막힌 실행의 규칙·예외 관리와 설정 대화상자는 960×600, 배율 1·1.5·2에서 경고 줄과 꼬리 단추가 창 안에 든다")
    {
        const states_scratch folder { L"wsc-fix-settings-unsaved-fit" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        put_file(path, "{ broken");
        const HANDLE held { CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
        WSC_CHECK(held != INVALID_HANDLE_VALUE);
        cleaner_options options {};
        options.settings_path = path.native();
        cleaner_driver driver { options };
        WSC_CHECK(settings_save_blocked(driver.state().settings_issue));
        const auto inside = [](const luil::ui_frame& frame, const luil::ui_element_id& id, const float width, const float height)
        {
            const luil::ui_element* const element { frame.tree->find(id) };
            if (element == nullptr)
                return false;
            const luil::rect_f box { element->bounds() };
            return box.width > 0.0f && box.height > 0.0f
                && box.x >= -0.5f && box.y >= -0.5f
                && box.x + box.width <= width + 0.5f && box.y + box.height <= height + 0.5f;
        };
        for (const float scale : { 1.0f, 1.5f, 2.0f })
        {
            const float width { 960.0f * scale };
            const float height { 600.0f * scale };
            driver.handle(luil::app_message { metrics_intent { width, height, scale } });
            driver.handle(luil::app_message { open_rules_intent { rules_tab::exclusions, {} } });
            driver.handle(luil::app_message { rules_add_intent { rules_tab::exclusions } });
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                WSC_CHECK(inside(*frame, { kind_label, u8"rules-unsaved" }, width, height));
                WSC_CHECK(inside(*frame, { kind_button, u8"rules-save" }, width, height));
                WSC_CHECK(inside(*frame, { kind_button, u8"rules-cancel" }, width, height));
                // 경고 줄은 탭 줄과 겹치지 않는다.
                const luil::ui_element* const line { frame->tree->find({ kind_label, u8"rules-unsaved" }) };
                const luil::ui_element* const form { frame->tree->find({ kind_layout, u8"rules-form" }) };
                WSC_CHECK(line != nullptr && form != nullptr);
                if (line != nullptr && form != nullptr)
                    WSC_CHECK(line->bounds().y + line->bounds().height <= form->bounds().y + 0.5f);
            }
            driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
            WSC_CHECK(driver.state().modal == modal_kind::none);
            run(driver, command_ids::settings);
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                WSC_CHECK(inside(*frame, { kind_label, u8"settings-unsaved" }, width, height));
                WSC_CHECK(inside(*frame, { kind_button, u8"settings-close" }, width, height));
            }
            driver.handle(luil::app_message { close_settings_intent {} });
        }
        driver.stop_workers();
        if (held != INVALID_HANDLE_VALUE)
            CloseHandle(held);
    }

    WSC_TEST("fix: 다시 판정이 오기 전에는 휴지통으로 이동이 열리지 않아 다시 읽기·규칙 저장으로 새로 지켜진 폴더가 옛 판정으로 지워지지 않는다")
    {
        const states_scratch folder { L"wsc-fix-delete-while-judging" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        {
            saved_settings kept {};
            kept.user_rules.exclusions.push_back(user_exclusion { .id = u8"EX-1", .kind = user_match_kind::folder_name, .pattern = u8".vs" });
            WSC_CHECK(save_settings(path.native(), kept));
        }
        const std::u8string judging_text { u8"판정하는 동안에는 휴지통으로 옮길 수 없습니다" };
        // 다시 판정을 붙잡는다. 작업 스레드가 빨리 끝나면 다음 handle이 결과를 먼저 꺼내 판정 중 창을 지나쳐 버린다.
        std::atomic<bool> hold { false };
        const auto gate = [&hold](const std::stop_token stop)
        {
            while (hold.load() && stop.stop_requested() == false)
                std::this_thread::sleep_for(std::chrono::milliseconds { 1 });
        };

        // (가) 읽지 못한 실행에서 .vs를 손으로 체크해 두고, 잠금이 풀린 뒤 [다시 읽기]에 성공한다(바꾼 규칙이 없어 묻지 않는다).
        //  다시 판정은 relay를 비울 때 온다. 그 전의 "휴지통으로 이동"은 옛 판정(사용자 예외 없음)의 체크로 짓는 것이라 받지 않는다.
        {
            const HANDLE held { CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
            WSC_CHECK(held != INVALID_HANDLE_VALUE);
            cleaner_options options {};
            options.settings_path = path.native();
            options.judge_gate = gate;
            cleaner_driver driver { options };
            if (held != INVALID_HANDLE_VALUE)
                CloseHandle(held);
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreadable);
            WSC_CHECK(open_and_wait(driver, root));
            driver.handle(luil::app_message { toggle_check_intent { u8".vs" } });
            WSC_CHECK(driver.state().checked.contains(u8".vs"));
            const std::shared_ptr<const classification> before { driver.state().classes };
            hold.store(true);
            driver.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
            WSC_CHECK(driver.state().settings_issue == settings_trouble::none);
            WSC_CHECK(driver.state().classes == before);
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                const luil::ui_element* const trash { frame->tree->find({ kind_button, u8"summary-trash" }) };
                WSC_CHECK(trash != nullptr && trash->enabled() == false);
                if (trash != nullptr)
                    WSC_CHECK(trash->tooltip() == judging_text);
            }
            const command_status status { evaluate_command(driver.state(), command_ids::recycle) };
            WSC_CHECK(status.enabled == false && status.reason == judging_text);
            driver.handle(luil::app_message { request_delete_intent {} });
            WSC_CHECK(driver.state().modal == modal_kind::none && driver.state().confirm.has_value() == false);
            WSC_CHECK(has_toast(driver.state(), judging_text));
            run(driver, command_ids::recycle);
            WSC_CHECK(driver.state().modal == modal_kind::none);
            // 판정이 오면 .vs는 지켜져 체크에서 빠지고, 휴지통으로 이동이 다시 열린다. 확인 목록에 .vs는 없다.
            hold.store(false);
            WSC_CHECK(wait_classes(driver, before));
            WSC_CHECK(driver.state().checked.contains(u8".vs") == false);
            WSC_CHECK(driver.state().checked.empty() == false);
            driver.handle(luil::app_message { request_delete_intent {} });
            WSC_CHECK(driver.state().modal == modal_kind::confirm_delete && driver.state().confirm.has_value());
            if (driver.state().confirm.has_value())
            {
                for (const confirm_row& row : driver.state().confirm->targets.rows())
                    WSC_CHECK(row.path.ends_with(u8".vs") == false);
            }
            driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::cancel } });
            WSC_CHECK(driver.state().modal == modal_kind::none);
            driver.stop_workers();
        }

        // (나) 평소 실행에서 체크한 폴더를 빠른 지정으로 예외로 저장하자마자 "휴지통으로 이동"을 누른다(이미 있던 같은 창).
        {
            cleaner_options options {};
            options.settings_path = (folder.path() / L"settings-ok.json").native();
            options.judge_gate = gate;
            cleaner_driver driver { options };
            WSC_CHECK(open_and_wait(driver, root));
            const std::u8string key { u8"a\\__pycache__" };
            if (driver.state().checked.contains(key) == false)
                driver.handle(luil::app_message { toggle_check_intent { key } });
            WSC_CHECK(driver.state().checked.contains(key));
            driver.handle(luil::app_message { select_node_intent { key } });
            run(driver, command_ids::mark_exclusion);
            WSC_CHECK(driver.state().modal == modal_kind::quick_rule);
            const std::shared_ptr<const classification> before { driver.state().classes };
            hold.store(true);
            driver.handle(luil::app_message { quick_rule_close_intent { quick_rule_close::save } });
            WSC_CHECK(driver.state().modal == modal_kind::none);
            driver.handle(luil::app_message { request_delete_intent {} });
            WSC_CHECK(driver.state().modal == modal_kind::none && driver.state().confirm.has_value() == false);
            hold.store(false);
            WSC_CHECK(wait_classes(driver, before));
            WSC_CHECK(driver.state().checked.contains(key) == false);
            driver.stop_workers();
        }
    }

    namespace {
        // 붙잡을 수 있는 스캔·다시 판정이다. 원자 플래그가 켜져 있는 동안 작업 스레드가 기다린다. hold_scan·hold_judge는 멈춤을
        // 청하면 곧 돌아온다 — 스캔 중지·새 작업이 앞 작업 스레드를 join하므로 붙잡힌 채 남으면 시험이 멈춘다.
        struct held_jobs
        {
            std::atomic<bool> hold_scan { false };
            std::atomic<bool> hold_judge { false };
            // 켜 두면 다시 판정이 작업 스레드에서 예외를 던진다(판정이 오류로 끝나는 길).
            std::atomic<bool> fail_judge { false };
            // 느린 디스크·네트워크 IO에 묶인 스캔이다. 멈춤 신호를 보지 않고 풀어 줄 때까지 기다린다. 논리 스레드가 이 스레드를
            // join하면 그동안 멈추므로, 시험이 영영 멈추지 않게 상한(stubborn_limit)이 지나면 스스로 돌아온다.
            std::atomic<bool> stubborn_scan { false };
            // 스캔 갈고리가 돌아왔다. 붙잡은 스캔이 언제 끝났는지(누가 기다렸는지) 시험이 본다.
            std::atomic<bool> scan_returned { false };
            static constexpr std::chrono::seconds stubborn_limit { 3 };

            [[nodiscard]] scan_controller::scan_function scan()
            {
                return [this](const scan_options& options, scan_progress& progress, const std::stop_token stop)
                {
                    const auto limit { std::chrono::steady_clock::now() + stubborn_limit };
                    while (stubborn_scan.load() && std::chrono::steady_clock::now() < limit)
                        std::this_thread::sleep_for(std::chrono::milliseconds { 1 });
                    while (hold_scan.load() && stop.stop_requested() == false)
                        std::this_thread::sleep_for(std::chrono::milliseconds { 1 });
                    scan_result result { scan_workspace(options, progress, stop) };
                    scan_returned.store(true);
                    return result;
                };
            }

            [[nodiscard]] scan_controller::judge_gate gate()
            {
                return [this](const std::stop_token stop)
                {
                    while (hold_judge.load() && stop.stop_requested() == false)
                        std::this_thread::sleep_for(std::chrono::milliseconds { 1 });
                    if (fail_judge.load())
                        throw std::runtime_error { "judge failed" };
                };
            }
        };

        // 규칙·예외 관리에서 상대 경로 예외 하나를 더하고 저장한다(commit_rules를 탄다). 저장되면 참이다.
        [[nodiscard]] bool save_rules_exclusion(cleaner_driver& driver, const std::u8string_view key)
        {
            const std::size_t before { driver.state().settings.user_rules.exclusions.size() };
            driver.handle(luil::app_message { run_command_intent { std::u8string { command_ids::manage_rules } } });
            driver.handle(luil::app_message { rules_add_intent { rules_tab::exclusions } });
            if (driver.state().modal != modal_kind::rules || driver.state().rules.has_value() == false)
                return false;
            driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_rules_pattern, .command = luil::text::text_edit_command::select_all } } });
            driver.handle(luil::app_message { text_edit_intent { luil::text_edit_request { .target = target_rules_pattern, .command = luil::text::text_edit_command::insert, .text = std::u8string { key } } } });
            driver.handle(luil::app_message { rules_close_intent { rules_close::save } });
            return driver.state().modal == modal_kind::none
                && driver.state().settings.user_rules.exclusions.size() == before + 1
                && driver.state().settings.user_rules.exclusions.back().pattern == key
                ;
        }

        // 휴지통으로 이동을 청해 확인 창이 섰는지 본다. 섰으면 그 목록에 key가 있는지 적고 바로 취소한다(실제로 옮기지 않는다).
        struct delete_probe
        {
            bool opened { false };
            bool listed { false };
        };

        [[nodiscard]] delete_probe probe_delete(cleaner_driver& driver, const std::u8string_view key)
        {
            delete_probe probe {};
            driver.handle(luil::app_message { request_delete_intent {} });
            probe.opened = driver.state().modal == modal_kind::confirm_delete && driver.state().confirm.has_value();
            if (driver.state().confirm.has_value())
            {
                for (const confirm_row& row : driver.state().confirm->targets.rows())
                    probe.listed = probe.listed || row.path.ends_with(key);
            }
            if (driver.state().modal == modal_kind::confirm_delete)
                driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::cancel } });
            return probe;
        }
    }

    WSC_TEST("fix: 다시 스캔 중에 예외로 지정하고 스캔을 멈추면 다시 판정이 오기 전까지 휴지통으로 이동을 받지 않고, 그 폴더는 확인 목록에 들지 않는다")
    {
        const states_scratch folder { L"wsc-fix-cancel-stale-judgment" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        const std::u8string key { u8"a\\__pycache__" };
        const std::u8string other { u8"b\\__pycache__" };
        held_jobs jobs {};
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        options.scan = jobs.scan();
        options.judge_gate = jobs.gate();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root));
        // 처음 체크된 후보다. 손으로 체크하지 않는다 — 판정의 처음 체크가 남는 이야기다.
        WSC_CHECK(driver.state().checked.contains(key));
        WSC_CHECK(driver.state().checked.contains(other));
        const std::shared_ptr<const classification> before { driver.state().classes };

        // F5를 붙잡은 채 규칙·예외 관리에서 그 폴더를 예외로 저장한다. 스캔 중이라 다시 판정은 스캔 끝으로 미뤄진다.
        jobs.hold_scan.store(true);
        run(driver, command_ids::rescan);
        WSC_CHECK(driver.state().stage == app_stage::scanning);
        WSC_CHECK(save_rules_exclusion(driver, key));
        WSC_CHECK(driver.state().stage == app_stage::scanning);

        // 스캔을 멈추면 앞 결과로 돌아간다. 그 판정은 방금 저장한 예외를 모른다.
        jobs.hold_judge.store(true);
        run(driver, command_ids::stop_scan);
        jobs.hold_scan.store(false);
        WSC_CHECK(driver.state().stage == app_stage::main);
        // (가) 새 판정이 오기 전에는 받지 않는다.
        {
            const delete_probe probe { probe_delete(driver, key) };
            std::printf("    after stop: confirm=%d listed=%d\n", probe.opened ? 1 : 0, probe.listed ? 1 : 0);
            WSC_CHECK(probe.opened == false);
            WSC_CHECK(probe.listed == false);
        }
        run(driver, command_ids::recycle);
        WSC_CHECK(driver.state().modal == modal_kind::none);
        if (driver.state().modal == modal_kind::confirm_delete)
            driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::cancel } });
        // (나) 판정이 오면 그 폴더는 지켜져 체크에서 빠진다.
        jobs.hold_judge.store(false);
        WSC_CHECK(wait_classes(driver, before));
        WSC_CHECK(driver.state().checked.contains(key) == false);
        WSC_CHECK(driver.state().checked.contains(other));
        // (다) 다른 체크된 행으로는 확인 창이 다시 선다(영영 막히지 않는다). 그 목록에 지킨 폴더는 없다.
        {
            const delete_probe probe { probe_delete(driver, key) };
            WSC_CHECK(probe.opened);
            WSC_CHECK(probe.listed == false);
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 예외 저장의 다시 판정이 도는 중에 다시 스캔을 시작했다가 멈춰도 옛 판정으로 휴지통으로 이동을 받지 않는다")
    {
        const states_scratch folder { L"wsc-fix-cancel-over-reclassify" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        const std::u8string key { u8"a\\__pycache__" };
        const std::u8string other { u8"b\\__pycache__" };
        held_jobs jobs {};
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        options.scan = jobs.scan();
        options.judge_gate = jobs.gate();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root));
        WSC_CHECK(driver.state().checked.contains(key));
        const std::shared_ptr<const classification> before { driver.state().classes };

        // 메인에서 예외를 저장한다. 다시 판정을 붙잡아 진행 중으로 둔다.
        jobs.hold_judge.store(true);
        WSC_CHECK(save_rules_exclusion(driver, key));
        WSC_CHECK(driver.state().stage == app_stage::main && driver.state().classes == before);
        // 그 사이 F5를 누른다. 새 스캔은 새 옵션으로 시작하지만 붙잡힌 채 멈춘다 — 화면의 판정은 예외 전의 것 그대로다.
        jobs.hold_scan.store(true);
        run(driver, command_ids::rescan);
        WSC_CHECK(driver.state().stage == app_stage::scanning);
        run(driver, command_ids::stop_scan);
        jobs.hold_scan.store(false);
        WSC_CHECK(driver.state().stage == app_stage::main);
        WSC_CHECK(driver.state().classes == before);
        {
            const delete_probe probe { probe_delete(driver, key) };
            std::printf("    after stop over reclassify: confirm=%d listed=%d\n", probe.opened ? 1 : 0, probe.listed ? 1 : 0);
            WSC_CHECK(probe.opened == false);
            WSC_CHECK(probe.listed == false);
        }
        jobs.hold_judge.store(false);
        WSC_CHECK(wait_classes(driver, before));
        WSC_CHECK(driver.state().checked.contains(key) == false);
        WSC_CHECK(driver.state().checked.contains(other));
        {
            const delete_probe probe { probe_delete(driver, key) };
            WSC_CHECK(probe.opened);
            WSC_CHECK(probe.listed == false);
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 예외 저장의 다시 판정이 오류로 끝나면 휴지통으로 이동을 받지 않고 다시 스캔(F5)을 가리키며, 다시 스캔하면 열린다")
    {
        const states_scratch folder { L"wsc-fix-failed-reclassify" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        const std::u8string key { u8"a\\__pycache__" };
        const std::u8string other { u8"b\\__pycache__" };
        const std::u8string stale_text { u8"판정이 지금 규칙보다 낡았습니다 — 다시 스캔(F5)하세요" };
        held_jobs jobs {};
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        options.judge_gate = jobs.gate();
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, root));
        WSC_CHECK(driver.state().checked.contains(key));
        const std::shared_ptr<const classification> before { driver.state().classes };

        jobs.fail_judge.store(true);
        WSC_CHECK(save_rules_exclusion(driver, key));
        WSC_CHECK(settle(driver, [](const app_state& state) { return notice_of(state, u8"scan-failed") != nullptr; }));
        jobs.fail_judge.store(false);
        WSC_CHECK(driver.state().stage == app_stage::main && driver.state().classes == before);
        // 도는 작업이 없는데 판정은 예외 전의 것이다. 단추·명령·알림이 "판정하는 동안"이 아니라 낡은 판정과 출구를 말한다.
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const trash { frame->tree->find({ kind_button, u8"summary-trash" }) };
            WSC_CHECK(trash != nullptr && trash->enabled() == false);
            if (trash != nullptr)
                WSC_CHECK(trash->tooltip() == stale_text);
        }
        const command_status status { evaluate_command(driver.state(), command_ids::recycle) };
        WSC_CHECK(status.enabled == false && status.reason == stale_text);
        {
            const delete_probe probe { probe_delete(driver, key) };
            std::printf("    after failed reclassify: confirm=%d listed=%d\n", probe.opened ? 1 : 0, probe.listed ? 1 : 0);
            WSC_CHECK(probe.opened == false);
            WSC_CHECK(probe.listed == false);
        }
        WSC_CHECK(has_toast(driver.state(), stale_text));

        // 출구: 실패 막대의 [다시 시도](다시 스캔과 같다)로 새 옵션의 판정을 받으면 다시 열린다.
        driver.handle(luil::app_message { notice_action_intent { std::u8string { u8"scan-failed" } } });
        WSC_CHECK(driver.state().stage == app_stage::scanning);
        WSC_CHECK(wait_classes(driver, before));
        WSC_CHECK(notice_of(driver.state(), u8"scan-failed") == nullptr);
        WSC_CHECK(driver.state().checked.contains(key) == false);
        WSC_CHECK(driver.state().checked.contains(other));
        {
            const delete_probe probe { probe_delete(driver, key) };
            WSC_CHECK(probe.opened);
            WSC_CHECK(probe.listed == false);
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 다시 스캔 중에 예외로 지정하고 스캔을 멈추면 멈춘 스캔을 기다리지 않고 돌아오고, 그 스캔이 끝나는 대로 다시 판정한다")
    {
        const states_scratch folder { L"wsc-fix-cancel-no-wait" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        const std::u8string key { u8"a\\__pycache__" };
        const std::u8string other { u8"b\\__pycache__" };
        held_jobs jobs {};
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        options.scan = jobs.scan();
        options.judge_gate = jobs.gate();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root));
        WSC_CHECK(driver.state().checked.contains(key));
        WSC_CHECK(driver.state().checked.contains(other));
        const std::shared_ptr<const classification> before { driver.state().classes };

        // F5가 느린 IO에 묶여 멈춤 신호에도 돌아오지 않는다. 그 사이 그 폴더를 예외로 저장한다 — 다시 판정은 스캔 끝으로 미뤄진다.
        jobs.scan_returned.store(false);
        jobs.stubborn_scan.store(true);
        run(driver, command_ids::rescan);
        WSC_CHECK(driver.state().stage == app_stage::scanning);
        WSC_CHECK(save_rules_exclusion(driver, key));
        WSC_CHECK(driver.state().stage == app_stage::scanning);

        // (가) 스캔을 멈추면 묶인 스캔 스레드를 기다리지 않고 바로 앞 결과로 돌아온다. 중지는 느린 스캔에서 빠져나오는 길이다.
        // 다시 판정도 붙잡아 둔다 — 멈춘 스캔을 기다린 뒤 시작한 다시 판정이 (나)보다 먼저 와 실패 까닭을 흐리지 않게 한다.
        jobs.hold_judge.store(true);
        run(driver, command_ids::stop_scan);
        const bool returned_during_stop { jobs.scan_returned.load() };
        std::printf("    stop returned: scan_returned=%d\n", returned_during_stop ? 1 : 0);
        WSC_CHECK(returned_during_stop == false);
        WSC_CHECK(driver.state().stage == app_stage::main);
        WSC_CHECK(driver.state().classes == before);
        // (나) 멈춘 스캔이 끝나 다시 판정이 오기 전에는 받지 않는다. 기다리면 풀리므로 F5가 아니라 "판정하는 동안"을 말한다.
        {
            const command_status status { evaluate_command(driver.state(), command_ids::recycle) };
            WSC_CHECK(status.enabled == false && status.reason == judging_delete_text());
        }
        {
            const delete_probe probe { probe_delete(driver, key) };
            std::printf("    before late judgment: confirm=%d listed=%d\n", probe.opened ? 1 : 0, probe.listed ? 1 : 0);
            WSC_CHECK(probe.opened == false);
            WSC_CHECK(probe.listed == false);
        }
        run(driver, command_ids::recycle);
        WSC_CHECK(driver.state().modal == modal_kind::none);
        if (driver.state().modal == modal_kind::confirm_delete)
            driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::cancel } });

        // (다) 스캔을 풀어 주면 그 끝 결과를 받는 대로 다시 판정한다. 그 폴더는 지켜져 체크에서 빠지고, 다른 체크된 행으로는
        // 확인 창이 다시 선다(영영 막히지 않는다).
        jobs.stubborn_scan.store(false);
        jobs.hold_judge.store(false);
        WSC_CHECK(wait_classes(driver, before));
        WSC_CHECK(driver.state().checked.contains(key) == false);
        WSC_CHECK(driver.state().checked.contains(other));
        {
            const delete_probe probe { probe_delete(driver, key) };
            WSC_CHECK(probe.opened);
            WSC_CHECK(probe.listed == false);
        }
        driver.stop_workers();
    }

    namespace {
        // CMake 빌드 트리다. 근거가 캐시의 경로 줄들로 길어 960×600에서 상세 카드가 높이 상한에 닿는다.
        void make_build_tree(const std::filesystem::path& root)
        {
            const std::filesystem::path build { root / L"build" / L"vs2026" };
            const auto slashed = [](const std::filesystem::path& path)
            {
                return std::string { reinterpret_cast<const char*>(path.generic_u8string().c_str()) };
            };
            put_file(build / L"CMakeCache.txt"
                , "# This is the CMakeCache file.\r\nCMAKE_CACHEFILE_DIR:INTERNAL=" + slashed(build)
                    + "\r\nCMAKE_GENERATOR:INTERNAL=Visual Studio 18 2026\r\nCMAKE_HOME_DIRECTORY:INTERNAL=" + slashed(root) + "\r\n"
            );
            put_file(build / L"CMakeFiles" / L"cmake.check_cache", "x");
            put_file(build / L"Debug" / L"app.exe", std::string(16000, 'e'));
        }

        // 표의 가로 흘림 막대다(luil 표가 owner 뒤에 "scroll-x"를 붙인다).
        [[nodiscard]] const luil::ui_element* table_horizontal_bar(const luil::ui_element& element)
        {
            if (element.id().kind == luil::ui_element_kind::scroll_area_bar && element.id().owner.starts_with(u8"artifacts") && element.id().owner.ends_with(u8"scroll-x"))
                return &element;
            for (const std::unique_ptr<luil::ui_element>& child : element.children())
            {
                if (const luil::ui_element* const found { table_horizontal_bar(*child) }; found != nullptr)
                    return found;
            }
            return nullptr;
        }
    }

    WSC_TEST("fix: 960×600에서 표에 가로 막대가 서도(넓은 사이드바·좁은 패널) 후보를 고른 표가 6행 넘게 보인다(배율 1·1.5·2)")
    {
        const states_scratch folder { L"wsc-fix-table-hbar" };
        const std::filesystem::path many { folder.path() / L"many" };
        make_workspace(many / L"ws-a");
        make_build_tree(many / L"ws-a");
        make_workspace(many / L"ws-b");
        const std::filesystem::path single { folder.path() / L"one" };
        make_workspace(single);
        make_build_tree(single);

        struct route
        {
            const char* name {};
            std::filesystem::path root {};
            open_mode mode { open_mode::workspace };
            float sidebar_width { 248.0f };
            float panel_width { 420.0f };
            bool broken { false };
            float minimum_rows { 6.0f };
        };
        // 설정 경고 막대까지 서면 상세 카드가 가장 작은 꼴(근거 한 줄)이어도 5.38행이다. 카드를 더 줄일 자리가 없어 남은 문제로
        // 두고(s3o fix_g), 그 값이 더 내려가지 않는지만 지킨다.
        const std::vector<route> routes {
            { "folder, sidebar 360", many, open_mode::folder_of_workspaces, 360.0f, 420.0f, false, 6.0f }
            , { "workspace, panel 320", single, open_mode::workspace, 248.0f, 320.0f, false, 6.0f }
            , { "workspace, panel 320, settings bar", single, open_mode::workspace, 248.0f, 320.0f, true, 5.35f }
        };
        for (const route& item : routes)
        {
            const std::filesystem::path settings { folder.path() / (item.broken ? L"broken.json" : L"settings.json") };
            if (item.broken)
            {
                put_file(settings, "{ broken");
            }
            else
            {
                saved_settings saved {};
                saved.sidebar_width = item.sidebar_width;
                saved.panel_width = item.panel_width;
                WSC_CHECK(save_settings(settings.native(), saved));
            }
            cleaner_options options {};
            options.settings_path = settings.native();
            cleaner_driver driver { options };
            if (item.broken)
            {
                driver.handle(luil::app_message { panel_resize_intent { item.panel_width - driver.state().settings.panel_width } });
                driver.handle(luil::app_message { panel_resize_finished_intent {} });
            }
            WSC_CHECK(open_and_wait(driver, item.root, item.mode));
            WSC_CHECK(driver.state().rows != nullptr);
            if (driver.state().rows == nullptr)
            {
                driver.stop_workers();
                continue;
            }
            std::vector<std::u8string> keys {};
            for (const artifact_row& row : *driver.state().rows)
                keys.push_back(row.key);
            for (const float scale : { 1.0f, 1.5f, 2.0f })
            {
                driver.handle(luil::app_message { metrics_intent { 960.0f * scale, 600.0f * scale, scale } });
                float fewest { 1000.0f };
                bool bar_seen { true };
                for (const std::u8string& key : keys)
                {
                    driver.handle(luil::app_message { select_node_intent { key } });
                    const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                    const luil::ui_element* const table { frame->tree->find({ luil::ui_element_kind::virtual_list, u8"artifacts" }) };
                    WSC_CHECK(table != nullptr);
                    if (table == nullptr)
                        continue;
                    const luil::ui_element* const bar { table_horizontal_bar(*frame->tree->root()) };
                    bar_seen = bar_seen && bar != nullptr && bar->visible();
                    fewest = std::min(fewest, table->bounds().height / (24.0f * scale));
                }
                std::printf("    %s %.1fx: horizontal bar=%d fewest table rows %.2f\n", item.name, static_cast<double>(scale), bar_seen ? 1 : 0, static_cast<double>(fewest));
                // 이 꼴이 가로 막대를 세우는지부터 본다(아니면 이 시험이 길을 타지 않는다).
                WSC_CHECK(bar_seen);
                WSC_CHECK(fewest >= item.minimum_rows);
            }
            driver.stop_workers();
        }
    }

    WSC_TEST("fix: 다시 읽기는 이번 실행에서 바꾼 테마·패널 폭을 지키고, 바꾸지 않은 설정과 최근 목록은 파일 값을 받는다")
    {
        const states_scratch folder { L"wsc-fix-reload-merge" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        const std::u8string kept_recent { to_utf8((folder.path() / L"kept-recent").native()) };
        {
            saved_settings kept {};
            kept.theme = theme_choice::dark;
            kept.accent_id = u8"indigo";
            kept.sort_column = u8"name";
            kept.sort_descending = false;
            kept.sidebar_width = 300.0f;
            // 표 열과 창 자리도 파일에만 있다. 이번 실행이 스스로 정규화해 "바꾼 것"으로 보면 파일 값을 덮는다.
            kept.table_columns.push_back(saved_table_column { .key = u8"cost", .width = 0.0f, .hidden = true });
            kept.table_columns.push_back(saved_table_column { .key = u8"name", .width = 260.0f, .hidden = false });
            kept.window = saved_window_placement { .valid = true, .x = 40, .y = 50, .width = 1100, .height = 700, .maximized = false };
            kept.recents.push_back(recent_workspace { .path = kept_recent, .last_opened = 1, .pinned = true });
            kept.user_rules.exclusions.push_back(user_exclusion { .id = u8"EX-1", .kind = user_match_kind::folder_name, .pattern = u8".vs" });
            WSC_CHECK(save_settings(path.native(), kept));
        }
        const HANDLE held { CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
        WSC_CHECK(held != INVALID_HANDLE_VALUE);
        cleaner_options options {};
        options.settings_path = path.native();
        cleaner_driver driver { options };
        if (held != INVALID_HANDLE_VALUE)
            CloseHandle(held);
        WSC_CHECK(driver.state().settings_issue == settings_trouble::unreadable);
        WSC_CHECK(open_and_wait(driver, root));
        // 이번 실행에서 테마와 패널 폭만 바꾼다(규칙은 그대로라 묻지 않는다).
        run(driver, command_ids::theme_light);
        WSC_CHECK(driver.state().settings.theme == theme_choice::light);
        const float started_panel { driver.state().settings.panel_width };
        driver.handle(luil::app_message { panel_resize_intent { -40.0f } });
        driver.handle(luil::app_message { panel_resize_finished_intent {} });
        const float changed_panel { driver.state().settings.panel_width };
        WSC_CHECK(changed_panel < started_panel);

        // 화면을 한 번 지어 frame이 설정을 건드리지 않는지도 본다.
        static_cast<void>(driver.make_frame());
        const std::shared_ptr<const classification> before { driver.state().classes };
        driver.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
        WSC_CHECK(driver.state().modal == modal_kind::none);
        WSC_CHECK(driver.state().settings_issue == settings_trouble::none);
        WSC_CHECK(wait_classes(driver, before));
        const saved_settings& now { driver.state().settings };
        WSC_CHECK(now.table_columns.size() == 2 && now.table_columns[0].key == u8"cost" && now.table_columns[0].hidden);
        WSC_CHECK(now.table_columns.size() == 2 && now.table_columns[1].width == 260.0f);
        WSC_CHECK(now.window.valid && now.window.x == 40 && now.window.width == 1100);
        // 바꾼 것은 이번 실행 값이다.
        WSC_CHECK(now.theme == theme_choice::light);
        WSC_CHECK(driver.make_frame()->appearance.accent_id == u8"indigo");
        WSC_CHECK(now.panel_width == changed_panel);
        // 바꾸지 않은 것과 규칙·최근 목록은 파일 값이다.
        WSC_CHECK(now.sort_column == u8"name" && now.sort_descending == false);
        WSC_CHECK(now.sidebar_width == 300.0f);
        WSC_CHECK(now.user_rules.exclusions.size() == 1);
        WSC_CHECK(find_recent(now, kept_recent) != nullptr && find_recent(now, kept_recent)->pinned);
        WSC_CHECK(find_recent(now, to_utf8(root.native())) != nullptr);
        driver.stop_workers();
        // 저장한 파일도 같다.
        const settings_load_result after { load_settings(path.native()) };
        WSC_CHECK(after.ok);
        WSC_CHECK(after.settings.theme == theme_choice::light);
        WSC_CHECK(after.settings.accent_id == u8"indigo");
        WSC_CHECK(after.settings.sort_column == u8"name");
        WSC_CHECK(find_recent(after.settings, kept_recent) != nullptr);
        WSC_CHECK(after.settings.user_rules.exclusions.size() == 1);
    }

    WSC_TEST("fix: 물음 없이 [다시 읽기]에 성공해 막대가 걷히면 초점이 크기 지도로 간다(시작 화면이면 설정 단추)")
    {
        const states_scratch folder { L"wsc-fix-reload-focus" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        WSC_CHECK(save_settings(path.native(), saved_settings {}));
        for (const bool opened : { true, false })
        {
            const HANDLE held { CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
            WSC_CHECK(held != INVALID_HANDLE_VALUE);
            cleaner_options options {};
            options.settings_path = path.native();
            cleaner_driver driver { options };
            if (held != INVALID_HANDLE_VALUE)
                CloseHandle(held);
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreadable);
            if (opened)
                WSC_CHECK(open_and_wait(driver, root));
            const std::uint64_t focus_before { driver.state().focus_revision };
            driver.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
            WSC_CHECK(driver.state().modal == modal_kind::none && driver.state().settings_issue == settings_trouble::none);
            WSC_CHECK(driver.state().focus_revision > focus_before);
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame->focus.has_value());
            if (frame->focus.has_value())
            {
                const luil::ui_element_id expected { opened ? luil::ui_element_id { kind_treemap, u8"treemap" } : luil::ui_element_id { kind_button, u8"tool-settings" } };
                WSC_CHECK(frame->focus->target == expected);
                WSC_CHECK(frame->tree->find(frame->focus->target) != nullptr);
            }
            driver.stop_workers();
        }
    }

    WSC_TEST("fix: 사용자 규칙 없이 시작한 실행의 확인 창은 까닭 줄을 \"목록을 확인했습니다\" 바로 위에 둔다(의심 행 있고 없고)")
    {
        const states_scratch folder { L"wsc-fix-confirm-reason" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        put_file(path, "{ broken");
        cleaner_options options {};
        options.settings_path = path.native();
        cleaner_driver driver { options };
        WSC_CHECK(driver.state().settings_issue == settings_trouble::damaged_moved);
        WSC_CHECK(open_and_wait(driver, root));
        driver.handle(luil::app_message { toggle_check_intent { u8".vs" } });
        const auto bottom = [](const luil::ui_element* const element) { return element->bounds().y + element->bounds().height; };
        for (const bool with_suspect : { false, true })
        {
            if (with_suspect)
            {
                const artifact_row* const suspect { suspect_row(driver.state()) };
                WSC_CHECK(suspect != nullptr);
                if (suspect != nullptr)
                    driver.handle(luil::app_message { toggle_check_intent { suspect->key } });
            }
            driver.handle(luil::app_message { request_delete_intent {} });
            WSC_CHECK(driver.state().modal == modal_kind::confirm_delete && driver.state().confirm.has_value());
            if (driver.state().confirm.has_value())
                WSC_CHECK(driver.state().confirm->suspects.rows().empty() != with_suspect);
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                const luil::ui_element* const reason { find_owner(*frame, u8"confirm-warning-0") };
                const luil::ui_element* const acknowledge { find_owner(*frame, u8"confirm-acknowledge") };
                const luil::ui_element* const summary { find_owner(*frame, u8"confirm-summary") };
                WSC_CHECK(reason != nullptr && acknowledge != nullptr && summary != nullptr);
                if (reason != nullptr && acknowledge != nullptr && summary != nullptr)
                {
                    // 까닭 → 확인 체크 → 요약·항목 표 차례다. 까닭과 체크 사이에 다른 것이 없다.
                    WSC_CHECK(bottom(reason) <= acknowledge->bounds().y + 0.5f);
                    WSC_CHECK(acknowledge->bounds().y - bottom(reason) <= 16.0f);
                    WSC_CHECK(bottom(acknowledge) <= summary->bounds().y + 0.5f);
                }
            }
            driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::cancel } });
            WSC_CHECK(driver.state().modal == modal_kind::none);
        }
        driver.stop_workers();
    }

    WSC_TEST("fix: 사용자 규칙 없이 시작한 실행에서 설정의 기본 체크를 바꿔 다시 판정해도 처음 체크는 꺼진 채다")
    {
        const states_scratch folder { L"wsc-fix-trouble-switch" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        put_file(path, "{ broken");
        cleaner_options options {};
        options.settings_path = path.native();
        cleaner_driver driver { options };
        WSC_CHECK(driver.state().settings_issue == settings_trouble::damaged_moved);
        WSC_CHECK(open_and_wait(driver, root));
        WSC_CHECK(driver.state().checked.empty());
        run(driver, command_ids::settings);
        WSC_CHECK(driver.state().modal == modal_kind::settings);
        for (const settings_switch which : { settings_switch::check_medium_by_default, settings_switch::check_redownload_by_default })
        {
            const std::shared_ptr<const classification> before { driver.state().classes };
            driver.handle(luil::app_message { settings_switch_intent { which, true } });
            WSC_CHECK(wait_classes(driver, before));
            WSC_CHECK(driver.state().checked.empty());
        }
        driver.handle(luil::app_message { close_settings_intent {} });
        run(driver, command_ids::reset_checks);
        WSC_CHECK(driver.state().checked.empty());
        driver.stop_workers();
    }

    WSC_TEST("fix: 크기 지도의 판정 없는 칸·보호 안쪽 칸을 Ctrl+누르기로 체크해도 아무것도 체크되지 않는다")
    {
        const states_scratch folder { L"wsc-fix-tile-check-inert" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        put_file(root / L".git" / L"objects" / L"ab" / L"cdef", std::string(3000, 'g'));
        put_file(root / L".git" / L"HEAD", "ref: refs/heads/main");
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        cleaner_driver driver { options };
        WSC_CHECK(open_and_wait(driver, root));
        const artifact_row* const git { row_of(driver.state(), u8".git") };
        WSC_CHECK(git != nullptr && git->checkable == false);
        const std::set<std::u8string> before { driver.state().checked };
        for (const std::u8string_view key : { std::u8string_view { u8"src" }, std::u8string_view { u8"src\\main.cpp" }, std::u8string_view { u8".git" }, std::u8string_view { u8".git\\objects" }, std::u8string_view { u8"" } })
        {
            driver.handle(luil::app_message { tile_check_intent { std::u8string { key } } });
            WSC_CHECK(driver.state().checked == before);
        }
        WSC_CHECK(driver.state().checked.contains(u8".git") == false);
        driver.stop_workers();
    }

    WSC_TEST("fix: 저장이 막힌 실행의 도움말 정보 탭 설정 파일 줄은 이번 실행은 저장하지 않는다고 말한다")
    {
        const states_scratch folder { L"wsc-fix-help-unsaved" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        WSC_CHECK(save_settings(path.native(), saved_settings {}));
        for (const bool locked : { true, false })
        {
            const HANDLE held { locked ? CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) : INVALID_HANDLE_VALUE };
            WSC_CHECK(locked == false || held != INVALID_HANDLE_VALUE);
            cleaner_options options {};
            options.settings_path = path.native();
            cleaner_driver driver { options };
            if (held != INVALID_HANDLE_VALUE)
                CloseHandle(held);
            WSC_CHECK(settings_save_blocked(driver.state().settings_issue) == locked);
            run(driver, command_ids::about);
            WSC_CHECK(driver.state().modal == modal_kind::help);
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const label { find_owner(*frame, u8"help-about-file-label") };
            WSC_CHECK(label != nullptr);
            if (label != nullptr)
                WSC_CHECK(has_text(label->accessibility().name, u8"이번 실행은 저장하지 않습니다") == locked);
            driver.stop_workers();
        }
    }

    namespace {
        // 시안 SettingsCarry·SettingsCarryClose의 글이다. 코드의 상수와 따로 적어 글이 바뀌면 시험이 안다.
        constexpr std::u8string_view carry_close_tooltip { u8"경고 닫기 — 처음 체크를 다시 켤지 묻습니다" };
        constexpr std::u8string_view carry_closed_toast { u8"경고를 닫고 처음 체크를 되살렸습니다" };
        constexpr std::u8string_view carry_reloaded_toast { u8"규칙·예외를 다시 읽었습니다 — 처음 체크는 아직 꺼 둡니다" };
        constexpr std::u8string_view carry_close_failed_toast { u8"설정을 저장하지 못해 경고를 닫지 못했습니다" };
        constexpr std::u8string_view carry_delete_reason { u8"깨져서 옮긴 설정의 사용자 규칙·예외가 빠져 있을 수 있는 실행입니다 — 예외로 지키던 폴더가 목록에 없는지 확인하세요" };

        // T2(이름을 앎)·T2′(이름 모름)다.
        [[nodiscard]] std::u8string carry_bar_text(const std::u8string_view name)
        {
            const std::u8string shown { name.empty() ? std::u8string { u8"설정 폴더의 .bad 파일" } : std::u8string { name } };
            return u8"깨져서 옮긴 설정의 사용자 규칙·예외가 빠져 있을 수 있습니다(원본은 " + shown + u8"). 경고를 닫을 때까지 처음 체크를 꺼 둡니다.";
        }

        // T4(이름을 앎)·T4′(이름 모름)다.
        [[nodiscard]] std::u8string carry_close_body(const std::u8string_view name)
        {
            const std::u8string shown { name.empty() ? std::u8string { u8"설정 폴더의 .bad 파일" } : std::u8string { name } };
            return u8"닫으면 처음 체크가 바로 켜지고 다음 실행부터 이 경고가 나오지 않습니다. " + shown
                + u8"에만 남은 예외로 지키던 폴더도 체크될 수 있으니, 필요한 예외는 닫기 전에 규칙·예외 관리에 다시 넣으세요.";
        }

        [[nodiscard]] luil::ui_element_id settings_close_id()
        {
            return { luil::ui_element_kind::info_bar_close, u8"notice-" + std::u8string { settings_notice_key } };
        }

        [[nodiscard]] std::optional<std::u8string> disk_mark(const std::filesystem::path& path)
        {
            const settings_load_result loaded { load_settings(path.native()) };
            return loaded.found && loaded.ok ? loaded.settings.unreviewed_bad_file : std::nullopt;
        }

        // 막대의 X를 누르고 확인 창에 답한다. 확인 창이 떴으면 참이다.
        [[nodiscard]] bool answer_warning_close(cleaner_driver& driver, const bool accept)
        {
            driver.handle(luil::app_message { request_settings_warning_close_intent {} });
            if (driver.state().modal != modal_kind::settings_warning_close)
                return false;
            driver.handle(luil::app_message { settings_warning_close_answer_intent { accept } });
            return true;
        }

        [[nodiscard]] const app_toast* last_toast(const app_state& state)
        {
            return state.toasts.empty() ? nullptr : &state.toasts.back();
        }
    }

    WSC_TEST("fix: 깨진 설정을 옮긴 뒤에는 경고를 닫기 전까지 어느 다음 실행도 처음 체크를 켜지 않는다(실행 1~4)")
    {
        const states_scratch folder { L"wsc-fix-settings-carry" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        const std::filesystem::path bad { folder.path() / L"settings.json.bad" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        put_file(path, "{ broken");
        // 깨끗한 설정이면 처음 체크되는 후보다.
        const std::u8string key { u8"a\\__pycache__" };
        cleaner_options options {};
        options.settings_path = path.native();
        std::vector<std::u8string> revealed {};
        options.shell.reveal = [&revealed](const std::u8string& target) { revealed.push_back(target); return true; };
        options.shell.open_folder = [&revealed](const std::u8string& target) { revealed.push_back(target); return true; };

        // 실행 1: 깨진 파일을 옮기고 아무것도 하지 않고 끝난다. 표시는 그 자리에서 이미 디스크에 있다.
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::damaged_moved);
            WSC_CHECK(driver.state().toasts.empty());
            driver.stop_workers();
        }
        WSC_CHECK(std::filesystem::exists(bad));
        WSC_CHECK(disk_mark(path) == std::optional<std::u8string> { u8"settings.json.bad" });

        // 실행 2: unreviewed다. 막대 T2 + X(T3), 처음 체크 꺼짐, 삭제 확인 T8 + "목록을 확인했습니다". 평범한 저장·규칙 저장이 표시를 지키고 끝난다.
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
            WSC_CHECK(driver.state().settings_bad_name == u8"settings.json.bad");
            WSC_CHECK(driver.state().toasts.empty());
            const std::optional<workspace_notice> notice { settings_trouble_notice(driver.state()) };
            WSC_CHECK(notice.has_value());
            if (notice.has_value())
            {
                WSC_CHECK(notice->message == carry_bar_text(u8"settings.json.bad"));
                WSC_CHECK(notice->closable && notice->close_confirms);
                WSC_CHECK(notice->close_tooltip == carry_close_tooltip);
                WSC_CHECK(notice->action == notice_action::open_settings_folder);
            }
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                const luil::ui_element* const close { frame->tree->find(settings_close_id()) };
                WSC_CHECK(close != nullptr);
                if (close != nullptr)
                {
                    WSC_CHECK(close->enabled());
                    WSC_CHECK(close->tooltip() == carry_close_tooltip);
                    WSC_CHECK(close->access_name() == carry_close_tooltip);
                }
            }
            WSC_CHECK(open_and_wait(driver, root));
            WSC_CHECK(driver.state().checked.empty());
            {
                const artifact_row* const row { row_of(driver.state(), key) };
                WSC_CHECK(row != nullptr && row->checkable);
            }
            WSC_CHECK(settings_bar_shown(driver));

            run(driver, command_ids::check_all);
            driver.handle(luil::app_message { request_delete_intent {} });
            WSC_CHECK(driver.state().modal == modal_kind::confirm_delete && driver.state().confirm.has_value());
            if (driver.state().confirm.has_value())
            {
                const delete_confirm_view& confirm { *driver.state().confirm };
                WSC_CHECK(confirm.warnings.empty() == false && confirm.warnings.front() == carry_delete_reason);
                WSC_CHECK(confirm.settings_missing && confirm.can_confirm() == false);
            }
            driver.handle(luil::app_message { confirm_delete_intent { driver.state(), confirm_action::cancel } });
            run(driver, command_ids::uncheck_all);

            // [설정 폴더 열기]는 옮긴 .bad를 고른다.
            driver.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
            WSC_CHECK(revealed.empty() == false && revealed.back() == to_utf8(bad.native()));

            // 평범한 저장(테마)과 규칙 저장(빠른 지정 예외)이 표시를 버리지 않는다.
            run(driver, command_ids::theme_dark);
            WSC_CHECK(disk_mark(path) == std::optional<std::u8string> { u8"settings.json.bad" });
            save_quick_exclusion(driver, u8"b\\__pycache__");
            WSC_CHECK(load_settings(path.native()).settings.user_rules.exclusions.size() == 1);
            WSC_CHECK(disk_mark(path) == std::optional<std::u8string> { u8"settings.json.bad" });
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
            driver.stop_workers();
        }

        // 실행 3: 여전히 unreviewed다. X → 확인 창 → 취소(단추·Esc)는 아무것도 바꾸지 않고, [경고 닫기]가 처음 체크를 켠다.
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
            WSC_CHECK(driver.state().settings.theme == theme_choice::dark);
            WSC_CHECK(open_and_wait(driver, root));
            WSC_CHECK(driver.state().checked.empty());

            driver.handle(luil::app_message { request_settings_warning_close_intent {} });
            WSC_CHECK(driver.state().modal == modal_kind::settings_warning_close);
            {
                // 넣는 차례는 [취소] → [경고 닫기]이고 첫 초점은 [취소]다.
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                const luil::ui_element* const host { frame->tree->find({ luil::ui_element_kind::modal_host, std::u8string { settings_close_confirm_owner } }) };
                WSC_CHECK(host != nullptr);
                const luil::ui_element_id cancel_id { luil::message_box_button_id(settings_close_confirm_owner, settings_close_cancel_key) };
                const luil::ui_element_id accept_id { luil::message_box_button_id(settings_close_confirm_owner, settings_close_accept_key) };
                if (host != nullptr)
                    WSC_CHECK(host->focus_entry() == cancel_id);
                const luil::ui_element* const cancel { frame->tree->find(cancel_id) };
                const luil::ui_element* const accept { frame->tree->find(accept_id) };
                WSC_CHECK(cancel != nullptr && accept != nullptr);
                if (cancel != nullptr && accept != nullptr)
                {
                    WSC_CHECK(cancel->bounds().x < accept->bounds().x);
                    WSC_CHECK(has_text(cancel->accessibility().name, u8"취소"));
                    WSC_CHECK(has_text(accept->accessibility().name, u8"경고 닫기"));
                }
            }
            WSC_CHECK(settings_warning_close_body(u8"settings.json.bad") == carry_close_body(u8"settings.json.bad"));
            {
                const std::uint64_t focus_before { driver.state().focus_revision };
                driver.handle(luil::app_message { settings_warning_close_answer_intent { false } });
                WSC_CHECK(driver.state().modal == modal_kind::none);
                WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
                WSC_CHECK(settings_bar_shown(driver));
                // 취소하면 초점은 막대의 X로 돌아간다.
                WSC_CHECK(driver.state().focus_revision > focus_before);
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                WSC_CHECK(frame->focus.has_value() && frame->focus->target == settings_close_id());
            }
            driver.handle(luil::app_message { request_settings_warning_close_intent {} });
            WSC_CHECK(driver.state().modal == modal_kind::settings_warning_close);
            press_escape(driver);
            WSC_CHECK(driver.state().modal == modal_kind::none);
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
            WSC_CHECK(disk_mark(path).has_value());

            const std::shared_ptr<const classification> before { driver.state().classes };
            const std::uint64_t focus_before { driver.state().focus_revision };
            WSC_CHECK(answer_warning_close(driver, true));
            WSC_CHECK(driver.state().modal == modal_kind::none);
            WSC_CHECK(driver.state().settings_issue == settings_trouble::none);
            {
                const app_toast* const toast { last_toast(driver.state()) };
                WSC_CHECK(toast != nullptr && toast->text == carry_closed_toast && toast->severity == luil::ui_severity::success);
                WSC_CHECK(toast != nullptr && toast->action == toast_action::none);
            }
            WSC_CHECK(settings_trouble_notice(driver.state()).has_value() == false);
            WSC_CHECK(disk_mark(path).has_value() == false);
            WSC_CHECK(load_settings(path.native()).settings.theme == theme_choice::dark);
            // .bad는 지우지 않는다.
            WSC_CHECK(std::filesystem::exists(bad));
            // 막대가 걷히면 초점은 표로 간다.
            WSC_CHECK(driver.state().focus_revision > focus_before);
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                WSC_CHECK(frame->tree->find({ luil::ui_element_kind::info_bar, u8"notice-" + std::u8string { settings_notice_key } }) == nullptr);
                WSC_CHECK((frame->focus.has_value() && frame->focus->target == luil::ui_element_id { luil::ui_element_kind::virtual_list, u8"artifacts" }));
            }
            WSC_CHECK(wait_classes(driver, before));
            WSC_CHECK(driver.state().checked.contains(key));
            driver.stop_workers();
        }

        // 실행 4: 경고 없이 처음 체크가 켜진 채 시작한다.
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::none);
            WSC_CHECK(settings_trouble_notice(driver.state()).has_value() == false);
            WSC_CHECK(open_and_wait(driver, root));
            WSC_CHECK(driver.state().checked.contains(key));
            driver.stop_workers();
        }
    }

    WSC_TEST("fix: 깨진 설정을 옮긴 실행에서 바로 경고를 닫으면 다음 실행은 경고 없이 시작하고, 시작 화면의 초점은 [작업 영역 열기…]로 간다")
    {
        const states_scratch folder { L"wsc-fix-settings-carry-now" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        put_file(path, "{ broken");
        cleaner_options options {};
        options.settings_path = path.native();
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::damaged_moved);
            WSC_CHECK(settings_bar_shown(driver));
            WSC_CHECK(answer_warning_close(driver, true));
            WSC_CHECK(driver.state().settings_issue == settings_trouble::none);
            WSC_CHECK(has_toast(driver.state(), carry_closed_toast));
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            WSC_CHECK(frame->tree->find(settings_close_id()) == nullptr);
            WSC_CHECK((frame->focus.has_value() && frame->focus->target == luil::ui_element_id { kind_button, u8"welcome-open" }));
            driver.stop_workers();
        }
        WSC_CHECK(disk_mark(path).has_value() == false);
        WSC_CHECK(std::filesystem::exists(folder.path() / L"settings.json.bad"));
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::none);
            WSC_CHECK(driver.state().toasts.empty());
            driver.stop_workers();
        }
    }

    WSC_TEST("fix: 이어 간 실행 뒤 설정 파일이 다시 깨지면 .bad.1로 옮기고 표시도 .bad.1을 가리켜, 다음 실행은 그 이름으로 이어 간다")
    {
        const states_scratch folder { L"wsc-fix-settings-carry-again" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        const std::filesystem::path bad { folder.path() / L"settings.json.bad" };
        const std::filesystem::path bad_again { folder.path() / L"settings.json.bad.1" };
        put_file(path, "{ broken");
        cleaner_options options {};
        options.settings_path = path.native();

        // 실행 A: 깨진 파일을 .bad로 옮기고 표시를 곧바로 쓴다.
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::damaged_moved);
            WSC_CHECK(driver.state().settings_bad_name == u8"settings.json.bad");
            driver.stop_workers();
        }
        WSC_CHECK(disk_mark(path) == std::optional<std::u8string> { u8"settings.json.bad" });

        // 실행 B: 표시를 읽어 이어 간다. 끝난 뒤 설정 파일이 다시 깨진다(다른 프로그램·손 편집).
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
            WSC_CHECK(driver.state().settings_bad_name == u8"settings.json.bad");
            driver.stop_workers();
        }
        put_file(path, "{ broken again");

        // 실행 C: 앞선 .bad를 덮지 않고 .bad.1로 옮긴다. 막대는 T1이고 표시도 곧바로 새 이름을 가리킨다.
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::damaged_moved);
            WSC_CHECK(driver.state().settings_bad_name == u8"settings.json.bad.1");
            const std::optional<workspace_notice> notice { settings_trouble_notice(driver.state()) };
            WSC_CHECK(notice.has_value());
            if (notice.has_value())
                WSC_CHECK(notice->message == u8"설정 파일이 깨져 사용자 규칙·예외 없이 시작했습니다. 처음 체크를 껐고 원본은 settings.json.bad.1로 옮겼습니다.");
            WSC_CHECK(disk_mark(path) == std::optional<std::u8string> { u8"settings.json.bad.1" });
            driver.stop_workers();
        }

        // 실행 D: 표시가 가리키는 .bad.1이 있으니 .bad가 함께 남아도 이름을 안다(T2).
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
            WSC_CHECK(driver.state().settings_bad_name == u8"settings.json.bad.1");
            const std::optional<workspace_notice> notice { settings_trouble_notice(driver.state()) };
            WSC_CHECK(notice.has_value());
            if (notice.has_value())
                WSC_CHECK(notice->message == carry_bar_text(u8"settings.json.bad.1"));
            driver.stop_workers();
        }
        WSC_CHECK(std::filesystem::exists(bad));
        WSC_CHECK(std::filesystem::exists(bad_again));
    }

    WSC_TEST("fix: 설정 파일 없이 .bad만 남았으면 unreviewed이고, .bad.N이 함께 있으면 이름 모름 글(T2′·T4′)로 폴더를 연다")
    {
        const states_scratch folder { L"wsc-fix-settings-orphan" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        const std::filesystem::path bad { folder.path() / L"settings.json.bad" };
        put_file(bad, "{ old user rules");
        cleaner_options options {};
        options.settings_path = path.native();
        std::vector<std::u8string> revealed {};
        std::vector<std::u8string> opened {};
        options.shell.reveal = [&revealed](const std::u8string& target) { revealed.push_back(target); return true; };
        options.shell.open_folder = [&opened](const std::u8string& target) { opened.push_back(target); return true; };

        // (가) .bad 하나만: 이름을 안다. 평범한 저장이 표시를 함께 쓴다.
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
            WSC_CHECK(driver.state().settings_bad_name == u8"settings.json.bad");
            const std::optional<workspace_notice> notice { settings_trouble_notice(driver.state()) };
            WSC_CHECK(notice.has_value() && notice->message == carry_bar_text(u8"settings.json.bad"));
            driver.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
            WSC_CHECK(revealed.size() == 1 && revealed.back() == to_utf8(bad.native()));
            run(driver, command_ids::theme_dark);
            driver.stop_workers();
        }
        WSC_CHECK(disk_mark(path) == std::optional<std::u8string> { u8"settings.json.bad" });
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
            WSC_CHECK(driver.state().settings_bad_name == u8"settings.json.bad");
            driver.stop_workers();
        }

        // (나) .bad와 .bad.1이 함께 있고 설정 파일이 없다: 이름 모름이다. [설정 폴더 열기]는 폴더를 연다.
        std::filesystem::remove(path);
        put_file(folder.path() / L"settings.json.bad.1", "{ older");
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
            WSC_CHECK(driver.state().settings_bad_name.empty());
            const std::optional<workspace_notice> notice { settings_trouble_notice(driver.state()) };
            WSC_CHECK(notice.has_value());
            if (notice.has_value())
            {
                WSC_CHECK(notice->message == carry_bar_text({}));
                WSC_CHECK(notice->action_tooltip == u8"설정 폴더를 엽니다");
                WSC_CHECK(notice->closable && notice->close_tooltip == carry_close_tooltip);
            }
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                const luil::ui_element* const action { frame->tree->find({ luil::ui_element_kind::info_bar_action, u8"notice-" + std::u8string { settings_notice_key } }) };
                WSC_CHECK(action != nullptr && action->enabled() && action->tooltip() == u8"설정 폴더를 엽니다");
            }
            WSC_CHECK(settings_warning_close_body({}) == carry_close_body({}));
            const std::size_t revealed_before { revealed.size() };
            driver.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
            WSC_CHECK(revealed.size() == revealed_before);
            WSC_CHECK(opened.size() == 1 && opened.back() == to_utf8(folder.path().native()));
            // 이름 모름 표시도 평범한 저장이 지킨다(빈 이름으로 남는다).
            run(driver, command_ids::theme_dark);
            WSC_CHECK(disk_mark(path) == std::optional<std::u8string> { std::u8string {} });
            driver.stop_workers();
        }
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
            WSC_CHECK(driver.state().settings_bad_name.empty());
            driver.stop_workers();
        }

        // (다) .bad 없이 .bad.N만 남아도 닫힌 쪽으로 unreviewed(이름 모름)다.
        std::filesystem::remove(path);
        std::filesystem::remove(bad);
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
            WSC_CHECK(driver.state().settings_bad_name.empty());
            driver.stop_workers();
        }

        // (라) 처음 실행(설정 파일도 .bad도 없음)은 그대로 경고 없이 시작한다.
        std::filesystem::remove(path);
        std::filesystem::remove(folder.path() / L"settings.json.bad.1");
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::none);
            driver.stop_workers();
        }
    }

    WSC_TEST("fix: 설정 경로가 파일 이름뿐이어도(--settings=s.json) 남은 .bad를 알아채 처음 체크를 켜지 않는다")
    {
        // 부모가 빈 상대 경로에서 directory_iterator가 오류로 끝나 남은 .bad를 놓치고 처음 체크를 켰다(열린 쪽 실패).
        const states_scratch folder { L"wsc-fix-settings-relative" };
        // 작업 폴더를 scratch로 옮기고, scratch를 지우기 전에 되돌린다(folder보다 뒤에 두어 먼저 소멸한다).
        struct current_folder_guard
        {
            std::filesystem::path previous { std::filesystem::current_path() };

            ~current_folder_guard()
            {
                std::error_code error {};
                std::filesystem::current_path(previous, error);
            }
        } const guard {};
        std::filesystem::current_path(folder.path());

        WSC_CHECK(resolve_settings_path(L"s.json") == (folder.path() / L"s.json").native());

        cleaner_options options {};
        options.settings_path = L"s.json";
        put_file(folder.path() / L"s.json", "{ broken");
        // 실행 1: 깨진 파일을 s.json.bad로 옮기고 표시를 바로 쓴다.
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::damaged_moved);
            WSC_CHECK(driver.state().settings_bad_name == u8"s.json.bad");
            WSC_CHECK(driver.state().settings_path == to_utf8((folder.path() / L"s.json").native()));
            driver.stop_workers();
        }
        WSC_CHECK(std::filesystem::is_regular_file(folder.path() / L"s.json.bad"));
        WSC_CHECK(disk_mark(folder.path() / L"s.json") == std::optional<std::u8string> { u8"s.json.bad" });

        // 실행 2: 사용자가 s.json만 지웠다(또는 바로 쓰기가 실패했다). 같은 상대 경로로 띄워도 남은 .bad를 알아챈다.
        std::filesystem::remove(folder.path() / L"s.json");
        {
            cleaner_driver driver { options };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
            WSC_CHECK(driver.state().settings_bad_name == u8"s.json.bad");
            const std::optional<workspace_notice> notice { settings_trouble_notice(driver.state()) };
            WSC_CHECK(notice.has_value() && notice->message == carry_bar_text(u8"s.json.bad"));
            driver.stop_workers();
        }

        // 없는 폴더의 설정 파일은 처음 실행이다. 목록을 못 읽은 까닭이 '없음'이면 닫힌 쪽으로 치지 않는다.
        {
            cleaner_options fresh {};
            fresh.settings_path = (folder.path() / L"missing" / L"settings.json").native();
            cleaner_driver driver { fresh };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::none);
            driver.stop_workers();
        }

        // 설정 파일은 없는데 폴더 목록을 읽지 못하면(권한) 남은 .bad가 있는지 모른다. 닫힌 쪽으로 unreviewed(이름 모름)다.
        {
            const locked_folder locked { folder.path() / L"locked" };
            WSC_CHECK(locked.locked());
            cleaner_options closed {};
            closed.settings_path = (folder.path() / L"locked" / L"settings.json").native();
            cleaner_driver driver { closed };
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
            WSC_CHECK(driver.state().settings_bad_name.empty());
            driver.stop_workers();
        }
    }

    WSC_TEST("fix: 표시가 가리키는 .bad가 없거나 이름이 이상하거나 값의 타입이 틀려도 unreviewed(이름 모름)이고, 평범한 저장 뒤에도 남는다")
    {
        struct mark_case
        {
            std::string_view json {};
            // 이름을 아는 경우의 이름이다. 비면 이름 모름이다.
            std::u8string_view name {};
        };
        const mark_case cases[] {
            { R"({"unreviewed_bad_file": "settings.json.bad.3"})", u8"settings.json.bad.3" }
            , { R"({"unreviewed_bad_file": "settings.json.bad"})", {} }
            , { R"({"unreviewed_bad_file": 5})", {} }
            , { R"({"unreviewed_bad_file": ""})", {} }
            , { R"({"unreviewed_bad_file": "..\\settings.json.bad.3"})", {} }
            , { R"({"unreviewed_bad_file": "sub/settings.json.bad.3"})", {} }
            , { R"({"unreviewed_bad_file": "C:settings.json.bad.3"})", {} }
            , { R"({"unreviewed_bad_file": ".."})", {} }
        };
        for (const mark_case& item : cases)
        {
            const states_scratch folder { L"wsc-fix-settings-mark" };
            const std::filesystem::path path { folder.path() / L"settings.json" };
            put_file(path, item.json);
            // .bad.3만 있다. 표시가 "settings.json.bad"를 가리키면 그 파일은 없다.
            put_file(folder.path() / L"settings.json.bad.3", "{ old");
            cleaner_options options {};
            options.settings_path = path.native();
            {
                cleaner_driver driver { options };
                WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
                WSC_CHECK(driver.state().settings_bad_name == item.name);
                const std::optional<workspace_notice> notice { settings_trouble_notice(driver.state()) };
                WSC_CHECK(notice.has_value() && notice->message == carry_bar_text(item.name));
                run(driver, command_ids::theme_dark);
                driver.stop_workers();
            }
            WSC_CHECK(disk_mark(path).has_value());
            {
                cleaner_driver driver { options };
                WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
                driver.stop_workers();
            }
        }
    }

    WSC_TEST("fix: [다시 읽기]가 표시 있는 파일을 읽으면 unreviewed와 T7이 되고, 다시 읽는 사이 깨졌으면 damaged_moved와 표시를 곧바로 쓴다")
    {
        // (가) 표시가 있는 정상 파일이다. 처음 체크는 아직 꺼 둔다.
        {
            const states_scratch folder { L"wsc-fix-reload-marked" };
            const std::filesystem::path path { folder.path() / L"settings.json" };
            const std::filesystem::path root { folder.path() / L"ws" };
            make_workspace(root);
            {
                saved_settings marked {};
                marked.unreviewed_bad_file = u8"settings.json.bad";
                WSC_CHECK(save_settings(path.native(), marked));
            }
            put_file(folder.path() / L"settings.json.bad", "{ old");
            const HANDLE held { CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
            WSC_CHECK(held != INVALID_HANDLE_VALUE);
            cleaner_options options {};
            options.settings_path = path.native();
            cleaner_driver driver { options };
            if (held != INVALID_HANDLE_VALUE)
                CloseHandle(held);
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreadable);
            WSC_CHECK(open_and_wait(driver, root));
            const std::shared_ptr<const classification> before { driver.state().classes };
            const std::uint64_t focus_before { driver.state().focus_revision };
            driver.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
            WSC_CHECK(driver.state().modal == modal_kind::none);
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
            WSC_CHECK(driver.state().settings_bad_name == u8"settings.json.bad");
            // 물음 없이 읽었다(바꾼 규칙 없음). 막대가 이어 감 막대로 남으니 초점은 크기 지도가 아니라 그 막대의 [설정 폴더 열기]에 선다.
            WSC_CHECK(driver.state().focus_revision > focus_before);
            {
                const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
                const luil::ui_element_id expected { luil::ui_element_kind::info_bar_action, u8"notice-" + std::u8string { settings_notice_key } };
                WSC_CHECK(frame->focus.has_value() && frame->focus->target == expected);
                WSC_CHECK(frame->tree->find(expected) != nullptr);
            }
            WSC_CHECK(has_toast(driver.state(), carry_reloaded_toast));
            WSC_CHECK(has_toast(driver.state(), settings_reloaded_toast_text()) == false);
            {
                const app_toast* const toast { last_toast(driver.state()) };
                WSC_CHECK(toast != nullptr && toast->severity == luil::ui_severity::info);
            }
            WSC_CHECK(settings_bar_shown(driver));
            WSC_CHECK(wait_classes(driver, before));
            WSC_CHECK(driver.state().checked.empty());
            driver.stop_workers();
            WSC_CHECK(disk_mark(path) == std::optional<std::u8string> { u8"settings.json.bad" });
        }

        // (나) 읽지 못하고 시작한 뒤 그 파일이 깨졌다. 옮기면서 표시를 곧바로 쓴다.
        {
            const states_scratch folder { L"wsc-fix-reload-broke" };
            const std::filesystem::path path { folder.path() / L"settings.json" };
            WSC_CHECK(save_settings(path.native(), saved_settings {}));
            const HANDLE held { CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
            WSC_CHECK(held != INVALID_HANDLE_VALUE);
            cleaner_options options {};
            options.settings_path = path.native();
            cleaner_driver driver { options };
            if (held != INVALID_HANDLE_VALUE)
                CloseHandle(held);
            WSC_CHECK(driver.state().settings_issue == settings_trouble::unreadable);
            put_file(path, "{ broken");
            driver.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
            WSC_CHECK(driver.state().settings_issue == settings_trouble::damaged_moved);
            WSC_CHECK(driver.state().settings_bad_name == u8"settings.json.bad");
            WSC_CHECK(settings_bar_shown(driver));
            WSC_CHECK(disk_mark(path) == std::optional<std::u8string> { u8"settings.json.bad" });
            driver.stop_workers();
        }
    }

    WSC_TEST("fix: 스캔·판정·멈춘 스캔 대기 중에는 설정 경고 막대의 X가 꺼지고 툴팁이 까닭이며, 낡은 닫기는 알림만 띄운다([다시 읽기]도 멈춘 스캔 대기 중 꺼진다)")
    {
        const states_scratch folder { L"wsc-fix-settings-close-block" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        put_file(path, "{ broken");
        held_jobs jobs {};
        cleaner_options options {};
        options.settings_path = path.native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        options.scan = jobs.scan();
        options.judge_gate = jobs.gate();
        const std::u8string owner { u8"notice-" + std::u8string { settings_notice_key } };

        // X가 꺼졌는지, 툴팁·접근 이름을 본다. [설정 폴더 열기]는 막혀도 켜 둔다.
        const auto check_close = [&owner](cleaner_driver& driver, const std::u8string_view blocked)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const close { frame->tree->find(settings_close_id()) };
            WSC_CHECK(close != nullptr);
            if (close == nullptr)
                return;
            WSC_CHECK(close->enabled() == blocked.empty());
            WSC_CHECK(close->tooltip() == (blocked.empty() ? carry_close_tooltip : blocked));
            WSC_CHECK(close->access_name() == carry_close_tooltip);
            // 꺼진 X 위의 포인터는 화살표다. 켜진 X는 luil이 지은 손 모양 그대로다.
            const luil::rect_f box { close->bounds() };
            const float x { box.x + box.width / 2.0f };
            const float y { box.y + box.height / 2.0f };
            WSC_CHECK(frame->tree->hit_test(x, y) == close);
            WSC_CHECK(frame->tree->cursor_at(x, y, {}) == (blocked.empty() ? luil::ui_cursor::hand : luil::ui_cursor::arrow));
            const luil::ui_element* const action { frame->tree->find({ luil::ui_element_kind::info_bar_action, owner }) };
            WSC_CHECK(action != nullptr && action->enabled());
        };
        // 낡은 frame·UIA Invoke로 온 닫기다. 확인 창을 열지 않고 까닭만 알린다.
        const auto stale_close = [](cleaner_driver& driver, const std::u8string_view blocked)
        {
            driver.handle(luil::app_message { request_settings_warning_close_intent {} });
            WSC_CHECK(driver.state().modal == modal_kind::none);
            const app_toast* const toast { last_toast(driver.state()) };
            WSC_CHECK(toast != nullptr && toast->text == blocked && toast->severity == luil::ui_severity::info);
        };

        cleaner_driver driver { options };
        WSC_CHECK(driver.state().settings_issue == settings_trouble::damaged_moved);
        WSC_CHECK(open_and_wait(driver, root));
        check_close(driver, {});

        // (가) 스캔하는 동안
        {
            const std::shared_ptr<const classification> before { driver.state().classes };
            jobs.hold_scan.store(true);
            run(driver, command_ids::rescan);
            WSC_CHECK(driver.state().stage == app_stage::scanning);
            check_close(driver, u8"스캔하는 동안에는 경고를 닫을 수 없습니다");
            stale_close(driver, u8"스캔하는 동안에는 경고를 닫을 수 없습니다");
            jobs.hold_scan.store(false);
            WSC_CHECK(wait_classes(driver, before));
            check_close(driver, {});
        }

        // (나) 다시 판정하는 동안(기본 규칙 끄기)
        {
            const std::shared_ptr<const classification> before { driver.state().classes };
            jobs.hold_judge.store(true);
            run(driver, std::u8string { command_ids::builtin_prefix } + u8"vs-cache");
            WSC_CHECK(driver.state().judging == judgment_state::running);
            check_close(driver, u8"판정하는 동안에는 경고를 닫을 수 없습니다");
            stale_close(driver, u8"판정하는 동안에는 경고를 닫을 수 없습니다");
            jobs.hold_judge.store(false);
            WSC_CHECK(wait_classes(driver, before));
            check_close(driver, {});
        }

        // (다) 멈춘 스캔이 끝나기를 기다리는 동안. 여기서 닫으면 다시 판정이 묶인 스캔 스레드를 join해 화면이 멈춘다.
        {
            jobs.scan_returned.store(false);
            jobs.stubborn_scan.store(true);
            run(driver, command_ids::rescan);
            WSC_CHECK(driver.state().stage == app_stage::scanning);
            run(driver, command_ids::stop_scan);
            WSC_CHECK(driver.state().stage == app_stage::main);
            check_close(driver, u8"판정하는 동안에는 경고를 닫을 수 없습니다");
            stale_close(driver, u8"판정하는 동안에는 경고를 닫을 수 없습니다");
            WSC_CHECK(jobs.scan_returned.load() == false);
            jobs.stubborn_scan.store(false);
            // 멈춘 스캔의 끝 결과가 오면 풀린다(driver가 메시지마다 까닭을 다시 맞춘다).
            WSC_CHECK(settle(driver, [&jobs](const app_state& state) { return jobs.scan_returned.load() && state.settings_close_block.empty(); }));
            check_close(driver, {});
        }
        driver.stop_workers();

        // (라) [다시 읽기]도 멈춘 스캔 대기 중에는 꺼지고, 낡은 누름은 까닭을 알린다.
        {
            const std::filesystem::path locked_path { folder.path() / L"locked.json" };
            WSC_CHECK(save_settings(locked_path.native(), saved_settings {}));
            const HANDLE held { CreateFileW(locked_path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
            WSC_CHECK(held != INVALID_HANDLE_VALUE);
            held_jobs reload_jobs {};
            cleaner_options reload_options {};
            reload_options.settings_path = locked_path.native();
            reload_options.fixed_drive = [](const std::wstring&) { return true; };
            reload_options.scan = reload_jobs.scan();
            reload_options.judge_gate = reload_jobs.gate();
            cleaner_driver reloading { reload_options };
            if (held != INVALID_HANDLE_VALUE)
                CloseHandle(held);
            WSC_CHECK(reloading.state().settings_issue == settings_trouble::unreadable);
            WSC_CHECK(open_and_wait(reloading, root));
            reload_jobs.scan_returned.store(false);
            reload_jobs.stubborn_scan.store(true);
            run(reloading, command_ids::rescan);
            run(reloading, command_ids::stop_scan);
            WSC_CHECK(reloading.state().stage == app_stage::main);
            {
                const std::shared_ptr<const luil::ui_frame> frame { reloading.make_frame() };
                const luil::ui_element* const action { frame->tree->find({ luil::ui_element_kind::info_bar_action, owner }) };
                WSC_CHECK(action != nullptr && action->enabled() == false);
                if (action != nullptr)
                    WSC_CHECK(action->tooltip() == u8"판정하는 동안에는 다시 읽을 수 없습니다");
            }
            reloading.handle(luil::app_message { notice_action_intent { std::u8string { settings_notice_key } } });
            WSC_CHECK(reloading.state().settings_issue == settings_trouble::unreadable && reloading.state().modal == modal_kind::none);
            WSC_CHECK(has_toast(reloading.state(), u8"판정하는 동안에는 다시 읽을 수 없습니다"));
            reload_jobs.stubborn_scan.store(false);
            reloading.stop_workers();
        }
    }

    WSC_TEST("fix: 경고를 닫으며 표시를 지운 저장이 실패하면 경고(T10)만 띄우고 unreviewed·막대·표시를 그대로 둔다")
    {
        const states_scratch folder { L"wsc-fix-settings-close-fail" };
        const std::filesystem::path path { folder.path() / L"settings.json" };
        put_file(folder.path() / L"settings.json.bad", "{ old");
        {
            saved_settings marked {};
            marked.unreviewed_bad_file = u8"settings.json.bad";
            WSC_CHECK(save_settings(path.native(), marked));
        }
        cleaner_options options {};
        options.settings_path = path.native();
        cleaner_driver driver { options };
        WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);

        // 다른 프로그램이 공유 없이 열고 있어 바꿔 쓸 수 없다. 이 꾸밈이 실제로 저장을 막는지 먼저 본다.
        const HANDLE held { CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
        WSC_CHECK(held != INVALID_HANDLE_VALUE);
        {
            saved_settings probe {};
            probe.unreviewed_bad_file = u8"settings.json.bad";
            WSC_CHECK(save_settings(path.native(), probe) == false);
        }
        WSC_CHECK(answer_warning_close(driver, true));
        WSC_CHECK(driver.state().modal == modal_kind::none);
        WSC_CHECK(driver.state().settings_issue == settings_trouble::unreviewed);
        WSC_CHECK(driver.state().settings.unreviewed_bad_file.has_value());
        WSC_CHECK(settings_bar_shown(driver));
        {
            const app_toast* const toast { last_toast(driver.state()) };
            WSC_CHECK(toast != nullptr && toast->text == carry_close_failed_toast && toast->severity == luil::ui_severity::warning);
        }
        // 일반 저장 실패 알림([재시도])과 겹치지 않는다.
        WSC_CHECK(toast_with(driver.state(), toast_action::retry_save) == nullptr);
        WSC_CHECK(has_toast(driver.state(), carry_closed_toast) == false);
        if (held != INVALID_HANDLE_VALUE)
            CloseHandle(held);
        WSC_CHECK(disk_mark(path).has_value());

        // 풀리면 닫힌다.
        WSC_CHECK(answer_warning_close(driver, true));
        WSC_CHECK(driver.state().settings_issue == settings_trouble::none);
        WSC_CHECK(has_toast(driver.state(), carry_closed_toast));
        WSC_CHECK(disk_mark(path).has_value() == false);
        driver.stop_workers();
    }

    WSC_TEST("fix: 꺼진 도우미 단추(휴지통으로 이동·뒤로·규칙 저장·예외 삭제) 위에서는 손 모양 대신 화살표가 뜨고, 켜지면 손 모양이다")
    {
        const states_scratch folder { L"wsc-fix-disabled-cursor" };
        const std::filesystem::path root { folder.path() / L"ws" };
        make_workspace(root);
        cleaner_options options {};
        options.settings_path = (folder.path() / L"settings.json").native();
        options.fixed_drive = [](const std::wstring&) { return true; };
        cleaner_driver driver { options };
        driver.handle(luil::app_message { metrics_intent { 1280.0f, 800.0f, 1.0f } });
        WSC_CHECK(open_and_wait(driver, root));
        // 단추 가운데의 hit가 그 단추인지 먼저 본다. 꺼진 단추도 툴팁·커서가 있으면 포인터를 받으므로 그 모양이 화살표여야 한다.
        const auto check_pointer = [&driver](const luil::ui_element_id& id, const bool enabled)
        {
            const std::shared_ptr<const luil::ui_frame> frame { driver.make_frame() };
            const luil::ui_element* const button { frame->tree->find(id) };
            WSC_CHECK(button != nullptr && button->enabled() == enabled);
            if (button == nullptr)
                return;
            const luil::rect_f box { button->bounds() };
            const float x { box.x + box.width / 2.0f };
            const float y { box.y + box.height / 2.0f };
            WSC_CHECK(frame->tree->hit_test(x, y) == button);
            WSC_CHECK(frame->tree->cursor_at(x, y, {}) == (enabled ? luil::ui_cursor::hand : luil::ui_cursor::arrow));
        };

        // 휴지통으로 이동은 체크가 없으면 꺼지고, 체크가 생기면 켜진다.
        const luil::ui_element_id trash { kind_button, u8"summary-trash" };
        run(driver, command_ids::uncheck_all);
        WSC_CHECK(driver.state().checked.empty());
        check_pointer(trash, false);
        driver.handle(luil::app_message { table_header_check_intent {} });
        WSC_CHECK(driver.state().checked.empty() == false);
        check_pointer(trash, true);

        // 뒤로(tool_button)는 연 직후 갈 자리가 없어 꺼지고, 한 번 들어가면 켜진다.
        const luil::ui_element_id back { kind_button, u8"navigate-back" };
        WSC_CHECK(driver.state().zoom_back.empty());
        check_pointer(back, false);
        driver.handle(luil::app_message { navigate_intent { u8"out" } });
        WSC_CHECK(driver.state().zoom_back.empty() == false);
        check_pointer(back, true);

        // 규칙·예외 관리의 저장은 바꾼 것이 없으면 꺼지고, 항목을 더하면 켜진다.
        // 예외 삭제(make_icon_button)는 고른 예외가 없으면 꺼지고, 더한 예외를 고르면 켜진다.
        const luil::ui_element_id save { kind_button, u8"rules-save" };
        const luil::ui_element_id remove { kind_button, u8"rules-delete" };
        driver.handle(luil::app_message { open_rules_intent { rules_tab::exclusions, {} } });
        WSC_CHECK(driver.state().modal == modal_kind::rules);
        check_pointer(save, false);
        check_pointer(remove, false);
        driver.handle(luil::app_message { rules_add_intent { rules_tab::exclusions } });
        check_pointer(save, true);
        check_pointer(remove, true);
        driver.handle(luil::app_message { rules_close_intent { rules_close::discard } });
        driver.stop_workers();
    }
}
