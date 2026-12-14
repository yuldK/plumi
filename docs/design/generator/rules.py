# 규칙·예외 관리 대화상자. 탭마다 보드 하나: Rules(산출물 조건), RulesExclusions(예외 폴더), RulesBuiltin(기본 규칙).
from kit import KIT_CSS, MONO, PAL, PAL_LIGHT, backdrop, check, ci, dialog, dropdown, seg, shoot, switch, text_input, write_board
import main_v2

DLG_STYLE = 'left:100px;top:50px;width:1080px;height:652px'

CSS = main_v2.CSS + KIT_CSS + '''
.qtabs{height:40px;flex:none;display:flex;align-items:stretch;padding:0 12px 0 8px;border-bottom:1px solid @div@}
.qtab{position:relative;display:flex;align-items:center;gap:6px;padding:0 12px;color:@fg2@;white-space:nowrap}
.qtab .ci{font-size:14px}
.qtab.on{color:@fg@;font-weight:600}
.qtab.on::after{content:"";position:absolute;left:8px;right:8px;bottom:-1px;height:2px;border-radius:1px;background:@acchi@}
.qtab .qbd{font-weight:400}
.qpri{margin-left:auto;display:flex;align-items:center;gap:4px;font-size:11px;color:@fg2@;white-space:nowrap}
.qpri b{font-weight:400;color:@fg@;background:@inbg@;border-radius:3px;padding:1px 6px;line-height:16px}
.qpri b.me{background:@acctint@;color:@note@}
.qpri .ci{font-size:12px;color:@fg2@}
.qcols{flex:1;min-height:0;display:flex}
.qlist{width:260px;flex:none;border-right:1px solid @div@;display:flex;flex-direction:column;min-height:0}
.qlt{height:44px;flex:none;display:flex;align-items:center;gap:4px;padding:0 8px 0 12px}
.qli{height:46px;margin:0 6px;padding:0 8px 0 8px;border-radius:4px;display:flex;align-items:center;gap:10px}
.qli.sel{background:@accsel@;box-shadow:inset 3px 0 0 @acc@}
.qli .qtx{flex:1;min-width:0;display:flex;flex-direction:column;gap:1px}
.qli .q1{display:flex;align-items:center;gap:6px}
.qli .q1 b{font-weight:600;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.qli .q1 .qid{margin-left:auto;font-size:11px;color:@fg2@;font-family:''' + MONO + '''}
.qli .q2{display:flex;align-items:center;font-size:11px;color:@fg2@;white-space:nowrap}
.qli .q2 .qp{overflow:hidden;text-overflow:ellipsis;min-width:0}
.qli .q2 .qn{margin-left:auto;padding-left:8px}
.qli.dim b{color:@fg2@;font-weight:400}
.qdot{width:6px;height:6px;border-radius:3px;background:@acchi@;flex:none}
.qlf{margin-top:auto;height:32px;flex:none;display:flex;align-items:center;padding:0 14px;font-size:11px;color:@fg2@;border-top:1px solid @div@}
.qform{flex:1;min-width:0;padding:14px 20px;display:flex;flex-direction:column;gap:8px}
.qfr{display:grid;grid-template-columns:84px minmax(0,1fr);column-gap:8px;align-items:center}
.qfr>.qhint{grid-column:2;margin-top:3px}
.qsub{display:flex;align-items:center;gap:8px;font-size:11px;color:@fg2@;margin:3px 0 0}
.qsub::after{content:"";flex:1;height:1px;background:@div@}
.qprev{width:320px;flex:none;border-left:1px solid @div@;background:@win@;padding:14px 16px;display:flex;flex-direction:column;box-sizing:border-box}
.qpg{height:24px;display:flex;align-items:center;gap:6px;font-size:11px;color:@fg2@;margin-top:8px;border-bottom:1px solid @div@}
.qpg b{font-weight:600;color:@fg@}
.qpr{height:24px;display:flex;align-items:center;gap:6px;white-space:nowrap}
.qpr .ci{font-size:14px;flex:none}
.qpr .qpp{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;font-family:''' + MONO + ''';font-size:11px}
.qpr .qps{color:@fg@;width:50px;text-align:right;flex:none}
.qpr .qpt{font-size:11px;color:@fg2@;width:60px;flex:none;text-align:right}
.qpr.dim .qpp,.qpr.dim .qps{color:@fg2@}
.qstk{height:6px;border-radius:3px;overflow:hidden;display:flex;gap:1px;background:@inbg@;margin-top:8px}
.qstk i{display:block;height:6px}
.qtb{display:grid;grid-template-columns:58px 64px 204px 104px 50px 62px 122px minmax(0,1fr);align-items:center;height:24px;padding:0 14px 0 6px;font-size:12px;white-space:nowrap}
.qtb>span{overflow:hidden;text-overflow:ellipsis;padding:0 6px;box-sizing:border-box}
.qtb>span:first-child{display:flex;justify-content:center;overflow:visible;padding:0}
.qtb.qth{height:28px;font-size:11px;color:@fg2@;border-bottom:1px solid @div@}
.qtb.qth>span{height:100%;display:flex;align-items:center;border-left:1px solid @div@}
.qtb.qth>span:first-child{border-left:0}
.qtb .qid{font-family:''' + MONO + ''';font-size:11px;color:@fg2@}
.qtb .qg{text-align:center}
.qtb .qds{color:@fg2@;font-size:11px}
.qtb.offr>span{color:@fg2@}
.qtb.sel{background:@accsel@;box-shadow:inset 3px 0 0 @acc@}
.qex{display:flex;flex-direction:column;gap:4px;min-width:0}
'''

