# WorkspacesV2 보드: 폴더 열기(여러 작업 영역)의 메인. 사이드바에 찾은 작업 영역, 크기 지도 첫 단계는 작업 영역 칸.
from kit import KIT_CSS, MONO, PAL, PAL_LIGHT, ci, shoot, write_board
from common import caption, menu_bar
import main_v2
from main_v2 import GAP, build_tree_children, legend_chip, node, render, size_text, squarify, text_width

KIND = {
    'cmake': ('EB6D', 'CMake'),
    'vs': ('EBD2', 'VS'),
    'repo': ('EA62', '저장소'),
}
KIND_FULL = {'cmake': 'CMake 작업 영역', 'vs': 'Visual Studio 작업 영역', 'repo': '저장소'}

CSS = main_v2.CSS + KIT_CSS + '''
.qside{width:248px;flex:none;box-sizing:border-box;border-right:1px solid @div@;background:@surf@;display:flex;flex-direction:column;min-height:0}
.qsh2{height:36px;flex:none;display:flex;align-items:center;gap:6px;padding:0 6px 0 12px}
.qwr{height:42px;margin:0 6px;padding:0 8px;border-radius:4px;display:flex;flex-direction:column;justify-content:center;gap:3px}
.qwr.sel{background:@accsel@;box-shadow:inset 3px 0 0 @acc@}
.qwr.hv{background:@hov@}
.qwr .w1{display:flex;align-items:center;gap:6px;white-space:nowrap}
.qwr .w1 .ci{font-size:14px;color:@fg2@;flex:none}
.qwr .w1 b{font-weight:600;overflow:hidden;text-overflow:ellipsis}
.qwr .w1 .k{font-size:11px;color:@fg2@}
.qwr .w1 .z{margin-left:auto;padding-left:6px}
.qwr .w2{display:flex;align-items:center;gap:6px;font-size:11px;color:@fg2@;white-space:nowrap;padding-left:20px}
.qwr .w2 .tr{width:72px;height:4px;flex:none;display:block;position:relative}
.qwr .w2 .tr i{position:absolute;left:0;top:0;height:4px;border-radius:2px;display:block}
.qwr .w2 .ck{margin-left:auto;display:flex;align-items:center;gap:3px}
.qwr .w2 .ck .ci{font-size:12px;color:@acchi@}
.qws{background:transparent;border:1px solid @inbd@}
.qws .ci{font-size:12px;vertical-align:-2px;color:@fg2@}
.qout{background:transparent;border:1px dashed @inbd@;color:@fg2@}
.qtri{width:16px;height:16px;display:inline-flex;align-items:center;justify-content:center;color:@fg2@;flex:none}
.row.grp{font-weight:600}
.row.grp .n span{font-weight:400;color:@fg2@}
.row .n.ind{padding-left:16px}
'''

# (이름, 종류, 전체 MB, 산출물 MB, 체크 MB, 후보 수)
WORKSPACES = [
    ('luil', 'cmake', 18600, 15000, 7000, 12),
    ('ahc-audio-manager', 'cmake', 5100, 3300, 2900, 2),
    ('ahc', 'vs', 4600, 2400, 1800, 3),
    ('ahc-video-nodes', 'cmake', 3900, 2600, 2100, 2),
    ('workspace-cleaner', 'cmake', 3800, 3100, 2200, 4),
    ('cyella', 'cmake', 2400, 1739, 925, 4),
    ('legacy-tools', 'vs', 2200, 900, 0, 2),
    ('ai-post-skill', 'repo', 1400, 0, 0, 0),
    ('bench-data', 'cmake', 1200, 600, 600, 1),
    ('homepage', 'repo', 1100, 0, 0, 0),
    ('scratch-ui', 'vs', 500, 300, 300, 1),
    ('dotfiles', 'repo', 300, 0, 0, 0),
]
OUTSIDE = [('downloads', 2200), ('notes', 600), ('_archive', 300)]
TOTAL = sum(item[2] for item in WORKSPACES) + sum(item[1] for item in OUTSIDE)
ARTIFACT = sum(item[3] for item in WORKSPACES)
CHECKED = sum(item[4] for item in WORKSPACES)


