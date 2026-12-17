#include "classifier_test_tree.h"
#include "test_support.h"

#include "domain/delete_plan.h"
#include "infrastructure/win32/settings_store.h"

#include <algorithm>
#include <string_view>

namespace wsc {
    namespace {
        using namespace classifier_test;

        constexpr auto cache_signature { "Signature: 8a477f597d28d172789f06886806bc55\n# cache\n" };

        void check_rule(const classification& output, const node_index node, const std::u8string_view id, const bool checked = false)
        {
            const verdict* const value { find_verdict(output, node) };
            if (value == nullptr || value->rule_id != id || value->default_checked != checked)
                test::report_failure(__FILE__, __LINE__, "unexpected match or default for " + std::string(id.begin(), id.end()));
        }

        WSC_TEST("locale: project markers identify build output, dependencies and tool caches")
        {
            tree_builder tree { L"C:\\code" };
            const auto web { tree.directory(0, u8"site") };
            tree.file(web, u8"PACKAGE.JSON");
            const auto modules { tree.directory(web, u8"node_modules") };
            const auto library { tree.directory(modules, u8"lib") };
            tree.file(library, u8"index.js");
            tree.file(library, u8"package.json");
            const auto next { tree.directory(web, u8".next") };
            tree.directory(next, u8"cache");
            const auto ts { tree.file(web, u8"client.tsbuildinfo") };
            const auto python { tree.directory(0, u8"python") };
            tree.file(python, u8"pyproject.toml");
            const auto pytest { tree.directory(python, u8".pytest_cache") };
            tree.file(pytest, u8"lastfailed");
            const auto rust { tree.directory(0, u8"rust") };
            tree.file(rust, u8"Cargo.toml");
            const auto cargo { tree.directory(rust, u8"target") };
            const auto profile { tree.directory(cargo, u8"debug") };
            tree.directory(profile, u8".fingerprint");
            const auto java { tree.directory(0, u8"java") };
            tree.file(java, u8"pom.xml");
            const auto maven { tree.directory(java, u8"target") };
            tree.directory(maven, u8"classes");
            const auto kotlin { tree.directory(0, u8"kotlin") };
            tree.file(kotlin, u8"build.gradle.kts");
            const auto gradle { tree.directory(kotlin, u8"build") };
            tree.directory(gradle, u8"libs");
            const auto dotnet { tree.directory(0, u8"dotnet") };
            tree.file(dotnet, u8"App.csproj");
            const auto obj { tree.directory(dotnet, u8"obj") };
            tree.file(obj, u8"project.assets.json");
            const auto bin { tree.directory(dotnet, u8"bin") };
            const auto debug { tree.directory(bin, u8"Debug") };
            tree.file(tree.directory(debug, u8"net8.0"), u8"App.dll");

            const scan_result scan { tree.build() };
            const classification output { classify(scan, {}, {}) };
            check_invariants(scan, output);
            check_rule(output, modules, u8"JS-01");
            check_rule(output, next, u8"JS-02");
            check_rule(output, ts, u8"JS-03", true);
            check_rule(output, pytest, u8"PY-01", true);
            check_rule(output, cargo, u8"RS-01");
            check_rule(output, maven, u8"JV-01");
            check_rule(output, gradle, u8"JV-02");
            check_rule(output, obj, u8"DN-01");
            check_rule(output, bin, u8"DN-01");
            WSC_CHECK_EQ(9U, output.verdicts.size());
            const auto module_slot { output.node_verdicts[modules] };
            WSC_CHECK(module_slot >= 0);
            if (module_slot >= 0)
            {
                const auto plan { make_delete_plan(scan, output, { static_cast<std::size_t>(module_slot) }) };
                WSC_CHECK(plan.items.size() == 1 && plan.redownload_count == 1);
            }
            classify_options options {};
            options.check_redownload_by_default = true;
            check_rule(classify(scan, options, {}), modules, u8"JS-01", true);
            options.user_rules.disabled_rules = { u8"JS-01", u8"JS-02", u8"JS-03", u8"PY-01", u8"RS-01", u8"JV-01", u8"JV-02", u8"DN-01" };
            WSC_CHECK(classify(scan, options, {}).verdicts.empty());
        }

