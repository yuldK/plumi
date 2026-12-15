# 시안 보드 생성 도우미. 보드 원본(.dc.html)과 미리보기용 정적 사본을 함께 쓴다.
import os
import re
import shutil
import subprocess
import tempfile

# 저장소 루트는 이 파일(docs/design/generator) 기준으로 찾는다. 보드는 docs/design에, PNG는 docs/design/preview에 쓴다.
# 미리보기용 정적 사본(support.js를 뺀 HTML)과 Edge 프로필은 임시 폴더에 두어 저장소를 더럽히지 않는다.
HERE = os.path.dirname(os.path.abspath(__file__)).replace('\\', '/')
REPO = os.path.abspath(os.path.join(HERE, '..', '..', '..')).replace('\\', '/')
DESIGN = os.environ.get('WSC_DESIGN', REPO + '/docs/design')
PREVIEW = os.environ.get('WSC_PREVIEW', (tempfile.gettempdir() + '/wsc-design-preview').replace('\\', '/'))
EDGE_PROFILE = (tempfile.gettempdir() + '/wsc-design-edge-profile').replace('\\', '/')
EDGE = 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'

os.makedirs(PREVIEW, exist_ok=True)
os.makedirs(DESIGN + '/preview', exist_ok=True)
_CODICON = REPO + '/third_party/luil/assets/codicons/codicon.ttf'
if os.path.exists(_CODICON) and not os.path.exists(PREVIEW + '/codicon.ttf'):
    shutil.copyfile(_CODICON, PREVIEW + '/codicon.ttf')

DARK = {
    'win': '#1e1e1e', 'surf': '#2d2d30', 'cap': '#252526',
    'fg': '#ffffff', 'fg2': '#ffffffbf', 'fg3': '#ffffff73',
    'div': '#ffffff1f', 'inbg': '#ffffff14', 'inbd': '#ffffff59', 'inbdx': '#ffffff59', 'ctl': '#ffffff8c',
    'hov': '#ffffff1a', 'prs': '#ffffff2d',
    'tipbg': '#252526', 'tipbd': '#5a5a5c', 'raised': '#38383c',
    'acc': '#009070', 'accfg': '#000000', 'accsel': '#91ddc22e', 'acctint': '#91ddc240', 'acchi': '#2ca483',
    'warn': '#dcaa2d', 'warnsoft': '#dcaa2d2e', 'warnfg': '#dcaa2d', 'err': '#e06c75', 'errsoft': '#e06c7533', 'errfg': '#f1a7ad',
    'blue': '#6fa3d6', 'bluesoft': '#3f7ebb4d',
    'cbg': '#e06c7561', 'cbd': '#e06c75e6', 'c2bg': '#e06c753d', 'c2bd': '#e06c7580',
    'hbg': '#dcaa2d59', 'hbd': '#dcaa2d', 'h2bg': '#dcaa2d38', 'h2bd': '#dcaa2d8c',
    'dbg': '#3f7ebb80', 'dbd': '#6fa3d6', 'd2bg': '#3f7ebb4d', 'd2bd': '#6fa3d699',
    'ma': '#dcaa2d2e', 'mb': '#dcaa2d14', 'mbd': '#dcaa2d99',
    'pbg': '#ffffff0a', 'pbd': '#ffffff4d', 'obg': '#ffffff1a', 'obd': '#ffffff1f',
    'ring': '#ffffff', 'shadow': '#00000066', 'popbd': '#ffffff2e', 'popshadow': '#00000080',
    'gradec': '#f1a7ad', 'barc': '#e06c75', 'bard': '#6fa3d6', 'barh': '#dcaa2d',
    'dim': '#1e1e1eb8',
}

