# 도움말 대화상자. 단축키 · 판정 방식 · 정보를 탭 셋으로 한 대화상자에 둔다. 보드는 탭마다 하나와 단축키의 라이트다:
# HelpShortcuts · HelpJudgment · HelpAbout · HelpShortcutsLight.
# 앞 묶음 스크립트(kit · main_v2 · rules · settings_v2)는 읽어 쓰기만 한다. 이 보드만의 도우미는 이 파일 안에 둔다.
from itertools import combinations

import common
import main_v2
import rules
import settings_v2
from kit import KIT_CSS, MONO, PAL, PAL_LIGHT, backdrop, ci, dialog, shoot, text_input, write_board

# 규칙·예외 관리와 같은 크기 · 같은 자리다(1080×652).
DLG_STYLE = rules.DLG_STYLE

# 키 칸의 테는 luil `group_border`다. 앞 묶음 팔레트에 없는 자리라 여기서 더한다(라이트에도 같이 더해야 칠할 수 있다).
HPAL = dict(PAL, grp='#ffffff40')
HPAL_LIGHT = dict(PAL_LIGHT, grp='#1f1f1f40')

BASE = main_v2.CSS + KIT_CSS


def borrowed(css, prefixes):
    """앞 묶음 CSS에서 이 보드가 쓰는 줄만 가져온다. 탭 줄 · 우선순위 조각 · 설정 줄의 모양을 다시 치지 않는다."""
    if not css.startswith(BASE):
        raise SystemExit('rules · settings_v2의 CSS 꼴이 바뀌었다')
    return '\n'.join(line for line in css[len(BASE):].split('\n') if line.startswith(prefixes)) + '\n'


CSS = BASE + borrowed(rules.CSS, ('.qtab', '.qpri')) + borrowed(settings_v2.CSS, ('.qdlg.qset', '.qsr')) + '''
.hptab{width:120px;box-sizing:border-box;padding:0 10px}
.hptool{height:40px;flex:none;display:flex;align-items:center;gap:10px;padding:0 20px}
.hpcount{font-size:11px;color:@fg2@;white-space:nowrap}
.hphint{margin-left:auto;font-size:11px;color:@fg2@;white-space:nowrap}
.hpcols{position:relative;flex:1;min-height:0;display:flex;align-items:flex-start;gap:28px;padding:2px 20px 8px;overflow:hidden}
.hpcol{flex:1;min-width:0;display:flex;flex-direction:column;gap:12px}
.hpgh{height:24px;display:flex;align-items:center;font-weight:600;border-bottom:1px solid @div@;box-sizing:border-box}
.hpr{display:grid;grid-template-columns:minmax(0,1fr) auto;column-gap:12px;align-items:center}
.hpm{height:24px;display:flex;align-items:center;gap:6px;min-width:0;white-space:nowrap}
.hpq{font-size:11px;color:@fg2@}
.hpks{height:24px;display:flex;align-items:center;gap:3px;white-space:nowrap}
.hpsub{grid-column:1/-1;height:16px;font-size:11px;line-height:16px;color:@fg2@;white-space:nowrap;margin-top:-2px;padding-bottom:2px}
kbd.hpkc{height:20px;min-width:20px;box-sizing:border-box;padding:0 6px;border:1px solid @grp@;border-radius:3px;background:@raised@;color:@fg@;font:inherit;font-size:11px;display:inline-flex;align-items:center;justify-content:center}
.hpplus{font-style:normal;font-size:11px;color:@fg2@}
.hpor{font-size:11px;color:@fg2@;margin:0 4px}
.hpj{position:relative;flex:1;min-height:0;display:flex;gap:32px;padding:14px 20px 12px;overflow:hidden}
.hpjl{width:580px;flex:none;display:flex;flex-direction:column}
.hpjr{flex:1;min-width:0;display:flex;flex-direction:column}
.hpsh{font-size:13px;font-weight:600;line-height:20px;margin-bottom:4px;display:flex;align-items:baseline;gap:8px}
.hpsh span{font-size:11px;font-weight:400;color:@fg2@}
.hpsec+.hpsec{margin-top:18px}
.hpt{display:grid;grid-template-columns:28px 86px minmax(0,1fr) 72px;column-gap:10px;align-items:center;min-height:28px}
.hpt.hph{min-height:24px;font-size:11px;color:@fg2@;border-bottom:1px solid @div@;margin-bottom:2px}
.hpsw{width:28px;height:16px;box-sizing:border-box;border-radius:2px;display:flex;align-items:center;justify-content:center}
.hpsw .ci{font-size:11px;color:@fg2@}
.hpnm{white-space:nowrap}
.hpnm b{font-weight:600;margin-left:4px}
.hpmean{line-height:18px;padding:5px 0}
.hpmean span{color:@fg2@}
.hpck{white-space:nowrap;display:flex;align-items:center;gap:4px}
.hpck .ci{font-size:12px;color:@fg2@}
.hpnote{font-size:11px;line-height:16px;color:@fg2@;margin-top:6px}
.hpp{margin:6px 0 0;line-height:18px;color:@fg2@}
.hpchain{margin-left:0;height:24px;font-size:11px}
.hpsafe{display:grid;grid-template-columns:16px minmax(0,1fr);column-gap:10px;align-items:start}
.hpsafe>.ci{margin-top:1px}
.hpsafe b{font-weight:600;line-height:18px;display:block}
.hpsafe span{color:@fg2@;line-height:18px;display:block}
.hpsafe+.hpsafe{margin-top:10px}
.hpab{flex:1;min-height:0;display:flex;justify-content:center;padding:30px 20px 12px;overflow:hidden}
.hpabc{width:680px;display:flex;flex-direction:column}
.hphero{display:flex;align-items:center;gap:16px}
.hplogo{width:48px;height:48px;border-radius:6px;background:@acctint@;display:flex;align-items:center;justify-content:center;flex:none}
.hpname{margin:0;font-size:20px;font-weight:600;line-height:28px}
.hpver{line-height:18px}
.hpver b{font-weight:600}
.hpver span{color:@fg2@}
.hpdesc{margin:0;line-height:18px;color:@fg2@}
.hpprin{margin-top:22px;display:flex;align-items:center;gap:10px;border:1px solid @div@;border-radius:6px;background:@win@;padding:10px 14px}
.hpprin>span{flex:1;min-width:0}
.hprows{margin-top:14px;display:flex;flex-direction:column}
.hprows .qsr{min-height:52px;gap:8px}
.hprows .qsr .ql{margin-right:8px}
.hprows .qsr+.qsr{border-top:1px solid @div@}
'''


