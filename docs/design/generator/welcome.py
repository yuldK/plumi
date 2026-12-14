# WelcomeV2 보드: 시작 화면. 주 동작 둘, 끌어 놓기 안내, 최근 목록(고정·최근), 빈 상태 문구.
from common import CHROME_CSS, DARK, caption, ci, menu_bar, shoot, write_board

CSS = CHROME_CSS + '''
.pb{height:40px;border:0;border-radius:3px;font:inherit;font-size:13px;display:flex;align-items:center;justify-content:center;gap:8px;padding:0 14px;white-space:nowrap;width:100%;box-sizing:border-box}
.ds kbd{font:inherit;color:@fg@;margin-left:6px}
.pb.a{background:@acc@;color:@accfg@;font-weight:600}
.pb.n{background:@inbg@;color:@fg@}
.ds{margin:6px 2px 0;font-size:11px;line-height:16px;color:@fg2@}
.rw{display:grid;grid-template-columns:32px 190px minmax(0,1fr) 84px 190px 96px 60px;align-items:center;height:32px;border-radius:4px;font-size:12px}
.rw>*:first-child{justify-self:center;color:@fg2@}
.rw b{font-weight:600;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.rw .pt{color:@fg2@;font-size:11px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;padding-right:12px}
.rw .nm{text-align:right;padding-right:16px}
.rw .ar{display:flex;align-items:center;gap:8px;font-size:11px;color:@fg2@}
.rw .ar .br{width:64px;height:4px;border-radius:2px;background:@inbg@;display:inline-block;position:relative;overflow:hidden;flex:none}
.rw .ar .br i{position:absolute;left:0;top:0;bottom:0;background:@acc@}
.rw .dt{color:@fg2@;font-size:11px}
.rw .ac{display:flex;justify-content:flex-end;gap:2px;padding-right:4px}
.rw.hv{background:@hov@}
.rw.hd{height:26px;font-size:11px;color:@fg2@;border-bottom:1px solid @div@;border-radius:0}
.rw.gone b,.rw.gone .pt{color:@fg2@;font-weight:400}
.gh{height:26px;display:flex;align-items:center;gap:6px;font-size:11px;color:@fg2@;padding:6px 0 0 10px;box-sizing:border-box}
.sb{width:22px;height:22px;border:0;border-radius:3px;background:transparent;color:@fg2@;display:flex;align-items:center;justify-content:center;padding:0}
.tg{font-size:11px;line-height:16px;padding:0 6px;border-radius:8px;background:@inbg@;color:@fg2@;margin-left:8px;font-weight:400;white-space:nowrap}
'''


def recent(icon, name, path, total, artifact, percent, date, pinned=False, hover=False, tag='', gone=False):
    cls = 'rw' + (' hv' if hover else '') + (' gone' if gone else '')
    tag_part = f'<span class="tg">{tag}</span>' if tag else ''
    if gone:
        usage = '<span class="ar" style="color:@warn@">' + ci('EA6C', 14) + '폴더를 찾을 수 없습니다</span>'
        total_part = '<span class="nm" style="color:@fg2@">—</span>'
    elif total:
        usage = f'<span class="ar" title="산출물 {artifact} · 전체의 {percent}%"><i class="br" role="img" aria-label="산출물 {percent}%"><i style="width:{percent}%"></i></i>{artifact} · {percent}%</span>'
        total_part = f'<span class="nm">{total}</span>'
    else:
        usage = '<span class="ar">아직 스캔하지 않았습니다</span>'
        total_part = '<span class="nm" style="color:@fg2@">—</span>'
    buttons = ''
    if gone and not pinned:
        buttons += '<span class="sb" style="visibility:hidden"></span>'
    elif hover or pinned or gone:
        pin_code, pin_label = ('EBA0', '고정 풀기') if pinned else ('EB2B', '고정')
        pin_color = ';color:@acchi@' if pinned else ''
        buttons += f'<button class="sb" aria-label="{name} {pin_label}" aria-pressed="{"true" if pinned else "false"}" title="{pin_label}" style="{pin_color[1:]}">{ci(pin_code, 14)}</button>'
    if hover or gone:
        buttons += f'<button class="sb" aria-label="{name} 목록에서 빼기" title="목록에서 빼기 (Delete)">{ci("EA76", 14)}</button>'
    return f'''<div class="{cls}" role="row" title="{path} 열기">
{ci(icon)}
<span style="display:flex;align-items:center;min-width:0"><b>{name}</b>{tag_part}</span>
<span class="pt">{path}</span>
{total_part}
{usage}
<span class="dt">{date}</span>
<span class="ac">{buttons}</span>
</div>'''