LIGHT = {
    'win': '#f8f8f8', 'surf': '#ffffff', 'cap': '#f0f0f0',
    'fg': '#1f1f1f', 'fg2': '#1f1f1fbf', 'fg3': '#1f1f1f73',
    'div': '#1f1f1f1f', 'inbg': '#1f1f1f14', 'inbd': '#1f1f1f59', 'inbdx': '#1f1f1f80', 'ctl': '#1f1f1f8c',
    'hov': '#00000014', 'prs': '#00000024',
    'tipbg': '#ffffff', 'tipbd': '#c8c8c8', 'raised': '#f0f0f0',
    'acc': '#007258', 'accfg': '#ffffff', 'accsel': '#0054402e', 'acctint': '#00544024', 'acchi': '#007258',
    'warn': '#9a6700', 'warnsoft': '#9a670024', 'warnfg': '#855900', 'err': '#c0303a', 'errsoft': '#c0303a33', 'errfg': '#a1262f',
    'blue': '#0062ab', 'bluesoft': '#0062ab24',
    'cbg': '#c0303a24', 'cbd': '#c0303a', 'c2bg': '#c0303a12', 'c2bd': '#c0303a8c',
    'hbg': '#9a670024', 'hbd': '#9a6700', 'h2bg': '#9a670012', 'h2bd': '#9a67008c',
    'dbg': '#0062ab24', 'dbd': '#0062ab', 'd2bg': '#0062ab12', 'd2bd': '#0062ab8c',
    'ma': '#9a67002e', 'mb': '#9a670010', 'mbd': '#9a6700b3',
    'pbg': '#1f1f1f08', 'pbd': '#1f1f1f80', 'obg': '#1f1f1f0f', 'obd': '#1f1f1f29',
    'ring': '#1f1f1f', 'shadow': '#0000001f', 'popbd': '#1f1f1f2e', 'popshadow': '#00000033',
    'gradec': '#c0303a', 'barc': '#c0303a', 'bard': '#0062ab', 'barh': '#9a6700',
    'dim': '#f8f8f8b8',
}

# inbdx는 입력 칸(글 입력 칸·드롭다운·찾기 칸)의 테두리다. 라이트 #1f1f1f80은 luil 7695e7d의 내장값이다(흰 표면 위 3.2:1, 앱은 덮지 않는다).
# inbd는 입력 칸이 아닌 테(타일 테, 끌어 놓기 점선, 막대 바탕)가 쓰는 시안의 옅은 값이다(src/presentation/app_style.h light_quiet_border, quiet_border).
# warnfg·errfg는 옅은 주의·오류 바탕(warnsoft·errsoft) 위에 쓰는 글자색이다. 라이트의 warn(#9a6700)은 warnsoft 위에서 4.05:1,
# err는 errsoft 위에서 다크 3.6:1·라이트 3.7:1이라 글자로 쓰지 않는다(읽어야 하는 글은 4.5:1 이상).
_TOKEN = re.compile(r'@([a-z0-9]+)@')


def paint(text, palette):
    """`@이름@` 자리를 팔레트 색으로 바꾼다. 모르는 이름은 조용히 넘기지 않는다."""
    def swap(match):
        return palette[match.group(1)]
    return _TOKEN.sub(swap, text)


def ci(code, size=16, color=None, extra=''):
    style = ''
    if size != 16:
        style += f'font-size:{size}px;'
    if color:
        style += f'color:{color};'
    style += extra
    attr = f' style="{style}"' if style else ''
    return f'<i class="ci"{attr} aria-hidden="true">&#x{code};</i>'


SHELL = '''<!doctype html>
<html lang="ko">
<head>
<meta charset="utf-8">
<title>%(title)s</title>
<script src="./support.js"></script>
</head>
<body>
<x-dc>
<helmet>
<style>
@font-face{font-family:codicon;src:url(/_blob/e6c63b78d54b2ddbab47a60b1daabc20) format("truetype")}
body{margin:0}
%(css)s
</style>
</helmet>
%(body)s
</x-dc>
<script type="text/x-dc" data-dc-script data-props='{"$preview":{"width":1280,"height":%(height)d}}'>
class Component extends DCLogic {
renderVals() {
return {};
}
}
</script>
</body>
</html>
'''

DROP = {'<script src="./support.js"></script>', '<x-dc>', '</x-dc>', '<helmet>', '</helmet>'}


