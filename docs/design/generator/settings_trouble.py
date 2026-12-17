# SettingsTrouble 보드: 설정 파일을 읽지 못하거나 깨져 "사용자 규칙 없이 시작한 실행"의 화면들을 한 장에 모은 문서용 보드다.
# 경고 막대 셋(깨져서 옮긴 막대만 확인 뒤 닫는 X가 있다 — SettingsCarry 보드), 삭제 확인 창의 까닭 줄과 "목록을 확인했습니다", [다시 읽기] 물음, 규칙·예외 관리·설정의 저장 막힘 줄, 알림 문구.
# 글은 src/presentation/views/main_view.cpp(막대·물음), cleaner_driver.cpp·app_state.h(알림·확인 창)의 것과 글자까지 같다.
# 다만 [다시 읽기] 물음 본문은 목표 글이다: 읽은 파일에 표시가 있으면 처음 체크가 되살아나지 않아(SettingsCarry) "처음 체크와"를 뺐다.
# 코드(build_settings_reload_confirm)는 구현 때 이 글과 [취소]·[다시 읽기] 넣는 차례에 맞춘다.
from kit import KIT_CSS, PAL, ci, check, shoot, write_board
import main_v2
import states
from states import toast

CSS = main_v2.CSS + KIT_CSS + states.CSS + '''
.sbar{box-sizing:border-box;min-height:40px;display:flex;align-items:center;gap:8px;padding:0 6px 0 12px;margin:4px 8px 0;border-radius:6px;background:@raised@;border:1px solid @warn@;white-space:nowrap}
.sbar>.ci{flex:none}
.sbar .stx{flex:1;min-width:0;overflow:hidden;white-space:normal;line-height:16px;display:-webkit-box;-webkit-box-orient:vertical;-webkit-line-clamp:2}
.sbar .qb{height:24px;flex:none}
.sbar .qb.dis{color:@fg3@}
.sbar.cx{padding-right:8px}
.sbar .sx{width:24px;height:24px;border-radius:3px;display:flex;align-items:center;justify-content:center;color:@fg2@;flex:none}
.sbar .sx.hv{background:@hov@;color:@fg@}
.sbar .sx.off{color:@fg3@}
.sbar .qb.hv{background:@hov@}
.cdw{display:flex;align-items:flex-start;gap:6px;line-height:18px}
.cdw .ci{flex:none;margin-top:2px}
.cdt{border:1px solid @div@;border-radius:3px;margin-top:0}
.cdr{display:grid;grid-template-columns:minmax(0,1fr) 72px 34px 34px;align-items:center;height:24px;padding:0 8px;font-size:12px}
.cdr.h{height:26px;color:@fg2@;font-size:11px;border-bottom:1px solid @div@}
.cdr .n{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.sw{display:flex;align-items:center;gap:6px;height:24px;box-sizing:border-box;padding:4px 16px;flex:none;line-height:16px}
.sw span{font-size:12px;white-space:nowrap}
.stab{height:32px;flex:none;display:flex;align-items:center;gap:18px;padding:0 16px;border-bottom:1px solid @div@;color:@fg2@}
.stab b{font-weight:600;color:@fg@;border-bottom:2px solid @acc@;padding:5px 0}
.sbtn-d{background:@errsoft@;color:@errfg@}
.sbtn-d .ci{color:@errfg@}
'''

TOP = 8
BAR_TEXT = {
    'unreadable': '설정 파일을 읽지 못해 사용자 규칙·예외 없이 시작했습니다. 처음 체크를 껐고 이번 실행은 저장하지 않습니다.',
    'moved': '설정 파일이 깨져 사용자 규칙·예외 없이 시작했습니다. 처음 체크를 껐고 원본은 settings.json.bad로 옮겼습니다.',
    'kept': '설정 파일이 깨져 사용자 규칙·예외 없이 시작했습니다. 처음 체크를 껐고 원본을 두려고 저장하지 않습니다.',
}


CLOSE_TIP = '경고 닫기 — 처음 체크를 다시 켤지 묻습니다'


def bar(text, action, tip, close=False, hover=False, blocked='', action_hover=False):
    """경고 정보 막대: 제목 없이 한 문장(넘치면 두 줄), 동작 단추 하나. close면 맨 오른쪽에 X(24)를 단다 — 누르면 바로 닫지 않고 확인 창을 연다.
    blocked가 있으면 X를 끄고 툴팁에 그 까닭을 단다(접근 이름은 CLOSE_TIP 그대로)."""
    x = ''
    if close:
        state = ' off' if blocked else (' hv' if hover else '')
        disabled = ' aria-disabled="true"' if blocked else ''
        x = f'<span class="sx{state}" role="button" aria-label="{CLOSE_TIP}"{disabled} title="{blocked or CLOSE_TIP}">{ci("EA76", 14)}</span>'
    cls = 'sbar cx' if close else 'sbar'
    action_cls = 'qb hv' if action_hover else 'qb'
    return f'''<div class="{cls}" role="alert">{ci('EA6C', 16, '@warn@')}<span class="stx" title="{text}">{text}</span><button class="{action_cls}" title="{tip}">{action}</button>{x}</div>'''


