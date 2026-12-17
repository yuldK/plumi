#include "domain/artifact_model.h"

#include "domain/text_catalog.h"

#include <array>

namespace wsc {
    std::span<const artifact_rule> builtin_rules() noexcept
    {
        // 시작 시 언어를 고른 뒤 처음 규칙을 찾을 때만 표를 만든다.
        // 규칙의 이름과 설명은 앱 수명 동안 유지되는 카탈로그를 가리킨다.
        static const std::array rule_catalog {
            artifact_rule {
                u8"CM-01", tr(u8"domain.rule.cmake_tree.name"), artifact_category::build_tree, confidence::certain, regen_cost::r1_rebuild
                , tr(u8"domain.rule.cmake_tree.description")
            }
            , artifact_rule {
                u8"CM-02", tr(u8"domain.rule.orphan_tree.name"), artifact_category::build_tree, confidence::high, regen_cost::r3_irreplaceable
                , tr(u8"domain.rule.orphan_tree.description")
            }
            , artifact_rule {
                u8"CM-03", tr(u8"domain.rule.moved_tree.name"), artifact_category::build_tree, confidence::medium, regen_cost::r1_rebuild
                , tr(u8"domain.rule.moved_tree.description")
            }
            , artifact_rule {
                u8"CM-04", tr(u8"domain.rule.in_source.name"), artifact_category::build_tree, confidence::protected_, regen_cost::r1_rebuild
                , tr(u8"domain.rule.in_source.description")
            }
            , artifact_rule {
                u8"CM-06", tr(u8"domain.rule.build_folder.name"), artifact_category::container, confidence::needs_ai, regen_cost::r3_irreplaceable
                , tr(u8"domain.rule.build_folder.description")
            }
            , artifact_rule {
                u8"CM-07", tr(u8"domain.rule.install.name"), artifact_category::install_output, confidence::medium, regen_cost::r1_rebuild
                , tr(u8"domain.rule.install.description")
            }
            , artifact_rule {
                u8"CM-11", tr(u8"domain.rule.fetchcontent.name"), artifact_category::dependency_cache, confidence::certain, regen_cost::r2_redownload
                , tr(u8"domain.rule.fetchcontent.description")
            }
            , artifact_rule {
                u8"CM-12", tr(u8"domain.rule.vcpkg.name"), artifact_category::dependency_cache, confidence::certain, regen_cost::r2_redownload
                , tr(u8"domain.rule.vcpkg.description")
            }
            , artifact_rule {
                u8"VS-01", tr(u8"domain.rule.vs_index.name"), artifact_category::ide_cache, confidence::high, regen_cost::r0_instant
                , tr(u8"domain.rule.vs_index.description")
            }
            , artifact_rule {
                u8"VS-03", tr(u8"domain.rule.vs_cache.name"), artifact_category::ide_cache, confidence::high, regen_cost::r0_instant
                , tr(u8"domain.rule.vs_cache.description")
            }
            , artifact_rule {
                u8"VS-04", tr(u8"domain.rule.intellisense.name"), artifact_category::ide_cache, confidence::high, regen_cost::r0_instant
                , tr(u8"domain.rule.intellisense.description")
            }
            , artifact_rule {
                u8"VS-07", tr(u8"domain.rule.vs_output.name"), artifact_category::final_output, confidence::high, regen_cost::r1_rebuild
                , tr(u8"domain.rule.vs_output.description")
            }
            , artifact_rule {
                u8"VS-08", tr(u8"domain.rule.vs_intermediate.name"), artifact_category::intermediate, confidence::high, regen_cost::r1_rebuild
                , tr(u8"domain.rule.vs_intermediate.description")
            }
            , artifact_rule {
                u8"OT-08", tr(u8"domain.rule.package_prep.name"), artifact_category::dependency_cache, confidence::high, regen_cost::r2_redownload
                , tr(u8"domain.rule.package_prep.description")
            }
            , artifact_rule {
                u8"OT-09", tr(u8"domain.rule.python_cache.name"), artifact_category::intermediate, confidence::high, regen_cost::r0_instant
                , tr(u8"domain.rule.python_cache.description")
            }
            , artifact_rule {
                u8"JS-01", tr(u8"domain.rule.node_modules.name"), artifact_category::dependency_cache, confidence::high, regen_cost::r2_redownload
                , tr(u8"domain.rule.node_modules.description")
            }
            , artifact_rule {
                u8"JS-02", tr(u8"domain.rule.web_build.name"), artifact_category::intermediate, confidence::medium, regen_cost::r1_rebuild
                , tr(u8"domain.rule.web_build.description")
            }
            , artifact_rule {
                u8"JS-03", tr(u8"domain.rule.ts_build.name"), artifact_category::cache, confidence::high, regen_cost::r1_rebuild
                , tr(u8"domain.rule.ts_build.description")
            }
            , artifact_rule {
                u8"PY-01", tr(u8"domain.rule.python_tools.name"), artifact_category::cache, confidence::high, regen_cost::r0_instant
                , tr(u8"domain.rule.python_tools.description")
            }
            , artifact_rule {
                u8"RS-01", tr(u8"domain.rule.cargo.name"), artifact_category::intermediate, confidence::medium, regen_cost::r1_rebuild
                , tr(u8"domain.rule.cargo.description")
            }
            , artifact_rule {
                u8"JV-01", tr(u8"domain.rule.maven.name"), artifact_category::intermediate, confidence::medium, regen_cost::r1_rebuild
                , tr(u8"domain.rule.maven.description")
            }
            , artifact_rule {
                u8"JV-02", tr(u8"domain.rule.gradle.name"), artifact_category::intermediate, confidence::medium, regen_cost::r1_rebuild
                , tr(u8"domain.rule.gradle.description")
            }
            , artifact_rule {
                u8"DN-01", tr(u8"domain.rule.dotnet.name"), artifact_category::intermediate, confidence::medium, regen_cost::r1_rebuild
                , tr(u8"domain.rule.dotnet.description")
            }
            , artifact_rule {
                u8"FS-01", tr(u8"domain.rule.temporary.name"), artifact_category::temporary, confidence::medium, regen_cost::r3_irreplaceable
                , tr(u8"domain.rule.temporary.description")
            }
            , artifact_rule {
                u8"FS-02", tr(u8"domain.rule.thumbnails.name"), artifact_category::cache, confidence::high, regen_cost::r0_instant
                , tr(u8"domain.rule.thumbnails.description")
            }
            , artifact_rule {
                u8"FS-03", tr(u8"domain.rule.tagged_cache.name"), artifact_category::cache, confidence::medium, regen_cost::r0_instant
                , tr(u8"domain.rule.tagged_cache.description")
            }
            , artifact_rule {
                u8"PR-01", tr(u8"domain.rule.git_metadata.name"), artifact_category::source, confidence::protected_, regen_cost::r3_irreplaceable
                , tr(u8"domain.rule.git_metadata.description")
            }
            , artifact_rule {
                u8"PR-02", tr(u8"domain.rule.repository.name"), artifact_category::boundary, confidence::protected_, regen_cost::r3_irreplaceable
                , tr(u8"domain.rule.repository.description")
            }
            , artifact_rule {
                u8"PR-05", tr(u8"domain.rule.reparse_point.name"), artifact_category::link, confidence::protected_, regen_cost::r3_irreplaceable
                , tr(u8"domain.rule.reparse_point.description")
            }
            , artifact_rule {
                u8"PR-07", tr(u8"domain.rule.source_root.name"), artifact_category::source, confidence::protected_, regen_cost::r3_irreplaceable
                , tr(u8"domain.rule.source_root.description")
            }
        };

        return rule_catalog;
    }