def to_crlf(name):
    """앞 묶음 대화상자 보드와 같은 CRLF로 둔다(write_board는 LF로 쓴다. .gitattributes가 *.html을 eol=crlf로 둔다)."""
    path = f'{common.DESIGN}/{name}.dc.html'
    with open(path, encoding='utf-8', newline='') as source:
        text = source.read()
    with open(path, 'w', encoding='utf-8', newline='') as target:
        target.write(text.replace('\r\n', '\n').replace('\n', '\r\n'))


# ── 탭 줄과 꼬리 ─────────────────────────────────────────────

TABS = [
    # (키, 이름, 글리프, 툴팁)
    ('shortcuts', '단축키', 'EA65', '단축키 (F1)'),
    ('judgment', '판정 방식', 'EAB3', '판정 방식'),
    ('about', '정보', 'EA74', 'Workspace Cleaner 정보'),
]


def tabs(active):
    out = []
    for key, label, glyph, tip in TABS:
        on = key == active
        cls = 'qtab hptab on' if on else 'qtab hptab'
        out.append(f'<div class="{cls}" role="tab" aria-selected="{"true" if on else "false"}" title="{tip}">{ci(glyph, 14)}{label}</div>')
    return f'''<!-- 탭 줄: 40. 탭 폭 120 고정(tab_width). 여는 길이 탭을 정한다 -->
<div class="qtabs">
<div role="tablist" aria-label="도움말 주제" style="display:flex">
{chr(10).join(out)}
</div>
</div>'''


def footer(note):
    return f'''<div style="display:flex;align-items:center;gap:6px;color:@fg2@;font-size:11px;min-width:0">{ci('EA74', 14)}<span>{note}</span></div>
<div style="flex:1"></div>
<button class="qb" title="닫기 (Esc)">닫기</button>'''


# ── 단축키 ─────────────────────────────────────────────────

