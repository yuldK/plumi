# ScanErrors 보드: 주의 막대의 [목록 보기]가 여는 "열지 못한 폴더" 대화상자와, 대화상자가 떠 있을 때의 알림 자리·알림 문구들.
# 문서용이다. 대화상자는 600폭에 줄 40, 줄이 많아도 8줄까지 보이고 넘치면 흐른다(scan_errors_dialog.cpp).
from kit import KIT_CSS, MONO, PAL, backdrop, ci, dialog, shoot, write_board
import main_v2

CSS = main_v2.CSS + KIT_CSS + '''
.sev{display:flex;align-items:center;gap:8px;height:40px;box-sizing:border-box;margin:0 4px;padding:0 8px 0 12px;border-radius:4px}
.sev.cur{background:@accsel@;box-shadow:inset 3px 0 0 @acc@}
.sev .sp{font-family:''' + MONO + ''';font-size:11px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;direction:ltr}
.sev .sr{font-size:11px;color:@fg2@;white-space:nowrap}
.sev>div{flex:1;min-width:0;display:flex;flex-direction:column}
.sto{height:40px;box-sizing:border-box;border-radius:6px;background:@raised@;border:1px solid @tipbd@;display:flex;align-items:center;gap:8px;padding:0 8px 0 10px;box-shadow:0 4px 12px @shadow@;white-space:nowrap}
.sto .stt{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis}
.sto .qb{height:24px;min-width:64px;width:64px;padding:0}
'''

ROWS = [
    ('S:\\Lusain\\luil\\build\\vs2026\\third_party\\skia.dir\\Debug', '권한이 없습니다', True),
    ('S:\\Lusain\\luil\\build\\wt-nodes\\.git\\objects', '다른 프로그램이 쓰고 있습니다', False),
    ('S:\\Lusain\\luil\\tools\\old-tool', '스캔하는 사이 폴더가 사라졌습니다', False),
    ('S:\\Lusain\\luil\\mnt\\share', '네트워크 연결이 끊겼습니다', False),
    ('S:\\Lusain\\luil\\build\\huge-cache', '항목이 너무 많아 그 아래를 건너뛰었습니다', False),
]


def row(path, reason, current):
    cls = 'sev cur' if current else 'sev'
    return f'''<div class="{cls}" role="listitem" aria-label="{path}, {reason}">
{ci('EA6C', 14, '@warn@')}
<div><span class="sp" title="{path}">{path}</span><span class="sr">{reason}</span></div>
<button class="ib" style="width:26px;height:26px" aria-label="경로 복사" title="경로 복사">{ci('EBCC', 14)}</button>
</div>'''


def toast(glyph, tone, text, action='', tip=''):
    button = f'<button class="qb" title="{tip}">{action}</button>' if action else ''
    return f'<div class="sto" role="status">{ci(glyph, 14, tone)}<span class="stt">{text}</span>{button}</div>'


def list_dialog():
    rows = '\n'.join(row(*item) for item in ROWS)
    body = f'''<div style="height:40px;flex:none;display:flex;align-items:center;gap:6px;padding:0 16px;font-size:11px;color:@fg2@">{ci('EA74', 14, '@fg2@')}<span>이 폴더들 아래 크기는 합계에서 빠졌습니다. 까닭을 고친 뒤 다시 스캔(F5)하세요.</span></div>
<div role="list" aria-label="열지 못한 폴더" style="padding-bottom:8px">
{rows}
</div>'''
    foot = f'''<button class="qb" title="경로 5개를 한 줄에 하나씩 복사합니다">{ci('EBCC', 14)}경로 모두 복사</button>
<div style="flex:1"></div>
<button class="qb" title="닫기 (Esc)">닫기</button>'''
    html = dialog('se', '열지 못한 폴더 5개', 'left:340px;top:96px;width:600px', body, foot)
    return html.replace('<div class="qft">', '<div class="qft" style="height:44px">', 1)


def notes():
    return f'''<!-- 알림 자리: 대화상자 아래 띠에 든다(place_toasts 규칙 2). 평소 자리(요약 막대 위)는 대화상자 몸과 겹쳐 쓰지 못한다 -->
<div class="qnote" style="left:340px;top:484px">대화상자가 떠 있는 동안의 알림 — 몸과 겹치지 않는 띠(아래 → 위 → 대화상자 안의 빈 틈)에 선다</div>
<div style="position:absolute;left:430px;top:434px;width:420px">
{toast('EA6C', '@warn@', '수동 파일 의심 항목 2개는 체크하지 않았습니다', '보기', '건너뛴 행을 표에서 보여 줍니다')}
</div>

<div class="qann" style="left:100px;top:612px;width:1080px;height:168px;display:flex;flex-direction:column;gap:8px;padding-top:16px">
<div class="qat">알림 문구 — 한 줄 40, 동작 단추 폭 64. 앞 둘은 시작할 때 설정 파일을 읽은 결과다</div>
<div style="display:flex;gap:20px">
<div style="width:520px">{toast('EA6C', '@warn@', '설정이 깨져 기본값으로 시작했습니다. 원본: settings.json.bad-20261213', '', '')}</div>
<div class="qhint" style="flex:1;align-self:center">깨진 설정을 옮겨 두었을 때 — 원본 파일 이름을 적는다</div>
</div>
<div style="display:flex;gap:20px">
<div style="width:520px">{toast('EA6C', '@warn@', '설정이 깨져 기본값으로 시작했습니다. 원본을 두려고 저장하지 않습니다', '', '')}</div>
<div class="qhint" style="flex:1;align-self:center">옮기지 못했을 때 — 그 실행에서는 설정과 규칙을 파일에 쓰지 않는다(원본을 덮지 않는다)</div>
</div>
<div style="display:flex;gap:20px">
<div style="width:520px">{toast('EA6C', '@warn@', '설정 파일을 읽지 못해 기본값으로 시작했습니다. 저장하지 않습니다', '', '')}</div>
<div class="qhint" style="flex:1;align-self:center">읽지 못했을 때 — 마찬가지로 저장하지 않는다</div>
</div>
</div>'''


if __name__ == '__main__':
    body = backdrop() + '\n<!-- 열지 못한 폴더 대화상자: 600폭, 줄 40(8줄까지), 머리 34 · 안내 40 · 꼬리 44 -->\n' + list_dialog() + '\n' + notes() + '\n</div>'
    write_board('ScanErrors', '열지 못한 폴더 — 목록 대화상자와 알림 문구', CSS, body, PAL)
    shoot('ScanErrors')
    print('ok')
