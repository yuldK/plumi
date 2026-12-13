#include "test_support.h"

#include "domain/user_rules.h"

namespace wsc {
    namespace {
        WSC_TEST("user rules: name wildcard")
        {
            WSC_CHECK(match_wildcard(u8"cmake-build-*", u8"cmake-build-debug", false));
            WSC_CHECK(match_wildcard(u8"CMAKE-BUILD-*", u8"cmake-build-Release", false));
            WSC_CHECK(match_wildcard(u8"*.pdb", u8"app.PDB", false));
            WSC_CHECK(match_wildcard(u8"out", u8"out", false));
            WSC_CHECK(!match_wildcard(u8"out", u8"output", false));
            WSC_CHECK(match_wildcard(u8"?ut", u8"out", false));
            WSC_CHECK(!match_wildcard(u8"", u8"", false));
            WSC_CHECK(match_wildcard(u8"빌드?", u8"빌드폴", false));
            WSC_CHECK(!match_wildcard(u8"빌드?", u8"빌드폴더", false));
        }

        WSC_TEST("user rules: path wildcard")
        {
            WSC_CHECK(match_wildcard(u8"build", u8"build", true));
            WSC_CHECK(!match_wildcard(u8"build", u8"src\\build", true));
            WSC_CHECK(match_wildcard(u8"**/build", u8"src\\build", true));
            WSC_CHECK(match_wildcard(u8"**\\build", u8"build", true));
            WSC_CHECK(match_wildcard(u8"tools\\*\\bin", u8"tools/cmake/bin", true));
            WSC_CHECK(!match_wildcard(u8"tools\\*\\bin", u8"tools\\a\\b\\bin", true));
            WSC_CHECK(match_wildcard(u8"tools\\**\\bin", u8"tools\\a\\b\\bin", true));
            WSC_CHECK(match_wildcard(u8".\\Build\\", u8"build", true));
            WSC_CHECK(match_wildcard(u8"**", u8"anything\\deep", true));
            WSC_CHECK(!match_wildcard(u8"", u8"build", true));
        }

        WSC_TEST("user rules: ids and builtin switches")
        {
            user_rule_set rules {};
            WSC_CHECK(next_user_rule_id(rules) == u8"US-1");
            rules.rules.push_back({ .id = u8"US-3" });
            rules.rules.push_back({ .id = u8"US-1" });
            WSC_CHECK(next_user_rule_id(rules) == u8"US-4");
            WSC_CHECK(next_user_exclusion_id(rules) == u8"EX-1");
            WSC_CHECK(find_user_rule(rules, u8"US-3") != nullptr);
            WSC_CHECK(find_user_rule(rules, u8"US-9") == nullptr);
            WSC_CHECK(can_disable_builtin_rule(u8"OT-09"));
            WSC_CHECK(!can_disable_builtin_rule(u8"PR-01"));
            WSC_CHECK(!can_disable_builtin_rule(u8"ZZ-99"));
        }
    }
}