def clear_marks(items):
    for item in items:
        item.pop('select', None)
        item.pop('hover', None)
        clear_marks(item['children'])
    return items


def tree(scale, seed, deps=True):
    return build_tree_children(scale, seed, deps)


def contents(name):
    """작업 영역 칸 안쪽이다. 첫 단계 아래는 한 작업 영역을 열었을 때와 같은 규칙으로 그린다."""
    git = lambda size: node('.git', size, 'p', lock=True)  # noqa: E731
    if name == 'luil':
        build = clear_marks(main_v2.scene())
        third = node('third_party', 1900, 'o', [node('skia-prep', 629, 'd'), node('skia-prep-archives', 170, 'd'), node('skia', 700, 'o'), node('webview2', 401, 'o')])
        return [node('build', 14900, 'o', build), third, git(1600), node('src', 80, 'o'), node('include', 40, 'o'), node('tests', 30, 'o'), node('docs', 30, 'o'), node('demo', 20, 'o')]
    if name == 'ahc-audio-manager':
        return [node('build', 2900, 'o', [node('vs2026', 2900, 'c', tree(0.69, 61), check=True)]), node('third_party', 700, 'o', [node('skia-prep', 400, 'd'), node('json', 300, 'o')]), git(900), node('src', 400, 'o'), node('assets', 200, 'o')]
    if name == 'ahc':
        return [node('x64', 1800, 'o', [node('Debug', 1100, 'h', check=True), node('Release', 700, 'h', check=True)]), node('.vs', 600, 'm'), git(800), node('src', 900, 'o'), node('packages', 500, 'o')]
    if name == 'ahc-video-nodes':
        return [node('build', 2600, 'o', [node('vs2026', 2100, 'c', tree(0.5, 67, deps=False), check=True), node('bench', 500, 'm')]), git(700), node('assets', 400, 'o'), node('src', 200, 'o')]
    if name == 'workspace-cleaner':
        luil = node('luil', 1200, 'p', [node('skia-prep', 629, 'd'), node('skia-prep-archives', 170, 'd'), node('src', 401, 'o')], lock=True)
        return [node('build', 2300, 'o', [node('vs2026', 2200, 'c', tree(0.524, 71, deps=False), check=True), node('probe', 100, 'm')]), node('third_party', 1200, 'o', [luil]), git(200), node('src', 100, 'o')]
    if name == 'cyella':
        luil = node('luil', 867, 'p', [node('skia-prep', 629, 'd'), node('skia-prep-archives', 170, 'd'), node('src', 68, 'o')], lock=True)
        return [node('build', 925, 'o', [node('vs2026', 925, 'c', tree(0.22, 73, deps=False), check=True)]), node('third_party', 867, 'o', [luil]), git(520), node('src', 73, 'o'), node('bin', 15, 'm')]
    if name == 'legacy-tools':
        return [node('src', 1000, 'o'), node('Debug', 500, 'm'), node('Release', 400, 'm'), git(300)]
    if name == 'ai-post-skill':
        return [node('data', 600, 'o'), git(400), node('src', 400, 'o')]
    if name == 'bench-data':
        return [node('build', 600, 'c', check=True), node('data', 500, 'o'), git(100)]
    if name == 'homepage':
        return [node('public', 500, 'o'), git(300), node('src', 300, 'o')]
    if name == 'scratch-ui':
        return [node('x64', 300, 'o', [node('Debug', 300, 'h', check=True)]), node('src', 150, 'o'), git(50)]
    return [node('home', 200, 'o'), git(100)]


def percent(part, whole):
    return round(part * 100 / whole) if whole else 0


