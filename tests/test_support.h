#pragma once

// 외부 test 프레임워크 없이 쓰는 작은 검사 도구다. domain 단위 test는 표준 라이브러리만으로 돌아가야
// luil·Skia 없이도 빨리 빌드되고, 모듈을 맡은 사람이 cl 한 줄로 자기 test만 돌려 볼 수 있다.
//
//   WSC_TEST(이름) { WSC_CHECK(조건); WSC_CHECK_EQ(기대, 실제); }
//
// 실패는 파일·줄과 함께 모아 두고 끝에서 실패 수를 종료 코드로 돌려준다.

#include <cstdio>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace wsc::test {
    struct test_case
    {
        const char* name { nullptr };
        std::function<void()> body {};
    };

    inline std::vector<test_case>& registry()
    {
        static std::vector<test_case> cases {};
        return cases;
    }

    inline int& failure_count()
    {
        static int count { 0 };
        return count;
    }

    struct registrar
    {
        registrar(const char* name, std::function<void()> body)
        {
            registry().push_back({ name, std::move(body) });
        }
    };

    inline void report_failure(const char* file, const int line, const std::string& message)
    {
        ++failure_count();
        std::fprintf(stderr, "  FAIL %s(%d): %s\n", file, line, message.c_str());
    }

    inline int run_all()
    {
        for (const test_case& item : registry())
        {
            const int before { failure_count() };
            item.body();
            std::fprintf(stdout, "%s %s\n", failure_count() == before ? "[ ok ]" : "[FAIL]", item.name);
        }
        std::fprintf(stdout, "%zu test(s), %d failure(s)\n", registry().size(), failure_count());
        return failure_count() == 0 ? 0 : 1;
    }
}

#define WSC_TEST_CONCAT_INNER(a, b) a##b
#define WSC_TEST_CONCAT(a, b) WSC_TEST_CONCAT_INNER(a, b)

#define WSC_TEST(name)                                                                                   \
    static void WSC_TEST_CONCAT(wsc_test_body_, __LINE__)();                                             \
    static const ::wsc::test::registrar WSC_TEST_CONCAT(wsc_test_registrar_, __LINE__) {                \
        name                                                                                             \
        , &WSC_TEST_CONCAT(wsc_test_body_, __LINE__)                                                     \
    };                                                                                                   \
    static void WSC_TEST_CONCAT(wsc_test_body_, __LINE__)()

#define WSC_CHECK(condition)                                                                             \
    do                                                                                                   \
    {                                                                                                    \
        if (!(condition))                                                                                \
            ::wsc::test::report_failure(__FILE__, __LINE__, #condition);                                 \
    } while (false)

#define WSC_CHECK_EQ(expected, actual)                                                                   \
    do                                                                                                   \
    {                                                                                                    \
        if (!((expected) == (actual)))                                                                   \
            ::wsc::test::report_failure(__FILE__, __LINE__, #expected " == " #actual);                  \
    } while (false)
