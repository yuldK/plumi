# MainV2 / MainV2Light 보드. 같은 본문을 팔레트만 바꿔 두 번 쓴다.
import random

from common import CHROME_CSS, DARK, LIGHT, caption, ci, menu_bar, shoot, write_board

GAP = 2
HEADER = 18


def size_text(mb):
    if mb >= 1000:
        return f'{mb / 1000:.1f} GB'
    if mb >= 10:
        return f'{mb:.0f} MB'
    return f'{mb:.1f} MB'


def text_width(text, bold=False):
    width = 0.0
    for ch in text:
        if ord(ch) > 0x2E80:
            width += 11.0
        elif ch in ' .·':
            width += 3.2
        else:
            width += 6.1
    return width * (1.07 if bold else 1.0)


def node(name, size, cls=None, children=None, **flags):
    return {'name': name, 'size': size, 'cls': cls, 'children': children or [], **flags}


def files(total, seed, names):
    """빌드 중간 폴더 안의 파일들이다. 큰 것 몇 개와 긴 꼬리로 나눈다."""
    rng = random.Random(seed)
    out = []
    left = total
    for index, name in enumerate(names):
        part = total * (0.34 if index == 0 else 0.09 / (index ** 0.5))
        out.append(node(name, part))
        left -= part
    while left > total * 0.004:
        part = min(left, total * rng.uniform(0.006, 0.03))
        out.append(node('', part))
        left -= part
    return out


def build_tree_children(scale, seed, deps=True):
    """CMake 빌드 트리 안쪽이다. 여러 단계가 자연스럽게 나오게 실제 꼴을 흉내 낸다."""
    debug = node('Debug', 1180 * scale, None, files(1180 * scale, seed, ['luil.pdb', 'vc143.pdb', 'ui_interaction.obj', 'text_layout.obj', 'table_element.obj', 'menu_element.obj']))
    release = node('Release', 700 * scale, None, files(700 * scale, seed + 1, ['luil.pdb', 'luil.lib', 'ui_interaction.obj']))
    luil_dir = node('luil.dir', 1880 * scale, None, [debug, release])
    src = node('src', 2100 * scale, None, [luil_dir, node('demo.dir', 160 * scale, None, files(160 * scale, seed + 2, ['demo.pdb'])), node('CMakeFiles', 40 * scale), node('x64', 20 * scale)])
    skia = node('skia.dir', 820 * scale, None, [node('Debug', 520 * scale, None, files(520 * scale, seed + 3, ['skia.pdb', 'SkCanvas.obj'])), node('Release', 300 * scale, None, files(300 * scale, seed + 4, ['skia.lib']))])
    third = node('third_party', 1200 * scale, None, [skia, node('webview2.dir', 240 * scale, None, files(240 * scale, seed + 5, ['loader.pdb'])), node('json.dir', 80 * scale), node('CMakeFiles', 60 * scale)])
    tests = node('tests', 520 * scale, None, [node('Debug', 330 * scale, None, files(330 * scale, seed + 6, ['luil_tests.pdb', 'luil_tests.exe'])), node('Release', 190 * scale, None, files(190 * scale, seed + 7, ['luil_tests.exe']))])
    out = [src, third, tests]
    if deps:
        out.append(node('_deps', 310 * scale, 'd', [
            node('catch2-src', 120 * scale, 'p', lock=True), node('catch2-build', 90 * scale, 'd2'),
            node('json-src', 60 * scale, 'p', lock=True), node('json-build', 40 * scale, 'd2')]))
    out += [node('.vs', 40 * scale), node('CMakeFiles', 20 * scale), node('x64', 10 * scale)]
    return out


def worktree(name, build_children, skia, third_total, rest):
    spare = third_total - skia
    inside = [node('nlohmann-json', spare * 0.5, 'o'), node('catch2', spare * 0.3, 'o'), node('webview2', spare * 0.2, 'o')]
    if skia > 0:
        inside.insert(0, node('skia-prep', skia, 'd'))
    third = node('third_party', third_total, 'o', inside)
    others = [node('src', rest * 0.45, 'o'), node('include', rest * 0.2, 'o'), node('tests', rest * 0.15, 'o'), node('docs', rest * 0.12, 'o'), node('demo', rest * 0.08, 'o')]
    build = node('build', sum(child['size'] for child in build_children), 'o', build_children)
    return node(name, build['size'] + third['size'] + rest, 'p', [build, third] + others, lock=True, note='worktree 경계')