# 우선순위 줄의 설명이다(src/domain/user_rules.h 머리 주석의 순서). 조각은 넷 그대로 두고, 조건이 짐작 판정을 이긴다는 것은 설명이 말한다.
PRIORITY_TIP = '앞의 것이 뒤의 것을 이깁니다. 예외 폴더는 무엇보다 먼저입니다. 산출물 조건은 다른 규칙이 판정하지 않은 곳과, 기본 규칙이 마커 없이 짐작만 한 곳(CM-06 검토 · CM-07 설치 위치)을 잡습니다.'
PRIORITY_NAME = '우선순위: 예외 폴더, 보호 규칙, 기본 규칙, 산출물 조건 순으로 이깁니다. 기본 규칙이 짐작만 한 곳(CM-06, CM-07)은 산출물 조건이 이깁니다'
# 끌 수 없는 규칙의 문구는 메뉴·표·꼬리 글이 이 한 줄을 같이 쓴다. 카탈로그 등급이 P인 규칙(PR-01·02·05·07, CM-04)이다.
LOCK_TIP = '보호(P) 규칙은 끌 수 없습니다'
GUESS_TIP = '마커 없이 이름·위치로 짐작한 판정입니다. 같은 곳에 맞는 산출물 조건이 있으면 조건이 앞섭니다.'


def tabs(active):
    defs = [
        ('rules', '산출물 조건', 'EAB3', '<span class="qbd" title="조건 4개 · 1개 꺼짐">4</span>'),
        ('exclusions', '예외 폴더', 'EB53', '<span class="qbd" title="예외 3개">3</span>'),
        ('builtin', '기본 규칙', 'EB29', '<span class="qbd w" title="끌 수 있는 기본 규칙 14개 가운데 1개를 껐습니다">1개 꺼짐</span>'),
    ]
    out = []
    for key, label, glyph, badge in defs:
        cls = 'qtab on' if key == active else 'qtab'
        out.append(f'<div class="{cls}" role="tab" aria-selected="{"true" if key == active else "false"}">{ci(glyph, 14)}{label}{badge}</div>')
    me = {'rules': 3, 'exclusions': 0, 'builtin': 2}[active]
    chain = []
    for index, label in enumerate(['예외 폴더', '보호 규칙', '기본 규칙', '산출물 조건']):
        chain.append(f'<b class="{"me" if index == me else ""}">{label}</b>')
    arrow = ci('EAB6', 12)
    return f'''<!-- 탭 줄: 40. 오른쪽 끝에 우선순위 한 줄 -->
<div class="qtabs">
<div role="tablist" aria-label="규칙 종류" style="display:flex">
{chr(10).join(out)}
</div>
<div class="qpri" role="note" aria-label="{PRIORITY_NAME}" title="{PRIORITY_TIP}">우선순위 {arrow.join(chain)} {ci('EA74', 14, '@fg2@', 'margin-left:2px')}</div>
</div>'''


def footer(note, dirty=True):
    save = '<button class="qb pri" title="바꾼 내용을 저장하고 다시 판정합니다 (Ctrl+Enter)">저장</button>' if dirty else '<button class="qb pri off" disabled title="바꾼 내용이 없습니다" style="opacity:.45">저장</button>'
    return f'''<div style="display:flex;align-items:center;gap:6px;color:@fg2@;font-size:11px;min-width:0">{ci('EA74', 14)}<span>{note}</span></div>
<div style="flex:1"></div>
<button class="qb" title="바꾼 내용을 버리고 닫습니다 (Esc)">취소</button>
{save}'''


def list_item(on, title, ident, line, count, selected=False, dirty=False, mono_title=False, warn=False):
    cls = 'qli' + (' sel' if selected else '') + ('' if on else ' dim')
    dot = '<i class="qdot" role="img" aria-label="저장하지 않은 변경" title="저장하지 않은 변경"></i>' if dirty else ''
    title_style = f' style="font-family:{MONO};font-weight:400"' if mono_title else ''
    count_style = ' style="color:@warn@"' if warn else ''
    return f'''<div class="{cls}" role="option" aria-selected="{"true" if selected else "false"}">
{switch(on, title + ' 켜짐')}
<div class="qtx">
<div class="q1"><b{title_style}>{title}</b>{dot}<span class="qid">{ident}</span></div>
<div class="q2"><span class="qp">{line}</span><span class="qn"{count_style}>{count}</span></div>
</div>
</div>'''