# 키는 대안의 목록이고, 대안은 함께 누르는 키의 목록이다. 튜플은 "↑ ↓"처럼 나란히 서는 짝(따로 누르는 키)이다.
# 명령이 있는 줄의 키 글은 구현에서 명령 표의 shortcut_label을 쓴다(메뉴와 같은 출처). 키는 design.md "키보드 지도"와 메뉴 절의 것이다.
# 뒤로·앞으로의 마우스 단추(X1·X2)는 키가 아니라 명령 표에 없다. 크기 지도의 "가운데 누르기"처럼 이 표의 글이다.
GROUPS = [
    ('file', '파일·작업 영역', [
        ('file.open', '작업 영역 열기…', '', [['Ctrl', 'O']], ''),
        ('file.open-folder', '폴더 열기(여러 작업 영역)…', '', [['Ctrl', 'Shift', 'O']], ''),
        ('file.close', '작업 영역 닫기', '', [['Ctrl', 'W']], ''),
        ('file.rescan', '다시 스캔', '', [['F5']], ''),
        ('file.recycle', '휴지통으로 이동…', '', [['Ctrl', 'Shift', 'Delete']], ''),
        ('file.settings', '설정…', '', [['Ctrl', ',']], ''),
        ('file.exit', '끝내기', '', [['Alt', 'F4']], ''),
        ('local.recent-remove', '최근 목록에서 빼기', '시작 화면', [['Delete']], ''),
    ]),
    ('navigate', '탐색·확대', [
        ('view.zoom', '선택한 폴더로 확대', '', [['Enter']], ''),
        ('view.back', '뒤로', '', [['Alt', '←'], ['마우스 뒤로 단추']], ''),
        ('view.forward', '앞으로', '', [['Alt', '→'], ['마우스 앞으로 단추']], ''),
        ('view.up', '위로', '', [['Alt', '↑'], ['Backspace']], ''),
        ('view.home', '처음으로', '연 루트', [['Alt', 'Home']], ''),
        ('local.focus-next', '다음 영역으로', '', [['F6']], '작업 영역 목록 → 크기 지도 → 상세 카드 → 표 → 요약 막대'),
        ('local.focus-previous', '이전 영역으로', '', [['Shift', 'F6']], ''),
        ('local.focus-control', '다음 · 이전 컨트롤', '', [['Tab'], ['Shift', 'Tab']], ''),
        ('edit.find', '찾기', '표 검색 상자로', [['Ctrl', 'F']], ''),
    ]),
    ('check', '선택·체크', [
        ('edit.check-selected', '선택한 항목 체크 / 체크 해제', '', [['Space']], ''),
        ('local.group-check', '묶음 체크 / 체크 해제', '묶음 행에서', [['Space']], ''),
        ('edit.select-all', '모두 선택', '표의 보이는 행', [['Ctrl', 'A']], ''),
        ('edit.check-all', '모두 체크', '', [['Ctrl', 'Shift', 'A']], ''),
        ('edit.uncheck-all', '모두 체크 해제', '', [['Ctrl', 'Shift', 'D']], ''),
        ('edit.invert', '체크 반전', '', [['Ctrl', 'Shift', 'I']], ''),
        ('edit.copy-path', '경로 복사', '', [['Ctrl', 'Shift', 'C']], ''),
        ('edit.reveal', '탐색기에서 보기', '', [['Ctrl', 'Shift', 'E']], ''),
    ]),
    ('rules', '규칙', [
        ('rules.mark-artifact', '선택한 폴더를 산출물로 지정…', '', [['Ctrl', 'M']], ''),
        ('rules.mark-exclusion', '선택한 폴더를 예외로 지정…', '', [['Ctrl', 'E']], ''),
        ('rules.manage', '규칙·예외 관리…', '', [['Ctrl', 'Shift', 'R']], ''),
    ]),
    ('view', '보기', [
        ('view.highlight.all', '분류 강조 풀기', '', [['Ctrl', '0']], ''),
        ('view.highlight', '분류 강조 켜고 끄기', '', [['Ctrl', '1~6']], '1 확실 · 2 후보 · 3 검토 · 4 의존성 · 5 보호 · 6 기타'),
        ('view.hide-protected', '보호 행 숨기기', '', [['Ctrl', 'H']], ''),
        ('view.panel', '오른쪽 패널', '', [['Ctrl', 'B']], ''),
        ('view.sidebar', '작업 영역 목록', '여러 작업 영역', [['Ctrl', 'Shift', 'B']], ''),
    ]),
    ('help', '도움말·명령', [
        ('help.shortcuts', '단축키', '', [['F1']], ''),
        ('help.palette', '명령 찾기…', '', [['Ctrl', 'Shift', 'P']], ''),
        ('local.menu-bar', '메뉴 막대로', '', [['Alt'], ['F10']], 'Alt+F · E · V · R · H로 그 메뉴를 바로 엽니다'),
        ('local.context-menu', '우클릭 메뉴', '', [['Shift', 'F10'], ['메뉴 키']], ''),
        ('local.escape', '닫기·취소', '', [['Esc']], '차례로 하나만: 메뉴 → 대화상자 → 스캔 → 분류 강조 → 검색 글'),
    ]),
    ('treemap', '크기 지도 안', [
        ('local.treemap-parent', '부모 칸', '', [['↑']], ''),
        ('local.treemap-child', '첫 자식 칸', '', [['↓']], ''),
        ('local.treemap-sibling', '형제 칸', '', [[('←', '→')]], ''),
        ('local.treemap-check', '칸 체크 뒤집기', '', [['Ctrl', '누르기'], ['가운데 누르기']], '선택은 그대로 둡니다'),
        ('local.treemap-wheel', '한 단계 확대 · 축소', '', [['휠']], ''),
        ('local.treemap-double', '그 칸으로 확대', '', [['두 번 누르기']], ''),
    ]),
    ('table', '표 안', [
        ('local.table-move', '행 이동', '', [[('↑', '↓')]], ''),
        ('local.table-ends', '처음 · 끝 행', '', [[('Home', 'End')]], ''),
        ('local.table-page', '한 쪽 위 · 아래', '', [[('PageUp', 'PageDown')]], ''),
        ('local.table-range', '선택 넓히기', '이동 키와 함께', [['Shift', ('↑', '↓')]], ''),
        ('local.table-cursor', '커서만 옮기기', '선택은 그대로', [['Ctrl', ('↑', '↓')]], ''),
        ('local.table-toggle', '커서 행 선택 더하기 · 빼기', '', [['Ctrl', 'Space']], ''),
        ('local.table-fold', '묶음 접기 · 펴기', '묶음 행에서', [[('←', '→')]], ''),
        ('local.table-type', '이름으로 행 찾아가기', '표에 초점이 있을 때', [['글자 입력']], ''),
    ]),
]

