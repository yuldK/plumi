# SettingsCarry 보드 둘: 깨진 설정을 옮긴 실행(damaged_moved) 다음에도 경고와 처음 체크 끄기를 이어 가는 설계의 문서용 보드다.
# SettingsCarry: 흐름 띠(실행 1 → 실행 2…N → X → 확인 창 → 다음 실행)와 단계마다 디스크에 있는 것, 960 틀 안의 막대 넷
# (실행 1 · 실행 2…N · 이름 모름 · X가 꺼진 막대)과 툴팁, unreviewed 실행의 삭제 확인 경고 줄, 표시 칸과 한계 메모.
# SettingsCarryClose: 닫기 확인 창 둘(이름을 앎 · 이름 모름, luil message box), 시작 화면 조각과 닫은 뒤 초점, 알림 글 묶음.
# 막대·확인 창의 치수는 luil(info_bar_element.cpp·message_box_element.cpp)의 것이다. 글 폭은 hangul_safe_width 규칙
# (한글 음절 1em + 나머지는 Segoe UI 폭)으로 잰 값이다. 막대 모양은 settings_trouble.py와 같은 것을 쓴다.
from kit import PAL, ci, check, shoot, write_board
import settings_trouble
from settings_trouble import BAR_TEXT, CLOSE_TIP, bar
from states import toast

MONO = "'Cascadia Code',Consolas,'Malgun Gothic',monospace"

CSS = settings_trouble.CSS + '''
.fcard{position:absolute;box-sizing:border-box;width:236px;height:150px;border:1px solid @div@;border-radius:6px;background:@surf@;padding:8px 10px;display:flex;flex-direction:column;gap:5px}
.fcard.cur{border-color:@warn@}
.fcard.ok{border-color:@acchi@}
.fhd{display:flex;align-items:center;gap:6px;height:18px;white-space:nowrap}
.fhd b{font-weight:600;font-size:12px}
.ftx{font-size:11px;line-height:15px;color:@fg2@}
.ftx b{color:@fg@;font-weight:600}
.fdisk{margin-top:auto;border-radius:3px;background:@inbg@;padding:4px 6px;display:flex;flex-direction:column;gap:1px}
.fdisk>div{display:flex;align-items:baseline;gap:6px;height:15px;white-space:nowrap;font-size:11px}
.fdisk code{font-family:''' + MONO + ''';font-size:10.5px;color:@fg@;width:108px;flex:none}
.fdisk span{color:@fg2@;overflow:hidden;text-overflow:ellipsis}
.fdisk .mk{color:@warnfg@;font-style:normal}
.farr{position:absolute;width:19px;height:20px;display:flex;align-items:center;justify-content:center;color:@fg2@}
.mbx{position:absolute;box-sizing:border-box;width:360px;background:@surf@;border:1px solid @div@;border-radius:8px;box-shadow:0 8px 24px @popshadow@;padding:20px}
.mbx .mgl{position:absolute;left:20px;top:20px;width:24px;height:24px;display:flex;align-items:center;justify-content:center}
.mbx .mtt{margin-left:36px;font-size:14px;line-height:20px}
.mbx .mbd{margin-left:36px;margin-top:8px;width:284px;font-size:12px;line-height:18px}
.mbx .mbt{display:flex;justify-content:flex-end;gap:8px;margin-top:20px}
.mbx .mbt .qb{min-width:88px}
.scn{position:absolute;font-size:11px;line-height:15px;color:@fg2@;white-space:normal}
.scn b{font-weight:600;color:@fg@}
.scn code{font-family:''' + MONO + ''';font-size:10.5px;color:@fg@}
.scn ul{margin:2px 0 0;padding-left:14px}
.scn li{margin:0 0 2px}
.tsn{position:absolute;font-size:11px;line-height:14px;color:@fg2@;white-space:nowrap}
.tip{position:absolute;box-sizing:border-box;background:@tipbg@;border:1px solid @tipbd@;border-radius:2px;padding:5px 8px;font-size:11px;line-height:16px;box-shadow:0 4px 12px @shadow@;white-space:nowrap}
.wpb{height:40px;border:0;border-radius:3px;font:inherit;font-size:13px;display:flex;align-items:center;justify-content:center;gap:8px;padding:0 14px;white-space:nowrap;width:100%;box-sizing:border-box}
.wpb.a{background:@acc@;color:@accfg@;font-weight:600}
.wpb.n{background:@inbg@;color:@fg@}
.wpb.fr{outline:2px solid @ring@;outline-offset:2px}
.wds{margin:6px 2px 0;font-size:11px;line-height:16px;color:@fg2@}
'''

