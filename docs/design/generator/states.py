# StatesV2 보드: 다른 보드가 한 상태만 보여서 빠진 상태를 한 장에 모은 문서용 보드다.
# 스캔 중의 윗줄, 주의·오류 정보 막대, 상세 카드의 다섯 경우, 표의 거른 상태와 빈 상태, 알림(토스트).
# 자리가 빠듯하다(세 열). 윗줄은 TOP, 아래 세 열은 Y0에서 시작하고 카드 높이는 HEIGHT에 적어 두고 쌓는다.
# 보드는 1280×900이다(다른 보드는 1280×800). 여러 줄 알림을 더하며 가운데 열이 800을 넘었다.
# 카드의 줄 수를 바꾸면 HEIGHT도 고친다(미리보기 PNG에서 잰 값이다).
from kit import KIT_CSS, MONO, PAL, ci, shoot, write_board
import main_v2
from main_v2 import legend_chip, table_row

# settings_trouble.py가 CSS를 이어 쓰므로 이 보드에만 쓰는 높이는 CSS가 아니라 쓸 때 더한다.
BOARD_HEIGHT = 900

CSS = main_v2.CSS + KIT_CSS + '''
.scp{position:absolute;font-size:11px;line-height:16px;color:@fg2@;white-space:nowrap}
.scp b{font-weight:600;color:@fg@}
.sfr{position:absolute;box-sizing:border-box;border:1px solid @div@;border-radius:4px;overflow:hidden;display:flex;flex-direction:column}
.spn{position:absolute;box-sizing:border-box;border:1px solid @div@;border-radius:4px;overflow:hidden;background:@surf@;display:flex;flex-direction:column}
.scard{padding:12px 14px;display:flex;flex-direction:column;gap:8px}
.sib{box-sizing:border-box;min-height:40px;border-radius:6px;background:@raised@;display:flex;align-items:flex-start;gap:8px;padding:8px 6px 8px 12px;margin:4px 8px 0}
.sib>.ci{margin-top:1px;flex:none}
.sib .stx{flex:1;min-width:0;line-height:17px}
.sib .stx b{font-weight:600;display:block}
.sib .sx{width:24px;height:24px;display:flex;align-items:center;justify-content:center;color:@fg2@;flex:none}
.sib .qb{flex:none;align-self:center}
.semp{flex:1;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:4px;padding:14px 16px;text-align:center}
.semp .ci{font-size:20px;color:@fg2@;margin-bottom:2px}
.semp b{font-weight:600}
.semp span{font-size:11px;line-height:16px;color:@fg2@}
.sto{height:40px;box-sizing:border-box;border-radius:6px;background:@raised@;border:1px solid @tipbd@;display:flex;align-items:center;gap:8px;padding:0 8px 0 10px;box-shadow:0 4px 12px @shadow@;white-space:nowrap}
.sto .stt{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis}
.sto .qb{height:24px;min-width:64px;width:64px;padding:0}
/* 꺼진 칩: 통째로 흐리게 하지 않고 글만 꺼진 색으로 그린다 */
.lg.dis,.lg.dis *{color:@fg3@}
.ssd{width:176px;flex:none;box-sizing:border-box;border-right:1px solid @div@;background:@surf@;display:flex;flex-direction:column}
.ssh{height:30px;flex:none;display:flex;align-items:center;gap:6px;padding:0 8px 0 12px;font-size:12px}
.ssr{height:30px;margin:0 6px;padding:0 8px;border-radius:4px;display:flex;align-items:center;gap:6px;white-space:nowrap}
.ssr b{font-weight:600;overflow:hidden;text-overflow:ellipsis}
.ssr .k{font-size:11px;color:@fg2@}
.ssr .z{margin-left:auto;color:@fg2@}
.spin{width:14px;height:14px;box-sizing:border-box;border-radius:7px;border:2px solid @inbd@;border-top-color:@acchi@;display:inline-block;flex:none}
'''


TOP = 8      # 윗줄 설명 글의 위쪽
FRAME = 226  # 윗줄 두 틀의 높이
Y0 = 260     # 아래 세 열의 첫 설명 글 위쪽
CAP = 18     # 설명 글에서 카드까지
GAP = 8      # 카드에서 다음 설명 글까지
HEIGHT = {'none': 135, 'plain': 208, 'multi': 112, 'excluded': 201, 'user': 218, 'toast': 40, 'wrap': 58, 'table': 168, 'empty': 112, 'blank': 156}