    const artifact_rule* find_rule(const std::u8string_view id) noexcept
    {
        for (const artifact_rule& rule : builtin_rules())
        {
            if (rule.id == id)
                return &rule;
        }
        // 빠른 정리에서만 쓰는 규칙이다. 표와 상세 카드에서 찾을 수 있지만 일반 규칙 편집 목록에는 넣지 않는다.
        static const std::array cleanup_rules {
            artifact_rule {
                u8"QT-01", tr(u8"domain.rule.temp_cleanup.name"), artifact_category::temporary, confidence::medium, regen_cost::r3_irreplaceable
                , tr(u8"domain.rule.temp_cleanup.description")
            }
            , artifact_rule {
                u8"QC-01", tr(u8"domain.rule.browser_cache.name"), artifact_category::cache, confidence::high, regen_cost::r0_instant
                , tr(u8"domain.rule.browser_cache.description")
            }
        };
        for (const artifact_rule& rule : cleanup_rules)
        {
            if (rule.id == id)
                return &rule;
        }
        return nullptr;
    }

    display_class display_class_of(const verdict& value) noexcept
    {
        if (value.grade == confidence::protected_)
            return display_class::protected_;
        // 6.4절의 "R2를 가진 C·H"다. 검토 등급은 R2여도 검토 색이 먼저다 — 사람이 봐야 한다는 신호가 더 중요하다.
        if (value.cost == regen_cost::r2_redownload
            && (value.grade == confidence::certain || value.grade == confidence::high))
            return display_class::dependency;
        switch (value.grade)
        {
        case confidence::certain:
            return display_class::certain;
        case confidence::high:
            return display_class::candidate;
        default:
            return display_class::review;
        }
    }