def scene():
    """luil 작업 영역을 `build`로 확대한 화면이다. 크기는 MB다."""
    vs2026 = node('vs2026', 4200, 'c', build_tree_children(1.0, 11), check=True, note='CMake 빌드 트리')
    video_vs = node('video-vs', 2600, 'c', build_tree_children(0.619, 23), check=True, note='CMake 빌드 트리')
    nodes_tests = node('vs2026-tests', 2300, 'h', build_tree_children(0.5476, 31), note='다른 저장소 소속')
    nodes_bench = node('video-benchmark', 780, 'm', select=True)
    wt_nodes = worktree('wt-nodes', [nodes_tests, nodes_bench], 517, 640, 180)
    wt_merge = worktree('wt-merge', [node('vs2026', 1900, 'h', build_tree_children(0.4524, 47, deps=False), note='다른 저장소 소속')], 336, 420, 80)
    wt_mac = worktree('wt-mac', [node('vs2026', 900, 'h', build_tree_children(0.2143, 53, deps=False))], 0, 180, 20)
    bench = node('video-benchmark', 540, 'm')
    out = node('out', 160, 'h', check=True, hover=True)
    return [vs2026, wt_nodes, video_vs, wt_merge, wt_mac, bench, out]


def squarify(sizes, x, y, w, h):
    total = sum(sizes)
    if total <= 0 or w <= 0 or h <= 0:
        return [(x, y, 0, 0)] * len(sizes)
    unit = w * h / total
    areas = [value * unit for value in sizes]
    rects = []
    index = 0

    def worst(row, short):
        total_row = sum(row)
        return max(max(short * short * item / (total_row * total_row), total_row * total_row / (short * short * item)) for item in row)

    while index < len(areas):
        short = min(w, h)
        row = [areas[index]]
        last = index + 1
        while last < len(areas) and worst(row + [areas[last]], short) <= worst(row, short):
            row.append(areas[last])
            last += 1
        total_row = sum(row)
        if w >= h:
            strip = total_row / h
            top = y
            for item in row:
                rects.append((x, top, strip, item / strip))
                top += item / strip
            x += strip
            w -= strip
        else:
            strip = total_row / w
            left = x
            for item in row:
                rects.append((left, y, item / strip, strip))
                left += item / strip
            y += strip
            h -= strip
        index = last
    return rects


INNER = {'c': 'c2', 'c2': 'c2', 'h': 'h2', 'h2': 'h2', 'd': 'd2', 'd2': 'd2', 'o': 'o', 'p': 'o', 'm': 'm'}