TOP = 8
BAD = 'settings.json.bad'
UNKNOWN = '설정 폴더의 .bad 파일'

# 정한 글이다. design.md의 글 표와 글자까지 같다.
T2 = f'깨져서 옮긴 설정의 사용자 규칙·예외가 빠져 있을 수 있습니다(원본은 {BAD}). 경고를 닫을 때까지 처음 체크를 꺼 둡니다.'
T2_UNKNOWN = f'깨져서 옮긴 설정의 사용자 규칙·예외가 빠져 있을 수 있습니다(원본은 {UNKNOWN}). 경고를 닫을 때까지 처음 체크를 꺼 둡니다.'
T4_TITLE = '경고를 닫고 처음 체크를 켤까요?'
T4_BODY = (f'닫으면 처음 체크가 바로 켜지고 다음 실행부터 이 경고가 나오지 않습니다. {BAD}에만 남은 예외로 지키던 폴더도 체크될 수 있으니,'
           ' 필요한 예외는 닫기 전에 규칙·예외 관리에 다시 넣으세요.')
T4_BODY_UNKNOWN = T4_BODY.replace(BAD, UNKNOWN)
T4_CANCEL = '취소'
T4_CLOSE = '경고 닫기'
T5 = '경고를 닫고 처음 체크를 되살렸습니다'
T6 = [
    '스캔하는 동안에는 경고를 닫을 수 없습니다',
    '판정하는 동안에는 경고를 닫을 수 없습니다',
    '휴지통으로 옮기는 동안에는 경고를 닫을 수 없습니다',
]
T7 = '규칙·예외를 다시 읽었습니다 — 처음 체크는 아직 꺼 둡니다'
T8 = '깨져서 옮긴 설정의 사용자 규칙·예외가 빠져 있을 수 있는 실행입니다 — 예외로 지키던 폴더가 목록에 없는지 확인하세요'
T10 = '설정을 저장하지 못해 경고를 닫지 못했습니다'
TIP_FOLDER = '설정 폴더를 엽니다'
STALE = '판정이 지금 규칙보다 낡았습니다 — 다시 스캔(F5)하세요'

# hangul_safe_width 규칙으로 잰 폭(배율 1, 본문 12)이다. 알림은 376 × 0.9 = 338.4 안이어야 한다.
WIDTH = {
    'T1': 591.9, 'T2': 696.2, 'T2_99': 711.8, 'T2_UNKNOWN': 724.3, 'T4': 1060.5, 'T4_99': 1076.0, 'T4_UNKNOWN': 1088.6,
    'T5': 205.1, 'T6a': 232.4, 'T6b': 232.4, 'T6c': 283.7, 'T7': 316.9, 'STALE': 303.3, 'T8': 643.2, 'T10': 244.4,
}


def tip(left, top, text):
    return f'<div class="tip" role="tooltip" style="left:{left}px;top:{top}px">{text}</div>'