ROW = 24
SUB = 16
HEAD = 24
GAP = 12


def key_text(spec):
    """접근 이름과 찾기에 쓰는 키 글이다: "Ctrl+Shift+O", "Alt+↑ 또는 Backspace", "Ctrl+↑ ↓"."""
    return ' 또는 '.join('+'.join(' '.join(key) if isinstance(key, tuple) else key for key in chord) for chord in spec)


def caps(spec):
    plus = '<i class="hpplus">+</i>'
    alternatives = []
    for chord in spec:
        parts = []
        for key in chord:
            keys = key if isinstance(key, tuple) else (key,)
            parts.append(''.join(f'<kbd class="hpkc">{each}</kbd>' for each in keys))
        alternatives.append(plus.join(parts))
    return '<span class="hpor">또는</span>'.join(alternatives)


def key_row(ident, desc, qual, spec, sub):
    name = desc + (f', {qual}' if qual else '') + ', ' + key_text(spec)
    q = f'<span class="hpq">{qual}</span>' if qual else ''
    s = f'<span class="hpsub">{sub}</span>' if sub else ''
    return f'<div class="hpr" role="listitem" aria-label="{name}"><span class="hpm"><span>{desc}</span>{q}</span><span class="hpks" aria-hidden="true">{caps(spec)}</span>{s}</div>'


def group_height(group):
    return HEAD + sum(ROW + (SUB if row[4] else 0) for row in group[2])


def column_height(column):
    return sum(group_height(group) for group in column) + GAP * (len(column) - 1)


def split(groups, count):
    """묶음 순서를 지키며 count 열로 나눈다. 가장 높은 열이 가장 낮은 나눔을 고른다(구현도 같은 규칙)."""
    best = None
    for cuts in combinations(range(1, len(groups)), count - 1):
        bounds = (0,) + cuts + (len(groups),)
        columns = [groups[start:end] for start, end in zip(bounds, bounds[1:])]
        tallest = max(column_height(column) for column in columns)
        if best is None or tallest < best[0]:
            best = (tallest, columns)
    return best[1]


def group_html(group):
    key, name, rows = group
    body = '\n'.join(key_row(*row) for row in rows)
    return f'''<section class="hpg" role="group" aria-label="{name}">
<div class="hpgh">{name}</div>
<div role="list">
{body}
</div>
</section>'''


def search_field(value='', width=300):
    """찾기 칸 300×26. 열리면 초점이 여기 서므로 placeholder("단축키 찾기")는 그려지지 않는다(luil은 초점이 없을 때만 그린다)."""
    field = text_input(value, '단축키 찾기', 'foc', f'width:{width}px;height:26px', caret=True).replace('<span>', ci('EA6D', 14, '@fg2@') + '<span>', 1)
    if value:
        clear = f'<span style="margin-left:auto;display:flex;align-items:center" title="찾기 지우기">{ci("EA76", 14, "@fg2@")}</span>'
        field = field.replace('</div>', clear + '</div>', 1)
    return field


def shortcuts_tab():
    total = sum(len(group[2]) for group in GROUPS)
    columns = split(GROUPS, 3)
    # 52줄이라 1280×800에서도 흘린다. 본문 높이(약 483) 대비 가장 높은 열로 흘림 막대의 길이를 잡는다.
    visible = 483
    thumb = round(visible * visible / max(visible, column_height(max(columns, key=column_height))))
    cols = '\n'.join('<div class="hpcol">\n' + '\n'.join(group_html(group) for group in column) + '\n</div>' for column in columns)
    return f'''<div role="tabpanel" aria-label="단축키" style="flex:1;min-height:0;display:flex;flex-direction:column">

<!-- 도구 줄: 40. 찾기 칸 300×26(열리면 초점) + 개수 + 오른쪽 안내 -->
<div class="hptool">
{search_field()}
<span class="hpcount" role="status">단축키 {total}개</span>
<span class="hphint">설명이나 키로 찾습니다 — 예: 체크, Ctrl+Shift</span>
</div>

<!-- 키 목록: 흘리는 창(scroll_area). 묶음 순서를 지키며 열로 나눈다 — 본문 폭 960 이상 3열, 600 이상 2열, 그보다 좁으면 1열. 52줄이라 1280×800에서도 아래가 넘쳐 흐른다 -->
<div class="hpcols" role="list" aria-label="단축키">
{cols}
<div aria-hidden="true" style="position:absolute;right:4px;top:4px;width:6px;height:{thumb}px;border-radius:3px;background:@inbd@;opacity:.6"></div>
</div>
</div>'''