def render(item, x, y, w, h, cells, parent_cls):
    cls = item['cls'] or INNER[parent_cls]
    name = item['name']
    children = sorted(item['children'], key=lambda child: -child['size'])
    # 깊이로 끊지 않는다. 머리 띠 18과 자식 한 칸이 들어갈 자리가 있을 때만 안쪽을 그린다.
    opens = bool(children) and cls != 'm' and w - 6 >= 28 and h - HEADER - 5 >= 20 and (w - 6) * (h - HEADER - 5) >= 1600
    style = f'left:{x}px;top:{y}px;width:{w}px;height:{h}px'
    extra = ''
    if item.get('select'):
        extra += ';box-shadow:0 0 0 2px @acc@'
    if item.get('hover'):
        extra += ';outline:2px solid @ring@;outline-offset:-2px'
    label = ''
    title = ''
    if name and w >= 48 and h >= 15:
        size = size_text(item['size'])
        lock = ci('EA75', 12, extra='vertical-align:-2px') + ' ' if item.get('lock') and w >= 64 else ''
        name_width = text_width(name, True) + (16 if lock else 0)
        tail = ''
        note = item.get('note')
        if note and w >= name_width + text_width(f' {size} · {note}') + 34:
            tail = f' <span>{size} · {note}</span>'
        elif w >= name_width + text_width(' ' + size) + 12:
            tail = f' <span>{size}</span>'
        elif not opens and h >= 32 and w >= name_width + 8:
            tail = f'<br><span>{size}</span>'
        check = ''
        if item.get('check') and w >= name_width + 30:
            check = '<i class="ci ck" aria-label="체크됨">&#xEAB2;</i>'
        label = f'{lock}<b>{name}</b>{tail}{check}'
        title = f' role="listitem" aria-label="{name} {size}"'
    elif w < 12 or h < 12:
        style += ';padding:0'
    cells.append(f'<div class="t {cls}"{title} style="{style}{extra}">{label}</div>')
    if not opens:
        return
    ix, iy, iw, ih = x + 3, y + HEADER + 2, w - 6, h - HEADER - 5
    unit = iw * ih / sum(child['size'] for child in children)
    big = [child for child in children if child['size'] * unit >= 60]
    small = [child for child in children if child['size'] * unit < 60]
    if small:
        big.append(node(f'+{len(small)}', sum(child['size'] for child in small), None, plus=True))
    rects = squarify([child['size'] for child in big], ix, iy, iw + GAP, ih + GAP)
    for child, (rx, ry, rw, rh) in zip(big, rects):
        x0, y0 = round(rx), round(ry)
        x1, y1 = round(rx + rw) - GAP, round(ry + rh) - GAP
        if x1 - x0 < 3 or y1 - y0 < 3:
            continue
        if child.get('plus'):
            inner = INNER[cls]
            centered = f';padding:0;font-size:9px;text-align:center;line-height:{y1 - y0 - 2}px' if x1 - x0 >= 24 and y1 - y0 >= 11 else ';padding:0'
            text = child['name'] if x1 - x0 >= 24 and y1 - y0 >= 11 else ''
            cells.append(f'<div class="t {inner}" style="left:{x0}px;top:{y0}px;width:{x1 - x0}px;height:{y1 - y0}px{centered}">{text}</div>')
            continue
        render(child, x0, y0, x1 - x0, y1 - y0, cells, cls)


def treemap(width, height):
    cells = []
    top = scene()
    rects = squarify([item['size'] for item in top], 0, 0, width + GAP, height + GAP)
    for item, (rx, ry, rw, rh) in zip(top, rects):
        x0, y0 = round(rx), round(ry)
        render(item, x0, y0, round(rx + rw) - GAP - x0, round(ry + rh) - GAP - y0, cells, 'o')
    return '\n'.join(cells)


