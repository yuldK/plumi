# Compact960 보드: 창 최소 크기(960×600)에서 후보를 골랐을 때의 오른쪽 패널. 문서용이다.
# 상세 카드는 높이에 상한을 두고 근거 상자만 줄여 그 안에서 흘린다(detail_card.cpp make_evidence, main_view.cpp make_right_panel).
# 그래서 표가 머리글과 행 6개 이상을 보인다. 1280×800에서는 근거가 다 들어 이 모양이 나오지 않는다(MainV2).
from common import caption, menu_bar
from kit import KIT_CSS, MONO, PAL, ci, shoot, write_board
import main_v2
from main_v2 import legend_chip, table_row

CSS = main_v2.CSS + KIT_CSS + '''
.w960{position:absolute;left:12px;top:36px;width:960px;height:600px;box-sizing:content-box;border:1px solid @div@}
.cnote{position:absolute;left:996px;width:272px;font-size:11px;line-height:16px;color:@fg2@}
.cnote b{font-weight:600;color:@fg@}
.cnl{position:absolute;box-sizing:border-box;border:1px dashed @inbd@;border-radius:4px;pointer-events:none}
.evs{position:relative;overflow:hidden;background:@win@;border-radius:3px;font-family:''' + MONO + ''';font-size:11px;line-height:17px;color:@fg2@}
.evs .ln{padding:0 8px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.evs .sh{position:absolute;left:0;right:0;bottom:0;height:14px;background:linear-gradient(to bottom,#00000000,@shadow@)}
.evs .bar{position:absolute;right:2px;top:4px;width:6px;height:26px;border-radius:3px;background:@inbd@;opacity:.7}
'''

EVIDENCE = [
    '<span style="color:@warn@">CM-06</span> 흔한 빌드 폴더 이름(build) 아래',
    'CMakeCache.txt · CMakeFiles/ 없음',
    '다른 저장소 소속(wt-nodes) — 기본으로 체크하지 않습니다',
    '수동 파일 의심(하위): src\\main.cpp',
    '사람이 관리하는 설정 폴더(.vscode)를 품고 있습니다',
    '바로 아래에 .git 없음',
    '마지막으로 바뀐 때 2024-11-03',
    '재생성 비용 R3 — 다시 만들 수 있는지 알 수 없습니다',
    '기본으로 체크하지 않습니다',
    '지워도 되는지 확인한 뒤 직접 체크하세요',
]
VISIBLE = 4


def evidence_box():
    lines = ''.join(f'<div class="ln">{line}</div>' for line in EVIDENCE)
    return f'''<div class="evs" role="group" aria-label="판정 근거" style="height:{VISIBLE * 17 + 14}px">
<div style="padding:7px 0;margin-right:8px">{lines}</div>
<div class="bar" role="scrollbar" aria-label="판정 근거 흘림" aria-orientation="vertical"></div>
<div class="sh" aria-hidden="true"></div>
</div>'''


def card():
    return f'''<section aria-label="선택한 항목" style="padding:12px 14px;border-bottom:1px solid @div@;display:flex;flex-direction:column;gap:8px">
<div style="display:flex;align-items:center;gap:6px;height:20px">
<div style="font-size:13px;font-weight:600;margin-right:2px">video-benchmark</div>
<span class="bd" style="background:@warnsoft@;color:@warnfg@">검토 A</span>
<span class="bd" style="background:@inbg@;color:@fg2@">비용 R3</span>
<div style="flex:1"></div>
<label style="display:flex;align-items:center;gap:6px;color:@fg2@"><span class="cb" role="checkbox" aria-checked="false" aria-label="video-benchmark 체크"></span>체크</label>
</div>
<div style="display:flex;align-items:center;gap:2px;color:@fg2@;font-size:11px;height:22px;margin:-2px 0">
<span style="flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap">S:\\Lusain\\luil\\build\\wt-nodes\\build\\video-benchmark</span>
<button class="ib" style="width:22px;height:22px" aria-label="경로 복사" title="경로 복사 (Ctrl+Shift+C)">{ci('EBCC', 14)}</button>
<button class="ib" style="width:22px;height:22px" aria-label="탐색기에서 보기" title="탐색기에서 보기 (Ctrl+Shift+E)">{ci('EB14', 14)}</button>
</div>
<div style="display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:8px">
<div><div class="kv">할당 크기</div><div>780 MB</div></div><div><div class="kv">논리 크기</div><div>771 MB</div></div>
<div><div class="kv">파일</div><div>1,204개</div></div><div><div class="kv">폴더</div><div>96개</div></div>
</div>
{evidence_box()}
<div style="display:flex;gap:6px">
<button class="btn">{ci('EB53')}예외로 지정…</button>
<button class="btn">{ci('EA60')}산출물로 지정…</button>
<div style="flex:1"></div>
<button class="btn">{ci('EB81')}여기로 확대</button>
</div>
</section>'''