def mid(path, limit=22):
    """경로 칸은 가운데를 줄인다(표의 text_elide::middle과 같은 모양)."""
    if len(path) <= limit:
        return path
    head = (limit - 1) // 2
    return path[:head] + '…' + path[-(limit - 1 - head):]


def prev_row(glyph, color, path, size, tag, dim=False, tip=''):
    tip = tip or path
    cls = 'qpr dim' if dim else 'qpr'
    title = f' title="{tip}"' if tip else ''
    return f'<div class="{cls}" role="listitem"{title}>{ci(glyph, 14, color)}<span class="qpp">{mid(path)}</span><span class="qps">{size}</span><span class="qpt">{tag}</span></div>'


def error_note():
    """패턴 오류 문구를 모은 주석 띠다. 실제 화면에서는 패턴 칸 바로 아래 한 줄이다."""
    def sample(kind, value, cls, message, message_cls, placeholder=False):
        return f'''<div style="flex:1;min-width:0;display:flex;flex-direction:column;gap:2px">
<div style="display:flex;align-items:center;gap:8px"><span class="qlab" style="width:58px;font-size:11px">{kind}</span>{text_input(value, '패턴', 'mono ' + cls, 'flex:1;min-width:0', placeholder=placeholder)}</div>
<div class="{message_cls}" role="alert" style="margin-left:66px">{message}</div>
</div>'''
    return f'''<!-- 주석: 패턴 오류 문구. 실제 화면에는 패턴 칸 아래 한 줄로 선다 -->
<div class="qann" style="left:100px;top:716px;width:1080px;height:72px;display:flex;gap:20px;align-items:flex-start;padding-top:14px">
<div class="qat">패턴 칸의 오류·주의 — 칸 아래 한 줄. 오류가 있으면 "저장"이 꺼집니다</div>
{sample('비었을 때', '예: out, cmake-build-*', 'err', '패턴을 입력해 주세요', 'qerr', placeholder=True)}
{sample('폴더 이름', 'tools\\dist', 'err', '이름에는 \\ 를 쓸 수 없습니다', 'qerr')}
{sample('상대 경로', 'S:\\Lusain\\luil\\dist', 'err', '작업 영역 기준 상대 경로로 써 주세요', 'qerr')}
{sample('폴더 이름', '*', 'wrn', '모든 폴더가 맞습니다 — 1,204곳', 'qwrn')}
</div>'''