        WSC_TEST("locale: loose temporary files and tagged caches require individual checks")
        {
            tree_builder tree { L"C:\\photos" };
            const auto first { tree.file(0, u8"render.TMP") };
            const auto second { tree.file(0, u8"scratch.temp") };
            const auto thumb { tree.file(0, u8"THUMBS.DB") };
            const auto cache { tree.directory(0, u8"previews") };
            tree.file(cache, u8"CACHEDIR.TAG");
            tree.file(cache, u8"preview.bin");
            const auto invalid { tree.directory(0, u8"work") };
            tree.file(invalid, u8"CACHEDIR.TAG");
            const auto link { tree.directory(0, u8"do-not-read") };
            tree.set_flags(tree.file(link, u8"CACHEDIR.TAG"), node_flag::reparse_point);
            tree.set_flags(tree.file(0, u8"cloud.tmp"), node_flag::cloud_placeholder);
            tree.set_flags(tree.file(0, u8"shortcut.tmp"), node_flag::reparse_point);
            tree.file(tree.directory(0, u8".vscode"), u8"editor.tmp");
            tree.file(tree.directory(0, u8"cache"), u8"notes.txt");
            tree.file(tree.directory(0, u8"temp"), u8"draft.docx");
            tree.file(0, u8"photo.tmp.jpg");
            tree.file(0, u8".tmp");
            tree.file(0, u8"personal.db");
            const auto excluded { tree.file(0, u8"keep.tmp") };

            const scan_result scan { tree.build() };
            fake_files markers {};
            markers.add(L"C:\\photos\\previews\\CACHEDIR.TAG", cache_signature);
            markers.add(L"C:\\photos\\work\\CACHEDIR.TAG", "not a cache");
            markers.add(L"C:\\photos\\do-not-read\\CACHEDIR.TAG", cache_signature);
            classify_options options { .check_medium_by_default = true, .check_redownload_by_default = true };
            options.user_rules.exclusions.push_back({ .id = u8"EX-1", .kind = user_match_kind::file_name, .pattern = u8"keep.tmp" });
            const classification output { classify(scan, options, markers.reader()) };
            check_invariants(scan, output, options.user_rules);
            check_rule(output, first, u8"FS-01");
            check_rule(output, second, u8"FS-01");
            check_rule(output, thumb, u8"FS-02", true);
            check_rule(output, cache, u8"FS-03");
            const auto* const tagged { find_verdict(output, cache) };
            WSC_CHECK(tagged != nullptr && !tagged->handwritten_suspect && tagged->grade == confidence::medium);
            check_rule(output, excluded, u8"EX-1");
            std::vector<std::size_t> selected {};
            for (const verdict& item : output.verdicts)
            {
                if (item.grade == confidence::protected_)
                    continue;
                WSC_CHECK(item.manual_only == (item.node != thumb));
                selected.push_back(static_cast<std::size_t>(output.node_verdicts[item.node]));
            }
            const auto plan { make_delete_plan(scan, output, selected) };
            WSC_CHECK_EQ(4U, plan.items.size());
            WSC_CHECK(std::ranges::all_of(plan.items, [&](const delete_item& item) {
                return item.node == first || item.node == second || item.node == thumb || item.node == cache;
            }));
            options.user_rules.disabled_rules = { u8"FS-01", u8"FS-02", u8"FS-03" };
            const classification off { classify(scan, options, markers.reader()) };
            WSC_CHECK(std::ranges::all_of(off.verdicts, [](const verdict& item) { return item.grade == confidence::protected_; }));
        }

        WSC_TEST("locale: similar folder names alone are not cleanup markers")
        {
            tree_builder tree { L"C:\\docs" };
            for (const auto name : { u8"target", u8"node_modules", u8"bin", u8"obj", u8".next", u8".pytest_cache", u8".ruff_cache", u8".mypy_cache" })
                tree.file(tree.directory(0, name), u8"notes.txt");
            const auto project { tree.directory(0, u8"project") };
            for (const auto name : { u8"Cargo.toml", u8"pom.xml", u8"build.gradle", u8"App.csproj", u8"package.json" })
                tree.file(project, name);
            for (const auto name : { u8"target", u8"build", u8"bin", u8"obj", u8".next" })
                tree.file(tree.directory(project, name), u8"notes.txt");
            const auto scan { tree.build() };
            WSC_CHECK(classify(scan, {}, {}).verdicts.empty());
        }

        WSC_TEST("locale: handwritten sources and exclusions survive project cleanup")
        {
            tree_builder tree { L"C:\\project" };
            tree.file(0, u8"build.gradle");
            const auto build { tree.directory(0, u8"build") };
            const auto classes { tree.directory(build, u8"classes") };
            tree.file(classes, u8"Main.class");
            tree.file(classes, u8"Main.kt");
            const auto keep { tree.directory(build, u8"keep") };
            tree.file(keep, u8"saved.tmp");
            const auto scan { tree.build() };
            classify_options options { .check_medium_by_default = true };
            options.user_rules.exclusions.push_back({ .id = u8"EX-1", .kind = user_match_kind::folder_name, .pattern = u8"keep" });
            const auto output { classify(scan, options, {}) };
            check_invariants(scan, output, options.user_rules);
            check_rule(output, build, u8"JV-02");
            check_rule(output, keep, u8"EX-1");
            const verdict* const value { find_verdict(output, build) };
            WSC_CHECK(value != nullptr && value->handwritten_suspect && value->unit == delete_unit_kind::split);
            const auto plan { make_delete_plan(scan, output, { static_cast<std::size_t>(output.node_verdicts[build]) }) };
            WSC_CHECK(plan.items.size() == 1 && plan.items.front().node == classes);
        }