def panel():
    rows = '\n'.join([
        table_row(True, 'build\\vs2026', '4.2 GB', 36, '@barc@', 'C', '@gradec@', 'R1', '@fg2@', 'CM-01'),
        table_row(True, 'build\\video-vs', '2.6 GB', 22, '@barc@', 'C', '@gradec@', 'R1', '@fg2@', 'CM-01'),
        table_row(False, 'build\\wt-nodes\\build\\vs2026-tests', '2.3 GB', 20, '@barh@', 'H', '@warn@', 'R1', '@fg2@', 'CM-01'),
        table_row(False, 'build\\wt-merge\\build\\vs2026', '1.9 GB', 16, '@barh@', 'H', '@warn@', 'R1', '@fg2@', 'CM-01'),
        table_row(False, 'build\\wt-mac\\build\\vs2026', '900 MB', 8, '@barh@', 'H', '@warn@', 'R1', '@fg2@', 'CM-01'),
        table_row(False, 'build\\wt-nodes\\build\\video-benchmark', '780 MB', 7, '@barh@', 'A', '@fg2@', 'R3', '@fg2@', 'CM-06', selected=True),
        table_row(False, 'third_party\\skia-prep', '629 MB', 5, '@bard@', 'H', '@warn@', 'R2', '@warn@', 'OT-08'),
    ])
    return f'''<div style="width:420px;flex:none;background:@surf@;display:flex;flex-direction:column;min-height:0">
{card()}
<div style="display:flex;align-items:center;height:36px;flex:none;padding:0 8px 0 14px;gap:6px">
<div style="font-weight:600">산출물 후보</div>
<span class="bd" style="background:@inbg@;color:@fg2@;margin-right:4px">12</span>
<div role="search" style="flex:1;height:26px;box-sizing:border-box;border:1px solid @inbdx@;border-radius:3px;background:@inbg@;display:flex;align-items:center;gap:5px;padding:0 8px;color:@fg3@">{ci('EA6D', 14)}<span style="flex:1">이름·경로 찾기 (Ctrl+F)</span></div>
<button class="ib" aria-label="분류 거르기">{ci('EAF1')}</button>
<button class="ib" aria-label="보호 행 숨기기">{ci('EA75')}</button>
</div>
<div role="table" aria-label="산출물 후보" style="flex:1;min-height:0;overflow:hidden">
<div class="row hd" role="row">
<span class="hm" style="border-left:0"><span class="cb mx" role="checkbox" aria-checked="mixed" aria-label="모두 체크"></span></span>
<span>이름</span><span class="he">크기{ci('EAB4', 12)}</span><span class="hm">등급</span><span class="hm">비용</span><span>규칙</span>
</div>
{rows}
</div>
</div>'''