CSS = CHROME_CSS + '''
.nav{height:32px;flex:none;display:flex;align-items:center;gap:2px;padding:0 8px;border-bottom:1px solid @div@}
.seg{color:@fg2@;padding:3px 6px;border-radius:3px;text-decoration:none;white-space:nowrap}
.seg.cur{color:@fg@;font-weight:600}
.chv{width:16px;height:22px;border-radius:3px;display:flex;align-items:center;justify-content:center;color:@fg3@}
.lg{height:22px;border:1px solid @div@;border-radius:11px;background:transparent;color:@fg2@;font:inherit;font-size:11px;display:flex;align-items:center;gap:5px;padding:0 8px 0 6px;white-space:nowrap}
.lg b{font-weight:400;color:@fg@}
.lg i{width:10px;height:10px;border-radius:2px;box-sizing:border-box;display:inline-block}
.t{position:absolute;box-sizing:border-box;overflow:hidden;text-overflow:ellipsis;border-radius:2px;font-size:11px;line-height:14px;color:@fg@;padding:1px 5px;white-space:nowrap}
.t b{font-weight:600}
.t span{color:@fg2@}
.t .ck{float:right;font-size:14px;margin-right:-2px}
.c{background:@cbg@;border:1px solid @cbd@}
.c2{background:@c2bg@;border:1px solid @c2bd@}
.h{background:@hbg@;border:1px solid @hbd@}
.h2{background:@h2bg@;border:1px solid @h2bd@}
.d{background:@dbg@;border:1px solid @dbd@}
.d2{background:@d2bg@;border:1px solid @d2bd@}
.m{background:repeating-linear-gradient(135deg,@ma@ 0 4px,@mb@ 4px 8px);border:1px solid @mbd@}
.p{background:@pbg@;border:1px dashed @pbd@}
.o{background:@obg@;border:1px solid @obd@}
.bd{font-size:11px;line-height:16px;padding:0 6px;border-radius:8px;display:inline-flex;align-items:center;gap:4px;white-space:nowrap}
.btn{height:28px;border:0;border-radius:3px;background:@inbg@;color:@fg@;font:inherit;padding:0 10px;display:flex;align-items:center;gap:6px;white-space:nowrap}
.btn .ci{font-size:14px;color:@fg2@}
.btn.off,.btn.off .ci{color:@fg3@}
.cb{width:14px;height:14px;box-sizing:border-box;border:1px solid @ctl@;border-radius:3px;display:inline-flex;align-items:center;justify-content:center;flex:none}
.cb.on,.cb.mx{background:@acc@;border-color:@acc@;color:@accfg@}
.cb.on .ci{font-size:12px}
.cb.mx::after{content:"";width:8px;height:2px;background:@accfg@;border-radius:1px}
.row{display:grid;grid-template-columns:30px minmax(0,1fr) 92px 36px 34px 50px;align-items:center;height:24px;padding-right:10px;font-size:12px}
.row>*:first-child{justify-self:center}
.row .n{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.row .sz{display:flex;align-items:center;gap:6px;justify-content:flex-end}
.row .sz i{height:4px;border-radius:2px;display:inline-block}
.row .g{text-align:center}
.row .r{color:@fg2@;font-size:11px;padding-left:6px}
.hd{height:28px;color:@fg2@;font-size:11px;border-bottom:1px solid @div@}
.hd>span{height:100%;display:flex;align-items:center;border-left:1px solid @div@;padding:0 6px;box-sizing:border-box}
.hd>span.he{justify-content:flex-end;gap:2px}
.hd>span.hm{justify-content:center;padding:0}
.pr{color:@fg2@}
.kv{font-size:11px;color:@fg2@}
.kv+div{font-size:13px;font-weight:600}
.sum b{font-weight:600}
.sum span{color:@fg2@}
'''


def legend_chip(cls, name, size, tip):
    size_part = f' <b>{size}</b>' if size else ''
    return f'<button class="lg" role="switch" aria-checked="false" aria-label="{name}{" " + size if size else ""} 강조" title="{tip}"><i class="{cls}"></i>{name}{size_part}</button>'


def middle(name, limit=27):
    if len(name) <= limit:
        return name
    head = (limit - 1) // 2 - 1
    return name[:head] + '…' + name[-(limit - 1 - head):]


def table_row(checked, name, size, bar, bar_color, grade, grade_color, cost, cost_color, rule, selected=False, note=''):
    box = '<span class="cb on" role="checkbox" aria-checked="true" aria-label="%s 체크">%s</span>' % (name, ci('EAB2')) if checked else '<span class="cb" role="checkbox" aria-checked="false" aria-label="%s 체크"></span>' % name
    style = ' style="background:@accsel@;box-shadow:inset 3px 0 0 @acc@" aria-selected="true"' if selected else ''
    note_part = f' <span style="color:@fg2@">— {note}</span>' if note else ''
    return f'''<div class="row" role="row"{style}>
{box}
<span class="n" title="{name}">{middle(name)}{note_part}</span>
<span class="sz"><i style="width:{bar}px;background:{bar_color}"></i>{size}</span>
<span class="g" style="color:{grade_color}">{grade}</span><span class="g" style="color:{cost_color}">{cost}</span><span class="r">{rule}</span>
</div>'''


