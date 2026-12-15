#pragma once

// 크기 지도(트리맵)가 그릴 칸 목록과 그 캐시다.
//
// 배치(squarified)와 칸마다의 글(이름·크기·분류·툴팁)은 스캔 판·확대 노드·크기가 바뀔 때만 짓는다. make_frame은
// 메시지마다 불리므로(체크 하나, 머무름 하나) 거기서 노드를 다시 훑지 않고 캐시한 모델을 공유 포인터로 넘긴다.
// 좌표는 논리 픽셀이다 — 배율은 그리는 쪽이 곱하므로 배율이 바뀌어도 같은 칸이 나온다. 그래서 캐시 키에 배율이 없다.

#include "domain/artifact_model.h"
#include "domain/scan_model.h"
#include "domain/treemap_layout.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace wsc {
    // 폴더 열기(여러 작업 영역)에서 칸이 맡은 자리다.
    enum class treemap_role : std::uint8_t
    {
        // 보통 노드 칸이다(작업 영역 하나로 열었을 때는 모두 이것이다).
        node,
        // 작업 영역 루트 칸이다. 채우지 않고 테와 머리 띠(종류 글리프 + 이름 + 크기 · 종류 · 산출물 %)만 그린다.
        workspace,
        // 작업 영역 밖의 가장 바깥 칸이다. 점선 테만 그리고 안을 펼치지 않는다.
        outside,
    };

    struct treemap_cell
    {
        // 논리 픽셀, 트리맵 영역 왼쪽 위 기준이다.
        treemap_tile tile {};
        // 노드의 상대 경로 키다. "기타" 칸이면 묶인 칸들의 부모 키다.
        std::u8string key {};
        // 칸 요소의 owner다. 화면 안에서 겹치지 않는다("기타" 칸은 부모 키 + `|+`, `|`는 파일 이름에 쓸 수 없다).
        std::u8string owner {};
        std::u8string name {};
        std::u8string size_text {};
        // 헤더 띠 뒤·칸 둘째 줄의 설명이다. 판정 노드면 규칙 이름이다("CMake 빌드 트리").
        std::u8string detail {};
        // 보조 기술 이름이다("이름, 크기, 분류").
        std::u8string access_name {};
        // 한 줄 툴팁("이름 · 크기")이다. 머무름이 차면 아래 두 줄을 더한 여러 줄 툴팁으로 바뀐다.
        std::u8string tooltip {};
        // 둘째 줄: "분류 · 등급 · 비용".
        std::u8string tooltip_class {};
        // 둘째 줄이 넘칠 때 가운데를 줄일 부분이다(tooltip_note_span과 같다). 산출물 안쪽 칸의 품은 후보 이름이다
        // ("산출물 안쪽 — <후보>(등급)에 포함"). 줄 전체를 가운데 줄이면 긴 후보 이름의 끝이 빠졌다.
        std::u8string tooltip_class_span {};
        // 셋째 줄: 근거나 경계 안내.
        std::u8string tooltip_note {};
        // 셋째 줄이 넘칠 때 가운데를 줄일 부분이다. 툴팁은 이 부분만 줄여 앞뒤 글을 남긴다. 비면 줄 전체를 가운데 줄임으로 그린다.
        //  - 상위 판정 줄은 경로다("상위 <경로>의 판정을 따릅니다").
        //  - 판정 칸은 "규칙 ID 근거"다. 근거 끝에 패턴(폴더 이름)이 오는데, 뒤에 " — 기본으로 고르지 않습니다"가 붙으면 줄 전체의
        //    가운데 줄임은 그 꼬리가 뒤 몫을 다 써 패턴이 사라진다.
        std::u8string tooltip_note_span {};
        display_class kind { display_class::other };
        // 판정 노드의 자손이다(산출물 안쪽 — 더 옅게 그린다). 보호 판정 안도 참이다.
        bool inner { false };
        // 산출물 안쪽이면 품은 후보의 키다(`enclosing_candidate`). 보호 판정 안이면 비어 있다.
        // 누르면 이 폴더를 고르고 표는 이 후보 행을 고른다. Ctrl+누르기·가운데 누르기·Space는 이 후보의 체크를 뒤집는다.
        std::u8string container {};
        // 두 번 눌러 들어갈 수 있는 폴더다.
        bool zoomable { false };
        treemap_role role { treemap_role::node };
        // 작업 영역 칸의 종류다(머리 띠의 글리프).
        workspace_kind workspace { workspace_kind::repository };
    };

    struct treemap_model
    {
        std::vector<treemap_cell> cells {};
        std::unordered_map<std::u8string, std::size_t> by_owner {};
        float width { 0.0f };
        float height { 0.0f };
    };

    // "기타" 칸의 owner다.
    [[nodiscard]] std::u8string treemap_other_owner(std::u8string_view parent_key);

    // 트리맵 영역 크기(논리 픽셀)로 칸을 짓는다. zoom_key가 없는 노드면 루트로 본다.
    // measure는 칸 넓이와 칸 글의 크기가 함께 따르는 크기 기준이다(화면의 크기 기준).
    [[nodiscard]] std::shared_ptr<const treemap_model> build_treemap_model(
        const scan_result& result
        , const classification& classes
        , std::u8string_view zoom_key
        , float width
        , float height
        , treemap_measure measure = treemap_measure::allocated
    );

    // 폴더 열기의 작업 영역 칸 계산이다: 노드마다 든 작업 영역 자리와 작업 영역마다의 산출물 크기·후보 수.
    // 판·판정·크기 기준에만 달려 있어 확대 자리가 바뀌어도 다시 쓴다(노드 전체를 훑는 계산이다).
    struct treemap_workspace_index
    {
        // 작업 영역마다의 산출물 크기와 후보 수다(칸 머리·툴팁). compute_totals처럼 노드마다 자기 몫을 더한다.
        struct figures
        {
            std::vector<std::uint64_t> artifact_bytes {};
            std::vector<std::size_t> candidates {};
        };

        std::shared_ptr<const std::vector<std::int32_t>> slots {};
        figures counts {};
    };

    // 폴더 열기가 아니면(작업 영역 하나로 열었다) 비어 있다. 폴더 열기에서 작업 영역을 하나도 찾지 못했으면 루트 아래가 모두 밖이다.
    [[nodiscard]] std::shared_ptr<const treemap_workspace_index> index_workspaces(const scan_result& result, const classification& classes, treemap_measure measure);

    // 앞서 센 작업 영역 칸 계산으로 칸을 짓는다. workspaces가 비어 있으면 작업 영역 칸을 세우지 않는다.
    [[nodiscard]] std::shared_ptr<const treemap_model> build_treemap_model(
        const scan_result& result
        , const classification& classes
        , std::u8string_view zoom_key
        , float width
        , float height
        , treemap_measure measure
        , const treemap_workspace_index* workspaces
    );

    // (스캔 판, 판정, 확대 노드, 크기, 크기 기준)이 같으면 앞서 지은 모델을 그대로 돌려준다. logic thread에서만 부른다.
    // 확대 노드·크기만 바뀌면 작업 영역 칸 계산은 다시 쓴다.
    class treemap_cache
    {
    public:
        [[nodiscard]] std::shared_ptr<const treemap_model> get(
            const std::shared_ptr<const scan_result>& result
            , const std::shared_ptr<const classification>& classes
            , const std::u8string& zoom_key
            , float width
            , float height
            , treemap_measure measure = treemap_measure::allocated
        );

        void clear() noexcept;

    private:
        // 판의 정체를 포인터로 가른다. 공유 포인터로 붙잡아 두어 앞 판이 풀린 자리에 새 판이 들어서는 일을 막는다.
        std::shared_ptr<const scan_result> result_ {};
        std::shared_ptr<const classification> classes_ {};
        std::u8string zoom_key_ {};
        float width_ { 0.0f };
        float height_ { 0.0f };
        treemap_measure measure_ { treemap_measure::allocated };
        std::shared_ptr<const treemap_model> model_ {};
        std::shared_ptr<const treemap_workspace_index> workspaces_ {};
    };
}
