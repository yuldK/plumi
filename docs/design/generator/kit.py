# v0.2 둘째 묶음 보드(규칙·예외 관리, 빠른 지정, 설정, 여러 작업 영역)의 공통 도우미다.
# 앞 묶음의 common.py·main_v2.py는 읽어 쓰기만 한다(그 보드를 바꾸지 않는다).
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__)).replace('\\', '/')
sys.path.insert(0, HERE)

import common  # noqa: E402
import main_v2  # noqa: E402
from common import DARK, LIGHT, ci, write_board  # noqa: E402,F401

# 모달 뒤를 덮는 색과 선택 묶음의 뜬 판 색을 더한다.
PAL = dict(DARK, scrim='#00000073', plate='#ffffff2d', annbg='#1e1e1ef2', note='#91ddc2')

PAL_LIGHT = dict(LIGHT, scrim='#00000059', plate='#ffffff', annbg='#f8f8f8f2', note='#005440')

MONO = "'Cascadia Code',Consolas,'Malgun Gothic',monospace"


def shoot(name, height=800):
    """미리보기를 찍는다. 사용자 프로필은 이 폴더의 것을 따로 쓴다. height는 보드 높이다(write_board와 같다)."""
    if os.environ.get('WSC_NOSHOOT'):
        return
    png = f'{common.DESIGN}/preview/{name}.png'
    if os.path.exists(png):
        os.remove(png)
    subprocess.run([
        common.EDGE, '--headless=new', '--disable-gpu', '--hide-scrollbars', f'--window-size=1280,{height}',
        '--user-data-dir=' + common.EDGE_PROFILE,
        '--screenshot=' + png.replace('/', '\\'), 'file:///' + f'{common.PREVIEW}/{name}.html',
    ], check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
    if not os.path.exists(png):
        raise SystemExit(f'{name}: 미리보기를 찍지 못했다')


# 대화상자와 폼 컨트롤. 클래스는 모두 q로 시작한다(main_v2의 .t .c .h .row 등과 겹치지 않게).
KIT_CSS = '''
.mbar.qoff>*{opacity:.42}
.qscrim{position:absolute;left:0;top:36px;right:0;bottom:0;background:@scrim@}
.qdlg{position:absolute;box-sizing:border-box;background:@surf@;border:1px solid @div@;border-radius:8px;box-shadow:0 8px 24px @popshadow@;display:flex;flex-direction:column;overflow:hidden}
.qhd{height:34px;flex:none;display:flex;align-items:center;gap:8px;padding:0 4px 0 14px;border-bottom:1px solid @div@}
.qhd .qtt{flex:1;font-size:13px;font-weight:600}
.qft{height:52px;flex:none;display:flex;align-items:center;gap:8px;padding:0 16px;border-top:1px solid @div@;box-sizing:border-box}
.qb{height:28px;min-width:64px;box-sizing:border-box;border:0;border-radius:3px;background:@inbg@;color:@fg@;font:inherit;padding:0 12px;display:inline-flex;align-items:center;justify-content:center;gap:6px;white-space:nowrap}
.qb .ci{font-size:14px;color:@fg2@}
.qb.pri{background:@acc@;color:@accfg@;font-weight:600}
.qb.pri .ci{color:@accfg@}
.qb.off{color:@fg3@}
.qb.off .ci{color:@fg3@}
.qb.dfl{box-shadow:0 0 0 1px @surf@,0 0 0 2px @acchi@}
.qlink{color:@acchi@;white-space:nowrap}
.qin{height:28px;box-sizing:border-box;border:1px solid @inbdx@;border-radius:3px;background:@inbg@;color:@fg@;display:flex;align-items:center;gap:5px;padding:0 8px;white-space:nowrap;overflow:hidden}
.qin.mono{font-family:''' + MONO + ''';font-size:12px}
.qin.ph{color:@fg3@}
.qin.err{border-color:@err@}
.qin.wrn{border-color:@warn@}
.qin.foc{border-color:@acchi@;box-shadow:inset 0 -1px 0 @acchi@}
.qin.dis{border-color:@div@;color:@fg3@}
.qin .car{width:1px;height:15px;background:@fg@;margin-left:-4px}
.qerr{font-size:11px;line-height:16px;color:@errfg@;white-space:nowrap}
.qwrn{font-size:11px;line-height:16px;color:@warn@;white-space:nowrap}
.qhint{font-size:11px;line-height:16px;color:@fg2@}
.qhint code,.qmono{font-family:''' + MONO + '''}
.qdd{height:28px;box-sizing:border-box;border:1px solid @inbdx@;border-radius:3px;background:@inbg@;color:@fg@;display:flex;align-items:center;justify-content:space-between;gap:6px;padding:0 4px 0 8px;white-space:nowrap}
.qdd .ci{font-size:14px;color:@fg2@}
.qdd.dis{border-color:@div@;color:@fg3@}
.qdd.dis .ci{color:@fg3@}
.qseg{height:26px;box-sizing:border-box;border-radius:4px;background:@inbg@;padding:2px;display:inline-flex;gap:2px}
.qseg>span{height:22px;border-radius:3px;padding:0 14px;display:flex;align-items:center;justify-content:center;color:@fg2@;white-space:nowrap;flex:none}
.qseg.fill{display:flex}
.qseg.fill>span{flex:1;padding:0 4px}
.qseg>span.on{background:@plate@;color:@fg@;box-shadow:0 1px 2px @shadow@}
.qseg>span.dis{color:@fg3@}
.qseg.dis>span{color:@fg3@}
.qseg.dis>span.on{background:@inbg@;box-shadow:none}
.qsw{width:30px;height:16px;box-sizing:border-box;border-radius:8px;border:1px solid @ctl@;display:inline-block;position:relative;flex:none}
.qsw::after{content:"";position:absolute;left:3px;top:3px;width:8px;height:8px;border-radius:4px;background:@ctl@}
.qsw.on{background:@acc@;border-color:@acc@}
.qsw.on::after{left:17px;background:@accfg@}
.qsw.dis{border-color:@fg3@}
.qsw.dis::after{background:@fg3@}
.qrd{width:14px;height:14px;box-sizing:border-box;border-radius:7px;border:1px solid @ctl@;display:inline-flex;align-items:center;justify-content:center;flex:none}
.qrd.on{border-color:@acc@}
.qrd.on::after{content:"";width:8px;height:8px;border-radius:4px;background:@acc@}
.qrd.dis{border-color:@fg3@}
.qcb{width:14px;height:14px;box-sizing:border-box;border:1px solid @ctl@;border-radius:3px;display:inline-flex;align-items:center;justify-content:center;flex:none}
.qcb.on,.qcb.mx{background:@acc@;border-color:@acc@;color:@accfg@}
.qcb.on .ci{font-size:12px}
.qcb.mx::after{content:"";width:8px;height:2px;background:@accfg@;border-radius:1px}
.qbd{font-size:11px;line-height:16px;height:16px;padding:0 6px;border-radius:8px;display:inline-flex;align-items:center;gap:4px;white-space:nowrap;background:@inbg@;color:@fg2@;flex:none}
.qbd.w{background:@warnsoft@;color:@warnfg@}
.qbd.a{background:@acctint@;color:@note@}
.qbd.c{background:@errsoft@;color:@errfg@}
.qlab{color:@fg2@;white-space:nowrap}
.qann{position:absolute;box-sizing:border-box;border:1px dashed @inbd@;border-radius:6px;background:@annbg@;padding:10px 14px}
.qann>.qat{position:absolute;left:12px;top:-9px;background:@win@;border-radius:3px;padding:0 6px;font-size:11px;line-height:16px;color:@fg2@;white-space:nowrap}
.qnote{position:absolute;font-size:11px;line-height:16px;color:@fg2@;white-space:nowrap;background:@annbg@;border:1px dashed @inbd@;border-radius:10px;padding:1px 10px}
'''


def backdrop():
    """모달 뒤의 메인 화면이다. 메뉴 막대는 꺼진 모양으로 두고 scrim을 덮는다. 루트의 닫는 태그는 뺀다."""
    html = main_v2.body()
    head, tail = html.rsplit('</div>', 1)
    if tail.strip():
        raise SystemExit('main_v2.body()의 꼴이 바뀌었다')
    head = head.replace('<div class="mbar">', '<div class="mbar qoff" aria-disabled="true">', 1)
    # 뒤 화면의 hover 툴팁은 모달이 뜨면 사라진다.
    start = head.index('<!-- hover 툴팁')
    end = head.index('</div>\n</div>', start) + len('</div>\n</div>\n')
    head = head[:start] + head[end:]
    return head + '\n<!-- scrim: 모달 뒤를 덮는다. caption은 덮지 않는다 -->\n<div class="qscrim" aria-hidden="true"></div>\n'


def dialog(ident, title, style, body, footer, glyph=''):
    icon = ci(glyph, 16, '@fg2@') if glyph else ''
    return f'''<div class="qdlg" role="dialog" aria-modal="true" aria-labelledby="{ident}" style="{style}">
<div class="qhd">{icon}<div class="qtt" id="{ident}">{title}</div><button class="ib" style="width:28px;height:28px" aria-label="닫기" title="닫기 (Esc)">{ci('EA76', 14)}</button></div>
{body}
<div class="qft">
{footer}
</div>
</div>'''


def seg(items, selected, name, fill=False, disabled=False, off=()):
    cells = []
    for label in items:
        cls = []
        if label == selected:
            cls.append('on')
        if label in off:
            cls.append('dis')
        checked = 'true' if label == selected else 'false'
        dis = ' aria-disabled="true"' if disabled or label in off else ''
        cells.append(f'<span class="{" ".join(cls)}" role="radio" aria-checked="{checked}"{dis}>{label}</span>')
    cls = 'qseg' + (' fill' if fill else '') + (' dis' if disabled else '')
    return f'<div class="{cls}" role="radiogroup" aria-label="{name}">' + ''.join(cells) + '</div>'


def switch(on, name, disabled=False, tip=''):
    cls = 'qsw' + (' on' if on else '') + (' dis' if disabled else '')
    dis = ' aria-disabled="true"' if disabled else ''
    title = f' title="{tip}"' if tip else ''
    return f'<span class="{cls}" role="switch" aria-checked="{"true" if on else "false"}" aria-label="{name}"{dis}{title}></span>'


def radio(on, name, disabled=False):
    cls = 'qrd' + (' on' if on else '') + (' dis' if disabled else '')
    return f'<span class="{cls}" role="radio" aria-checked="{"true" if on else "false"}" aria-label="{name}"></span>'


def check(on, name):
    if on:
        return f'<span class="qcb on" role="checkbox" aria-checked="true" aria-label="{name}">{ci("EAB2")}</span>'
    return f'<span class="qcb" role="checkbox" aria-checked="false" aria-label="{name}"></span>'


def dropdown(text, name, width, disabled=False):
    cls = 'qdd' + (' dis' if disabled else '')
    dis = ' aria-disabled="true"' if disabled else ''
    return f'<div class="{cls}" role="combobox" aria-haspopup="listbox" aria-expanded="false" aria-label="{name}"{dis} style="width:{width}px"><span>{text}</span>{ci("EAB4")}</div>'


def text_input(value, name, cls='', style='', placeholder=False, caret=False):
    classes = 'qin' + (' ' + cls if cls else '') + (' ph' if placeholder else '')
    car = '<i class="car" aria-hidden="true"></i>' if caret else ''
    attr = f'aria-placeholder="{value}"' if placeholder else ''
    invalid = ' aria-invalid="true"' if 'err' in cls.split() else ''
    return f'<div class="{classes}" role="textbox" aria-label="{name}" {attr}{invalid} style="{style}"><span>{value}</span>{car}</div>'
