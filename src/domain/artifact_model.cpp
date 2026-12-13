#include "domain/artifact_model.h"

#include <array>

namespace wsc {
    namespace {
        // 정적 카탈로그다. 판정 함수(classifier.cpp)와 떼어 두어 나중에 JSON 규칙 파일로 넓힐 때 표만 바꾸면 되게 한다.
        // verdict::rule_id는 이 배열의 문자열을 가리키므로 프로그램 수명 내내 살아 있어야 한다.
        constexpr std::array<artifact_rule, 19> rule_catalog {
            artifact_rule {
                u8"CM-01", u8"CMake 빌드 트리", artifact_category::build_tree, confidence::certain, regen_cost::r1_rebuild
                , u8"CMakeCache.txt와 CMakeFiles/가 있고 캐시의 위치·소스 루트가 실제와 맞는 폴더"
            }
            , artifact_rule {
                u8"CM-02", u8"고아 빌드 트리", artifact_category::build_tree, confidence::high, regen_cost::r3_irreplaceable
                , u8"CMAKE_HOME_DIRECTORY가 가리키는 소스 루트가 없어 다시 빌드할 수 없는 빌드 트리"
            }
            , artifact_rule {
                u8"CM-03", u8"복사·이동된 빌드 트리", artifact_category::build_tree, confidence::medium, regen_cost::r1_rebuild
                , u8"CMAKE_CACHEFILE_DIR이 실제 위치와 달라 CMake가 다시 쓰지 않는 빌드 트리"
            }
            , artifact_rule {
                u8"CM-04", u8"인소스 빌드", artifact_category::build_tree, confidence::protected_, regen_cost::r1_rebuild
                , u8"소스 폴더 안에서 구성한 빌드. 폴더를 통째로 지우면 소스가 사라진다"
            }
            , artifact_rule {
                u8"CM-06", u8"흔한 빌드 폴더 이름", artifact_category::container, confidence::needs_ai, regen_cost::r3_irreplaceable
                , u8"build·out 같은 이름의 마커 없는 폴더 아래. 이름만으로는 산출물인지 알 수 없다"
            }
            , artifact_rule {
                u8"CM-07", u8"설치 위치", artifact_category::install_output, confidence::medium, regen_cost::r1_rebuild
                , u8"빌드 트리의 CMAKE_INSTALL_PREFIX가 가리키는 작업 영역 안 폴더. 손으로 둔 파일이 섞였을 수 있어 검토로 둔다"
            }
            , artifact_rule {
                u8"CM-11", u8"FetchContent 의존성", artifact_category::dependency_cache, confidence::certain, regen_cost::r2_redownload
                , u8"빌드 트리 안 _deps/. 네트워크에서 다시 받는다"
            }
            , artifact_rule {
                u8"CM-12", u8"vcpkg 설치 폴더", artifact_category::dependency_cache, confidence::certain, regen_cost::r2_redownload
                , u8"빌드 트리 안 vcpkg_installed/. 네트워크에서 다시 받는다"
            }
            , artifact_rule {
                u8"VS-01", u8"Visual Studio 캐시 하위", artifact_category::ide_cache, confidence::high, regen_cost::r0_instant
                , u8".vs/ 아래의 IntelliSense 데이터베이스와 색인"
            }
            , artifact_rule {
                u8"VS-03", u8"Visual Studio .vs 폴더", artifact_category::ide_cache, confidence::high, regen_cost::r0_instant
                , u8"Visual Studio가 다시 만드는 캐시 폴더. 사용자 설정 파일이 있으면 검토로 낮춘다"
            }
            , artifact_rule {
                u8"VS-04", u8"레거시 IntelliSense 캐시", artifact_category::ide_cache, confidence::high, regen_cost::r0_instant
                , u8"VS2010~2013의 ipch/ 폴더"
            }
            , artifact_rule {
                u8"VS-07", u8"Visual Studio 기본 출력 폴더", artifact_category::final_output, confidence::high, regen_cost::r1_rebuild
                , u8"<플랫폼>\\<구성> 모양의 OutDir. MSBuild 마커가 없으면 검토로 낮춘다"
            }
            , artifact_rule {
                u8"VS-08", u8"Visual Studio 기본 중간 폴더", artifact_category::intermediate, confidence::high, regen_cost::r1_rebuild
                , u8"Debug·Release 모양의 IntDir·OutDir. MSBuild 마커가 없으면 검토로 낮춘다"
            }
            , artifact_rule {
                u8"OT-08", u8"스크립트가 받는 준비물", artifact_category::dependency_cache, confidence::high, regen_cost::r2_redownload
                , u8"같은 이름의 .json 고정 파일을 둔 *-prep 폴더. 패키지 스크립트로 다시 받는다"
            }
            , artifact_rule {
                u8"OT-09", u8"Python 캐시", artifact_category::intermediate, confidence::high, regen_cost::r0_instant
                , u8"__pycache__/. 실행하면 저절로 다시 생긴다"
            }
            , artifact_rule {
                u8"PR-01", u8"git 메타데이터", artifact_category::source, confidence::protected_, regen_cost::r3_irreplaceable
                , u8".git과 그 안은 절대 대상이 아니다"
            }
            , artifact_rule {
                u8"PR-02", u8"중첩 저장소 경계", artifact_category::boundary, confidence::protected_, regen_cost::r3_irreplaceable
                , u8"서브모듈·worktree·중첩 저장소. 상위를 통째로 지우지 못하게 막는다"
            }
            , artifact_rule {
                u8"PR-05", u8"재분석 지점", artifact_category::link, confidence::protected_, regen_cost::r3_irreplaceable
                , u8"정션·심볼릭 링크. 따라가지 않고 크기에 넣지 않으며 대상을 지우지 않는다"
            }
            , artifact_rule {
                u8"PR-07", u8"소스 루트", artifact_category::source, confidence::protected_, regen_cost::r3_irreplaceable
                , u8"열린 작업 영역 루트와 각 빌드 트리의 소스 루트"
            }
        };
    }