def flow():
    cards = [
        ('실행 1', 'damaged_moved', 'w', 'cur',
         '깨진 설정 파일을 <b>.bad로 옮기고</b>(있으면 .bad.1~) 그 자리에서 <b>표시를 곧바로 저장</b>한다. 막대 T1 + X, 처음 체크 끔',
         [('settings.json', '기본값 + <i class="mk">표시</i>'), (BAD, '깨진 원본')]),
        ('실행 2…N', 'unreviewed', 'w', 'cur',
         '파일은 잘 읽히지만 <b>표시가 있다</b>. 막대 T2 + X, 처음 체크 끔, 삭제 확인 경고. 저장은 막지 않고 표시를 늘 지닌다',
         [('settings.json', '이번 규칙 + <i class="mk">표시</i>'), (BAD, '그대로')]),
        ('X 누름', '확인 창', '', '',
         '확인 창(T4)을 연다. 스캔·판정·휴지통 이동 중에는 <b>X가 꺼지고</b> 툴팁이 까닭(T6)을 말한다. [취소]·Esc·바깥 누름은 아무것도 바꾸지 않는다',
         [('디스크', '바뀌지 않는다')]),
        ('[경고 닫기]', '같은 실행', '', '',
         '<b>표시를 지우고 저장</b> → 까닭 none → 처음 체크를 켠 옵션으로 다시 판정 → 알림 T5. 저장이 실패하면 <b>막대를 그대로</b> 두고 경고 T10',
         [('settings.json', '표시를 지움'), (BAD, '지우지 않고 둔다')]),
        ('다음 실행', 'none', 'a', 'ok',
         '표시가 없다. <b>경고 없이</b>, 처음 체크가 켜진 채 시작한다. .bad는 남지만 설정 파일이 있으면 보지 않는다',
         [('settings.json', '표시 없음'), (BAD, '남음 · 읽지 않음')]),
    ]
    out = [f'<div class="scp" style="left:12px;top:{TOP}px"><b>흐름</b> · 깨진 설정을 옮긴 뒤 사용자가 경고를 닫기 전까지 어느 다음 실행도 처음 체크가 켜지지 않는다. 칸 아래는 그 단계 끝의 디스크</div>']
    for index, (step, badge, tone, cls, text, disk) in enumerate(cards):
        left = 12 + index * 255
        badge_cls = f'qbd {tone}' if tone else 'qbd'
        rows = ''.join(f'<div><code>{name}</code><span>{what}</span></div>' for name, what in disk)
        out.append(f'''<div class="fcard {cls}" style="left:{left}px;top:{TOP + 18}px">
<div class="fhd"><b>{step}</b><span class="{badge_cls}">{badge}</span></div>
<div class="ftx">{text}</div>
<div class="fdisk" aria-label="디스크">{rows}</div>
</div>''')
        if index < len(cards) - 1:
            out.append(f'<div class="farr" style="left:{left + 236}px;top:{TOP + 18 + 65}px">{ci("EA9C", 14)}</div>')
    return '\n'.join(out)


# 막대 틀 안 자리(틀 안쪽 기준). 탐색 막대 32 + 선 1, 막대마다 위 4 · 높이 40. 툴팁이 있는 막대 뒤에는 툴팁 자리 34를 비운다.
BAR_ROW = 44
TIP_ROOM = 34
X_RIGHT = 950 - 8   # 막대 오른쪽 끝(8 여백) − 오른쪽 안쪽 8 = X의 오른쪽 끝
ACTION_LEFT = X_RIGHT - 24 - 8 - 103


def bars():
    frame_top = 204
    spec = [
        ('실행 1 · damaged_moved', f'글은 그대로(T1), X를 새로 단다. 글 {WIDTH["T1"]} / 자리 771',
         bar(BAR_TEXT['moved'], '설정 폴더 열기', f'옮긴 {BAD}를 탐색기에서 고릅니다', close=True), None),
        ('실행 2…N · unreviewed', f'글 {WIDTH["T2"]}(.bad.99면 {WIDTH["T2_99"]}) / 771. 이름에 163.4(ASCII 약 27자)가 남고, 넘치면 두 줄. X에 올리면 툴팁 T3',
         bar(T2, '설정 폴더 열기', f'{BAD}를 탐색기에서 고릅니다', close=True, hover=True),
         (X_RIGHT - 256, CLOSE_TIP)),
        ('이름 모름 · unreviewed', f'표시 값이 틀렸거나, 설정 파일 없이 .bad와 .bad.1~이 함께 있을 때. 글 {WIDTH["T2_UNKNOWN"]}. [설정 폴더 열기]는 폴더만 연다',
         bar(T2_UNKNOWN, '설정 폴더 열기', TIP_FOLDER, close=True, action_hover=True),
         (ACTION_LEFT, TIP_FOLDER)),
        ('스캔·판정·휴지통 이동 중', 'X가 꺼지고 툴팁이 까닭(T6)을 말한다. 접근 이름은 T3 그대로. [설정 폴더 열기]는 켜진 채. 알림 T6은 낡은 frame·UIA Invoke만',
         bar(T2, '설정 폴더 열기', f'{BAD}를 탐색기에서 고릅니다', close=True, blocked=T6[0]),
         (X_RIGHT - 250, T6[0])),
    ]
    inner = []
    notes = []
    tips = []
    y = 33
    for title, text, html, tooltip in spec:
        bar_top = y + 4
        inner.append(html)
        notes.append(f'<div class="scp" style="left:984px;top:{frame_top + 1 + bar_top - 4}px;width:288px;white-space:normal;line-height:14px"><b>{title}</b><br>{text}</div>')
        y = bar_top + 40
        if tooltip:
            left, label = tooltip
            tips.append(tip(left, bar_top + 40 + 6, label))
            inner.append(f'<div style="height:{TIP_ROOM}px;flex:none"></div>')
            y += TIP_ROOM
    height = y + 8 + 2
    budget = ('<b>글 자리</b> = 막대 960 − 38(여백 12 · 글리프 16 · 간격 10) − 8 − 103([설정 폴더 열기] 79 + 24) − 8 − 24(X) − 8 = <b>771</b>'
              ' · X 없는 막대는 803(다시 읽기 830) · 시작 화면 막대도 창 폭 그대로라 같다. 앱은 한 번에 막대 하나만 세운다(여기는 모음)')
    return f'''<div class="scp" style="left:12px;top:{frame_top - 18}px"><b>막대</b> · 폭 960, 배율 1에서 한 줄(높이 40, 넘치면 두 줄). 동작은 [설정 폴더 열기] 그대로, 맨 오른쪽에 X(24) — 누르면 바로 닫지 않고 확인 창을 연다</div>
<div class="sfr" style="left:12px;top:{frame_top}px;width:960px;height:{height}px">
<div class="nav" style="color:@fg3@;gap:8px"><span class="seg">탐색 막대 — luil</span></div>
{chr(10).join(inner)}
{chr(10).join(tips)}
</div>
{chr(10).join(notes)}
<div class="scp" style="left:12px;top:{frame_top + height + 6}px;width:960px;white-space:normal;line-height:14px">{budget}</div>'''