def bars():
    tops = [27 + 32 + 4 + 44 * index for index in range(3)]
    notes = [
        ('읽지 못함(잠김·권한·IO 오류)', '[다시 읽기]. 이번 실행은 저장하지 않는다'),
        ('깨져서 옮김', '원본은 .bad로(.bad.1~). 저장은 된다. X는 확인 창 뒤 닫는다'),
        ('깨졌는데 못 옮김', '원본을 둔다. 저장하지 않는다'),
    ]
    note_html = ''.join(
        f'<div class="scp" style="left:984px;top:{top - 4}px;width:288px;white-space:normal;line-height:14px"><b>{title}</b><br>{text}</div>'
        for top, (title, text) in zip(tops, notes))
    return f'''<div class="scp" style="left:12px;top:{TOP}px"><b>설정 경고 막대</b> · 탐색 막대 아래 정보 막대 자리의 맨 위(시작 화면은 맨 위). 제목 없이 한 문장, 폭 960에서 한 줄(높이 40). X는 깨져서 옮긴 막대에만</div>
<div class="sfr" style="left:12px;top:26px;width:960px;height:178px">
<div class="nav" style="color:@fg3@;gap:8px"><span class="seg">탐색 막대 — demo</span></div>
{bar(BAR_TEXT['unreadable'], '다시 읽기', '저장 중이던 설정을 파일에서 다시 읽습니다. 스캔·판정·삭제 중에는 꺼지고 툴팁이 까닭을 말합니다')}
{bar(BAR_TEXT['moved'], '설정 폴더 열기', '옮긴 settings.json.bad를 탐색기에서 고릅니다', close=True)}
{bar(BAR_TEXT['kept'], '설정 폴더 열기', '깨진 원본을 탐색기에서 고릅니다')}
</div>
{note_html}'''


def confirm_dialog():
    reason = '사용자 규칙·예외를 읽지 못한 실행입니다 — 예외로 지키던 폴더가 목록에 없는지 확인하세요'
    rows = [
        ('build\\vs2026', '4.2 GB', 'C', '@gradec@', 'R1'),
        ('third_party\\sdk', '2.1 GB', 'H', '@warn@', 'R1'),
        ('.vs', '600 MB', 'C', '@gradec@', 'R1'),
    ]
    table_rows = ''.join(
        f'<div class="cdr" role="row"><span class="n">{name}</span><span style="text-align:right">{size}</span><span style="text-align:center;color:{color}">{grade}</span><span style="text-align:center;color:@fg2@">{cost}</span></div>'
        for name, size, grade, color, cost in rows)
    return f'''<div class="qdlg" role="dialog" aria-modal="true" aria-label="휴지통으로 이동" style="left:12px;top:232px;width:520px;box-sizing:border-box;padding:20px;gap:10px">
<div style="display:flex;align-items:center;gap:8px;height:24px;font-size:15px;font-weight:600">{ci('EA6C', 16, '@warn@')}휴지통으로 이동</div>
<div class="cdw" role="alert">{ci('EA6C', 14, '@warn@')}<span>{reason}</span></div>
<label style="display:flex;align-items:center;gap:8px;height:22px">{check(False, '목록을 확인했습니다')}목록을 확인했습니다</label>
<div style="font-size:13px;height:20px">3개 항목, 6.9 GB를 휴지통으로 옮깁니다.</div>
<div class="cdt" role="table" aria-label="옮길 항목">
<div class="cdr h" role="row"><span>경로</span><span style="text-align:right">크기</span><span style="text-align:center">등급</span><span style="text-align:center">비용</span></div>
{table_rows}
</div>
<label style="display:flex;align-items:center;gap:8px;height:22px">{check(True, '끝나면 다시 스캔')}끝나면 다시 스캔</label>
<div style="display:flex;justify-content:flex-end;gap:8px">
<button class="qb dfl" title="취소 (Esc)">취소</button>
<button class="qb off" disabled aria-disabled="true" title="사용자 규칙·예외를 읽지 못한 실행입니다 — 목록을 확인했습니다를 켜면 켜집니다">{ci('EA81', 14)}휴지통으로 이동</button>
</div>
</div>'''


def reload_box():
    return f'''<div class="qdlg" role="alertdialog" aria-modal="true" aria-label="설정 파일을 다시 읽을까요?" style="left:548px;top:232px;width:360px;box-sizing:border-box;padding:18px 20px;gap:10px">
<div style="display:flex;align-items:center;gap:8px;font-size:13px;font-weight:600">{ci('EA6C', 16, '@warn@')}설정 파일을 다시 읽을까요?</div>
<div style="font-size:12px;line-height:18px">이번 실행에서 바꾼 규칙 2개는 버려집니다. 파일의 사용자 규칙·예외로 다시 판정하고 저장을 되살립니다.</div>
<div style="display:flex;justify-content:flex-end;gap:8px;margin-top:4px">
<button class="qb dfl" title="취소 (Esc)">취소</button>
<button class="qb sbtn-d">다시 읽기</button>
</div>
</div>'''