def workspace_header(name, kind, total, artifact, w):
    glyph, short = KIND[kind]
    size = size_text(total)
    label = f'{ci(glyph, 12)} <b>{name}</b>'
    used = 18 + text_width(name, True)
    ratio = f'산출물 {percent(artifact, total)}%' if artifact else '산출물 없음'
    if w >= used + text_width(f' {size} · {short} · {ratio}') + 16:
        label += f' <span>{size} · {short} · {ratio}</span>'
    elif w >= used + text_width(' ' + size) + 12:
        label += f' <span>{size}</span>'
    return label


def treemap(width, height):
    cells = []
    spots = {}
    top = [(item, 'ws') for item in WORKSPACES] + [(item, 'out') for item in OUTSIDE]
    sizes = [item[2] if kind == 'ws' else item[1] for item, kind in top]
    rects = squarify(sizes, 0, 0, width + GAP, height + GAP)
    for (item, kind), (rx, ry, rw, rh) in zip(top, rects):
        x0, y0 = round(rx), round(ry)
        w, h = round(rx + rw) - GAP - x0, round(ry + rh) - GAP - y0
        if kind == 'out':
            name, size = item
            start = len(cells)
            render(node(name, size, 'o', note='작업 영역 밖'), x0, y0, w, h, cells, 'o')
            cells[start] = cells[start].replace('class="t o"', 'class="t o qout"', 1).replace('role="listitem" aria-label="' + name, 'role="listitem" aria-label="작업 영역 밖 ' + name, 1)
            continue
        name, wkind, total, artifact, checked, count = item
        spots[name] = (x0, y0, w, h)
        start = len(cells)
        render(node(name, total, 'o', contents(name)), x0, y0, w, h, cells, 'o')
        label = workspace_header(name, wkind, total, artifact, w) if w >= 48 and h >= 15 else ''
        access = f'{name} {size_text(total)}, {KIND_FULL[wkind]}, 산출물 {size_text(artifact)}'
        cells[start] = f'<div class="t qws" role="listitem" aria-label="{access}" style="left:{x0}px;top:{y0}px;width:{w}px;height:{h}px">{label}</div>'
    return '\n'.join(cells), spots


def side_row(name, kind, total, artifact, checked, count, largest):
    glyph, short = KIND[kind]
    track = max(4, round(72 * total / largest))
    fill = round(track * artifact / total) if total else 0
    ratio = f'산출물 {percent(artifact, total)}%' if artifact else '산출물 없음'
    check_part = f'<span class="ck" title="체크 {size_text(checked)}">{ci("EAB2", 12)}{size_text(checked)}</span>' if checked else '<span class="ck" title="체크한 항목이 없습니다">—</span>'
    cls = 'qwr' + ('' if artifact else ' none')
    access = f'{name}, {KIND_FULL[kind]}, 전체 {size_text(total)}, 산출물 {size_text(artifact)} {percent(artifact, total)}%, 체크 {size_text(checked)}'
    return f'''<div class="{cls}" role="option" aria-selected="false" aria-label="{access}" title="S:\\Lusain\\{name} — {KIND_FULL[kind]} · 후보 {count}개">
<div class="w1">{ci(glyph, 14)}<b>{name}</b><span class="k">{short}</span><span class="z">{size_text(total)}</span></div>
<div class="w2"><span class="tr" role="img" aria-label="전체 크기 막대, 산출물 {percent(artifact, total)}%"><i style="width:{track}px;background:@inbd@"></i><i style="width:{fill}px;background:@acc@"></i></span><span>{ratio}</span>{check_part}</div>
</div>'''


def mid(name, limit):
    if len(name) <= limit:
        return name
    head = (limit - 1) // 2 - 1
    return name[:head] + '…' + name[-(limit - 1 - head):]