def stack(names):
    """한 열에 쌓는 카드들의 (설명 글 위쪽, 카드 위쪽)을 돌려준다."""
    out = {}
    top = Y0
    for name in names:
        out[name] = (top, top + CAP)
        top += CAP + HEIGHT[name] + GAP
    if top - GAP > BOARD_HEIGHT - 8:
        raise SystemExit(f'StatesV2: 열이 넘친다 {names} {top - GAP}')
    return out


def info_bar(glyph, tone, title, message, action='', tip=''):
    """luil info_bar_element의 모양이다: 바탕 raised, 테는 심각도 색, 모서리 6, 제목 줄과 본문 줄."""
    button = f'<button class="qb" style="height:24px" title="{tip}">{action}</button>' if action else ''
    return f'''<div class="sib" role="status" style="border:1px solid {tone}">
{ci(glyph, 16, tone)}
<div class="stx"><b>{title}</b>{message}</div>
{button}
<span class="sx" role="button" aria-label="닫기" title="닫기">{ci('EA76', 14)}</span>
</div>'''


def toast(glyph, tone, text, action='', tip=''):
    button = f'<button class="qb" title="{tip}">{action}</button>' if action else ''
    return f'<div class="sto" role="status">{ci(glyph, 14, tone)}<span class="stt">{text}</span>{button}</div>'


def wrapped_toast(glyph, tone, lines, action='', tip=''):
    """여러 줄 알림이다(luil `toast_config::max_lines`). 높이는 위아래 10 + 줄 19 × 줄 수이고 한 줄이면 40이다.
    줄은 luil이 바꾸는 자리(공백·하이픈 뒤 따위. 라틴 글자·숫자·한글로 끝나는 폴더 이름 뒤의 경로 구분자 \\ 앞에서는 바꾸지
    않고, 그 \\ 뒤도 다음 이름이 글자·숫자·.·-로 시작하면 바꾸지 않는다. 다음 이름이 여는 괄호나 $·+·%로 시작하면 \\ 뒤에서,
    -·한자·)로 끝나는 이름 뒤에서는 \\ 앞에서 바꿀 수 있다 — 다만 (x86)처럼 ) 바로 앞이 숫자면 붙는다. 드라이브 글자의 :와
    첫 \\ 사이에서도 바꿀 수 있다. 바꿀 자리가 없는 긴 이름은 글자 사이에서 바꾼다)에서 미리 나눠 <br>로 고정한다."""
    button = f'<button class="qb" title="{tip}">{action}</button>' if action else ''
    height = max(40, 19 * len(lines) + 20)
    return f'<div class="sto" role="status" style="height:{height}px">{ci(glyph, 14, tone)}<span class="stt" style="line-height:19px">{"<br>".join(lines)}</span>{button}</div>'


def card_head(name, badges, check=''):
    return f'''<div style="display:flex;align-items:center;gap:6px;height:20px">
<div style="font-size:13px;font-weight:600;margin-right:2px">{name}</div>
{badges}
<div style="flex:1"></div>
{check}
</div>'''


def path_line(path, copy_tip='경로 복사 (Ctrl+Shift+C)', reveal=True):
    reveal_part = f'''<button class="ib" style="width:22px;height:22px" aria-label="탐색기에서 보기" title="탐색기에서 보기 (Ctrl+Shift+E)">{ci('EB14', 14)}</button>''' if reveal else ''
    return f'''<div style="display:flex;align-items:center;gap:2px;color:@fg2@;font-size:11px;height:22px;margin:-2px 0">
<span style="flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap" title="{path}">{path}</span>
<button class="ib" style="width:22px;height:22px" aria-label="경로 복사" title="{copy_tip}">{ci('EBCC', 14)}</button>
{reveal_part}
</div>'''


def numbers(items):
    cells = ''.join(f'<div><div class="kv">{label}</div><div>{value}</div></div>' for label, value in items)
    return f'<div style="display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:8px">{cells}</div>'


def evidence(lines):
    rows = ''.join(f'<div>{line}</div>' for line in lines)
    return f'''<div aria-label="판정 근거" style="font-size:11px;line-height:17px;color:@fg2@;font-family:{MONO};background:@win@;border-radius:3px;padding:6px 8px">{rows}</div>'''