def shortcuts_note():
    """단축키 보드 아래 주석이다. 찾는 중과 맞는 것이 없을 때의 모양."""
    total = sum(len(group[2]) for group in GROUPS)
    rows = '\n'.join(key_row(*row) for row in [GROUPS[0][2][4], GROUPS[0][2][7]])
    idle_field = text_input('단축키 찾기', '단축키 찾기', '', 'width:220px;height:26px', placeholder=True).replace('<span>', ci('EA6D', 14, '@fg2@') + '<span>', 1)
    return f'''<!-- 주석: 초점이 없을 때(placeholder) · 찾는 중 · 맞는 것이 없을 때 -->
<div class="qann" style="left:100px;top:714px;width:1080px;height:82px;display:flex;gap:20px;align-items:flex-start;padding-top:11px">
<div class="qat">찾기 칸 · 찾는 중 · 맞는 것이 없을 때 — 설명 · 묶음 이름 · 키 글에서 찾고, 맞는 줄이 없는 묶음은 감춘다</div>
<div style="width:330px;flex:none;display:flex;flex-direction:column;gap:6px">
<div style="display:flex;align-items:center;gap:8px">{idle_field}<span class="hpcount">초점이 없을 때</span></div>
<div style="display:flex;align-items:center;gap:8px">{search_field('delete', 220)}<span class="hpcount" role="status">{total}개 가운데 2개</span></div>
</div>
<div style="width:320px;flex:none" role="list" aria-label="단축키">
<div class="hpgh" style="height:20px;font-size:11px">파일·작업 영역</div>
{rows}
</div>
<div style="flex:1;min-width:0;align-self:stretch;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:3px;text-align:center;border-left:1px dashed @div@" role="status">
{ci('EB4E', 20, '@fg2@')}<b style="font-weight:600">맞는 단축키가 없습니다</b>
<span style="font-size:11px;line-height:16px;color:@fg2@">“로그”와 맞는 키·설명이 없습니다.<br><a class="qlink" href="#" title="찾기 칸을 비웁니다">검색어 지우기</a> · <a class="qlink" href="#" title="도움말을 닫고 명령 찾기를 이 검색어로 엽니다 — 단축키가 없는 명령도 찾습니다">명령 찾기에서 찾기</a></span>
</div>
</div>'''


# ── 판정 방식 ───────────────────────────────────────────────

SETTING_TIP = '설정 ▸ 판정에서 바꿀 수 있습니다'

GRADES = [
    # (견본, 이름, 글자, 글자 색, 뜻, 예, 처음 체크, 설정으로 바뀌는가)
    ('c', '확실', 'C', '@gradec@', 'CMake 마커로 확인한 빌드 트리', '', '체크', False),
    ('h', '후보', 'H', '@warn@', '근거가 충분한 산출물', '.vs, 마커가 있는 VS 출력, __pycache__', '체크', False),
    ('m', '검토', 'M', '@fg2@', '직접 확인할 후보', '마커 없는 VS 출력, 옮겨진 빌드 트리, 설치 위치', '안 함', True),
    ('m', '검토', 'A', '@fg2@', '이름만 맞은 곳', 'build·out 아래 마커 없는 폴더', '안 함', False),
    ('p', '보호', 'P', '@fg2@', '지우지 않는 곳', '.git, 중첩 저장소, 링크, 소스 루트, 예외 폴더', '할 수 없음', False),
]

COSTS = [
    ('', '즉시', 'R0', '@fg2@', '곧바로 다시 생기는 캐시', '.vs, __pycache__', '등급대로', False),
    ('', '재빌드', 'R1', '@fg2@', '다시 빌드하면 생깁니다', '', '등급대로', False),
    ('d', '다시 받기', 'R2', '@warn@', '네트워크에서 다시 받습니다', '*-prep, 빌드 트리 안 _deps · vcpkg_installed', '안 함', True),
    ('', '재생성 불가', 'R3', '@fg2@', '다시 만들 수 있는지 모릅니다', '고아 빌드 트리, 이름만 맞은 폴더', '등급대로', False),
]