def group_row(name, count, size, state, expanded=True):
    box = {'on': '<span class="cb on" role="checkbox" aria-checked="true" aria-label="%s 모두 체크">%s</span>' % (name, ci('EAB2')),
           'mx': '<span class="cb mx" role="checkbox" aria-checked="mixed" aria-label="%s 모두 체크"></span>' % name,
           'off': '<span class="cb" role="checkbox" aria-checked="false" aria-label="%s 모두 체크"></span>' % name}[state]
    tri = ci('EAB4', 12) if expanded else ci('EAB6', 12)
    return f'''<div class="row grp" role="row" aria-expanded="{"true" if expanded else "false"}" aria-level="1">
{box}
<span class="n" style="display:flex;align-items:center;gap:2px"><i class="qtri" aria-hidden="true">{tri}</i>{name}&nbsp;<span>{count}개</span></span>
<span class="sz">{size}</span>
<span></span><span></span><span></span>
</div>'''


def child_row(checked, name, size, bar, bar_color, grade, grade_color, cost, cost_color, rule, note=''):
    box = '<span class="cb on" role="checkbox" aria-checked="true" aria-label="%s 체크">%s</span>' % (name, ci('EAB2')) if checked else '<span class="cb" role="checkbox" aria-checked="false" aria-label="%s 체크"></span>' % name
    note_part = f' <span style="color:@fg2@">— {note}</span>' if note else ''
    return f'''<div class="row" role="row" aria-level="2">
{box}
<span class="n ind" title="{name}">{mid(name, 20)}{note_part}</span>
<span class="sz"><i style="width:{bar}px;background:{bar_color}"></i>{size}</span>
<span class="g" style="color:{grade_color}">{grade}</span><span class="g" style="color:{cost_color}">{cost}</span><span class="r">{rule}</span>
</div>'''