def scanning():
    tools = f'''<span style="font-size:11px;color:@fg2@;margin-right:6px;display:flex;align-items:center;gap:6px"><i class="spin" role="img" aria-label="진행 중"></i>스캔하는 중… 12초</span>
<button class="ib" aria-label="스캔 중지" title="스캔 중지 (Esc)">{ci('EAD7')}</button>
<button class="ib" aria-label="규칙·예외 관리" title="규칙·예외 관리 (Ctrl+Shift+R)">{ci('EB12')}</button>
<button class="ib on" aria-label="오른쪽 패널" aria-pressed="true" title="오른쪽 패널 (Ctrl+B)">{ci('EBF4')}</button>
<button class="ib" aria-label="설정" title="설정 (Ctrl+,)">{ci('EB51')}</button>'''
    menus = ''.join(f'<div class="mi" role="menuitem">{label}</div>' for label in ['파일(F)', '편집(E)', '보기(V)', '규칙(R)', '도움말(H)'])
    chips = ''.join(
        legend_chip(cls, name, '—' if cls != 'o' else '', f'{name} — 스캔이 끝나면 크기가 보입니다').replace('class="lg"', 'class="lg dis" disabled aria-disabled="true"', 1)
        for cls, name in [('c', '확실'), ('h', '후보'), ('m', '검토'), ('d', '의존성'), ('p', '보호'), ('o', '기타')])
    return f'''<div class="sfr" style="left:12px;top:{TOP + CAP}px;width:622px;height:{FRAME}px">
<div class="mbar"><div role="menubar" aria-label="메뉴 막대" style="display:flex;align-items:center">{menus}</div><div style="flex:1"></div>{tools}</div>
<div class="nav">
<button class="ib off" disabled aria-label="뒤로" title="뒤로 (Alt+←) — 스캔하는 중입니다">{ci('EA9B')}</button>
<button class="ib off" disabled aria-label="앞으로" title="앞으로 (Alt+→) — 스캔하는 중입니다">{ci('EA9C')}</button>
<button class="ib off" disabled aria-label="위로" title="위로 (Alt+↑) — 스캔하는 중입니다" style="margin-right:4px">{ci('EAA1')}</button>
<span class="seg cur" aria-current="location">luil</span>
<div style="flex:1;min-width:8px"></div>
<div role="group" aria-label="분류 강조" aria-disabled="true" style="display:flex;align-items:center;gap:4px">{chips}</div>
</div>
<div style="flex:1;display:flex;min-height:0">
<aside class="ssd" aria-label="작업 영역 목록">
<div class="ssh"><b style="font-weight:600">작업 영역</b><span class="bd" style="background:@inbg@;color:@fg2@;display:inline-flex;align-items:center;gap:4px" role="status"><i class="spin" style="width:10px;height:10px;border-width:2px" aria-hidden="true"></i>찾는 중 3곳</span></div>
<div class="ssr" role="option" aria-selected="false" aria-label="ahc, 찾는 중">{ci('EB46', 14, '@fg2@')}<b>ahc</b><span class="k">VS</span><span class="z">…</span></div>
<div class="ssr" role="option" aria-selected="false" aria-label="luil, 찾는 중">{ci('EB46', 14, '@fg2@')}<b>luil</b><span class="k">CMake</span><span class="z">…</span></div>
<div class="ssr" role="option" aria-selected="false" aria-label="cyella, 찾는 중">{ci('EB46', 14, '@fg2@')}<b>cyella</b><span class="k">CMake</span><span class="z">…</span></div>
<div style="flex:1"></div>
<div class="ssr" style="color:@fg3@;border:1px dashed @div@;height:24px;margin-bottom:6px" aria-disabled="true">작업 영역 밖 …</div>
</aside>
<div style="flex:1;min-width:0;display:flex;align-items:center;justify-content:center">
<div role="status" style="width:392px;box-sizing:border-box;background:@surf@;border:1px solid @div@;border-radius:8px;padding:14px 18px;display:flex;flex-direction:column;gap:8px">
<div style="display:flex;align-items:center;gap:8px"><i class="spin" role="img" aria-label="진행 중"></i><b style="font-weight:600">스캔하는 중…</b><span style="color:@fg2@">파일 166,392개 · 폴더 14,938개 · 49.9 GB</span></div>
<div style="font-family:{MONO};font-size:11px;line-height:17px;background:@win@;border-radius:3px;padding:5px 8px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap" title="지금 읽는 폴더">S:\\Lusain\\luil\\build\\vs2026\\third_party\\skia.dir\\Debug</div>
<div style="display:flex;align-items:center;gap:8px"><span style="font-size:11px;color:@fg2@">경과 12초 · 스레드 8개</span><div style="flex:1"></div><button class="qb" title="스캔 중지 (Esc)">{ci('EAD7', 14)}취소</button></div>
</div>
</div>
</div>
</div>'''


