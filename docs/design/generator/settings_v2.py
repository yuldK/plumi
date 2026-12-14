# 설정 v0.2. 왼쪽 범주 여섯, 오른쪽은 한 줄로 흐르는 절. 바꾸면 바로 적용하고 "닫기" 하나만 둔다.
from kit import KIT_CSS, MONO, PAL, backdrop, ci, dialog, dropdown, seg, shoot, switch, write_board
import main_v2

CSS = main_v2.CSS + KIT_CSS + '''
.qsbody{flex:1;min-height:0;display:flex;gap:20px;padding:12px 20px 10px}
.qdlg.qset .qft{height:44px}
.qnav{width:148px;flex:none;display:flex;flex-direction:column;gap:2px}
.qcat{display:flex;align-items:center;gap:8px;height:34px;padding:0 10px;border-radius:4px;color:@fg2@;text-decoration:none;white-space:nowrap}
.qcat.on{color:@fg@;background:@accsel@;box-shadow:inset 3px 0 0 @acc@}
.qcat.on .ci{color:@acchi@}
.qsec{display:flex;flex-direction:column}
.qsec+.qsec{margin-top:7px;padding-top:7px;border-top:1px solid @div@}
.qsh{font-size:13px;font-weight:600;line-height:20px;display:flex;align-items:center;gap:8px;margin-bottom:2px}
.qsr{display:flex;align-items:center;gap:16px;min-height:36px}
.qsr.s{min-height:32px}
.qsr .ql{flex:1;min-width:0}
.qsr .ql>div{line-height:16px}
.qsr .ql>.qd{font-size:11px;color:@fg2@}
.qsr.dis .ql>div{color:@fg3@}
.qstat{display:flex;gap:6px;flex:1;min-width:0}
.qstat>div{flex:1;min-width:0;border-radius:4px;background:@win@;padding:5px 10px}
.qstat b{font-weight:600;font-size:13px;display:block;line-height:18px}
.qstat span{font-size:11px;color:@fg2@;white-space:nowrap;line-height:16px;display:block}
'''


def row(label, desc, control, small=False, disabled=False):
    cls = 'qsr' + (' s' if small else '') + (' dis' if disabled else '')
    desc_part = f'<div class="qd">{desc}</div>' if desc else ''
    return f'<div class="{cls}"><div class="ql"><div>{label}</div>{desc_part}</div>{control}</div>'


