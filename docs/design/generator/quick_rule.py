# 우클릭에서 여는 작은 대화상자 둘: "산출물로 지정"과 "예외로 지정". 문서용으로 나란히 놓았다(실제로는 하나씩 뜬다).
from kit import KIT_CSS, MONO, PAL, backdrop, check, ci, dialog, dropdown, radio, seg, shoot, text_input, write_board
import main_v2

CSS = main_v2.CSS + KIT_CSS + '''
.qbody{padding:14px 20px 16px;display:flex;flex-direction:column;gap:10px}
.qtgt{display:flex;align-items:center;gap:8px;border:1px solid @div@;border-radius:4px;background:@win@;padding:8px 10px}
.qtgt .qtp{font-family:''' + MONO + ''';font-size:12px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.qtgt .qts{font-size:11px;color:@fg2@;white-space:nowrap}
.qopt{display:flex;align-items:center;gap:8px;height:24px;white-space:nowrap}
.qopt .qpat{font-family:''' + MONO + ''';font-size:11px;color:@fg2@;background:@inbg@;border-radius:3px;padding:0 6px;line-height:18px;overflow:hidden;text-overflow:ellipsis;min-width:0}
.qopt .qcnt{margin-left:auto;font-size:11px;color:@fg2@}
.qopt.dis{color:@fg3@}
.qfq{display:grid;grid-template-columns:64px minmax(0,1fr);column-gap:8px;align-items:center}
.qfq>.qhint{grid-column:2;margin-top:3px}
.qgl{font-size:11px;color:@fg2@;margin-bottom:-4px}
.qpv{display:flex;align-items:center;gap:8px;border-radius:4px;background:@win@;padding:0 10px;height:32px;white-space:nowrap}
.qpv b{font-weight:600}
.qpv span{color:@fg2@;font-size:11px}
.qinfo{display:flex;gap:8px;align-items:flex-start;border-radius:4px;border:1px solid @div@;background:@warnsoft@;padding:8px 10px}
.qinfo b{font-weight:600;display:block;line-height:18px}
.qcmd{display:grid;grid-template-columns:78px 34px minmax(0,1fr);column-gap:6px;align-items:start}
.qcmd>.qbd{justify-self:start}
'''


def option(on, label, pattern, count='', disabled=False, name=''):
    cls = 'qopt dis' if disabled else 'qopt'
    pat = f'<span class="qpat">{pattern}</span>' if pattern else ''
    cnt = f'<span class="qcnt">{count}</span>' if count else ''
    return f'<label class="{cls}">{radio(on, name or label, disabled)}<span>{label}</span>{pat}{cnt}</label>'


def artifact_dialog():
    body = f'''<div class="qbody">
<div class="qtgt" aria-label="대상 폴더">
{ci('EA83', 16, '@fg2@')}
<div style="flex:1;min-width:0"><div class="qtp" title="S:\\Lusain\\luil\\tools\\packager\\dist">tools\\packager\\dist</div><div class="qts">310 MB · 파일 212개 · 지금 판정 없음(기타)</div></div>
</div>
<div class="qgl" id="qa1">무엇을 맞출까요</div>
<div role="radiogroup" aria-labelledby="qa1" style="display:flex;flex-direction:column">
{option(False, '이 폴더만', 'tools\\packager\\dist', '상대 경로 · 1곳')}
{option(True, '같은 이름 모두', 'dist', '폴더 이름 · 7곳')}
{option(False, '직접 입력', '', '')}
<div style="display:flex;gap:6px;margin:2px 0 0 22px">{dropdown('폴더 이름', '맞출 것', 112, disabled=True)}{text_input('패턴', '패턴', 'mono dis', 'flex:1;min-width:0', placeholder=True)}</div>
</div>
<div class="qfq"><label class="qlab">이름</label>{text_input('비워 두면 패턴이 이름이 됩니다', '조건 이름', '', '', placeholder=True)}</div>
<div class="qfq"><label class="qlab">등급</label><div>{seg(['확실 C', '후보 H', '검토 M'], '후보 H', '등급')}</div></div>
<div class="qfq"><label class="qlab">비용</label><div>{seg(['즉시 R0', '재빌드 R1', '다시 받기 R2'], '재빌드 R1', '재생성 비용')}</div></div>
<div class="qfq"><label class="qlab">적용 범위</label>{seg(['모든 작업 영역', '이 작업 영역'], '모든 작업 영역', '적용 범위', fill=True)}</div>
<div class="qfq"><span></span><label style="display:flex;align-items:center;gap:8px;height:24px">{check(True, '처음부터 체크')}처음부터 체크해 둡니다</label></div>
<div class="qpv" role="status" title="지금 연 작업 영역(luil)에서 센 결과입니다">{ci('EA70', 14, '@fg2@')}<b>맞는 폴더 7개 · 1.2 GB</b><span>새 후보 5곳 · 다른 규칙이 먼저 2곳</span></div>
</div>'''
    foot = f'''<a class="qlink" href="#" title="규칙·예외 관리에서 분류까지 고치고 맞는 곳 목록을 봅니다">자세히 편집…</a>
<div style="flex:1"></div>
<button class="qb" title="Esc">취소</button>
<button class="qb pri" title="조건 US-2를 만들고 다시 판정합니다 (Enter)">조건 만들기</button>'''
    return dialog('qa', '산출물로 지정', 'left:156px;top:92px;width:468px', body, foot, glyph='EA60')