# height는 미리보기 높이다. 보드는 1280×800이고, 그 안에 들지 않는 문서용 보드(StatesV2)만 높이를 늘린다.
def write_board(name, title, css, body, palette, height=800):
    html = paint(SHELL % {'title': title, 'css': css.strip('\n'), 'body': body.strip('\n'), 'height': height}, palette)
    left = _TOKEN.findall(html)
    if left:
        raise SystemExit(f'{name}: 바꾸지 못한 색 자리 {left}')
    with open(f'{DESIGN}/{name}.dc.html', 'w', encoding='utf-8', newline='\n') as out:
        out.write(html)
    static = '\n'.join(line for line in html.split('\n') if line.strip() not in DROP)
    static = static.replace('/_blob/e6c63b78d54b2ddbab47a60b1daabc20', 'codicon.ttf')
    with open(f'{PREVIEW}/{name}.html', 'w', encoding='utf-8', newline='\n') as out:
        out.write(static)


def shoot(name):
    if os.environ.get('WSC_NOSHOOT'):
        return
    png = f'{DESIGN}/preview/{name}.png'
    if os.path.exists(png):
        os.remove(png)
    subprocess.run([
        EDGE, '--headless=new', '--disable-gpu', '--hide-scrollbars', '--window-size=1280,800',
        '--user-data-dir=' + EDGE_PROFILE,
        '--screenshot=' + png.replace('/', '\\'), 'file:///' + f'{PREVIEW}/{name}.html',
    ], check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
    if not os.path.exists(png):
        raise SystemExit(f'{name}: 미리보기를 찍지 못했다')


# 공통 틀 CSS: caption, 메뉴 막대, 아이콘 단추. 보드마다 같은 치수를 쓴다.
CHROME_CSS = '''
.ci{font-family:codicon;font-size:16px;line-height:1;font-style:normal}
.root{width:1280px;height:800px;background:@win@;color:@fg@;font-family:'Segoe UI','Malgun Gothic',system-ui,sans-serif;font-size:12px;display:flex;flex-direction:column;overflow:hidden;position:relative;word-break:keep-all}
.cap{height:36px;flex:none;background:@cap@;display:flex;align-items:center;padding-left:12px}
.cap .ttl{font-size:14px}
.wb{width:46px;height:36px;display:flex;align-items:center;justify-content:center;color:@fg2@}
.mbar{height:28px;flex:none;background:@cap@;display:flex;align-items:center;padding:0 8px 0 4px}
.mi{height:24px;padding:0 10px;border-radius:3px;display:flex;align-items:center;white-space:nowrap}
.mi.on{background:@prs@}
.mi.hv{background:@hov@}
.ib{width:26px;height:26px;border:0;border-radius:3px;background:transparent;color:@fg2@;display:flex;align-items:center;justify-content:center;padding:0;flex:none}
.ib.off{color:@fg3@}
.ib.on{background:@prs@;color:@fg@}
'''


def caption(title):
    return f'''<!-- caption: 36. 앱 글리프 + 제목, 오른쪽은 창 단추만 둔다 -->
<div class="cap">
{ci('EB46', color='@acc@', extra='margin-right:8px')}
<div class="ttl">{title}</div>
<div style="flex:1"></div>
<div class="wb" role="button" aria-label="최소화" title="최소화">{ci('EABA')}</div>
<div class="wb" role="button" aria-label="최대화" title="최대화">{ci('EAB9')}</div>
<div class="wb" role="button" aria-label="닫기" title="닫기">{ci('EAB8')}</div>
</div>'''


MENUS = [('파일', 'F'), ('편집', 'E'), ('보기', 'V'), ('규칙', 'R'), ('도움말', 'H')]


def menu_bar(right='', opened=None):
    items = []
    for label, key in MENUS:
        cls = 'mi on' if label == opened else 'mi'
        expanded = 'true' if label == opened else 'false'
        items.append(f'<div class="{cls}" role="menuitem" aria-haspopup="true" aria-expanded="{expanded}" aria-keyshortcuts="Alt+{key}" title="{label} (Alt+{key})">{label}({key})</div>')
    return ('<!-- 메뉴 막대: 28. caption과 같은 바탕, 항목 글 양옆 10 -->\n<div class="mbar">\n<div role="menubar" aria-label="메뉴 막대" style="display:flex;align-items:center">\n'
            + '\n'.join(items) + '\n</div>\n<div style="flex:1"></div>\n' + right + '\n</div>')