def rules_tab():
    items = '\n'.join([
        list_item(True, 'Ninja 출력', 'US-1', '폴더 이름 · out', '1곳 · 160 MB'),
        list_item(True, 'dist', 'US-2', '폴더 이름 · dist', '7곳 · 1.2 GB', selected=True, dirty=True),
        list_item(False, '링커 부산물', 'US-3', '파일 이름 · *.ilk', '꺼짐'),
        list_item(True, '셰이더 캐시', 'US-4', '상대 경로 · demo\\**\\shader-cache', '맞는 곳 없음', warn=True),
    ])
    preview = '\n'.join([
        prev_row('EAB2', '@acchi@', 'dist', '540 MB', '체크'),
        prev_row('EAB2', '@acchi@', 'tools\\packager\\dist', '310 MB', '체크'),
        prev_row('EAB2', '@acchi@', 'demo\\dist', '160 MB', '체크'),
        prev_row('EAB2', '@acchi@', 'examples\\widgets\\dist', '84 MB', '체크'),
        prev_row('EABC', '@fg2@', 'build\\wt-nodes\\dist', '96 MB', '체크 안 함', tip='다른 저장소 소속(wt-nodes) — 후보로 잡지만 처음부터 체크하지 않습니다'),
    ])
    hidden = '\n'.join([
        prev_row('EB12', '@fg2@', 'build\\vs2026\\dist', '22 MB', 'CM-01 안', dim=True, tip='기본 규칙 CM-01이 판정한 빌드 트리 안입니다. 그 후보에 이미 들어 있습니다'),
        prev_row('EA75', '@fg2@', 'third_party\\sdk\\dist', '18 MB', '예외 EX-1', dim=True, tip='예외 EX-1이 보호합니다'),
    ])
    return f'''<div class="qcols" role="tabpanel" aria-label="산출물 조건">

<!-- 조건 목록: 260 -->
<div class="qlist">
<div class="qlt">
<button class="qb" style="padding:0 10px" title="빈 조건을 더합니다 (Ctrl+N)">{ci('EA60')}조건 추가</button>
<div style="flex:1"></div>
<!-- 순서가 뜻을 가진다: 여러 조건이 같은 곳에 맞으면 위에 있는 켜진 조건 하나를 쓴다 -->
<button class="ib" aria-label="위로 옮기기" title="고른 조건을 위로 옮깁니다 (Alt+↑) — 같은 곳에 여러 조건이 맞으면 위에 있는 조건을 씁니다">{ci('EAA1')}</button>
<button class="ib" aria-label="아래로 옮기기" title="고른 조건을 아래로 옮깁니다 (Alt+↓)">{ci('EA9A')}</button>
<button class="ib" aria-label="조건 복제" title="고른 조건 복제 (Ctrl+D)">{ci('EBCC')}</button>
<button class="ib" aria-label="조건 삭제" title="고른 조건 삭제 (Delete)">{ci('EA81')}</button>
</div>
<div role="listbox" aria-label="산출물 조건" style="display:flex;flex-direction:column;gap:2px">
{items}
</div>
<div class="qlf" role="status" title="같은 곳에 여러 조건이 맞으면 목록에서 위에 있는 켜진 조건 하나를 씁니다">조건 4개 · 켜짐 3개 · 위에 있는 조건이 먼저</div>
</div>

<!-- 편집 폼 -->
<form class="qform" aria-label="조건 편집">
<div style="display:flex;align-items:center;gap:8px;height:24px">
<div style="font-size:13px;font-weight:600">dist</div>
<span class="qbd" style="font-family:{MONO}" title="조건 ID — 만들 때 정해지고 바뀌지 않습니다. 표의 규칙 열과 판정 근거에 보입니다">US-2</span>
<div style="flex:1"></div>
<label style="display:flex;align-items:center;gap:8px;color:@fg2@">켜짐{switch(True, '조건 켜짐', tip='끄면 이 조건은 판정하지 않습니다')}</label>
</div>
<div class="qfr"><label class="qlab">이름</label>{text_input('비워 두면 패턴이 이름이 됩니다', '이름', '', '', placeholder=True)}</div>
<div class="qfr"><label class="qlab">맞출 것</label>{seg(['폴더 이름', '파일 이름', '상대 경로', '안에 든 파일'], '폴더 이름', '맞출 것', fill=True)}
<div class="qhint">폴더 자기 이름이 패턴과 맞으면 그 폴더를 통째로 후보로 냅니다.</div></div>
<div class="qfr"><label class="qlab">패턴</label>{text_input('dist', '패턴', 'mono foc', caret=True)}
<div class="qhint"><code>*</code> 여러 글자 · <code>?</code> 한 글자 · 대소문자를 가리지 않습니다</div></div>
<div class="qfr"><label class="qlab">적용 범위</label>{seg(['모든 작업 영역', '이 작업 영역'], '모든 작업 영역', '적용 범위', fill=True)}
<div class="qhint">이 작업 영역 = <code>S:\\Lusain\\luil</code></div></div>
<div class="qsub">잡힌 항목의 판정</div>
<div class="qfr"><label class="qlab">분류</label>{dropdown('최종 산출물', '분류', 200)}</div>
<div class="qfr"><label class="qlab">등급</label><div>{seg(['확실 C', '후보 H', '검토 M'], '후보 H', '등급')}</div></div>
<div class="qfr"><label class="qlab">비용</label><div>{seg(['즉시 R0', '재빌드 R1', '다시 받기 R2'], '재빌드 R1', '재생성 비용')}</div></div>
<div class="qfr"><span></span><label style="display:flex;align-items:center;gap:8px;height:24px">{check(True, '처음부터 체크')}처음부터 체크해 둡니다</label>
<div class="qhint" style="margin-top:0">다른 저장소 소속과 다시 받기(R2)는 설정 ▸ 판정을 따릅니다.</div></div>
</form>

<!-- 미리 보기: 320. 지금 연 작업 영역에서 이 조건이 무엇을 잡는지 -->
<section class="qprev" aria-label="미리 보기">
<div style="display:flex;align-items:center;gap:6px;height:24px"><div style="font-weight:600">미리 보기</div><span class="qbd">{ci('EB46', 12)}luil</span><div style="flex:1"></div><span class="qbd a" title="저장하지 않은 조건으로 센 결과입니다">저장 전</span></div>
<div style="font-size:15px;font-weight:600;margin-top:6px" role="status">맞는 폴더 7개 · 1.2 GB</div>
<div class="qstk" role="img" aria-label="맞는 곳 가운데 새로 후보가 되는 비율 97%"><i style="width:97%;background:@barh@"></i><i style="flex:1;background:@ctl@"></i></div>
<div class="qpg"><b>새로 후보가 됩니다</b>5곳 · 1.19 GB<span style="margin-left:auto">처음 체크</span></div>
<div role="list" aria-label="새로 후보가 되는 곳">
{preview}
</div>
<div class="qpg" style="margin-top:12px"><b>다른 규칙이 먼저입니다</b>2곳 · 40 MB</div>
<div role="list" aria-label="다른 규칙이 먼저인 곳">
{hidden}
</div>
<!-- 주석: 이 조건(dist)에는 없는 두 경우의 행 모양. 실제 화면에서는 위 묶음들과 같은 자리에 선다 -->
<div class="qann" role="note" style="position:relative;margin:26px -9px 0;padding:12px 8px 8px">
<div class="qat" style="background:@win@">다른 조건이라면 — 이런 행도 나옵니다</div>
<div class="qpg" style="margin-top:0"><b>짐작 판정을 대신합니다</b>1곳 · 540 MB</div>
{prev_row('EAB2', '@acchi@', 'build\\video-benchmark', '540 MB', 'CM-06 대신', tip='기본 규칙 CM-06(흔한 빌드 폴더 이름)의 짐작보다 산출물 조건이 앞섭니다 — 검토 A에서 후보 H로 바뀌고 처음부터 체크합니다')}
<div class="qpg" style="margin-top:4px"><b>다른 규칙이 먼저입니다</b>1곳 · 12 MB</div>
{prev_row('EAB3', '@fg2@', 'demo\\out', '12 MB', 'US-1 먼저', dim=True, tip='목록에서 위에 있는 조건 US-1(Ninja 출력)이 먼저 잡았습니다')}
</div>
<div style="flex:1"></div>
<div class="qhint" style="display:flex;gap:6px;align-items:flex-start">{ci('EA74', 14, '@fg2@', 'margin-top:1px')}<span>칠 때마다 다시 셉니다. 저장하기 전에는 판정이 바뀌지 않습니다.</span></div>
</section>
</div>'''