def confirm_head(top):
    return f'''<div class="scp" style="left:12px;top:{top - 18}px"><b>unreviewed 실행의 삭제 확인</b> · 까닭 줄이 "목록을 확인했습니다" 바로 위(SettingsTrouble과 같은 자리)</div>
<div class="qdlg" role="dialog" aria-modal="true" aria-label="휴지통으로 이동" style="left:12px;top:{top}px;width:520px;box-sizing:border-box;padding:20px;gap:8px">
<div style="display:flex;align-items:center;gap:8px;height:24px;font-size:15px;font-weight:600">{ci('EA6C', 16, '@warn@')}휴지통으로 이동</div>
<div class="cdw" role="alert">{ci('EA6C', 14, '@warn@')}<span>{T8}</span></div>
<label style="display:flex;align-items:center;gap:8px;height:22px">{check(False, '목록을 확인했습니다')}목록을 확인했습니다</label>
<div style="display:flex;justify-content:flex-end;gap:8px">
<button class="qb dfl" title="취소 (Esc)">취소</button>
<button class="qb off" disabled aria-disabled="true" title="목록을 확인했습니다를 켜면 켜집니다">{ci('EA81', 14)}휴지통으로 이동</button>
</div>
</div>
<div class="scn" style="left:544px;top:{top}px;width:216px">까닭 줄 자리 458(480 − 22). 글 {WIDTH['T8']} → 2줄.<br><br>파일 이름을 넣지 않아 이름을 몰라도 글이 하나다.<br><br>damaged_moved 실행은 지금 글 그대로.<br><br>요약 줄 · 옮길 항목 표 · "끝나면 다시 스캔"은 줄였다(SettingsTrouble과 같다)</div>'''


def memo(top):
    return f'''<div class="scn" style="left:776px;top:{top}px;width:496px">
<b>X는 damaged_moved · unreviewed에만</b> · unreadable · damaged_kept는 원본이 그 자리에 있어 다음 실행도 같은 경고를 내므로 X 없이 그대로 둔다.
<div style="height:5px"></div>
<b>표시 칸</b> · <code>"unreviewed_bad_file": "{BAD}"</code>. 값은 옮긴 .bad의 파일 이름(경로 없이). damaged_moved를 알아챈 자리에서 곧바로 저장해, 그 실행이 저장 없이 끝나거나 죽어도 남는다. 값이 틀리면(문자열 아님 · 빈 값 · 경로 구분자) 있는 것으로 치고 이름만 모른다("{UNKNOWN}").
<div style="height:5px"></div>
<b>설정 파일 없이 .bad만</b> · settings.json이 없고 옆에 settings.json.bad가 있으면 unreviewed(첫 저장 실패 · 설정 파일만 지움). .bad.1~도 있으면 마지막 것을 몰라 이름 모름으로 친다.
<div style="height:5px"></div>
<b>T2는 단정하지 않는다</b> · unreviewed는 저장을 막지 않아, 다시 넣은 예외는 settings.json에도 있다. 그래서 "빠져 있을 수 있습니다"(T8과 같은 까닭).
<div style="height:5px"></div>
<b>알려진 한계</b> · 이 키를 모르는 예전 빌드는 저장할 때 키를 버린다. 그 뒤 실행은 경고 없이 처음 체크가 켜진다.
</div>'''