def protected_row(name, size, rule, note):
    return f'''<div class="row pr" role="row">
<i class="ci" style="font-size:14px" aria-label="보호">&#xEA75;</i>
<span class="n" title="{name}">{name} <span>— {note}</span></span>
<span class="sz">{size}</span>
<span class="g">P</span><span></span><span class="r">{rule}</span>
</div>'''


def body():
    tools = f'''<span style="font-size:11px;color:@fg2@;margin-right:6px" title="마지막 스캔 14:32 · 3.8초">2분 전 스캔</span>
<button class="ib" aria-label="다시 스캔" title="다시 스캔 (F5)">{ci('EB37')}</button>
<button class="ib" aria-label="규칙·예외 관리" title="규칙·예외 관리 (Ctrl+Shift+R)">{ci('EB12')}</button>
<button class="ib on" aria-label="오른쪽 패널" aria-pressed="true" title="오른쪽 패널 (Ctrl+B)">{ci('EBF4')}</button>
<button class="ib" aria-label="설정" title="설정 (Ctrl+,)">{ci('EB51')}</button>'''
    chips = '\n'.join([
        legend_chip('c', '확실', '6.8 GB', '확실 — 마커로 확인한 빌드 트리. 누르면 이 분류만 강조합니다 (Ctrl+1)'),
        legend_chip('h', '후보', '5.3 GB', '후보 — 근거가 충분한 산출물. 누르면 이 분류만 강조합니다 (Ctrl+2)'),
        legend_chip('m', '검토', '1.3 GB', '검토 — 직접 확인이 필요한 폴더. 누르면 이 분류만 강조합니다 (Ctrl+3)'),
        legend_chip('d', '의존성', '1.7 GB', '의존성 — 다시 받아야 하는 캐시. 누르면 이 분류만 강조합니다 (Ctrl+4)'),
        legend_chip('p', '보호', '1.9 GB', '보호 — 지우지 않는 곳. 누르면 이 분류만 강조합니다 (Ctrl+5)'),
        legend_chip('o', '기타', '', '기타 — 소스와 그 밖의 파일. 누르면 이 분류만 강조합니다 (Ctrl+6)'),
    ])
    rows = '\n'.join([
        table_row(True, 'build\\vs2026', '4.2 GB', 36, '@barc@', 'C', '@gradec@', 'R1', '@fg2@', 'CM-01'),
        table_row(True, 'build\\video-vs', '2.6 GB', 22, '@barc@', 'C', '@gradec@', 'R1', '@fg2@', 'CM-01'),
        table_row(False, 'build\\wt-nodes\\build\\vs2026-tests', '2.3 GB', 20, '@barh@', 'H', '@warn@', 'R1', '@fg2@', 'CM-01'),
        table_row(False, 'build\\wt-merge\\build\\vs2026', '1.9 GB', 16, '@barh@', 'H', '@warn@', 'R1', '@fg2@', 'CM-01'),
        table_row(False, 'build\\wt-mac\\build\\vs2026', '900 MB', 8, '@barh@', 'H', '@warn@', 'R1', '@fg2@', 'CM-01'),
        table_row(False, 'build\\wt-nodes\\build\\video-benchmark', '780 MB', 7, '@barh@', 'A', '@fg2@', 'R3', '@fg2@', 'CM-06', selected=True),
        table_row(False, 'third_party\\skia-prep', '629 MB', 5, '@bard@', 'H', '@warn@', 'R2', '@warn@', 'OT-08'),
        table_row(False, 'build\\video-benchmark', '540 MB', 5, '@barh@', 'A', '@fg2@', 'R3', '@fg2@', 'CM-06'),
        table_row(False, 'build\\wt-nodes\\third_party\\skia-prep', '517 MB', 4, '@bard@', 'H', '@warn@', 'R2', '@warn@', 'OT-08'),
        table_row(False, 'build\\wt-merge\\third_party\\skia-prep', '336 MB', 3, '@bard@', 'H', '@warn@', 'R2', '@warn@', 'OT-08'),
        table_row(False, 'third_party\\skia-prep-archives', '170 MB', 2, '@bard@', 'H', '@warn@', 'R2', '@warn@', 'OT-08'),
        table_row(True, 'build\\out', '160 MB', 2, '@barh@', 'H', '@warn@', 'R1', '@fg2@', 'US-1', note='Ninja 출력'),
        protected_row('build\\wt-nodes', '3.9 GB', 'PR-02', 'worktree 경계'),
        protected_row('build\\wt-merge', '2.4 GB', 'PR-02', 'worktree 경계'),
    ])
    return f'''<div class="root">

{caption('Workspace Cleaner — luil')}

{menu_bar(tools)}

<!-- 탐색 막대: 32. 뒤로·앞으로·위로, 경로 막대, 범례 칩 -->
<div class="nav">
<button class="ib" aria-label="뒤로" title="뒤로 — luil (Alt+←)">{ci('EA9B')}</button>
<button class="ib off" disabled aria-label="앞으로" title="앞으로 (Alt+→) — 갈 곳이 없습니다">{ci('EA9C')}</button>
<button class="ib" aria-label="위로" title="위로 — luil (Alt+↑, Backspace)" style="margin-right:4px">{ci('EAA1')}</button>
<nav aria-label="경로" style="display:flex;align-items:center;min-width:0">
<a class="seg" href="#" title="luil로 이동">luil</a>
<span class="chv" role="button" aria-label="luil · 하위 폴더" title="luil · 하위 폴더">{ci('EAB6', 14)}</span>
<!-- 지금 자리 조각은 폭이 모자라 글이 줄면 포인터를 두었을 때 전체 이름을 툴팁으로 보인다 -->
<span class="seg cur" aria-current="location" aria-label="build · 현재 위치">build</span>
<span class="chv" role="button" aria-label="build · 하위 폴더" title="build · 하위 폴더">{ci('EAB6', 14)}</span>
</nav>
<span style="color:@fg2@;font-size:11px;margin-left:6px;white-space:nowrap" title="지금 보는 폴더의 크기와 작업 영역에서 차지하는 비율">14.9 GB · 전체의 80%</span>
<div style="flex:1;min-width:8px"></div>
<div role="group" aria-label="분류 강조" style="display:flex;align-items:center;gap:4px">
{chips}
</div>
</div>

<!-- 본문: 664 -->
<div style="flex:1;display:flex;min-height:0">

<!-- 크기 지도: 깊이 제한 없이, 머리 띠와 자식 한 칸이 들어가는 칸만 안쪽을 그린다 -->
<div role="list" aria-label="크기 지도" style="flex:1;position:relative;margin:8px">
{treemap(838, 648)}
<!-- hover 툴팁: 라벨이 들어가지 않는 좁은 칸은 툴팁이 이름을 대신한다. 이름이 폭을 넘으면 " · 크기"를 남기고 이름의 가운데를 줄인다.
     안쪽 칸의 둘째 줄 "산출물 안쪽 — <후보>(<등급>)에 포함"이 넘치면 후보 이름만 가운데를 줄여 앞뒤 글을 남긴다 -->
<div role="tooltip" style="position:absolute;left:540px;top:544px;width:264px;box-sizing:border-box;background:@tipbg@;border:1px solid @tipbd@;border-radius:2px;padding:6px 8px;font-size:11px;line-height:16px;box-shadow:0 4px 12px @shadow@">
<div><b style="font-weight:600">out</b> · 160 MB</div>
<div style="color:@fg2@">후보(H) · 재빌드(R1) · 체크됨</div>
<div style="color:@fg2@">US-1 산출물 조건 · Ninja 출력 · 폴더 이름 = out</div>
</div>
</div>

<!-- 분할 손잡이: 6 -->
<div role="separator" aria-orientation="vertical" aria-label="패널 폭 조절" title="끌어서 패널 폭 조절 · 두 번 눌러 처음 폭으로" style="width:6px;flex:none;border-left:1px solid @div@"></div>

<!-- 오른쪽 패널: 420 -->
<div style="width:420px;flex:none;background:@surf@;display:flex;flex-direction:column;min-height:0">

<!-- 상세 카드: 기본 규칙이 마커 없이 짐작한 항목(CM-06 검토 A). 산출물 조건이 짐작보다 앞서므로 "산출물로 지정…"이 켜진다 -->
<section aria-label="선택한 항목" style="padding:12px 14px;border-bottom:1px solid @div@;display:flex;flex-direction:column;gap:8px">
<div style="display:flex;align-items:center;gap:6px;height:20px">
<div style="font-size:13px;font-weight:600;margin-right:2px">video-benchmark</div>
<span class="bd" style="background:@warnsoft@;color:@warnfg@" title="신뢰도 A — 직접 확인이 필요합니다">검토 A</span>
<span class="bd" style="background:@inbg@;color:@fg2@" title="재생성 비용 R3 — 다시 만들 수 있는지 모릅니다">비용 R3</span>
<span class="bd" style="background:@inbg@;color:@fg2@">빌드 폴더 하위</span>
<div style="flex:1"></div>
<label style="display:flex;align-items:center;gap:6px;color:@fg2@" title="휴지통으로 보낼 항목에 넣습니다 (Space)"><span class="cb" role="checkbox" aria-checked="false" aria-label="video-benchmark 체크"></span>체크</label>
</div>
<div style="display:flex;align-items:center;gap:2px;color:@fg2@;font-size:11px;height:22px;margin:-2px 0">
<span style="flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap" title="S:\\Lusain\\luil\\build\\wt-nodes\\build\\video-benchmark">S:\\Lusain\\luil\\build\\wt-nodes\\build\\video-benchmark</span>
<button class="ib" style="width:22px;height:22px" aria-label="경로 복사" title="경로 복사 (Ctrl+Shift+C)">{ci('EBCC', 14)}</button>
<button class="ib" style="width:22px;height:22px" aria-label="탐색기에서 보기" title="탐색기에서 보기 (Ctrl+Shift+E)">{ci('EB14', 14)}</button>
</div>
<div style="display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:8px">
<div><div class="kv">할당 크기</div><div>780 MB</div></div>
<div><div class="kv">논리 크기</div><div>771 MB</div></div>
<div><div class="kv">파일</div><div>1,204개</div></div>
<div><div class="kv">폴더</div><div>96개</div></div>
</div>
<div aria-label="판정 근거" style="font-size:11px;line-height:17px;color:@fg2@;font-family:'Cascadia Code',Consolas,'Malgun Gothic',monospace;background:@win@;border-radius:3px;padding:6px 8px">
<div><span style="color:@warn@">CM-06</span> 흔한 빌드 폴더 이름(build) 아래</div>
<div>CMakeCache.txt · CMakeFiles/ 없음</div>
<div>다른 저장소 소속(wt-nodes) — 기본으로 체크하지 않습니다</div>
</div>
<div style="display:flex;align-items:flex-start;gap:6px;font-size:11px;line-height:16px;color:@fg2@">{ci('EA61', 14, '@warn@', 'margin-top:1px')}<span>산출물이면 산출물로, 남길 폴더면 예외로 지정해 두세요.</span></div>
<div style="display:flex;gap:6px">
<button class="btn" title="이 폴더와 그 아래를 지우지 않게 보호합니다 (Ctrl+E)">{ci('EB53')}예외로 지정…</button>
<button class="btn" title="이 폴더를 산출물로 판정하는 조건을 만듭니다 — CM-06의 짐작보다 조건이 앞섭니다 (Ctrl+M)">{ci('EA60')}산출물로 지정…</button>
<div style="flex:1"></div>
<button class="btn" title="이 폴더를 크기 지도에 크게 보입니다 (Enter)">{ci('EB81')}여기로 확대</button>
</div>
</section>

<!-- 표 머리 막대: 36 -->
<div style="display:flex;align-items:center;height:36px;flex:none;padding:0 8px 0 14px;gap:6px">
<div style="font-weight:600">산출물 후보</div>
<span class="bd" style="background:@inbg@;color:@fg2@;margin-right:4px" title="후보 12개 · 보호 4개">12</span>
<div role="search" style="flex:1;height:26px;box-sizing:border-box;border:1px solid @inbdx@;border-radius:3px;background:@inbg@;display:flex;align-items:center;gap:5px;padding:0 8px;color:@fg3@" title="이름이나 경로로 거릅니다 (Ctrl+F)">
{ci('EA6D', 14)}<span aria-label="산출물 찾기" style="flex:1">이름·경로 찾기 (Ctrl+F)</span>
</div>
<button class="ib" aria-label="분류 거르기" aria-haspopup="true" title="분류 거르기 — 모든 분류를 보이는 중">{ci('EAF1')}</button>
<button class="ib" aria-label="보호 행 숨기기" aria-pressed="false" title="보호 행 숨기기 (Ctrl+H)">{ci('EA75')}</button>
</div>

<!-- 산출물 표: 머리글 28, 행 24 -->
<div role="table" aria-label="산출물 후보" style="flex:1;min-height:0;overflow:hidden;position:relative">
<div class="row hd" role="row">
<span class="hm" style="border-left:0"><span class="cb mx" role="checkbox" aria-checked="mixed" aria-label="모두 체크" title="모두 체크 — 지금 12개 중 3개"></span></span>
<span>이름</span>
<span class="he" aria-sort="descending" title="크기 — 큰 것부터. 누르면 작은 것부터">크기{ci('EAB4', 12)}</span>
<span class="hm" title="신뢰도 등급">등급</span><span class="hm" title="재생성 비용">비용</span><span title="판정한 규칙">규칙</span>
</div>
{rows}
<div aria-hidden="true" style="position:absolute;right:2px;top:30px;width:6px;height:296px;border-radius:3px;background:@inbd@;opacity:.6"></div>
</div>
</div>
</div>

<!-- 상태·요약 막대: 40 -->
<div class="sum" role="status" style="height:40px;flex:none;border-top:1px solid @div@;background:@cap@;display:flex;align-items:center;gap:18px;padding:0 12px 0 14px;white-space:nowrap">
<div><span>전체</span> <b>18.6 GB</b> <span>· 파일 212,480개</span></div>
<div><span>산출물</span> <b>15.0 GB</b> <span>(81%)</span></div>
<div style="display:flex;align-items:center;gap:8px"><span>체크</span> <b>7.0 GB</b> <span>· 3개</span>
<i role="img" aria-label="산출물 가운데 체크한 비율 46%" style="width:160px;height:6px;border-radius:3px;background:@inbg@;display:inline-block;position:relative;overflow:hidden"><i style="position:absolute;left:0;top:0;bottom:0;width:46%;background:@acc@"></i></i>
</div>
<div style="flex:1"></div>
<div style="display:flex;align-items:center;gap:8px" title="S: 드라이브 · 전체 931 GB&#10;사용 890 GB (96%) · 남음 41.2 GB&#10;휴지통을 비워야 남은 공간이 늘어납니다">
{ci('EACE', 14, '@fg2@')}<span>S: 남은 공간</span> <b>41.2 GB</b>
<i role="img" aria-label="S: 드라이브 사용량 96%" style="width:72px;height:6px;border-radius:3px;background:@inbg@;display:inline-block;position:relative;overflow:hidden"><i style="position:absolute;left:0;top:0;bottom:0;width:96%;background:@warn@"></i></i>
</div>
<button style="height:28px;border:0;border-radius:3px;background:@errsoft@;color:@errfg@;font:inherit;padding:0 12px;display:flex;align-items:center;gap:6px" title="체크한 3개 항목을 휴지통으로 옮깁니다 (Ctrl+Shift+Delete)">{ci('EA81', 14)}휴지통으로 이동…</button>
</div>
</div>'''


if __name__ == '__main__':
    content = body()
    write_board('MainV2', '메인 v0.2 — 메뉴 막대와 무제한 깊이 크기 지도', CSS, content, DARK)
    write_board('MainV2Light', '메인 v0.2 — 메뉴 막대와 무제한 깊이 크기 지도 (라이트)', CSS, content, LIGHT)
    shoot('MainV2')
    shoot('MainV2Light')
    print('ok')