def exclusions_tab():
    items = '\n'.join([
        list_item(True, 'third_party\\sdk', 'EX-1', '상대 경로 · 손으로 받은 SDK', '1곳 · 2.1 GB', mono_title=True),
        list_item(True, 'golden', 'EX-2', '폴더 이름 · 테스트 기준 이미지', '3곳 · 412 MB', selected=True, mono_title=True),
        list_item(False, '*.pfx', 'EX-3', '파일 이름 · 서명 인증서', '꺼짐', mono_title=True),
    ])
    protected = '\n'.join([
        prev_row('EA75', '@fg2@', 'tests\\golden', '310 MB', '보호'),
        prev_row('EA75', '@fg2@', 'build\\vs2026\\tests\\golden', '64 MB', '보호'),
        prev_row('EA75', '@fg2@', 'build\\video-vs\\tests\\golden', '38 MB', '보호'),
    ])
    split = '\n'.join([
        prev_row('EB12', '@gradec@', 'build\\vs2026', '4.2 GB', '나눠 지움', tip='golden을 남기고 나머지를 여러 단위로 나눠 휴지통으로 보냅니다'),
        prev_row('EB12', '@gradec@', 'build\\video-vs', '2.6 GB', '나눠 지움', tip='golden을 남기고 나머지를 여러 단위로 나눠 휴지통으로 보냅니다'),
    ])
    return f'''<div class="qcols" role="tabpanel" aria-label="예외 폴더">

<!-- 예외 목록: 260 -->
<div class="qlist">
<div class="qlt">
<div style="display:flex" role="group" aria-label="예외 추가">
<button class="qb" style="padding:0 10px;border-radius:3px 0 0 3px" title="폴더를 골라 예외로 더합니다 (Ctrl+N)">{ci('EA60')}예외 추가</button>
<button class="qb" style="min-width:0;width:26px;padding:0;margin-left:1px;border-radius:0 3px 3px 0" aria-label="예외 추가 방법" aria-haspopup="true" title="폴더 고르기… / 패턴 직접 입력">{ci('EAB4')}</button>
</div>
<div style="flex:1"></div>
<button class="ib" aria-label="예외 복제" title="고른 예외 복제 (Ctrl+D)">{ci('EBCC')}</button>
<button class="ib" aria-label="예외 삭제" title="고른 예외 삭제 (Delete)">{ci('EA81')}</button>
</div>
<div role="listbox" aria-label="예외 폴더" style="display:flex;flex-direction:column;gap:2px">
{items}
</div>
<div class="qlf" role="status" title="같은 곳에 여러 예외가 맞으면 목록에서 위에 있는 켜진 예외가 판정 근거에 보입니다">예외 3개 · 켜짐 2개</div>
</div>

<!-- 편집 폼 -->
<form class="qform" aria-label="예외 편집">
<div style="display:flex;align-items:center;gap:8px;height:24px">
<div style="font-size:13px;font-family:{MONO}">golden</div>
<span class="qbd" style="font-family:{MONO}" title="예외 ID — 보호 판정의 규칙 열에 보입니다">EX-2</span>
<div style="flex:1"></div>
<label style="display:flex;align-items:center;gap:8px;color:@fg2@">켜짐{switch(True, '예외 켜짐', tip='끄면 이 예외는 보호하지 않습니다')}</label>
</div>
<div class="qfr"><label class="qlab">맞출 것</label>{seg(['폴더 이름', '파일 이름', '상대 경로', '안에 든 파일'], '폴더 이름', '맞출 것', fill=True)}
<div class="qhint">이름이 패턴과 맞는 폴더와 그 아래 전부를 보호합니다.</div></div>
<div class="qfr"><label class="qlab">패턴</label><div style="display:flex;gap:6px">{text_input('golden', '패턴', 'mono', 'flex:1;min-width:0')}<button class="qb" style="padding:0 10px" title="작업 영역 안의 폴더를 골라 상대 경로로 채웁니다">{ci('EAF7')}폴더 고르기…</button></div>
<div class="qhint"><code>*</code> 여러 글자 · <code>?</code> 한 글자 · 대소문자를 가리지 않습니다</div></div>
<div class="qfr"><label class="qlab">적용 범위</label>{seg(['모든 작업 영역', '이 작업 영역'], '모든 작업 영역', '적용 범위', fill=True)}
<div class="qhint">이 작업 영역 = <code>S:\\Lusain\\luil</code></div></div>
<div class="qfr" style="align-items:start"><label class="qlab" style="line-height:28px">메모</label><div class="qin" role="textbox" aria-multiline="true" aria-label="메모" style="height:50px;align-items:flex-start;padding:5px 8px;white-space:normal;line-height:18px">테스트 기준 이미지. 손으로 고른 것이라 다시 만들 수 없음</div>
<div class="qhint">왜 남기는지 적어 둡니다. 표의 보호 행과 판정 근거에 보입니다.</div></div>
<div style="flex:1"></div>
<div style="display:flex;gap:8px;align-items:flex-start;border:1px solid @div@;border-radius:4px;padding:8px 10px;background:@win@">
{ci('EB53', 16, '@acchi@', 'margin-top:1px')}
<div class="qhint" style="color:@fg2@">맞는 폴더와 그 아래는 모두 <b style="color:@fg@;font-weight:600">보호(P)</b>가 되어 체크할 수 없습니다.<br>이 폴더를 품은 후보는 통째로 지우지 않고, 예외를 남기고 나눠 지웁니다.</div>
</div>
</form>

<!-- 미리 보기: 320 -->
<section class="qprev" aria-label="미리 보기">
<div style="display:flex;align-items:center;gap:6px;height:24px"><div style="font-weight:600">미리 보기</div><span class="qbd">{ci('EB46', 12)}luil</span><div style="flex:1"></div><span style="font-size:11px;color:@fg2@">저장됨</span></div>
<div style="font-size:15px;font-weight:600;margin-top:6px" role="status">맞는 폴더 3개 · 412 MB</div>
<div class="qpg"><b>보호합니다</b>3곳 · 412 MB</div>
<div role="list" aria-label="보호하는 곳">
{protected}
</div>
<div class="qpg" style="margin-top:12px"><b>이 예외를 품은 후보</b>2개 · 6.8 GB</div>
<div role="list" aria-label="이 예외를 품은 후보">
{split}
</div>
<div class="qhint" style="margin-top:8px">지우는 양은 102 MB 줄어듭니다. 체크는 그대로 남습니다.</div>
<div style="flex:1"></div>
<div class="qhint" style="display:flex;gap:6px;align-items:flex-start">{ci('EA74', 14, '@fg2@', 'margin-top:1px')}<span>줄을 누르면 대화상자를 닫고 크기 지도에서 그 폴더를 선택합니다.</span></div>
</section>
</div>'''