    std::u8string_view confidence_letter(const confidence value) noexcept
    {
        switch (value)
        {
        case confidence::certain:
            return u8"C";
        case confidence::high:
            return u8"H";
        case confidence::medium:
            return u8"M";
        case confidence::needs_ai:
            return u8"A";
        case confidence::protected_:
            return u8"P";
        }
        return u8"?";
    }

    std::u8string_view confidence_name(const confidence value) noexcept
    {
        switch (value)
        {
        case confidence::certain:
            return tr(u8"domain.class.certain");
        case confidence::high:
            return tr(u8"domain.confidence.high");
        case confidence::medium:
            return tr(u8"domain.confidence.medium");
        case confidence::needs_ai:
            return tr(u8"domain.confidence.ai");
        case confidence::protected_:
            return tr(u8"domain.class.protected");
        }
        return tr(u8"domain.unknown");
    }

    std::u8string_view regen_cost_label(const regen_cost value) noexcept
    {
        switch (value)
        {
        case regen_cost::r0_instant:
            return u8"R0";
        case regen_cost::r1_rebuild:
            return u8"R1";
        case regen_cost::r2_redownload:
            return u8"R2";
        case regen_cost::r3_irreplaceable:
            return u8"R3";
        }
        return u8"R?";
    }

    std::u8string_view regen_cost_name(const regen_cost value) noexcept
    {
        switch (value)
        {
        case regen_cost::r0_instant:
            return tr(u8"domain.cost.instant");
        case regen_cost::r1_rebuild:
            return tr(u8"domain.cost.rebuild");
        case regen_cost::r2_redownload:
            return tr(u8"domain.cost.redownload");
        case regen_cost::r3_irreplaceable:
            return tr(u8"domain.cost.irreplaceable");
        }
        return tr(u8"domain.unknown");
    }

    std::u8string_view category_name(const artifact_category value) noexcept
    {
        switch (value)
        {
        case artifact_category::build_tree:
            return tr(u8"domain.category.build_tree");
        case artifact_category::intermediate:
            return tr(u8"domain.category.intermediate");
        case artifact_category::final_output:
            return tr(u8"domain.category.final_output");
        case artifact_category::install_output:
            return tr(u8"domain.category.install_output");
        case artifact_category::ide_cache:
            return tr(u8"domain.category.ide_cache");
        case artifact_category::dependency_cache:
            return tr(u8"domain.category.dependency_cache");
        case artifact_category::generated_source:
            return tr(u8"domain.category.generated_source");
        case artifact_category::test_output:
            return tr(u8"domain.category.test_output");
        case artifact_category::package:
            return tr(u8"domain.category.package");
        case artifact_category::user_settings:
            return tr(u8"domain.category.user_settings");
        case artifact_category::source:
            return tr(u8"domain.category.source");
        case artifact_category::container:
            return tr(u8"domain.category.container");
        case artifact_category::boundary:
            return tr(u8"domain.category.boundary");
        case artifact_category::link:
            return tr(u8"domain.category.link");
        case artifact_category::cache:
            return tr(u8"domain.category.cache");
        case artifact_category::temporary:
            return tr(u8"domain.category.temporary");
        case artifact_category::unknown:
            return tr(u8"domain.unknown");
        }
        return tr(u8"domain.unknown");
    }

    std::u8string_view display_class_name(const display_class value) noexcept
    {
        switch (value)
        {
        case display_class::certain:
            return tr(u8"domain.class.certain");
        case display_class::candidate:
            return tr(u8"domain.class.candidate");
        case display_class::review:
            return tr(u8"domain.class.review");
        case display_class::dependency:
            return tr(u8"domain.class.dependency");
        case display_class::protected_:
            return tr(u8"domain.class.protected");
        case display_class::other:
            return tr(u8"domain.class.other");
        }
        return tr(u8"domain.class.other");
    }
}
