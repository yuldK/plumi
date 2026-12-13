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
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace wsc {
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
        // 셋째 줄: 근거나 경계 안내.
        std::u8string tooltip_note {};
        display_class kind { display_class::other };
        // 판정 노드의 자손이다(산출물 안쪽 — 더 옅게 그린다).
        bool inner { false };
        // 두 번 눌러 들어갈 수 있는 폴더다.
        bool zoomable { false };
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

    // (스캔 판, 판정, 확대 노드, 크기, 크기 기준)이 같으면 앞서 지은 모델을 그대로 돌려준다. logic thread에서만 부른다.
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
    };
}