def exclusion_dialog():
    body = f'''<div class="qbody">
<div class="qtgt" aria-label="대상 폴더">
{ci('EA83', 16, '@fg2@')}
<div style="flex:1;min-width:0"><div class="qtp" title="S:\\Lusain\\luil\\third_party\\skia-prep">third_party\\skia-prep</div><div class="qts">629 MB · 파일 3,418개</div></div>
<span class="qbd w" title="지금 판정: 후보(H) — OT-08 스크립트가 받는 준비물">후보 H</span><span class="qbd w" title="재생성 비용 R2 — 네트워크에서 다시 받아야 합니다">비용 R2</span>
</div>
<div class="qgl" id="qe1">무엇을 남길까요</div>
<div role="radiogroup" aria-labelledby="qe1" style="display:flex;flex-direction:column">
{option(True, '이 폴더만', 'third_party\\skia-prep', '상대 경로 · 1곳')}
{option(False, '같은 이름 모두', 'skia-prep', '폴더 이름 · 3곳')}
</div>
<div class="qfq"><label class="qlab">적용 범위</label>{seg(['모든 작업 영역', '이 작업 영역'], '이 작업 영역', '적용 범위', fill=True)}
<div class="qhint">이 작업 영역 = <code>S:\\Lusain\\luil</code></div></div>
<div class="qfq" style="align-items:start"><label class="qlab" style="line-height:28px">메모</label><div class="qin foc" role="textbox" aria-multiline="true" aria-label="메모" style="height:50px;align-items:flex-start;padding:5px 8px;white-space:normal;line-height:18px"><span>받는 데 40분 걸림. 지우지 않기</span><i class="car" style="margin:2px 0 0 1px" aria-hidden="true"></i></div></div>
<div class="qinfo" role="note">
{ci('EA6C', 16, '@warn@', 'margin-top:1px')}
<div><b>이 항목은 더 이상 지울 후보로 나오지 않습니다</b><span class="qhint">폴더와 그 아래가 모두 보호(P)가 됩니다. 규칙 ▸ 규칙·예외 관리에서 되돌릴 수 있습니다.</span></div>
</div>
<div class="qpv" role="status" title="지금 연 작업 영역(luil)에서 센 결과입니다">{ci('EA75', 14, '@fg2@')}<b>보호하는 폴더 1개 · 629 MB</b><span>후보 1개가 목록에서 빠집니다</span></div>
</div>'''
    foot = f'''<a class="qlink" href="#" title="규칙·예외 관리에서 패턴을 고치고 맞는 곳 목록을 봅니다">자세히 편집…</a>
<div style="flex:1"></div>
<button class="qb" title="Esc">취소</button>
<button class="qb pri" title="예외 EX-4를 만들고 다시 판정합니다 (Enter)">예외로 지정</button>'''
    return dialog('qe', '예외로 지정', 'left:656px;top:92px;width:468px', body, foot, glyph='EB53')