def unsaved_dialogs():
    rules = f'''<div class="qdlg" role="dialog" aria-label="규칙·예외 관리" style="left:548px;top:398px;width:560px;height:112px;box-sizing:border-box">
<div class="qhd">{ci('EB12', 16, '@fg2@')}<div class="qtt">규칙·예외 관리</div><button class="ib" style="width:28px;height:28px" aria-label="닫기" title="닫기">{ci('EA76', 14)}</button></div>
<div class="sw" role="alert" aria-label="저장하지 않는 실행">{ci('EA6C', 13, '@warn@')}<span>이번 실행은 저장하지 않습니다 — 바꾼 규칙은 앱을 닫으면 사라집니다</span></div>
<div class="stab"><b>산출물 조건</b><span>예외 폴더</span><span>기본 규칙</span></div>
</div>'''
    settings = f'''<div class="qdlg" role="dialog" aria-label="설정" style="left:548px;top:524px;width:560px;height:88px;box-sizing:border-box">
<div class="qhd">{ci('EB51', 16, '@fg2@')}<div class="qtt">설정</div><button class="ib" style="width:28px;height:28px" aria-label="닫기" title="닫기">{ci('EA76', 14)}</button></div>
<div class="sw" role="alert" aria-label="저장하지 않는 실행">{ci('EA6C', 13, '@warn@')}<span>이번 실행은 저장하지 않습니다 — 바꾼 설정은 앱을 닫으면 사라집니다</span></div>
<div style="padding:8px 16px;font-size:11px;color:@fg2@">일반 · 표시 · 판정 · 규칙·예외 · AI 보조 · 정보 …</div>
</div>'''
    return rules + '\n' + settings


def toasts():
    items = [
        ('EA6C', '@warn@', '이번 실행은 저장하지 않습니다 — 앱을 닫으면 사라집니다', '저장이 막힌 실행에서 규칙을 저장했을 때(경고, 8초). 성공 알림 뒤에 선다'),
        ('EBA4', '@acchi@', '설정을 다시 읽어 규칙·예외와 처음 체크를 되살렸습니다', '[다시 읽기] 성공(3초). 표시가 있으면 T7(SettingsCarry)'),
        ('EA6C', '@warn@', '설정 파일을 아직 읽지 못했습니다 — 막대를 그대로 둡니다', '[다시 읽기] 실패(경고, 8초). 그 사이 깨졌으면 아래 둘'),
        ('EA6C', '@warn@', '설정 파일이 깨져 원본을 settings.json.bad로 옮겼습니다', '[다시 읽기] 중 깨짐 — 막대가 [설정 폴더 열기]로 바뀐다'),
        ('EA6C', '@warn@', '설정 파일이 깨졌습니다 — 원본을 두려고 저장하지 않습니다', '[다시 읽기] 중 깨졌는데 못 옮김'),
        ('EA74', '@blue@', '판정하는 동안에는 휴지통으로 옮길 수 없습니다', '다시 판정을 기다리는 동안 삭제를 요청했을 때(정보, 3초)'),
    ]
    out = [f'<div class="scp" style="left:12px;top:{TOP + 640}px"><b>알림 문구</b> · 한 줄 40, 글 자리 376</div>']
    for index, (glyph, tone, text, note) in enumerate(items):
        column, row = index % 2, index // 2
        left = 12 + column * 632
        top = TOP + 640 + 18 + row * 46
        out.append(f'<div style="position:absolute;left:{left}px;top:{top}px;width:420px">{toast(glyph, tone, text)}</div>')
        out.append(f'<div class="scp" style="left:{left + 428}px;top:{top + 3}px;width:196px;white-space:normal;line-height:14px">{note}</div>')
    return '\n'.join(out)


def body():
    return f'''<div class="root">
{bars()}
<div class="scp" style="left:12px;top:{TOP + 206}px"><b>삭제 확인</b> · 까닭 줄이 "목록을 확인했습니다" 바로 위, 켜기 전에는 "휴지통으로 이동"이 꺼진다</div>
{confirm_dialog()}
<div class="scp" style="left:548px;top:{TOP + 206}px"><b>[다시 읽기] 물음</b> · 바꾼 규칙이 있을 때만. 첫 초점·Enter는 [취소]. 본문은 목표 글(코드는 구현 때)</div>
{reload_box()}
<div class="scp" style="left:548px;top:{TOP + 372}px"><b>저장이 막힌 실행의 규칙·예외 관리와 설정</b> · 머리 아래 경고 한 줄(높이 24)</div>
{unsaved_dialogs()}
{toasts()}
</div>'''


if __name__ == '__main__':
    write_board('SettingsTrouble', '설정을 읽지 못한 실행 v0.2 — 경고 막대·확인 창·다시 읽기·알림', CSS, body(), PAL)
    shoot('SettingsTrouble')
    print('ok')