    const artifact_rule* find_rule(const std::u8string_view id) noexcept
    {
        for (const artifact_rule& rule : rule_catalog)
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
            return u8"확실";
        case confidence::high:
            return u8"높음";
        case confidence::medium:
            return u8"중간";
        case confidence::needs_ai:
            return u8"AI 판정 필요";
        case confidence::protected_:
            return u8"보호";
        }
        return u8"알 수 없음";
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
            return u8"즉시";
        case regen_cost::r1_rebuild:
            return u8"재빌드";
        case regen_cost::r2_redownload:
            return u8"다시 받기";
        case regen_cost::r3_irreplaceable:
            return u8"재생성 불가";
        }
        return u8"알 수 없음";
    }

    std::u8string_view category_name(const artifact_category value) noexcept
    {
        switch (value)
        {
        case artifact_category::build_tree:
            return u8"빌드 트리";
        case artifact_category::intermediate:
            return u8"중간 산출물";
        case artifact_category::final_output:
            return u8"최종 산출물";
        case artifact_category::install_output:
            return u8"설치 산출물";
        case artifact_category::ide_cache:
            return u8"IDE 캐시";
        case artifact_category::dependency_cache:
            return u8"의존성 캐시";
        case artifact_category::generated_source:
            return u8"생성된 소스";
        case artifact_category::test_output:
            return u8"테스트 출력";
        case artifact_category::package:
            return u8"패키지";
        case artifact_category::user_settings:
            return u8"사용자 설정";
        case artifact_category::source:
            return u8"소스";
        case artifact_category::container:
            return u8"컨테이너";
        case artifact_category::boundary:
            return u8"저장소 경계";
        case artifact_category::link:
            return u8"링크";
        case artifact_category::unknown:
            return u8"알 수 없음";
        }
        return u8"알 수 없음";
    }

    std::u8string_view display_class_name(const display_class value) noexcept
    {
        switch (value)
        {
        case display_class::certain:
            return u8"확실";
        case display_class::candidate:
            return u8"후보";
        case display_class::review:
            return u8"검토";
        case display_class::dependency:
            return u8"의존성";
        case display_class::protected_:
            return u8"보호";
        case display_class::other:
            return u8"기타";
        }
        return u8"기타";
    }
}