BUILTIN = [
    # (켜짐, ID, 이름, 분류, 등급, 비용, 지금 잡은 것, 설명)
    (True, 'CM-01', 'CMake 빌드 트리', '빌드 트리', 'C', 'R1', '5곳 · 11.9 GB', 'CMakeCache.txt와 CMakeFiles/가 있고 캐시의 위치·소스 루트가 실제와 맞는 폴더'),
    (True, 'CM-02', '고아 빌드 트리', '빌드 트리', 'H', 'R3', '없음', 'CMAKE_HOME_DIRECTORY의 소스 루트가 없어 다시 빌드할 수 없는 빌드 트리'),
    (True, 'CM-03', '복사·이동된 빌드 트리', '빌드 트리', 'M', 'R1', '없음', 'CMAKE_CACHEFILE_DIR이 실제 위치와 달라 CMake가 다시 쓰지 않는 빌드 트리'),
    (None, 'CM-04', '인소스 빌드', '빌드 트리', 'P', 'R1', '없음', '소스 폴더 안에서 구성한 빌드 — 통째로 지우면 소스가 사라지므로 보호합니다'),
    (True, 'CM-06', '흔한 빌드 폴더 이름', '컨테이너', 'A', 'R3', '2곳 · 1.3 GB', 'build·out 같은 이름의 마커 없는 폴더 아래 — 이름만으로는 알 수 없어 검토로 둡니다'),
    (True, 'CM-07', '설치 위치', '설치 산출물', 'M', 'R1', '없음', '빌드 트리의 CMAKE_INSTALL_PREFIX가 가리키는 작업 영역 안 폴더'),
    (True, 'CM-11', 'FetchContent 의존성', '의존성 캐시', 'C', 'R2', '5곳 · 1.1 GB', '빌드 트리 안 _deps/ — 네트워크에서 다시 받습니다'),
    (True, 'CM-12', 'vcpkg 설치 폴더', '의존성 캐시', 'C', 'R2', '없음', '빌드 트리 안 vcpkg_installed/ — 네트워크에서 다시 받습니다'),
    (True, 'VS-01', 'Visual Studio 캐시 하위', 'IDE 캐시', 'H', 'R0', '없음', '.vs/ 아래의 IntelliSense 데이터베이스와 색인'),
    (True, 'VS-03', 'Visual Studio .vs 폴더', 'IDE 캐시', 'H', 'R0', '없음', 'Visual Studio가 다시 만드는 캐시 폴더 — 사용자 설정 파일이 있으면 검토로 낮춥니다'),
    (True, 'VS-04', '레거시 IntelliSense 캐시', 'IDE 캐시', 'H', 'R0', '없음', 'VS2010~2013의 ipch/ 폴더'),
    (True, 'VS-07', 'Visual Studio 기본 출력 폴더', '최종 산출물', 'H', 'R1', '없음', '&lt;플랫폼&gt;\\&lt;구성&gt; 모양의 OutDir — MSBuild 마커가 없으면 검토로 낮춥니다'),
    (True, 'VS-08', 'Visual Studio 기본 중간 폴더', '중간 산출물', 'H', 'R1', '없음', 'Debug·Release 모양의 IntDir·OutDir — MSBuild 마커가 없으면 검토로 낮춥니다'),
    (True, 'OT-08', '스크립트가 받는 준비물', '의존성 캐시', 'H', 'R2', '4곳 · 1.7 GB', '같은 이름의 .json 고정 파일을 둔 *-prep 폴더 — 패키지 스크립트로 다시 받습니다'),
    (False, 'OT-09', 'Python 캐시', '중간 산출물', 'H', 'R0', '꺼짐', '__pycache__/ — 실행하면 저절로 다시 생깁니다'),
    (None, 'PR-01', 'git 메타데이터', '소스', 'P', '—', '1곳 · 1.6 GB', '.git과 그 안 — 절대 대상이 아닙니다'),
    (None, 'PR-02', '중첩 저장소 경계', '경계', 'P', '—', '3곳 · 7.4 GB', '서브모듈·worktree·중첩 저장소 — 상위를 통째로 지우지 못하게 막습니다'),
    (None, 'PR-05', '재분석 지점', '링크', 'P', '—', '없음', '정션·심볼릭 링크 — 따라가지 않고, 크기에 넣지 않고, 대상을 지우지 않습니다'),
    (None, 'PR-07', '소스 루트', '소스', 'P', '—', '1곳', '열린 작업 영역 루트와 각 빌드 트리의 소스 루트'),
]