def notices():
    return f'''<div class="sfr" style="left:646px;top:{TOP + CAP}px;width:622px;height:{FRAME}px;padding-bottom:4px">
{info_bar('EA74', '@blue@', 'CMake 작업 영역이 아닙니다', '크기만 보고, 산출물은 마커가 있는 빌드 트리만 판정합니다.')}
{info_bar('EA6C', '@warn@', '일부 폴더를 열지 못했습니다', '폴더 3개를 열지 못해 그 아래 크기는 합계에서 빠졌습니다.', '목록 보기', '열지 못한 폴더와 이유를 봅니다')}
{info_bar('EA6C', '@warn@', '고정 드라이브가 아닙니다', '휴지통을 쓸 수 없는 드라이브라 "휴지통으로 이동"을 껐습니다.')}
{info_bar('EA87', '@err@', '스캔하지 못했습니다', 'S:\\Lusain\\old-project — 폴더를 찾을 수 없습니다.', '다시 시도', '같은 폴더를 다시 스캔합니다 (F5)')}
</div>'''


def cards():
    unchecked = '<label style="display:flex;align-items:center;gap:6px;color:@fg2@" title="휴지통으로 보낼 항목에 넣습니다 (Space)"><span class="cb" role="checkbox" aria-checked="false" aria-label="{} 체크"></span>체크</label>'
    checked = '<label style="display:flex;align-items:center;gap:6px;color:@fg2@" title="휴지통으로 보낼 항목에서 뺍니다 (Space)"><span class="cb on" role="checkbox" aria-checked="true" aria-label="{} 체크">' + ci('EAB2') + '</span>체크</label>'
    mixed = '<label style="display:flex;align-items:center;gap:6px;color:@fg2@" title="고른 5개 모두에 적용합니다 (Space)"><span class="cb mx" role="checkbox" aria-checked="mixed" aria-label="고른 항목 체크"></span>체크</label>'
    neutral = '<span class="bd" style="background:@inbg@;color:@fg2@">{}</span>'
    left = stack(['none', 'plain', 'multi'])
    mid = stack(['excluded', 'user', 'toast', 'wrap'])
    return f'''<!-- 상세 카드: 선택 없음 -->
<div class="scp" style="left:12px;top:{left['none'][0]}px"><b>상세 카드 — 선택 없음</b> · 연 곳의 요약</div>
<div class="spn" style="left:12px;top:{left['none'][1]}px;width:420px">
<section class="scard" aria-label="선택한 항목">
{card_head('luil', neutral.format('CMake 작업 영역') + neutral.format('git'))}
{path_line('S:\\Lusain\\luil')}
{numbers([('전체', '18.6 GB'), ('산출물', '15.0 GB'), ('체크', '7.0 GB'), ('후보', '12개')])}
<div style="display:flex;align-items:flex-start;gap:6px;font-size:11px;line-height:16px;color:@fg2@">{ci('EA74', 14, '@fg2@', 'margin-top:1px')}<span>칸이나 행을 누르면 판정 근거가 보입니다.</span></div>
</section>
</div>

<!-- 상세 카드: 판정 없는 폴더 — 산출물로 지정이 켜지는 자리. 기본 규칙이 짐작만 한 곳(CM-06·CM-07)에서도 켜진다(MainV2) -->
<div class="scp" style="left:12px;top:{left['plain'][0]}px"><b>판정 없는 폴더(기타)</b> · "산출물로 지정…" 켜짐 — 짐작 판정(CM-06·CM-07)에서도 켜짐</div>
<div class="spn" style="left:12px;top:{left['plain'][1]}px;width:420px">
<section class="scard" aria-label="선택한 항목">
{card_head('dist', neutral.format('기타') + neutral.format('판정 없음'))}
{path_line('S:\\Lusain\\luil\\tools\\packager\\dist')}
{numbers([('할당 크기', '310 MB'), ('논리 크기', '306 MB'), ('파일', '212개'), ('폴더', '9개')])}
{evidence(['어떤 규칙도 이 폴더를 판정하지 않았습니다'])}
<div style="display:flex;align-items:flex-start;gap:6px;font-size:11px;line-height:16px;color:@fg2@">{ci('EA61', 14, '@warn@', 'margin-top:1px')}<span>빌드가 만든 폴더면 산출물로 지정하세요. 다음부터 자동으로 찾습니다.</span></div>
<div style="display:flex;gap:6px">
<button class="btn" title="이 폴더와 그 아래를 지우지 않게 보호합니다 (Ctrl+E)">{ci('EB53')}예외로 지정…</button>
<button class="btn" title="이 폴더를 산출물로 판정하는 조건을 만듭니다 (Ctrl+M)">{ci('EA60')}산출물로 지정…</button>
<div style="flex:1"></div>
<button class="btn" title="이 폴더를 크기 지도에 크게 보입니다 (Enter)">{ci('EB81')}여기로 확대</button>
</div>
</section>
</div>

<!-- 상세 카드: 여러 행 선택 -->
<div class="scp" style="left:12px;top:{left['multi'][0]}px"><b>여러 행 선택</b> · 합계와 세 상태 체크, 경로 복사만</div>
<div class="spn" style="left:12px;top:{left['multi'][1]}px;width:420px">
<section class="scard" aria-label="선택한 항목">
{card_head('5개 선택', neutral.format('2개 체크됨'), mixed)}
{path_line('build\\vs2026 외 4개', '경로 5개 복사 (Ctrl+Shift+C)', reveal=False)}
{numbers([('할당 크기', '9.4 GB'), ('체크한 크기', '6.8 GB'), ('파일', '48,210개'), ('폴더', '3,106개')])}
</section>
</div>

<!-- 상세 카드: 예외로 보호한 폴더 — 체크 자리를 비우고, 고칠 길을 단추로 준다 -->
<div class="scp" style="left:444px;top:{mid['excluded'][0]}px"><b>보호 — 예외 폴더(EX-1)</b> · 체크 상자 없음, "예외 편집…"으로 되돌림</div>
<div class="spn" style="left:444px;top:{mid['excluded'][1]}px;width:420px">
<section class="scard" aria-label="선택한 항목">
{card_head('sdk', '<span class="bd" style="background:@inbg@;color:@fg2@">' + ci('EA75', 12) + '보호 P</span>' + neutral.format('예외 폴더'))}
{path_line('S:\\Lusain\\luil\\third_party\\sdk')}
{numbers([('할당 크기', '2.1 GB'), ('논리 크기', '2.1 GB'), ('파일', '8,412개'), ('폴더', '377개')])}
{evidence(['<span style="color:@fg@">EX-1</span> 예외 폴더 · 상대 경로 = third_party\\sdk', '메모: 손으로 받은 SDK'])}
<div style="display:flex;gap:6px">
<button class="btn" title="규칙·예외 관리에서 예외 EX-1을 엽니다">{ci('EA73')}예외 편집…</button>
<button class="btn off" disabled aria-disabled="true" title="산출물로 지정할 수 없습니다 — 보호하는 폴더입니다">{ci('EA60')}산출물로 지정…</button>
<div style="flex:1"></div>
<button class="btn" title="이 폴더를 크기 지도에 크게 보입니다 (Enter)">{ci('EB81')}여기로 확대</button>
</div>
</section>
</div>

<!-- 상세 카드: 산출물 조건이 기본 규칙의 짐작(CM-06)을 이긴 폴더. 근거 둘째 줄에 자리를 내준 규칙이 남고,
     "산출물로 지정…" 자리에는 그 조건을 여는 "조건 편집…"이 선다(예외 폴더의 "예외 편집…"과 같은 길) -->
<div class="scp" style="left:444px;top:{mid['user'][0]}px"><b>산출물 조건이 짐작을 이긴 폴더(US-5)</b> · 근거에 자리를 내준 규칙, "조건 편집…"</div>
<div class="spn" style="left:444px;top:{mid['user'][1]}px;width:420px">
<section class="scard" aria-label="선택한 항목">
{card_head('video-benchmark', '<span class="bd" style="background:@warnsoft@;color:@warnfg@" title="후보 H — 산출물 조건이 정한 등급입니다">후보 H</span>' + '<span class="bd" style="background:@inbg@;color:@fg2@" title="재생성 비용 R1 — 다시 빌드하면 생깁니다">비용 R1</span>' + neutral.format('산출물 조건'), checked.format('video-benchmark'))}
{path_line('S:\\Lusain\\luil\\build\\video-benchmark')}
{numbers([('할당 크기', '540 MB'), ('논리 크기', '533 MB'), ('파일', '846개'), ('폴더', '58개')])}
{evidence(['<span style="color:@warn@">US-5</span> 산출물 조건 · 벤치마크 출력 · 폴더 이름 = video-benchmark', '기본 규칙 CM-06(흔한 빌드 폴더 이름)의 짐작보다 산출물 조건이 앞섭니다'])}
<div style="display:flex;gap:6px">
<button class="btn" title="이 폴더와 그 아래를 지우지 않게 보호합니다 (Ctrl+E)">{ci('EB53')}예외로 지정…</button>
<button class="btn" title="규칙·예외 관리에서 조건 US-5를 엽니다">{ci('EA73')}조건 편집…</button>
<div style="flex:1"></div>
<button class="btn" title="이 폴더를 크기 지도에 크게 보입니다 (Enter)">{ci('EB81')}여기로 확대</button>
</div>
</section>
</div>

<!-- 알림(토스트): 한 줄이면 높이 40, 창 아래 가운데, 요약 막대 위 12. 동작 단추는 폭 64이고 동작이 없으면 글만 쓴다 -->
<div class="scp" style="left:444px;top:{mid['toast'][0]}px"><b>알림(토스트)</b> · 한 줄이면 40×420 · 동작 단추 폭 64, 없으면 글만 · 요약 막대 위 12</div>
<div style="position:absolute;left:444px;top:{mid['toast'][1]}px;width:420px">
{toast('EBA4', '@acchi@', '예외로 지정했습니다 — third_party\\skia-prep', '되돌리기', '예외 EX-4를 지우고 다시 판정합니다')}
</div>

<!-- 여러 줄 알림: 글이 한 줄 자리(376, 동작 단추가 있으면 306)를 넘으면 줄을 바꿔 세 줄까지 쓴다. 높이는 위아래 10 + 줄 19 × 줄 수(2줄 58 · 3줄 77)이고
     글리프·단추는 세로 가운데에 선다. 세 줄에도 넘치면 마지막 줄의 끝을 줄인다. 모든 알림이 같고, 넘치는 것은 경로·까닭이 붙은 알림이다
     (없는 폴더·끌어 놓은 파일·설정 저장 실패) -->
<div class="scp" style="left:444px;top:{mid['wrap'][0]}px"><b>여러 줄 알림</b> · 넘치면 줄을 바꿔 최대 3줄, 높이는 줄 수만큼(위아래 10 + 줄 19: 2줄 58 · 3줄 77) · 3줄을 넘으면 마지막 줄 끝을 줄임</div>
<div style="position:absolute;left:444px;top:{mid['wrap'][1]}px;width:420px">
{wrapped_toast('EA87', '@err@', ['폴더를 찾지 못했습니다: D:\\work\\example\\products\\desktop-', 'suite\\build\\vs2026-x64-release'])}
</div>'''