def board_carry():
    return f'''<div class="root">
{flow()}
{bars()}
{confirm_head(596)}
{memo(596)}
</div>'''


def close_box(left, top, body, label):
    return f'''<div class="scp" style="left:{left}px;top:{top - 18}px"><b>{label}</b></div>
<div class="mbx" role="alertdialog" aria-modal="true" aria-label="경고 {T4_TITLE}" style="left:{left}px;top:{top}px">
<div class="mgl">{ci('EA6C', 20, '@warn@')}</div>
<div class="mtt">{T4_TITLE}</div>
<div class="mbd">{body}</div>
<div class="mbt">
<button class="qb dfl" title="취소 (Esc)">{T4_CANCEL}</button>
<button class="qb sbtn-d">{T4_CLOSE}</button>
</div>
</div>'''


def close_notes(top):
    return f'''<div class="scn" style="left:756px;top:{top}px;width:516px">
<b>초점과 키</b>
<ul>
<li>첫 초점 · 뜨자마자 친 Enter는 [취소](마지막 reject). [경고 닫기]는 destructive: 오류색, Enter 대상도 첫 초점도 아니다. Tab 뒤 Space · Enter나 클릭으로만</li>
<li>Esc · 바깥 누름 · 뒤로 가기 = 취소(outside_dismisses 켬). 취소로 닫히면 초점은 막대의 X로</li>
<li>단추는 넣은 차례 [취소], [경고 닫기](184 &lt; 320, 한 줄). 본문 자리 284(360 − 20 − 24 − 12 − 20)</li>
<li>본문은 "닫기 전에" 예외를 넣으라고 한다: 닫으면 곧바로 처음 체크가 켜진 판정이 되고, 삭제 확인의 까닭 줄과 "목록을 확인했습니다"도 사라진다</li>
<li>본문 폭 {WIDTH['T4']}(.bad.99면 {WIDTH['T4_99']}) · 이름 모름 {WIDTH['T4_UNKNOWN']} — 셋 다 284 × 4 = 1136 안, 4줄</li>
</ul>
<div style="height:4px"></div>
<b>[다시 읽기] 물음과 맞출 것(구현)</b> · 지금 코드는 [다시 읽기]를 먼저 넣어 화면에 [다시 읽기][취소]로 선다. [취소], [다시 읽기] 차례로 넣어 이 창·보드와 맞춘다. 바깥 누름은 [다시 읽기] 물음만 받지 않는다(지금 코드 그대로): 이번 실행의 규칙을 버릴지 묻는 창이라 답을 단추로만 받는다. 닫기 확인의 바깥 누름은 취소라 안전 쪽이다.
</div>'''


def welcome_part(top):
    frame = f'''<div class="sfr" style="left:12px;top:{top}px;width:960px;height:236px">
<div class="nav" style="color:@fg3@;gap:8px"><span class="seg">메뉴 막대 — luil</span></div>
{bar(T2, '설정 폴더 열기', f'{BAD}를 탐색기에서 고릅니다', close=True)}
<div style="width:920px;margin:20px auto 0;display:flex;flex-direction:column">
<div style="display:flex;align-items:center;gap:14px">
<div style="width:40px;height:40px;border-radius:4px;background:@acctint@;display:flex;align-items:center;justify-content:center;flex:none">{ci('EB46', 24, '@acchi@')}</div>
<div><div style="font-size:18px;line-height:24px;font-weight:600">Workspace Cleaner</div><div style="line-height:18px;color:@fg2@">C++ 빌드 산출물을 찾아 휴지통으로 정리합니다</div></div>
</div>
<div style="margin-top:24px;display:grid;grid-template-columns:300px 300px minmax(0,1fr);gap:16px">
<div><button class="wpb a fr" title="작업 영역 열기 (Ctrl+O)">{ci('EAF7')}작업 영역 열기…</button><p class="wds">폴더 하나를 판정합니다.</p></div>
<div><button class="wpb n" title="폴더 열기 — 여러 작업 영역 (Ctrl+Shift+O)">{ci('EBDF')}폴더 열기(여러 작업 영역)…</button><p class="wds">아래의 작업 영역을 모두 찾습니다.</p></div>
<div><div style="height:40px;box-sizing:border-box;border:1px dashed @inbd@;border-radius:3px;display:flex;align-items:center;justify-content:center;gap:8px;color:@fg2@">{ci('EA83', 14)}폴더를 창에 끌어 놓아도 됩니다</div></div>
</div>
</div>
</div>
<div class="qnote" style="left:372px;top:{top + 33 + 44 + 20 + 40 + 24 - 30}px">[경고 닫기] 뒤 초점 — 아래 흰 고리</div>'''
    note = f'''<div class="scn" style="left:984px;top:{top}px;width:288px">
<b>시작 화면</b> · 실행 2…N은 보통 여기서 막대를 처음 본다. 막대는 920 내용 열이 아니라 창 폭 그대로의 welcome-frame 열에 담겨 주 화면과 같은 960 · 771이다. 아래 최근 목록은 줄였다.
<div style="height:5px"></div>
<b>닫은 뒤 초점</b> · 막대와 X가 사라져 돌아갈 자리가 없다. 시작 화면은 [작업 영역 열기…](welcome-open), 주 화면은 표로 보낸다.
<div style="height:5px"></div>
<b>글</b> · 다시 판정할 결과가 없어도 T5 "처음 체크를 되살렸습니다"는 참이다. 확인 창의 "바로 켜지고"도 옵션이 그때 켜지는 것이라 맞고, 체크는 다음 스캔에서 보인다.
</div>'''
    return f'<div class="scp" style="left:12px;top:{top - 18}px"><b>시작 화면 조각</b> · 960 창, 같은 settings_trouble_notice</div>\n' + frame + '\n' + note