# 산출물 조건이 이기는 기본 판정이다(user_rule_overrides_builtin).
GUESS = ('CM-06', 'CM-07')

GRADE_COLOR = {'C': '@gradec@', 'H': '@warn@', 'M': '@fg2@', 'A': '@fg2@', 'P': '@fg2@'}


def builtin_row(on, ident, name, category, grade, cost, hits, summary, selected=False):
    plain = name
    if on is None:
        toggle = f'<i class="ci" style="font-size:14px;color:@fg2@" role="img" aria-label="{ident} 항상 켜짐" title="{LOCK_TIP}">&#xEA75;</i>'
        cls = 'qtb'
    else:
        toggle = switch(on, f'{ident} {name} 켜짐')
        cls = 'qtb' if on else 'qtb offr'
    if selected:
        cls += ' sel'
    cost_color = '@warn@' if cost == 'R2' and on else '@fg2@'
    grade_color = '@fg2@' if on is False else GRADE_COLOR[grade]
    hits_style = ' style="color:@fg2@"' if hits in ('없음', '꺼짐') else ''
    # 짐작 판정(user_rule_overrides_builtin이 참인 규칙)은 이름 뒤에 배지를 단다. 끈 행에서는 다른 글과 같이 보조 색이다.
    if ident in GUESS:
        name = f'{name} <span class="qbd" style="margin-left:4px;vertical-align:1px" title="{GUESS_TIP}">짐작</span>'
    return f'''<div class="{cls}" role="row" aria-selected="{"true" if selected else "false"}" title="{ident} {plain} — {summary}">
<span>{toggle}</span><span class="qid">{ident}</span><span>{name}</span><span class="qds">{category}</span><span class="qg" style="color:{grade_color}">{grade}</span><span class="qg" style="color:{cost_color}">{cost}</span><span{hits_style}>{hits}</span><span class="qds">{summary}</span>
</div>'''