def swatch(cls):
    if not cls:
        return '<span></span>'
    lock = ci('EA75', 11) if cls == 'p' else ''
    return f'<span class="hpsw {cls}" aria-hidden="true">{lock}</span>'


def judge_row(cls, name, letter, color, meaning, example, check, configurable):
    gear = f'<i class="ci" role="img" aria-label="{SETTING_TIP}" title="{SETTING_TIP}">&#xEB51;</i>' if configurable else ''
    example_part = f' <span>— {example}</span>' if example else ''
    name_part = f'{name}<b style="color:{color}">{letter}</b>' if letter else name
    return f'''<div class="hpt" role="row">{swatch(cls)}<span class="hpnm" role="cell">{name_part}</span><span class="hpmean" role="cell">{meaning}{example_part}</span><span class="hpck" role="cell">{check}{gear}</span></div>'''


def judgment_tab():
    grades = '\n'.join(judge_row(*grade) for grade in GRADES)
    no_verdict = judge_row('o', '판정 없음', '', '', '규칙이 잡지 않은 곳', '소스 등. 크기 지도의 기타 색', '—', False)
    costs = '\n'.join(judge_row(*cost) for cost in COSTS)
    arrow = ci('EAB6', 12)
    chain = arrow.join(f'<b>{label}</b>' for label in ['예외 폴더', '보호 규칙', '기본 규칙', '산출물 조건'])
    return f'''<div class="hpj" role="tabpanel" aria-label="판정 방식">

<!-- 왼쪽 580: 등급 · 비용. 본문 폭이 900보다 좁으면 한 열로 흐른다(등급 → 비용 → 우선순위 → 지우기 전에) -->
<div class="hpjl">
<section class="hpsec" aria-labelledby="hp-grades">
<div class="hpsh" id="hp-grades">등급<span>얼마나 확실한가 — 처음 체크를 정합니다</span></div>
<div role="table" aria-label="등급">
<div class="hpt hph" role="row"><span></span><span role="columnheader">등급</span><span role="columnheader">뜻</span><span role="columnheader">처음 체크</span></div>
{grades}
{no_verdict}
</div>
<div class="hpnote">다른 저장소에 속한 후보와 손으로 쓴 파일이 의심되는 후보는 처음에 체크하지 않습니다. 산출물 조건이 잡은 곳은 조건에 적은 등급과 처음 체크를 따르되, 이 두 경우는 똑같이 체크하지 않고 다시 받기(R2)는 설정을 켜기 전에는 체크하지 않습니다.</div>
<div class="hpnote" style="margin-top:2px"><a class="qlink" href="#" title="도움말을 닫고 설정의 판정 절을 엽니다">설정 ▸ 판정 열기</a></div>
</section>

<section class="hpsec" aria-labelledby="hp-costs">
<div class="hpsh" id="hp-costs">비용<span>지우면 다시 만드는 데 드는 것</span></div>
<div role="table" aria-label="비용">
<div class="hpt hph" role="row"><span></span><span role="columnheader">비용</span><span role="columnheader">뜻</span><span role="columnheader">처음 체크</span></div>
{costs}
</div>
<div class="hpnote">다시 받기(R2) 폴더(*-prep)는 크기 지도에서 의존성 색(파랑)입니다. 빌드 트리 안의 _deps · vcpkg_installed는 그 트리의 색으로 칠하고 근거에 “다시 받아야 하는 의존성”을 적습니다. R2이거나 R2를 품은 항목은 설정을 켜기 전에는 처음에 체크하지 않고, 확인 대화상자가 따로 적습니다.</div>
</section>
</div>

<!-- 오른쪽: 우선순위 · 지우기 전에 -->
<div class="hpjr">
<section class="hpsec" aria-labelledby="hp-priority">
<div class="hpsh" id="hp-priority">우선순위<span>여러 규칙이 같은 곳에 맞을 때</span></div>
<div class="qpri hpchain" role="img" aria-label="{rules.PRIORITY_NAME}">{chain}</div>
<div class="qpri hpchain" aria-hidden="true">다만 <b>산출물 조건</b>{arrow}<b>짐작 판정 CM-06 · CM-07</b></div>
<p class="hpp">{rules.PRIORITY_TIP}</p>
<p class="hpp">같은 곳에 산출물 조건이 여럿 맞으면 목록에서 위에 있는 켜진 조건이 판정합니다.</p>
<p class="hpp" style="margin-top:2px"><a class="qlink" href="#" title="도움말을 닫고 규칙·예외 관리의 기본 규칙 탭을 엽니다">기본 규칙 보기</a></p>
</section>

<section class="hpsec" aria-labelledby="hp-safety">
<div class="hpsh" id="hp-safety">지우기 전에<span>체크해도 바로 지우지 않습니다</span></div>
<div class="hpsafe">{ci('EA6C', 16, '@warn@')}<div><b>손으로 쓴 파일이 의심되면 새로 체크하지 않습니다</b><span>후보 바로 아래(산출물 조건·설치 위치는 그 안 전체)에 CMakeLists.txt, *.sln, .cpp 같은 파일이 보이면 소스가 들어 있을 수 있어 등급을 낮추고 처음에 체크하지 않습니다. 기본 규칙의 확실(C)은 마커로 확인한 것이라 등급도 처음 체크도 그대로 두고 근거에만 적습니다. 모두 체크 · 체크 반전 · 분류별 체크 같은 묶음 체크도 그 행을 건너뜁니다. 한 행씩은 체크할 수 있고, 그러면 확인 대화상자에서 “목록을 확인했습니다”를 켜야 옮깁니다.</span></div></div>
<div class="hpsafe">{ci('EB77', 16, '@fg2@')}<div><b>지우기 직전에 다시 확인합니다</b><span>경로 · 종류 · 마커가 그대로인지, 링크로 바뀌거나 새 .git이 생기지 않았는지 봅니다. 산출물 조건과 짐작 판정은 새 항목이 생겼는지도 봅니다. 달라진 항목은 건너뛰고 결과에 까닭을 적습니다.</span></div></div>
<div class="hpsafe">{ci('EA81', 16, '@fg2@')}<div><b>지우지 않고 휴지통으로 옮깁니다</b><span>고정 드라이브에서만 옮기고, 옮긴 항목은 휴지통에서 되살릴 수 있습니다. 디스크 공간은 휴지통을 비워야 비워집니다. 휴지통에 넣지 못하는 항목(용량 초과 등)은 Windows가 영구 삭제할지 먼저 묻고, 그렇게 지운 항목은 결과에 따로 적습니다. 설정 파일이 있으면 옮길 때마다 계획과 결과를 로그에 남깁니다.</span></div></div>
<div class="hpnote" style="margin:8px 0 0 26px"><a class="qlink" href="#" title="{LOGS_TIP}">로그 폴더 열기</a></div>
</section>
</div>
<div aria-hidden="true" style="position:absolute;right:4px;top:4px;width:6px;height:410px;border-radius:3px;background:@inbd@;opacity:.6"></div>
</div>'''