def body():
    tools = f'''<button class="ib off" disabled aria-label="다시 스캔" title="다시 스캔 (F5) — 연 작업 영역이 없습니다">{ci('EB37')}</button>
<button class="ib" aria-label="규칙·예외 관리" title="규칙·예외 관리 (Ctrl+Shift+R)">{ci('EB12')}</button>
<button class="ib off" disabled aria-label="오른쪽 패널" title="오른쪽 패널 (Ctrl+B) — 연 작업 영역이 없습니다">{ci('EBF4')}</button>
<button class="ib" aria-label="설정" title="설정 (Ctrl+,)">{ci('EB51')}</button>'''
    return f'''<div class="root">

{caption('Workspace Cleaner')}

{menu_bar(tools)}

<main style="flex:1;min-height:0;border-top:1px solid @div@;display:flex;justify-content:center">
<div style="width:920px;padding-top:44px;display:flex;flex-direction:column">

<!-- 머리: 앱 이름과 한 줄 설명 -->
<div style="display:flex;align-items:center;gap:14px">
<div style="width:40px;height:40px;border-radius:4px;background:@acctint@;display:flex;align-items:center;justify-content:center;flex:none">{ci('EB46', 24, '@acchi@')}</div>
<div>
<h1 style="margin:0;font-size:18px;line-height:24px;font-weight:600">Workspace Cleaner</h1>
<p style="margin:0;line-height:18px;color:@fg2@">C++ 빌드 산출물을 찾아 휴지통으로 정리합니다</p>
</div>
</div>

<!-- 주 동작 둘 + 끌어 놓기 안내 -->
<section aria-label="열기" style="margin-top:24px;display:grid;grid-template-columns:300px 300px minmax(0,1fr);gap:16px">
<div>
<button class="pb a" title="작업 영역 열기 (Ctrl+O)">{ci('EAF7')}작업 영역 열기…</button>
<p class="ds">폴더 하나를 판정합니다.<kbd>Ctrl+O</kbd></p>
</div>
<div>
<button class="pb n" title="폴더 열기 — 여러 작업 영역 (Ctrl+Shift+O)">{ci('EBDF')}폴더 열기(여러 작업 영역)…</button>
<p class="ds">아래의 작업 영역을 모두 찾습니다.<kbd>Ctrl+Shift+O</kbd></p>
</div>
<div>
<div style="height:40px;box-sizing:border-box;border:1px dashed @inbd@;border-radius:3px;display:flex;align-items:center;justify-content:center;gap:8px;color:@fg2@">{ci('EA83', 14)}폴더를 창에 끌어 놓아도 됩니다</div>
<p class="ds">CMakeLists.txt·*.sln이 있으면 작업 영역으로 엽니다</p>
</div>
</section>

<!-- 최근 목록: 고정 묶음이 위, 최근 묶음이 아래 -->
<section aria-label="최근 작업 영역" style="margin-top:28px">
<div style="display:flex;align-items:center;height:28px;gap:8px">
<h2 style="margin:0;font-size:13px;font-weight:600">최근 작업 영역</h2>
<span style="color:@fg2@;font-size:11px">8곳</span>
<div style="flex:1"></div>
<button style="height:24px;border:0;border-radius:3px;background:transparent;color:@fg2@;font:inherit;font-size:11px;padding:0 8px" title="고정하지 않은 항목을 목록에서 뺍니다(폴더는 그대로입니다)">목록 지우기</button>
</div>
<div role="table" aria-label="최근 작업 영역">
<div class="rw hd" role="row"><span></span><span>이름</span><span>경로</span><span class="nm">마지막 크기</span><span>산출물</span><span>연 날짜</span><span></span></div>
<div class="gh">{ci('EBA0', 12)}고정</div>
{recent('EB46', 'luil', 'S:\\Lusain\\luil', '18.6 GB', '15.0 GB', 81, '오늘 14:32', pinned=True, hover=True)}
{recent('EB46', 'cyella', 'S:\\Lusain\\cyella', '2.4 GB', '1.7 GB', 72, '어제 21:05', pinned=True)}
{recent('EB46', 'old-tool', 'S:\\Lusain\\old-tool', '', '', 0, '10월 3일', pinned=True, gone=True)}
<div class="gh">{ci('EA82', 12)}최근</div>
{recent('EBDF', 'Lusain', 'S:\\Lusain', '48.2 GB', '29.9 GB', 62, '12월 11일', tag='작업 영역 12개')}
{recent('EB46', 'ahc-audio-manager', 'S:\\Lusain\\ahc-audio-manager', '5.1 GB', '3.3 GB', 65, '12월 9일')}
{recent('EB46', 'workspace-cleaner', 'S:\\Lusain\\workspace-cleaner', '3.8 GB', '3.1 GB', 82, '12월 8일')}
{recent('EB46', 'ahc', 'S:\\Lusain\\ahc', '', '', 0, '11월 30일')}
{recent('EB46', 'ai-post-skill', 'D:\\work\\ai-post-skill', '', '', 0, '11월 22일', gone=True)}
</div>
</section>

<!-- 판정 원칙 한 줄 -->
<div style="margin-top:18px;display:flex;align-items:center;gap:8px;font-size:11px;color:@fg2@">
{ci('EBA4', 14)}<span>근거로 판정하고, 지우기 직전에 다시 확인하고, 지우지 않고 휴지통으로 옮깁니다.</span>
<a href="#" style="color:@acchi@;text-decoration:none" title="도움말의 판정 방식 탭을 엽니다">판정 방식 보기</a>
</div>

<!-- 빈 상태: 최근이 없으면 목록 자리에 이 문구만 선다 (삽화 없음) -->
<div aria-label="최근이 없을 때의 목록 자리" style="margin-top:22px;border:1px dashed @div@;border-radius:4px;padding:12px 16px 14px;position:relative">
<div style="position:absolute;left:12px;top:-9px;background:@win@;padding:0 6px;font-size:11px;line-height:16px;color:@fg2@">최근이 없을 때 — 목록 자리에 이 문구만 보입니다</div>
<div style="font-size:13px;line-height:20px">아직 연 작업 영역이 없습니다</div>
<div style="font-size:11px;line-height:16px;color:@fg2@">작업 영역을 열면 여기에 최근 목록이 쌓입니다. 자주 여는 곳은 고정해 둘 수 있습니다.</div>
</div>

</div>
</main>
</div>'''


if __name__ == '__main__':
    write_board('WelcomeV2', '시작 v0.2 — 열기 둘과 최근 목록', CSS, body(), DARK)
    shoot('WelcomeV2')
    print('ok')