def body():
    nav = [
        ('s1', '일반', 'EB51', True, ''),
        ('s2', '표시', 'EA70', False, ''),
        ('s3', '판정', 'EAB3', False, ''),
        ('s4', '규칙·예외', 'EB12', False, ''),
        ('s5', 'AI 보조', 'EC10', False, '<span class="qbd" style="margin-left:auto">다음 판</span>'),
        ('s6', '정보', 'EA74', False, ''),
    ]
    links = '\n'.join(
        f'<a href="#{key}" class="qcat{" on" if on else ""}"{" aria-current=\"true\"" if on else ""}>{ci(glyph)}{label}{tail}</a>'
        for key, label, glyph, on, tail in nav)
    return f'''<div class="qsbody">
<!-- 범주: 148. 누르면 그 절로 흘리고, 흘리면 맨 위 절이 켜진다 -->
<nav class="qnav" aria-label="설정 범주">
{links}
<div style="flex:1"></div>
<div class="qhint" style="padding:0 2px">이 PC의 이 사용자에게만 저장합니다. 연 작업 영역 안에는 아무것도 쓰지 않습니다.</div>
</nav>

<!-- 항목: 한 줄로 흐른다 -->
<div style="flex:1;min-width:0;display:flex;flex-direction:column">
<section class="qsec" id="s1" aria-labelledby="h1">
<div class="qsh" id="h1">일반</div>
{row('삭제 뒤 다시 스캔', '휴지통으로 옮긴 뒤 바로 다시 스캔합니다. 확인 대화상자의 "끝나면 다시 스캔"이 이 값으로 시작합니다.', switch(True, '삭제 뒤 다시 스캔'))}
{row('최근 목록', '7곳을 기억하고 있습니다. 고정한 2곳은 비워도 남습니다.', '<button class="qb" style="padding:0 10px" title="고정하지 않은 최근 작업 영역 5곳을 목록에서 뺍니다">' + ci('EA81') + '최근 목록 비우기</button>')}
{row('설정 파일', f'<span class="qmono">%LOCALAPPDATA%\\workspace-cleaner\\settings.json</span>', '<button class="qb" style="padding:0 10px" title="탐색기에서 설정 파일이 있는 폴더를 엽니다">' + ci('EAF7') + '위치 열기</button>')}
</section>

<section class="qsec" id="s2" aria-labelledby="h2">
<div class="qsh" id="h2">표시</div>
{row('테마', '', seg(['시스템 설정', '라이트', '다크'], '시스템 설정', '테마'), small=True)}
{row('크기 기준', '할당 크기는 디스크에서 실제로 차지하는 양입니다(지우면 비는 공간).', seg(['할당 크기', '논리 크기'], '할당 크기', '크기 기준'))}
{row('보호 행 숨기기', '산출물 표에서 보호(P) 행을 감춥니다. 크기 지도에는 그대로 보입니다.', switch(False, '보호 행 숨기기'))}
</section>

<section class="qsec" id="s3" aria-labelledby="h3">
<div class="qsh" id="h3">판정</div>
{row('검토(M) 항목도 처음부터 체크', '이름만 맞는 후보까지 체크해 둡니다. 판단할 수 없는 항목(A)은 늘 체크하지 않습니다.', switch(False, '검토 M 항목도 처음부터 체크'))}
{row('다시 받아야 하는(R2) 항목도 처음부터 체크', '_deps, vcpkg_installed처럼 지우면 네트워크에서 다시 받는 폴더입니다.', switch(False, '다시 받아야 하는 R2 항목도 처음부터 체크'))}
</section>

<section class="qsec" id="s4" aria-labelledby="h4">
<div class="qsh" id="h4">규칙·예외</div>
<div class="qsr" style="min-height:48px">
<div class="qstat" role="group" aria-label="규칙·예외 요약">
<div><b>4개</b><span>산출물 조건 · 1개 꺼짐</span></div>
<div><b>3개</b><span>예외 폴더 · 1개 꺼짐</span></div>
<div title="기본 규칙 19개 가운데 18개가 켜져 있습니다. 끌 수 있는 규칙은 14개이고 보호(P) 규칙 5개는 늘 켜져 있습니다"><b>19개</b><span>기본 규칙 · 1개 꺼짐</span></div>
</div>
<button class="qb" style="padding:0 10px" title="설정을 닫고 규칙·예외 관리를 엽니다 (Ctrl+Shift+R)">{ci('EB12')}관리…</button>
</div>
</section>

<section class="qsec" id="s5" aria-labelledby="h5">
<div class="qsh" id="h5" style="color:@fg2@">AI 보조<span class="qbd">다음 판에서</span></div>
{row('AI에게 판정 묻기', '검토(A) 항목의 제안만 받습니다. 파일 내용은 보내지 않습니다.', dropdown('사용 안 함', 'AI에게 판정 묻기', 132, disabled=True), disabled=True)}
</section>

<section class="qsec" id="s6" aria-labelledby="h6">
<div class="qsh" id="h6">정보</div>
<div class="qsr s">
<div class="ql"><div>Workspace Cleaner <b style="font-weight:600">0.2.0</b> <span style="color:@fg2@">· luil · Skia</span> <a class="qlink" href="#" style="margin-left:12px" title="설정을 닫고 도움말의 판정 방식 탭을 엽니다">판정 방식 보기</a></div></div>
<button class="qb" style="padding:0 10px" title="설정 파일 폴더 아래 logs 폴더를 탐색기에서 엽니다. 휴지통으로 옮긴 기록(계획과 결과)이 날짜별 파일로 있습니다">{ci('EAF7')}로그 폴더 열기</button>
<button class="qb off" disabled aria-disabled="true" style="padding:0 10px" title="아직 준비되지 않았습니다 — 다음 판에서 엽니다">{ci('EB14')}제3자 고지 열기</button>
</div>
</section>
</div>
</div>'''


if __name__ == '__main__':
    foot = f'''<div style="display:flex;align-items:center;gap:6px;color:@fg2@;font-size:11px">{ci('EAB2', 14, '@acchi@')}<span>바꾸면 바로 적용하고 저장합니다.</span></div>
<div style="flex:1"></div>
<button class="qb" title="닫기 (Esc)">닫기</button>'''
    content = backdrop() + '\n<!-- 설정 대화상자: 800×720. 즉시 적용이라 단추는 "닫기" 하나다 -->\n' + dialog('st', '설정', 'left:240px;top:58px;width:800px;height:720px', body(), foot, glyph='EB51').replace('class="qdlg"', 'class="qdlg qset"', 1) + '\n</div>'
    write_board('SettingsV2', '설정 v0.2 — 즉시 적용', CSS, content, PAL)
    shoot('SettingsV2')
    print('ok')
