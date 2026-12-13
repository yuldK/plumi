#pragma once

// 크기 지도(트리맵) 요소다(docs/design.md 트리맵, spec 4.2·7.7).
//
// 칸이 1,500개를 넘을 수 있어 칸마다 그리는 요소를 두지 않는다. 그리기는 이 컨테이너 하나가 캐시한 칸 목록을 한 번
// 훑어 끝내고, 칸 자식(`tile`)은 그리지 않는 얇은 요소로 hover·툴팁·누름·우클릭·보조 기술의 정체(id)만 맡는다.
// luil의 상호작용 발행본은 좌표가 아니라 요소 id만 나르므로, 칸마다 hover 테·툴팁·list_item을 주려면 칸마다 id가
// 있어야 하기 때문이다. 포인터 아래 칸은 `hit_test`가 칸 사각형을 거꾸로(깊은 칸부터) 훑어 찾는다.
//
// 키보드: 크기 지도 전체가 Tab의 한 자리다. 칸은 Tab의 자리가 아니고, 눌러도 초점은 크기 지도로 온다. 그래야 Enter가
// 칸의 누름(고르기)으로 먼저 실행되지 않고 크기 지도의 키 처리기에 와서 고른 칸으로 확대한다. 화살표는 고른 칸을 옮긴다.
//
// 보조 기술: 이름 글이 그려지는 칸만 list_item으로 공개한다. 더 작은 칸은 부모 폴더 칸·"+N" 칸이 대신 선다.
//
// 여러 줄 툴팁은 머무름이 찬 칸 하나에만 단다(`treemap_view::tooltip_owner`). 칸마다 툴팁 tree를 지으면 frame마다
// 수천 개의 작은 tree가 생긴다.

#include "presentation/treemap_model.h"

#include "luil/ui/ui_element.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace wsc {
    struct treemap_view
    {
        std::shared_ptr<const treemap_model> model {};
        // 고른 노드의 키다. 그 칸에 바깥 2px accent 테를 두른다.
        std::u8string selected {};
        // 칸마다 체크(삭제 대상)인지다. model->cells와 같은 길이이고, 체크한 칸은 오른쪽 위에 check 글리프를 둔다.
        std::vector<std::uint8_t> checked {};
        // 머무름이 찬 칸의 owner다. 그 칸만 여러 줄 툴팁을 단다.
        std::u8string tooltip_owner {};
    };

    class treemap_element final : public luil::ui_element
    {
    public:
        explicit treemap_element(treemap_view view);

        void arrange(const luil::arrange_context& context) override;
        void draw(luil::draw_context& context, const luil::interaction_snapshot& interaction) const override;
        [[nodiscard]] const luil::ui_element* hit_test(float x, float y) const override;
        [[nodiscard]] luil::access_info accessibility() const override;

    private:
        std::shared_ptr<const treemap_model> model_ {};
        std::vector<std::uint8_t> checked_ {};
        // 고른 칸이다. 고른 노드가 칸으로 그려지지 않으면(더 깊거나 묶였으면) 그것을 품은 가장 깊은 칸이고 exact가 거짓이다.
        std::ptrdiff_t selected_ { -1 };
        bool selected_exact_ { false };
        // 배치한 칸 사각형이다(물리 픽셀). 칸 자식과 같은 순서다.
        std::vector<luil::rect_f> rects_ {};
        std::vector<const luil::ui_element*> tiles_ {};
    };
}