def builtin_tab():
    rows = '\n'.join(builtin_row(*entry, selected=(entry[1] == 'OT-09')) for entry in BUILTIN)
    return f'''<div role="tabpanel" aria-label="기본 규칙" style="flex:1;min-height:0;display:flex;flex-direction:column">

<!-- 도구 줄: 38 -->
<div style="height:38px;flex:none;display:flex;align-items:center;gap:8px;padding:0 12px">
{text_input('ID·이름 찾기', '기본 규칙 찾기', '', 'width:220px;height:26px', placeholder=True).replace('<span>', ci('EA6D', 14) + '<span>', 1)}
{seg(['모두 19', '켜짐 18', '꺼짐 1'], '모두 19', '켜짐으로 거르기')}
<div style="flex:1"></div>
<span class="qhint">끈 규칙이 잡던 곳은 판정 없음이 되고, 산출물 조건이 대신 잡을 수 있습니다.</span>
<button class="qb" style="padding:0 10px" title="끈 기본 규칙을 모두 다시 켭니다">{ci('EAE2')}모두 켜기</button>
</div>

<!-- 기본 규칙 표: 머리글 28, 행 24 -->
<div role="table" aria-label="기본 규칙" style="flex:1;min-height:0;overflow:hidden;border-top:1px solid @div@">
<div class="qtb qth" role="row"><span>켜짐</span><span>ID</span><span>이름</span><span>분류</span><span style="justify-content:center" title="신뢰도 등급">등급</span><span style="justify-content:center" title="재생성 비용">비용</span><span title="지금 연 작업 영역에서 이 규칙이 판정한 곳">지금 잡은 것</span><span>설명</span></div>
{rows}
</div>
</div>'''


def exclusions_note():
    """예외 폴더 보드 아래 주석이다. 조건 탭과 달리 순서 단추를 두지 않는 까닭을 적는다."""
    return '''<!-- 주석: 예외 목록에는 순서 단추가 없다 -->
<div class="qnote" style="left:100px;top:718px">예외 목록에는 "위로·아래로"가 없습니다 — 어느 예외가 맞아도 결과는 보호(P)로 같습니다. 여럿이 맞으면 위에 있는 켜진 예외가 판정 근거에 보입니다</div>'''


def builtin_note():
    """기본 규칙 보드 아래 주석 띠다. 화면에서는 올리면 뜨는 설명(툴팁) 글이다."""
    def tip(label, text, width):
        return f'''<div style="{width};min-width:0;display:flex;flex-direction:column;gap:3px">
<div class="qlab" style="font-size:11px;line-height:16px">{label}</div>
<div role="tooltip" style="background:@tipbg@;border:1px solid @tipbd@;border-radius:2px;padding:3px 8px;font-size:11px;line-height:16px">{text}</div>
</div>'''
    return f'''<!-- 주석: 설명(툴팁) 글. 우선순위 줄의 설명은 세 탭이 같다 -->
<div class="qann" style="left:100px;top:710px;width:1080px;height:82px;display:flex;gap:16px;align-items:flex-start;padding-top:12px">
<div class="qat">올리면 뜨는 설명 — 우선순위 줄 · 자물쇠 · "짐작" 배지</div>
{tip('우선순위 줄(세 탭 공통)', PRIORITY_TIP, 'flex:1')}
{tip('자물쇠 — PR-01·02·05·07, CM-04', LOCK_TIP, 'width:182px;flex:none')}
{tip('"짐작" 배지 — CM-06 · CM-07', GUESS_TIP, 'width:262px;flex:none')}
</div>'''


def board(name, title, tab, tab_body, foot, extra=''):
    body = backdrop() + f'''
<!-- 규칙·예외 관리 대화상자: 1080×652 -->
''' + dialog('rt', '규칙·예외 관리', DLG_STYLE, tabs(tab) + '\n' + tab_body, foot, glyph='EB12') + '\n' + extra + '\n</div>'
    write_board(name, title, CSS, body, PAL)
    shoot(name)
    if name == 'Rules':
        write_board('RulesLight', title + ' (라이트)', CSS, body, PAL_LIGHT)
        shoot('RulesLight')


if __name__ == '__main__':
    import sys
    which = sys.argv[1:] or ['Rules', 'RulesExclusions', 'RulesBuiltin']
    if 'Rules' in which:
        board('Rules', '규칙·예외 관리 — 산출물 조건', 'rules', rules_tab(),
              footer('저장하지 않은 변경 1개 — 저장하면 다시 판정합니다. 다시 스캔하지 않습니다.'), error_note())
    if 'RulesExclusions' in which:
        board('RulesExclusions', '규칙·예외 관리 — 예외 폴더', 'exclusions', exclusions_tab(),
              footer('바꾼 내용이 없습니다.', dirty=False), exclusions_note())
    if 'RulesBuiltin' in which:
        board('RulesBuiltin', '규칙·예외 관리 — 기본 규칙', 'builtin', builtin_tab(),
              footer('바꾼 내용이 없습니다. ' + LOCK_TIP + '.', dirty=False), builtin_note())
    print('ok')
