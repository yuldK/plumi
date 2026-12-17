#include "classifier_test_tree.h"
#include "test_support.h"

#include "domain/classifier.h"
#include "domain/cleanup_location.h"
#include "domain/delete_plan.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace wsc {
    namespace {
        using namespace classifier_test;

        constexpr std::int64_t one_day { 24LL * 60 * 60 * 10'000'000 };

        [[nodiscard]] scan_result aged_tree(tree_builder& tree)
        {
            scan_result scan { tree.build() };
            scan.scanned_at = 30 * one_day;
            for (scan_node& item : scan.nodes)
                item.newest_write_time = scan.scanned_at - 7 * one_day;
            return scan;
        }

        [[nodiscard]] classify_options location_options(const cleanup_location_kind kind, const std::wstring& path)
        {
            classify_options options {};
            options.cleanup = cleanup_location { kind, path, {} };
            options.check_medium_by_default = true;
            options.check_redownload_by_default = true;
            // 일반 조건이 빠른 정리의 범위를 넓히거나 처음 체크를 켜서는 안 된다.
            options.user_rules.rules.push_back({ .id = u8"US-1", .kind = user_match_kind::file_name, .pattern = u8"*", .default_checked = true });
            options.user_rules.rules.push_back({ .id = u8"US-2", .kind = user_match_kind::folder_name, .pattern = u8"*", .default_checked = true });
            return options;
        }

        WSC_TEST("cleanup locations: 전용 규칙은 조회만 가능하고 일반 판정에는 쓰이지 않는다")
        {
            for (const std::u8string_view id : { u8"QT-01", u8"QC-01" })
            {
                const artifact_rule* const rule { find_rule(id) };
                WSC_CHECK(rule != nullptr && !rule->name.empty() && !rule->summary.empty());
                WSC_CHECK(!can_disable_builtin_rule(id));
                WSC_CHECK(std::ranges::none_of(builtin_rules(), [id](const artifact_rule& item) { return item.id == id; }));
            }
            tree_builder tree { LR"(C:\Local\Temp)" };
            const node_index temporary { tree.file(0, u8"old.tmp") };
            tree.file(0, u8"old.log");
            const scan_result scan { aged_tree(tree) };
            const classification normal { classify(scan, {}, {}) };
            const verdict* const value { find_verdict(normal, temporary) };
            WSC_CHECK(normal.verdicts.size() == 1 && value != nullptr && value->rule_id == u8"FS-01" && value->manual_only);
        }

        WSC_TEST("cleanup locations: QT-01은 7일 경계를 포함하고 수정 시각이 없거나 최근인 파일과 원본 사본을 제외한다")
        {
            tree_builder tree { LR"(C:\Local\Temp)" };
            const node_index old { tree.file(0, u8"old.TMP") };
            const node_index nested { tree.directory(0, u8"nested") };
            const node_index temp { tree.file(nested, u8"setup.temp") };
            const node_index log { tree.file(nested, u8"setup.LOG") };
            const node_index dump { tree.file(nested, u8"crash.dmp") };
            const node_index fresh { tree.file(0, u8"recent.tmp") };
            const node_index unknown { tree.file(0, u8"unknown.tmp") };
            const node_index future { tree.file(0, u8"future.log") };
            tree.file(0, u8"main.cpp.tmp");
            tree.file(0, u8"settings.json.tmp");
            tree.file(0, u8"document.pdf");
            tree.file(0, u8".env.log");
            tree.file(0, u8"partial.tmp.bak");
            scan_result scan { aged_tree(tree) };
            ++scan.nodes[fresh].newest_write_time;
            scan.nodes[unknown].newest_write_time = 0;
            scan.nodes[future].newest_write_time = scan.scanned_at + one_day;
            scan.nodes[dump].newest_write_time -= one_day;
            const classify_options options { location_options(cleanup_location_kind::user_temp, scan.root_path) };
            const classification output { classify(scan, options, {}) };
            check_invariants(scan, output);
            WSC_CHECK_EQ(std::size_t { 4 }, output.verdicts.size());
            for (const node_index node : { old, temp, log, dump })
            {
                const verdict* const value { find_verdict(output, node) };
                WSC_CHECK(value != nullptr && value->rule_id == u8"QT-01" && value->unit == delete_unit_kind::whole);
                WSC_CHECK(value != nullptr && !value->manual_only && !value->default_checked && !value->handwritten_suspect);
            }
            const delete_plan plan { make_delete_plan(scan, output, { 0, 1, 2, 3 }) };
            WSC_CHECK_EQ(std::size_t { 4 }, plan.items.size());
            for (const delete_item& item : plan.items)
                WSC_CHECK(!scan.nodes[item.node].is_directory() && item.expected_marker.empty());
            scan.scanned_at = 0;
            WSC_CHECK(classify(scan, options, {}).verdicts.empty());
        }

        WSC_TEST("cleanup locations: QT-01은 프로젝트와 설정 폴더, 확인하지 못한 항목, 사용자 예외를 건너뛴다")
        {
            tree_builder tree { LR"(C:\Windows\Temp)" };
            const node_index allowed { tree.file(0, u8"allowed.log") };
            tree.file(0, u8"keep.log");
            tree.file(tree.directory(0, u8"excluded"), u8"old.tmp");
            const node_index pinned { tree.directory(0, u8"pinned") };
            tree.file(pinned, u8"keep.flag");
            tree.file(pinned, u8"protected.log");
            tree.file(tree.directory(0, u8".vscode"), u8"tool.log");
            tree.file(tree.directory(0, u8"locked", node_flag::access_denied), u8"private.tmp");
            tree.file(tree.directory(0, u8"cloud", node_flag::cloud_placeholder), u8"offline.tmp");
            tree.set_flags(tree.file(0, u8"link.tmp"), node_flag::reparse_point);
            tree.set_flags(tree.file(0, u8"sync.tmp"), node_flag::cloud_placeholder);
            const node_index system_file { tree.file(0, u8"system.tmp") };
            for (const std::u8string_view marker : { u8".git", u8"CMakeLists.txt", u8"Cargo.toml", u8"package.json", u8"main.cs" })
            {
                const node_index project { tree.directory(0, std::u8string { marker } + u8"-project") };
                tree.file(project, marker);
                tree.file(tree.directory(project, u8"logs"), u8"private.log");
            }
            scan_result scan { aged_tree(tree) };
            scan.nodes[system_file].attributes = 0x04U;
            classify_options options { location_options(cleanup_location_kind::windows_temp, scan.root_path) };
            options.user_rules.exclusions.push_back({ .id = u8"EX-1", .kind = user_match_kind::file_name, .pattern = u8"keep.log" });
            options.user_rules.exclusions.push_back({ .id = u8"EX-2", .kind = user_match_kind::relative_path, .pattern = u8"Temp\\excluded", .workspace = u8"C:\\Windows" });
            options.user_rules.exclusions.push_back({ .id = u8"EX-3", .kind = user_match_kind::contains_file, .pattern = u8"keep.flag" });
            const classification output { classify(scan, options, {}) };
            check_invariants(scan, output);
            WSC_CHECK(output.verdicts.size() == 1 && output.verdicts.front().node == allowed);
            options.user_rules.exclusions.push_back({ .id = u8"EX-4", .kind = user_match_kind::folder_name, .pattern = u8"Temp" });
            WSC_CHECK(classify(scan, options, {}).verdicts.empty());
        }

        WSC_TEST("cleanup locations: QC-01은 브라우저별 캐시 데이터 폴더 하나만 통째로 계획한다")
        {
            for (const cleanup_location_kind kind : { cleanup_location_kind::chrome, cleanup_location_kind::edge, cleanup_location_kind::brave, cleanup_location_kind::firefox })
            {
                const bool firefox { kind == cleanup_location_kind::firefox };
                tree_builder tree { firefox ? LR"(C:\Profile\cache2)" : LR"(C:\Profile\Cache)" };
                const node_index cache { tree.directory(0, firefox ? u8"entries" : u8"Cache_Data") };
                const node_index data { tree.file(cache, u8"0123456789ABCDEF") };
                tree.file(tree.directory(cache, u8"index-dir"), u8"the-real-index");
                tree.file(0, u8"Cookies");
                tree.file(tree.directory(0, u8"other"), u8"other.tmp");
                const scan_result scan { tree.build() };
                const classify_options options { location_options(kind, node_absolute_path(scan, cache)) };
                const classification output { classify(scan, options, {}) };
                check_invariants(scan, output);
                WSC_CHECK_EQ(std::size_t { 1 }, output.verdicts.size());
                const verdict* const value { find_verdict(output, cache) };
                WSC_CHECK(value != nullptr && value->rule_id == u8"QC-01" && value->cost == regen_cost::r0_instant);
                WSC_CHECK(value != nullptr && !value->manual_only && !value->default_checked && value->unit == delete_unit_kind::whole);
                WSC_CHECK(output.node_verdicts[data] == 0);
                const delete_plan plan { make_delete_plan(scan, output, { 0 }) };
                WSC_CHECK(plan.items.size() == 1 && plan.items.front().node == cache && plan.items.front().path == options.cleanup->path);
            }
        }

        WSC_TEST("cleanup locations: QC-01은 예외나 미확인 항목이 하나라도 있으면 부분 정리하지 않는다")
        {
            tree_builder tree { LR"(C:\Profile\Cache)" };
            const node_index cache { tree.directory(0, u8"Cache_Data") };
            const node_index inner { tree.directory(cache, u8"index-dir") };
            const classify_options options { location_options(cleanup_location_kind::edge, LR"(C:\Profile\Cache\Cache_Data)") };
            WSC_CHECK(classify(tree.build(), options, {}).verdicts.empty());
            tree.file(cache, u8"data_0");
            const node_index file { tree.file(inner, u8"index") };
            const scan_result scan { tree.build() };
            for (const std::uint32_t flag : { node_flag::reparse_point, node_flag::cloud_placeholder, node_flag::access_denied, node_flag::has_git_marker })
            {
                scan_result blocked { scan };
                blocked.nodes[inner].flags |= flag;
                WSC_CHECK(classify(blocked, options, {}).verdicts.empty());
            }
            scan_result renamed { scan };
            renamed.nodes[cache].name = u8"cache_data";
            WSC_CHECK(classify(renamed, options, {}).verdicts.empty());
            scan_result unsafe { scan };
            unsafe.nodes[file].flags |= node_flag::cloud_placeholder;
            WSC_CHECK(classify(unsafe, options, {}).verdicts.empty());
            classify_options excluded { options };
            excluded.user_rules.exclusions.push_back({ .id = u8"EX-1", .kind = user_match_kind::file_name, .pattern = u8"index" });
            WSC_CHECK(classify(scan, excluded, {}).verdicts.empty());
            tree.file(inner, u8".git");
            WSC_CHECK(classify(tree.build(), options, {}).verdicts.empty());
        }

        WSC_TEST("cleanup locations: 전용 위치가 스캔과 다르거나 루트가 링크이면 일반 규칙으로 돌아가지 않는다")
        {
            tree_builder tree { LR"(C:\Local\Temp)" };
            tree.file(0, u8"old.tmp");
            scan_result scan { aged_tree(tree) };
            classify_options options { location_options(cleanup_location_kind::user_temp, LR"(C:\Other\Temp)") };
            WSC_CHECK(classify(scan, options, {}).verdicts.empty());
            options.cleanup->path = scan.root_path;
            scan.nodes[0].attributes = 0x400U;
            WSC_CHECK(classify(scan, options, {}).verdicts.empty());
            tree_builder cache { LR"(C:\Profile\Cache)" };
            cache.file(cache.directory(0, u8"Cache_Data"), u8"index");
            cache.file(cache.directory(0, u8"entries"), u8"data");
            const scan_result browser { cache.build() };
            options = location_options(cleanup_location_kind::firefox, LR"(C:\Profile\Cache\entries)");
            WSC_CHECK(classify(browser, options, {}).verdicts.empty());
            options.cleanup->kind = cleanup_location_kind::brave;
            WSC_CHECK(classify(browser, options, {}).verdicts.empty());
        }
    }
}