def tables():
    rows = '\n'.join([
        table_row(False, 'third_party\\skia-prep', '629 MB', 20, '@bard@', 'H', '@warn@', 'R2', '@warn@', 'OT-08', selected=True),
        table_row(False, 'build\\wt-nodes\\third_party\\skia-prep', '517 MB', 16, '@bard@', 'H', '@warn@', 'R2', '@warn@', 'OT-08'),
        table_row(False, 'build\\wt-merge\\third_party\\skia-prep', '336 MB', 11, '@bard@', 'H', '@warn@', 'R2', '@warn@', 'OT-08'),
        table_row(False, 'third_party\\skia-prep-archives', '170 MB', 5, '@bard@', 'H', '@warn@', 'R2', '@warn@', 'OT-08'),
    ]).replace('grid-template', 'grid-template')
    right = stack(['table', 'empty', 'blank'])
    return f'''<!-- 표: 검색과 분류로 거른 상태 -->
<div class="scp" style="left:876px;top:{right['table'][0]}px"><b>표 — 거르는 중</b> · 배지 "맞는 수 / 전체", 지우기 단추, 켜진 거르기</div>
<div class="spn" style="left:876px;top:{right['table'][1]}px;width:392px">
<div style="display:flex;align-items:center;height:36px;flex:none;padding:0 8px 0 14px;gap:6px">
<div style="font-weight:600">산출물 후보</div>
<span class="bd" style="background:@inbg@;color:@fg2@;margin-right:4px" title="맞는 후보 4개 · 전체 12개">4 / 12</span>
<div role="search" style="flex:1;height:26px;box-sizing:border-box;border:1px solid @acchi@;border-radius:3px;background:@inbg@;display:flex;align-items:center;gap:5px;padding:0 2px 0 8px" title="이름이나 경로로 거릅니다 (Ctrl+F)">
{ci('EA6D', 14, '@fg2@')}<span aria-label="산출물 찾기" style="flex:1">skia</span><span role="button" aria-label="검색어 지우기" title="검색어 지우기 (Esc)" style="width:22px;height:22px;display:flex;align-items:center;justify-content:center;color:@fg2@">{ci('EA76', 14)}</span>
</div>
<button class="ib on" aria-label="분류 거르기" aria-haspopup="true" title="분류 거르기 — 의존성만 보이는 중" style="color:@acchi@">{ci('EBCE')}</button>
<button class="ib" aria-label="보호 행 숨기기" aria-pressed="false" title="보호 행 숨기기 (Ctrl+H)">{ci('EA75')}</button>
</div>
<div role="table" aria-label="산출물 후보">
<div class="row hd" role="row">
<span class="hm" style="border-left:0"><span class="cb" role="checkbox" aria-checked="false" aria-label="모두 체크" title="모두 체크 — 보이는 4개 중 0개"></span></span>
<span>이름</span>
<span class="he" aria-sort="descending" title="크기 — 큰 것부터">크기{ci('EAB4', 12)}</span>
<span class="hm">등급</span><span class="hm">비용</span><span>규칙</span>
</div>
{rows}
</div>
<div style="height:8px"></div>
</div>

<!-- 표: 빈 상태 둘 -->
<div class="scp" style="left:876px;top:{right['empty'][0]}px"><b>표 — 맞는 항목 없음</b> · 검색·거르기로 0개</div>
<div class="spn" style="left:876px;top:{right['empty'][1]}px;width:392px;height:{HEIGHT['empty']}px">
<div class="semp" role="status">{ci('EB4E')}<b>맞는 항목이 없습니다</b><span>"skai"와 맞는 후보가 없습니다. <a class="qlink" href="#" title="검색어와 분류 거르기를 모두 풉니다 (Esc)">거르기 풀기</a></span></div>
</div>
<div class="scp" style="left:876px;top:{right['blank'][0]}px"><b>표 — 후보 없음</b> · 스캔은 끝났고 잡힌 것이 없을 때</div>
<div class="spn" style="left:876px;top:{right['blank'][1]}px;width:392px;height:{HEIGHT['blank']}px">
<div class="semp" role="status">{ci('EBA4')}<b>산출물 후보가 없습니다</b><span>정리할 빌드 산출물을 찾지 못했습니다.<br>기본 규칙이 놓친 폴더가 있으면 조건으로 더해 두세요.</span>
<button class="qb" style="margin-top:6px" title="규칙·예외 관리의 산출물 조건 탭에서 새 조건을 만듭니다">{ci('EA60', 14)}산출물 조건 추가…</button></div>
</div>'''


def body():
    return f'''<div class="root">
<div class="scp" style="left:12px;top:{TOP}px"><b>스캔 중(S1, 폴더 열기)</b> · 다시 스캔이 "스캔 중지"로 바뀌고 탐색·범례는 꺼집니다. 왼쪽은 찾는 중 사이드바</div>
{scanning()}
<div class="scp" style="left:646px;top:{TOP}px"><b>주의·오류(S6)</b> · 탐색 막대 아래 정보 막대. 닫을 수 있고, 다시 스캔하면 다시 판단합니다</div>
{notices()}
{cards()}
{tables()}
</div>'''


if __name__ == '__main__':
    write_board('StatesV2', '상태 모음 v0.2 — 스캔 중·정보 막대·상세 카드·표·알림', CSS + f'.root{{height:{BOARD_HEIGHT}px}}', body(), PAL, BOARD_HEIGHT)
    shoot('StatesV2', BOARD_HEIGHT)
    print('ok')