        WSC_TEST("locale: nested dependencies keep their download warning and .git boundaries")
        {
            tree_builder tree { L"C:\\code" };
            const auto web { tree.directory(0, u8"web") };
            tree.file(web, u8"package.json");
            const auto modules { tree.directory(web, u8"node_modules") };
            tree.file(tree.directory(modules, u8"lib"), u8"index.js");
            const auto repo { tree.directory(modules, u8"local", node_flag::has_git_marker) };
            tree.directory(repo, u8".git");
            tree.file(repo, u8"edit.ts");
            const auto scan { tree.build() };
            classify_options options {};
            options.user_rules.rules.push_back({ .id = u8"US-1", .kind = user_match_kind::folder_name, .pattern = u8"web" });
            options.user_rules.disabled_rules = { u8"JS-01" };
            const auto output { classify(scan, options, {}) };
            check_invariants(scan, output, options.user_rules);
            check_rule(output, web, u8"US-1");
            check_rule(output, repo, u8"PR-02");
            const auto* const parent { find_verdict(output, web) };
            WSC_CHECK(parent != nullptr && parent->contains_redownload);
            const auto plan { make_delete_plan(scan, output, { static_cast<std::size_t>(output.node_verdicts[web]) }) };
            WSC_CHECK(plan.redownload_count == 1 && !plan.items.empty());
            for (const auto& item : plan.items)
                WSC_CHECK(!is_ancestor_or_self(scan, item.node, repo) && !is_ancestor_or_self(scan, repo, item.node));
        }

        WSC_TEST("locale: a disabled tool cache does not fall through to tagged cache cleanup")
        {
            tree_builder tree { L"C:\\code" };
            tree.file(0, u8"Cargo.toml");
            const auto cargo { tree.directory(0, u8"target") };
            tree.file(cargo, u8"CACHEDIR.TAG");
            const auto python { tree.directory(0, u8".mypy_cache") };
            tree.file(python, u8"CACHEDIR.TAG");
            const auto ignored { tree.directory(0, u8"archive") };
            tree.file(ignored, u8"CACHEDIR.TAG");
            const auto scan { tree.build() };
            fake_files markers {};
            markers.add(L"C:\\code\\target\\CACHEDIR.TAG", cache_signature);
            markers.add(L"C:\\code\\.mypy_cache\\CACHEDIR.TAG", cache_signature);
            markers.add(L"C:\\code\\archive\\CACHEDIR.TAG", std::string { " " } + cache_signature);
            const auto output { classify(scan, {}, markers.reader()) };
            check_rule(output, cargo, u8"RS-01");
            check_rule(output, python, u8"PY-01", true);
            WSC_CHECK_EQ(2U, output.verdicts.size());
            classify_options off {};
            off.user_rules.disabled_rules = { u8"RS-01", u8"PY-01" };
            WSC_CHECK(classify(scan, off, markers.reader()).verdicts.empty());
        }

        WSC_TEST("locale: broad file rules skip manifests and lockfiles")
        {
            tree_builder tree { L"C:\\project" };
            constexpr std::u8string_view protected_files[] {
                u8"package.json", u8"pnpm-lock.yaml", u8"yarn.lock", u8"tsconfig.json", u8"Cargo.toml", u8"Cargo.lock", u8"pom.xml"
                , u8"settings.gradle.kts", u8"build.gradle", u8"App.csproj", u8"lib.fsproj", u8"go.mod", u8"go.sum", u8"pyproject.toml", u8"uv.lock", u8"CACHEDIR.TAG"
            };
            for (const auto name : protected_files)
                tree.file(0, name);
            classify_options options {};
            options.user_rules.rules.push_back({ .id = u8"US-1", .kind = user_match_kind::file_name, .pattern = u8"*" });
            WSC_CHECK(classify(tree.build(), options, {}).verdicts.empty());
            options.user_rules.rules.front().category = artifact_category::cache;
            options.user_rules.rules.push_back({ .id = u8"US-2", .kind = user_match_kind::file_name, .pattern = u8"*.tmp", .category = artifact_category::temporary });
            saved_settings saved {};
            saved.user_rules = options.user_rules;
            const auto parsed { settings_from_json(settings_to_json(saved)) };
            WSC_CHECK(parsed && parsed->user_rules == saved.user_rules);
        }
    }
}