def notes():
    return f'''<!-- 주석: 여는 길 -->
<div class="qnote" style="left:156px;top:58px">우클릭 ▸ 같은 이름 모두 산출물로… — 처음부터 "같은 이름 모두"로 열립니다</div>
<div class="qnote" style="left:656px;top:58px">우클릭 ▸ 예외로 지정… (Ctrl+E) — 실제로는 한 번에 하나만 뜹니다</div>

<!-- 주석: 직접 입력을 골랐을 때, 명령이 켜지는 곳과 꺼지는 곳 -->
<div class="qann" style="left:156px;top:660px;width:468px;height:134px">
<div class="qat">"직접 입력"을 골랐을 때 — 맞출 것과 패턴이 켜지고, 오류는 칸 아래 한 줄</div>
<label class="qopt">{radio(True, '직접 입력')}<span>직접 입력</span></label>
<div style="display:flex;gap:6px;margin:2px 0 0 22px">{dropdown('폴더 이름', '맞출 것', 112)}{text_input('tools\\dist', '패턴', 'mono err', 'flex:1;min-width:0', caret=True)}</div>
<div class="qerr" role="alert" style="margin:2px 0 0 140px">이름에는 \\ 를 쓸 수 없습니다</div>
<div class="qhint" style="position:absolute;right:14px;top:12px">"조건 만들기" 꺼짐</div>
<div class="qpv" role="status" style="margin-top:8px;height:28px"><span class="spin" aria-hidden="true" style="width:12px;height:12px;box-sizing:border-box;border-radius:6px;border:2px solid @inbd@;border-top-color:@acchi@;display:inline-block;flex:none"></span><b style="font-weight:400;color:@fg2@">맞는 곳을 세는 중…</b><span>세는 일이 끝나기 전 — 선택지의 개수 자리도 "폴더 이름 · 세는 중…"</span></div>
</div>
<!-- 켜고 끄는 기준은 등급이 아니라 규칙이다(user_rule_overrides_builtin): 짐작 판정 CM-06·CM-07에서는 켜지고, 확인한 판정에서는 꺼진다 -->
<div class="qann" style="left:656px;top:638px;width:468px;height:134px;display:flex;flex-direction:column;gap:5px">
<div class="qat">명령이 켜지는 곳·꺼지는 곳 — 메뉴 항목은 흐리게, 단추는 툴팁으로 이유를 말합니다</div>
<div class="qcmd" style="margin-top:2px"><span class="qbd">산출물로 지정</span><span class="qbd a">켜짐</span><span class="qhint">판정 없는 폴더 · 기본 규칙이 짐작만 한 곳(CM-06·CM-07)</span></div>
<div class="qcmd"><span></span><span class="qbd">꺼짐</span><span class="qhint">확인한 기본 판정(CM-01~03·11·12, VS, OT — 등급과 상관없이) · 보호(P) · 조건이 이미 잡은 곳 · 작업 영역 루트 · 여러 개 선택</span></div>
<div class="qcmd"><span class="qbd">예외로 지정</span><span class="qbd">꺼짐</span><span class="qhint">이미 보호(PR-*·EX-*) · 작업 영역 루트 · 여러 개 선택</span></div>
<div role="tooltip" style="align-self:flex-start;margin-top:2px;background:@tipbg@;border:1px solid @tipbd@;border-radius:2px;padding:3px 8px;font-size:11px;line-height:16px;white-space:nowrap;box-shadow:0 4px 12px @shadow@">산출물로 지정할 수 없습니다 — 기본 규칙 CM-01이 이미 판정했습니다</div>
</div>'''


if __name__ == '__main__':
    body = backdrop() + '\n<!-- 빠른 지정 대화상자 둘. 문서용으로 나란히 놓았다 -->\n' + artifact_dialog() + '\n' + exclusion_dialog() + '\n' + notes() + '\n</div>'
    write_board('QuickRule', '빠른 지정 — 산출물로 지정 / 예외로 지정', CSS, body, PAL)
    shoot('QuickRule')
    print('ok')