def window():
    tools = f'''<span style="font-size:11px;color:@fg2@;margin-right:6px">2분 전 스캔</span>
<button class="ib" aria-label="다시 스캔">{ci('EB37')}</button><button class="ib" aria-label="규칙·예외 관리">{ci('EB12')}</button>
<button class="ib on" aria-label="오른쪽 패널" aria-pressed="true">{ci('EBF4')}</button><button class="ib" aria-label="설정">{ci('EB51')}</button>'''
    chips = ''.join(legend_chip(cls, name, '', name) for cls, name in [('c', '확실'), ('h', '후보'), ('m', '검토'), ('d', '의존성'), ('p', '보호'), ('o', '기타')])
    return f'''<div class="root w960">
{caption('Workspace Cleaner — luil')}
{menu_bar(tools)}
<div class="nav">
<button class="ib">{ci('EA9B')}</button><button class="ib off">{ci('EA9C')}</button><button class="ib" style="margin-right:4px">{ci('EAA1')}</button>
<a class="seg" href="#">luil</a><span class="chv">{ci('EAB6', 14)}</span><span class="seg cur">build</span>
<div style="flex:1;min-width:8px"></div>
<div style="display:flex;align-items:center;gap:4px">{chips}</div>
</div>
<div style="flex:1;display:flex;min-height:0">
<div role="list" aria-label="크기 지도" style="flex:1;position:relative;margin:8px">{main_v2.treemap(518, 448)}</div>
<div style="width:6px;flex:none;border-left:1px solid @div@"></div>
{panel()}
</div>
<div class="sum" style="height:40px;flex:none;border-top:1px solid @div@;background:@cap@;display:flex;align-items:center;gap:18px;padding:0 12px 0 14px;white-space:nowrap">
<div><span>전체</span> <b>18.6 GB</b> <span>· 파일 212,480개</span></div><div><span>산출물</span> <b>15.0 GB</b> <span>(81%)</span></div><div><span>체크</span> <b>6.8 GB</b> <span>· 2개</span></div>
<div style="flex:1"></div>
<button style="height:28px;border:0;border-radius:3px;background:@errsoft@;color:@errfg@;font:inherit;padding:0 12px;display:flex;align-items:center;gap:6px">{ci('EA81', 14)}휴지통으로 이동…</button>
</div>
</div>'''


# 창 안 좌표(바깥 틀 36 + 테 1)로 옮긴 오른쪽 패널의 자리다. 창은 left 12, top 36이다.
PANEL_LEFT = 12 + 1 + 960 - 420
CARD_TOP = 36 + 1 + 36 + 28 + 32


def body():
    top = CARD_TOP
    notes = [
        (top, '<b>카드 높이 상한</b> — 패널 내용 높이에서 탐색·정보·요약 막대, 표 구분선, 표 머리, 표 머리글 행, 행 6개를 뺀 나머지'),
        (top + 52, '<b>줄어드는 것은 근거 상자뿐</b> — 줄이 넘치면 높이를 1~12줄로 고정하고 안에서 흘린다. 흘림 막대는 넘칠 때만 서고 위·아래 그림자가 "더 있다"를 알린다'),
        (top + 146, '이름·경로·수치·단추 줄은 줄이지 않는다. 판정의 첫 줄(규칙 ID와 조건)은 상자 맨 위라 흘리지 않아도 보인다'),
        (top + 214, '<b>표는 머리글과 행 6개 이상</b> — 이 그림은 6행 넘게 보인다'),
        (top + 262, '1280×800에서는 근거가 다 들어 흘림 창이 서지 않는다(MainV2)'),
        (top + 298, '근거 상자 Tab 자리는 넘칠 때만 선다. 선택을 바꾸면 흘린 자리는 처음으로 돌아간다'),
    ]
    note_html = ''.join(f'<div class="cnote" style="top:{y}px">{text}</div>' for y, text in notes)
    outline_top = CARD_TOP + 12 + 20 + 8 + 18 + 8 + 34 + 8
    return f'''<div class="root">
<div class="scp" style="left:12px;top:12px;position:absolute;font-size:11px;color:@fg2@"><b style="color:@fg@">창 최소 크기(960×600)에서 후보를 고른 화면</b> · 오른쪽 패널 420, 사용자 규칙이 있는 평소 실행(설정 막대 없음)</div>
{window()}
<div class="cnl" style="left:{PANEL_LEFT + 14}px;top:{outline_top}px;width:392px;height:{VISIBLE * 17 + 14}px"></div>
{note_html}
</div>'''


if __name__ == '__main__':
    write_board('Compact960', '창 최소 크기 — 상세 카드의 근거 상자 흘림과 표 6행', CSS, body(), PAL)
    shoot('Compact960')
    print('ok')