def judgment_note():
    """판정 방식 보드 아래 주석이다. 링크와 톱니의 설명(툴팁) 글."""
    def tip(label, text, width):
        return f'''<div style="{width};min-width:0;display:flex;flex-direction:column;gap:3px">
<div class="qlab" style="font-size:11px;line-height:16px">{label}</div>
<div role="tooltip" style="background:@tipbg@;border:1px solid @tipbd@;border-radius:2px;padding:3px 8px;font-size:11px;line-height:16px">{text}</div>
</div>'''
    return f'''<!-- 주석: 링크 · 톱니의 설명(툴팁) 글. 다른 대화상자로 가는 링크는 도움말을 닫고 연다(한 번에 모달 하나) -->
<div class="qann" style="left:100px;top:712px;width:1080px;height:80px;display:flex;gap:16px;align-items:flex-start;padding-top:12px">
<div class="qat">올리면 뜨는 설명 — 다른 대화상자로 가는 링크는 도움말을 닫고 연다</div>
{tip('“설정 ▸ 판정 열기”', '도움말을 닫고 설정의 판정 절을 엽니다', 'width:250px;flex:none')}
{tip('“기본 규칙 보기”', '도움말을 닫고 규칙·예외 관리의 기본 규칙 탭을 엽니다', 'width:310px;flex:none')}
{tip('톱니 — 검토 M · 다시 받기 R2의 “안 함”', SETTING_TIP, 'flex:1')}
</div>'''


# ── 정보 ────────────────────────────────────────────────────

LOGS_TIP = '설정 파일 폴더 아래 logs 폴더를 탐색기에서 엽니다. 휴지통으로 옮긴 기록(계획과 결과)이 날짜별 파일로 있습니다'
NOTICES_TIP = '아직 준비되지 않았습니다 — 다음 판에서 엽니다'


def button(glyph, label, tip, disabled=False):
    if disabled:
        return f'<button class="qb off" disabled aria-disabled="true" style="padding:0 10px" title="{tip}">{ci(glyph)}{label}</button>'
    return f'<button class="qb" style="padding:0 10px" title="{tip}">{ci(glyph)}{label}</button>'


def settings_file_row(has_file=True):
    if has_file:
        desc = '<span class="qmono">%LOCALAPPDATA%\\workspace-cleaner\\settings.json</span>'
        copy_tip = '설정 파일 경로를 클립보드에 복사합니다 — C:\\Users\\…\\AppData\\Local\\workspace-cleaner\\settings.json'
    else:
        desc = '설정 파일 없이 실행 중입니다 — 바꾼 값은 저장하지 않습니다'
        copy_tip = '설정 파일이 없습니다'
    controls = button('EAF7', '위치 열기', '탐색기에서 설정 파일이 있는 폴더를 엽니다', not has_file) + button('EBCC', '경로 복사', copy_tip, not has_file)
    return settings_v2.row('설정 파일', desc, controls)