def body():
    tools = f'''<span style="font-size:11px;color:@fg2@;margin-right:6px" title="마지막 스캔 14:32 · 11.4초">방금 스캔</span>
<button class="ib" aria-label="다시 스캔" title="다시 스캔 (F5)">{ci('EB37')}</button>
<button class="ib" aria-label="규칙·예외 관리" title="규칙·예외 관리 (Ctrl+Shift+R)">{ci('EB12')}</button>
<button class="ib on" aria-label="작업 영역 목록" aria-pressed="true" title="작업 영역 목록 (Ctrl+Shift+B)">{ci('EBF3')}</button>
<button class="ib on" aria-label="오른쪽 패널" aria-pressed="true" title="오른쪽 패널 (Ctrl+B)">{ci('EBF4')}</button>
<button class="ib" aria-label="설정" title="설정 (Ctrl+,)">{ci('EB51')}</button>'''
    chips = '\n'.join([
        legend_chip('c', '확실', '15.5 GB', '확실 — 마커로 확인한 빌드 트리. 누르면 이 분류만 강조합니다 (Ctrl+1)'),
        legend_chip('h', '후보', '7.4 GB', '후보 — 근거가 충분한 산출물. 누르면 이 분류만 강조합니다 (Ctrl+2)'),
        legend_chip('m', '검토', '3.4 GB', '검토 — 직접 확인이 필요한 폴더. 누르면 이 분류만 강조합니다 (Ctrl+3)'),
        legend_chip('d', '의존성', '3.7 GB', '의존성 — 다시 받아야 하는 캐시. 누르면 이 분류만 강조합니다 (Ctrl+4)'),
        legend_chip('p', '보호', '14.2 GB', '보호 — 지우지 않는 곳. 누르면 이 분류만 강조합니다 (Ctrl+5)'),
        legend_chip('o', '기타', '', '기타 — 소스와 그 밖의 파일. 누르면 이 분류만 강조합니다 (Ctrl+6)'),
    ])
    largest = max(item[2] for item in WORKSPACES)
    rows = '\n'.join(side_row(*item, largest) for item in WORKSPACES)
    cells, spots = treemap(610, 648)
    tx, ty, tw, th = spots['ahc']
    table = '\n'.join([
        group_row('luil', 12, '15.0 GB', 'mx'),
        child_row(True, 'build\\vs2026', '4.2 GB', 36, '@barc@', 'C', '@gradec@', 'R1', '@fg2@', 'CM-01'),
        child_row(True, 'build\\video-vs', '2.6 GB', 22, '@barc@', 'C', '@gradec@', 'R1', '@fg2@', 'CM-01'),
        child_row(False, 'build\\wt-nodes\\build\\vs2026-tests', '2.3 GB', 20, '@barh@', 'H', '@warn@', 'R1', '@fg2@', 'CM-01'),
        child_row(False, 'build\\wt-merge\\build\\vs2026', '1.9 GB', 16, '@barh@', 'H', '@warn@', 'R1', '@fg2@', 'CM-01'),
        child_row(False, 'build\\wt-mac\\build\\vs2026', '900 MB', 8, '@barh@', 'H', '@warn@', 'R1', '@fg2@', 'CM-01'),
        child_row(False, 'build\\wt-nodes\\build\\video-benchmark', '780 MB', 7, '@barh@', 'A', '@fg2@', 'R3', '@fg2@', 'CM-06'),
        child_row(False, 'third_party\\skia-prep', '629 MB', 5, '@bard@', 'H', '@warn@', 'R2', '@warn@', 'OT-08'),
        child_row(False, 'build\\video-benchmark', '540 MB', 5, '@barh@', 'A', '@fg2@', 'R3', '@fg2@', 'CM-06'),
        child_row(False, 'build\\wt-nodes\\third_party\\skia-prep', '517 MB', 4, '@bard@', 'H', '@warn@', 'R2', '@warn@', 'OT-08'),
        child_row(False, 'build\\wt-merge\\third_party\\skia-prep', '336 MB', 3, '@bard@', 'H', '@warn@', 'R2', '@warn@', 'OT-08'),
        child_row(False, 'third_party\\skia-prep-archives', '170 MB', 2, '@bard@', 'H', '@warn@', 'R2', '@warn@', 'OT-08'),
        child_row(True, 'build\\out', '160 MB', 2, '@barh@', 'H', '@warn@', 'R1', '@fg2@', 'US-1'),
        group_row('ahc-audio-manager', 2, '3.3 GB', 'mx'),
        child_row(True, 'build\\vs2026', '2.9 GB', 25, '@barc@', 'C', '@gradec@', 'R1', '@fg2@', 'CM-01'),
        child_row(False, 'third_party\\skia-prep', '400 MB', 3, '@bard@', 'H', '@warn@', 'R2', '@warn@', 'OT-08'),
        group_row('workspace-cleaner', 4, '3.1 GB', 'mx', expanded=False),
        group_row('ahc-video-nodes', 2, '2.6 GB', 'mx', expanded=False),
        group_row('ahc', 3, '2.4 GB', 'mx', expanded=False),
    ])
    return f'''<div class="root">

{caption('Workspace Cleaner — Lusain')}

{menu_bar(tools)}

<!-- 탐색 막대: 32. 맨 위 단계에서는 경로 뒤에 머리 요약을 둔다 -->
<div class="nav">
<button class="ib off" disabled aria-label="뒤로" title="뒤로 (Alt+←) — 갈 곳이 없습니다">{ci('EA9B')}</button>
<button class="ib off" disabled aria-label="앞으로" title="앞으로 (Alt+→) — 갈 곳이 없습니다">{ci('EA9C')}</button>
<button class="ib off" disabled aria-label="위로" title="위로 (Alt+↑) — 연 폴더입니다" style="margin-right:4px">{ci('EAA1')}</button>
<nav aria-label="경로" style="display:flex;align-items:center;min-width:0">
<span class="seg cur" aria-current="location" aria-label="Lusain · 현재 위치" style="display:flex;align-items:center;gap:5px">{ci('EBDF', 14, '@fg2@')}Lusain</span>
<span class="chv" role="button" aria-label="Lusain · 작업 영역" title="Lusain · 작업 영역 고르기">{ci('EAB6', 14)}</span>
</nav>
<span role="status" style="color:@fg2@;font-size:11px;margin-left:6px;white-space:nowrap" title="S:\\Lusain 아래에서 찾은 작업 영역과 그 합계입니다">작업 영역 <b style="color:@fg@;font-weight:600">12개</b> · 전체 <b style="color:@fg@;font-weight:600">{size_text(TOTAL)}</b> · 산출물 <b style="color:@fg@;font-weight:600">{size_text(ARTIFACT)}</b></span>
<div style="flex:1;min-width:8px"></div>
<div role="group" aria-label="분류 강조" style="display:flex;align-items:center;gap:4px">
{chips}
</div>
</div>

<!-- 본문: 664 -->
<div style="flex:1;display:flex;min-height:0">

<!-- 사이드바: 248. 찾은 작업 영역 목록 -->
<aside class="qside" aria-label="작업 영역 목록">
<div class="qsh2">
<div style="font-weight:600">작업 영역</div>
<span class="qbd" title="찾은 작업 영역 12개">12</span>
<div style="flex:1"></div>
<button class="ib" aria-label="정렬" aria-haspopup="true" title="정렬 — 크기 큰 순 (이름 · 산출물 · 체크 · 종류로 바꿀 수 있습니다)">{ci('EB55')}</button>
<button class="ib" aria-label="작업 영역 목록 접기" title="작업 영역 목록 접기 (Ctrl+Shift+B)">{ci('EBF3')}</button>
</div>
<div style="padding:0 8px 6px"><div class="qin ph" role="search" style="height:26px" title="이름으로 작업 영역을 거릅니다">{ci('EA6D', 14)}<span aria-label="작업 영역 찾기">작업 영역 찾기</span></div></div>
<div role="listbox" aria-label="작업 영역" style="flex:1;min-height:0;overflow:hidden;display:flex;flex-direction:column">
<div class="qwr sel" role="option" aria-selected="true" aria-label="전체, 작업 영역 12개, {size_text(TOTAL)}, 산출물 {size_text(ARTIFACT)}, 체크 {size_text(CHECKED)}" title="S:\\Lusain — 모든 작업 영역의 후보를 함께 봅니다">
<div class="w1">{ci('EBDF', 14)}<b>전체</b><span class="k">S:\\Lusain</span><span class="z">{size_text(TOTAL)}</span></div>
<div class="w2"><span class="tr" role="img" aria-label="전체 크기 막대, 산출물 {percent(ARTIFACT, TOTAL)}%"><i style="width:72px;background:@inbd@"></i><i style="width:{round(72 * ARTIFACT / TOTAL)}px;background:@acc@"></i></span><span>산출물 {percent(ARTIFACT, TOTAL)}%</span><span class="ck" title="체크 {size_text(CHECKED)}">{ci('EAB2', 12)}{size_text(CHECKED)}</span></div>
</div>
<div role="separator" style="height:1px;background:@div@;margin:4px 12px"></div>
{rows}
</div>
<div style="flex:none;border-top:1px solid @div@;padding:6px 12px 7px;font-size:11px;line-height:16px;color:@fg2@">
<div style="display:flex;align-items:center;gap:6px;white-space:nowrap">{ci('EA83', 14, '@fg2@')}<span>작업 영역 밖 3곳</span><span style="margin-left:auto">{size_text(sum(item[1] for item in OUTSIDE))}</span></div>
</div>
</aside>

<!-- 크기 지도: 첫 단계는 작업 영역 칸. 작업 영역 밖 폴더는 흐리게 -->
<div role="list" aria-label="크기 지도" style="flex:1;position:relative;margin:8px">
{cells}
<div aria-hidden="true" style="position:absolute;left:{tx}px;top:{ty}px;width:{tw}px;height:{th}px;box-sizing:border-box;border:2px solid @ring@;border-radius:2px;pointer-events:none"></div>
<div role="tooltip" style="position:absolute;left:{tx + 96}px;top:{ty + 112}px;width:264px;box-sizing:border-box;background:@tipbg@;border:1px solid @tipbd@;border-radius:2px;padding:6px 8px;font-size:11px;line-height:16px;box-shadow:0 4px 12px @shadow@">
<div><b style="font-weight:600">ahc</b> · 4.6 GB</div>
<div style="color:@fg2@">Visual Studio 작업 영역 · 후보 3개</div>
<div style="color:@fg2@">산출물 2.4 GB (52%) · 체크 1.8 GB</div>
</div>
</div>

<!-- 분할 손잡이: 6 -->
<div role="separator" aria-orientation="vertical" aria-label="패널 폭 조절" title="끌어서 패널 폭 조절 · 두 번 눌러 처음 폭으로" style="width:6px;flex:none;border-left:1px solid @div@"></div>

<!-- 오른쪽 패널: 400 (사용자가 줄인 폭) -->
<div style="width:400px;flex:none;background:@surf@;display:flex;flex-direction:column;min-height:0">

<!-- 상세 카드: 고른 것이 없으면 연 폴더 요약 -->
<section aria-label="선택한 항목" style="padding:12px 14px;border-bottom:1px solid @div@;display:flex;flex-direction:column;gap:8px">
<div style="display:flex;align-items:center;gap:6px;height:20px">
<div style="font-size:13px;font-weight:600;margin-right:2px">Lusain</div>
<span class="bd" style="background:@inbg@;color:@fg2@">여러 작업 영역</span>
<span class="bd" style="background:@inbg@;color:@fg2@" title="CMake 6 · Visual Studio 3 · 저장소 3">CMake 6 · VS 3 · 저장소 3</span>
</div>
<div style="display:flex;align-items:center;gap:2px;color:@fg2@;font-size:11px;height:22px;margin:-2px 0">
<span style="flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap" title="S:\\Lusain">S:\\Lusain</span>
<button class="ib" style="width:22px;height:22px" aria-label="경로 복사" title="경로 복사 (Ctrl+Shift+C)">{ci('EBCC', 14)}</button>
<button class="ib" style="width:22px;height:22px" aria-label="탐색기에서 보기" title="탐색기에서 보기 (Ctrl+Shift+E)">{ci('EB14', 14)}</button>
</div>
<div style="display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:8px">
<div><div class="kv">작업 영역</div><div>12개</div></div>
<div><div class="kv">전체</div><div>{size_text(TOTAL)}</div></div>
<div><div class="kv">산출물</div><div>{size_text(ARTIFACT)}</div></div>
<div><div class="kv">작업 영역 밖</div><div>3.1 GB</div></div>
</div>
<div style="display:flex;align-items:flex-start;gap:6px;font-size:11px;line-height:16px;color:@fg2@">{ci('EA74', 14, '@fg2@', 'margin-top:1px')}<span>작업 영역을 누르면 그 안의 후보만 봅니다. 작업 영역 밖 폴더는 판정하지 않습니다.</span></div>
</section>

<!-- 표 머리 막대: 36 -->
<div style="display:flex;align-items:center;height:36px;flex:none;padding:0 8px 0 14px;gap:6px">
<div style="font-weight:600">산출물 후보</div>
<span class="bd" style="background:@inbg@;color:@fg2@;margin-right:4px" title="후보 31개 · 작업 영역 9곳">31</span>
<div role="search" style="flex:1;height:26px;box-sizing:border-box;border:1px solid @inbdx@;border-radius:3px;background:@inbg@;display:flex;align-items:center;gap:5px;padding:0 8px;color:@fg3@" title="이름이나 경로로 거릅니다 (Ctrl+F)">
{ci('EA6D', 14)}<span aria-label="산출물 찾기" style="flex:1">이름·경로 찾기 (Ctrl+F)</span>
</div>
<button class="ib" aria-label="분류 거르기" aria-haspopup="true" title="분류 거르기 — 모든 분류를 보이는 중">{ci('EAF1')}</button>
<button class="ib on" aria-label="보호 행 숨기기" aria-pressed="true" title="보호 행 숨기기 — 켜짐 (Ctrl+H)">{ci('EA75')}</button>
</div>

<!-- 산출물 표: 작업 영역마다 묶음 행(세 상태 체크), 그 아래 후보 -->
<div role="treegrid" aria-label="산출물 후보" style="flex:1;min-height:0;overflow:hidden;position:relative">
<div class="row hd" role="row">
<span class="hm" style="border-left:0"><span class="cb mx" role="checkbox" aria-checked="mixed" aria-label="모두 체크" title="모두 체크 — 지금 31개 중 11개"></span></span>
<span>이름</span>
<span class="he" aria-sort="descending" title="크기 — 큰 것부터. 묶음도 그 안의 행도 같은 순서입니다">크기{ci('EAB4', 12)}</span>
<span class="hm" title="신뢰도 등급">등급</span><span class="hm" title="재생성 비용">비용</span><span title="판정한 규칙">규칙</span>
</div>
{table}
<div aria-hidden="true" style="position:absolute;right:2px;top:30px;width:6px;height:230px;border-radius:3px;background:@inbd@;opacity:.6"></div>
</div>
</div>
</div>

<!-- 상태·요약 막대: 40 -->
<div class="sum" role="status" style="height:40px;flex:none;border-top:1px solid @div@;background:@cap@;display:flex;align-items:center;gap:18px;padding:0 12px 0 14px;white-space:nowrap">
<div><span>전체</span> <b>{size_text(TOTAL)}</b> <span>· 작업 영역 12개 · 파일 612,300개</span></div>
<div><span>산출물</span> <b>{size_text(ARTIFACT)}</b> <span>({percent(ARTIFACT, TOTAL)}%)</span></div>
<div style="display:flex;align-items:center;gap:8px"><span>체크</span> <b>{size_text(CHECKED)}</b> <span>· 11개 · 작업 영역 8곳</span>
<i role="img" aria-label="산출물 가운데 체크한 비율 {percent(CHECKED, ARTIFACT)}%" style="width:160px;height:6px;border-radius:3px;background:@inbg@;display:inline-block;position:relative;overflow:hidden"><i style="position:absolute;left:0;top:0;bottom:0;width:{percent(CHECKED, ARTIFACT)}%;background:@acc@"></i></i>
</div>
<div style="flex:1"></div>
<div style="display:flex;align-items:center;gap:8px" title="S: 드라이브 — 931 GB 가운데 41.2 GB 남음. 휴지통을 비워야 공간이 늘어납니다">
{ci('EACE', 14, '@fg2@')}<span>S: 남은 공간</span> <b>41.2 GB</b>
<i role="img" aria-label="S: 드라이브 사용량 96%" style="width:72px;height:6px;border-radius:3px;background:@inbg@;display:inline-block;position:relative;overflow:hidden"><i style="position:absolute;left:0;top:0;bottom:0;width:96%;background:@warn@"></i></i>
</div>
<button style="height:28px;border:0;border-radius:3px;background:@errsoft@;color:@errfg@;font:inherit;padding:0 12px;display:flex;align-items:center;gap:6px" title="체크한 11개 항목을 휴지통으로 옮깁니다 (Ctrl+Shift+Delete)">{ci('EA81', 14)}휴지통으로 이동…</button>
</div>
</div>'''


if __name__ == '__main__':
    print(TOTAL, ARTIFACT, CHECKED)
    content = body()
    write_board('WorkspacesV2', '여러 작업 영역 v0.2 — 폴더 열기의 메인', CSS, content, PAL)
    write_board('WorkspacesV2Light', '여러 작업 영역 v0.2 — 폴더 열기의 메인 (라이트)', CSS, content, PAL_LIGHT)
    shoot('WorkspacesV2')
    shoot('WorkspacesV2Light')
    print('ok')