def toasts(top):
    items = [
        ('EBA4', '@acchi@', T5, f'닫기 성공(성공, 3초). [다시 읽기] 성공처럼 되돌리기 없음 · {WIDTH["T5"]}'),
        ('EA6C', '@warn@', T10, f'표시를 지운 저장이 실패(경고, 8초). 막대 · 처음 체크 끔 그대로 · {WIDTH["T10"]}'),
        ('EA74', '@blue@', T6[0], f'X가 꺼져 있어 보통은 툴팁. 낡은 frame · UIA Invoke만(정보, 3초) · {WIDTH["T6a"]}'),
        ('EA74', '@blue@', T6[1], f'판정 중(다시 판정을 기다리는 동안 포함) · {WIDTH["T6b"]}'),
        ('EA74', '@blue@', T6[2], f'휴지통으로 옮기는 중 · {WIDTH["T6c"]}'),
        ('EA74', '@blue@', T7, f'[다시 읽기]가 표시 있는 파일을 읽음(정보, 3초) → 막대가 T2로 · {WIDTH["T7"]}'),
        ('EA74', '@blue@', STALE, f'판정이 낡았는데 휴지통으로 이동(정보, 3초) — 그동안 보드에 없던 글 · {WIDTH["STALE"]}'),
    ]
    out = [f'<div class="scp" style="left:12px;top:{top}px"><b>알림 문구</b> · 한 줄 40, 글 자리 376. 숫자는 hangul_safe_width 폭(338.4 안). T6 셋은 툴팁과 같은 글</div>']
    for index, (glyph, tone, text, note) in enumerate(items):
        column, row = index % 2, index // 2
        left = 12 + column * 432
        y = top + 18 + row * 58
        out.append(f'<div style="position:absolute;left:{left}px;top:{y}px;width:420px">{toast(glyph, tone, text)}</div>')
        out.append(f'<div class="tsn" style="left:{left + 2}px;top:{y + 42}px">{note}</div>')
    return '\n'.join(out)


def board_close():
    return f'''<div class="root">
<div class="scp" style="left:12px;top:{TOP}px"><b>닫기 확인 창</b> · luil message box, severity warning, 폭 360. X를 누르면 뜬다</div>
{close_box(12, 44, T4_BODY, '이름을 앎')}
{close_box(384, 44, T4_BODY_UNKNOWN, '이름 모름(표시 값이 틀림 · .bad와 .bad.1~이 함께)')}
{close_notes(26)}
{welcome_part(272)}
{toasts(530)}
</div>'''


if __name__ == '__main__':
    write_board('SettingsCarry', '깨진 설정 이어 가기 v0.2 — 흐름·막대·삭제 확인·표시', CSS, board_carry(), PAL)
    shoot('SettingsCarry')
    write_board('SettingsCarryClose', '깨진 설정 이어 가기 v0.2 — 닫기 확인·시작 화면·알림', CSS, board_close(), PAL)
    shoot('SettingsCarryClose')
    print('ok')