def about_tab():
    logs = settings_v2.row('로그 폴더', '<span class="qmono">%LOCALAPPDATA%\\workspace-cleaner\\logs</span>', button('EAF7', '로그 폴더 열기', LOGS_TIP))
    notices = settings_v2.row('제3자 고지', '함께 배포할 고지 파일이 아직 없습니다.', button('EB14', '제3자 고지 열기', NOTICES_TIP, disabled=True))
    return f'''<div class="hpab" role="tabpanel" aria-label="정보">
<!-- 가운데 열 680. 위 여백 30 -->
<div class="hpabc">
<div class="hphero">
<div class="hplogo" aria-hidden="true">{ci('EB46', 28, '@acchi@')}</div>
<div>
<h2 class="hpname">Workspace Cleaner</h2>
<div class="hpver" aria-label="판 0.2.0, luil, Skia">판 <b>0.2.0</b> <span>· luil · Skia</span></div>
<p class="hpdesc">C++ 작업 영역의 빌드 산출물을 찾아 휴지통으로 정리합니다</p>
</div>
</div>

<!-- 안전 원칙 한 줄 -->
<div class="hpprin" role="note">{ci('EBA4', 16, '@acchi@')}<span>근거로 판정하고, 지우기 직전에 다시 확인하고, 지우지 않고 휴지통으로 옮깁니다.</span><a class="qlink" href="#" title="판정 방식 탭으로 옮깁니다">판정 방식 보기</a></div>

<!-- 파일과 고지: 설정 ▸ 정보와 같은 단추 -->
<div class="hprows">
{settings_file_row()}
{logs}
{notices}
</div>
</div>
</div>'''


def about_note():
    """정보 보드 아래 주석이다. 설정 파일이 없을 때의 줄."""
    return f'''<!-- 주석: 설정 파일 없이 실행 중일 때 -->
<div class="qann" style="left:100px;top:712px;width:1080px;height:76px;display:flex;align-items:center;gap:24px;padding:12px 20px 8px">
<div class="qat">설정 파일 없이 실행 중일 때 — 위치 열기 · 경로 복사 · 로그 폴더 열기가 꺼진다</div>
<div style="width:680px;flex:none">{settings_file_row(has_file=False)}</div>
<div class="qhint" style="flex:1;min-width:0;white-space:normal">로그 폴더 줄도 경로 대신 “설정 파일 위치를 몰라 로그를 남기지 못합니다”가 되고 “로그 폴더 열기”가 꺼진다(툴팁도 같은 글).</div>
</div>'''


# ── 보드 ────────────────────────────────────────────────────

NOTES = {
    'shortcuts': '단축키가 없는 명령도 명령 찾기(Ctrl+Shift+P)로 찾아 실행할 수 있습니다.',
    'judgment': '판정 근거는 크기 지도나 표에서 항목을 고르면 상세 카드에 보입니다.',
    'about': '이 PC의 이 사용자에게만 저장합니다. 연 작업 영역 안에는 아무것도 쓰지 않습니다.',
}


def board(name, title, tab, panel, extra, palette=HPAL):
    body = backdrop() + '''
<!-- 도움말 대화상자: 1080×652. 탭 셋, 꼬리 44에 "닫기" 하나 -->
''' + dialog('hp', '도움말', DLG_STYLE, tabs(tab) + '\n' + panel, footer(NOTES[tab]), glyph='EB32').replace('class="qdlg"', 'class="qdlg qset"', 1) + '\n' + extra + '\n</div>'
    write_board(name, title, CSS, body, palette)
    to_crlf(name)
    shoot(name)


if __name__ == '__main__':
    import sys
    which = sys.argv[1:] or ['HelpShortcuts', 'HelpJudgment', 'HelpAbout', 'HelpShortcutsLight']
    if 'HelpShortcuts' in which:
        board('HelpShortcuts', '도움말 — 단축키', 'shortcuts', shortcuts_tab(), shortcuts_note())
    if 'HelpJudgment' in which:
        board('HelpJudgment', '도움말 — 판정 방식', 'judgment', judgment_tab(), judgment_note())
    if 'HelpAbout' in which:
        board('HelpAbout', '도움말 — 정보', 'about', about_tab(), about_note())
    if 'HelpShortcutsLight' in which:
        board('HelpShortcutsLight', '도움말 — 단축키 (라이트)', 'shortcuts', shortcuts_tab(), shortcuts_note(), HPAL_LIGHT)
    print('ok')
