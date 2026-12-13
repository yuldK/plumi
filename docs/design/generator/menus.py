# Menus 보드: 메뉴 막대의 메뉴와 우클릭 메뉴를 한 장에 펼친 문서용 보드다.
from common import CHROME_CSS, DARK, ci, shoot, write_board

ITEM = 26
SEP = 9
PAD = 4


def item(label, key='', sc='', icon='', kind='', checked=False, off=False, sub=False, sep=False, hl=False):
    return {'label': label, 'key': key, 'sc': sc, 'icon': icon, 'kind': kind, 'checked': checked, 'off': off, 'sub': sub, 'sep': sep, 'hl': hl}


def menu_height(items):
    return 2 * PAD + ITEM * len(items) + SEP * sum(1 for entry in items if entry['sep'])


def item_top(items, index):
    """index번째 항목의 위쪽이 메뉴 위에서 얼마나 내려와 있는지다."""
    top = PAD
    for position, entry in enumerate(items):
        if entry['sep']:
            top += SEP
        if position == index:
            return top
        top += ITEM
    raise IndexError(index)


def menu(items, name, style):
    rows = []
    for entry in items:
        if entry['sep']:
            rows.append('<div class="ms" role="separator"></div>')
        cls = 'mr'
        if entry['off']:
            cls += ' off'
        if entry['hl']:
            cls += ' hl'
        mark = ''
        role = 'menuitem'
        state = ''
        if entry['kind'] == 'check':
            role = 'menuitemcheckbox'
            state = f' aria-checked="{"true" if entry["checked"] else "false"}"'
            mark = ci('EAB2', 13) if entry['checked'] else ''
        elif entry['kind'] == 'radio':
            role = 'menuitemradio'
            state = f' aria-checked="{"true" if entry["checked"] else "false"}"'
            mark = '<i class="dot"></i>' if entry['checked'] else ''
        elif entry['icon']:
            mark = ci(entry['icon'], 13)
        label = entry['label']
        if entry['key'] and entry['key'].lower() not in label.lower():
            label += f'({entry["key"]})'
        shortcut = f'<span class="sc">{entry["sc"]}</span>' if entry['sc'] else ''
        arrow = f'<span class="ar">{ci("EAB6", 13)}</span>' if entry['sub'] else ''
        extra = ''
        if entry['off']:
            extra += ' aria-disabled="true"'
        if entry['sub']:
            extra += ' aria-haspopup="true"'
        if entry['sc'] and entry['kind'] != 'info':
            extra += f' aria-keyshortcuts="{entry["sc"]}"'
        rows.append(f'<div class="{cls}" role="{role}"{state}{extra}><span class="ic">{mark}</span><span class="lb">{label}</span>{shortcut}{arrow}</div>')
    return f'<div class="menu" role="menu" aria-label="{name}" style="{style}">\n' + '\n'.join(rows) + '\n</div>'


CSS = CHROME_CSS + '''
.menu{position:absolute;display:inline-flex;flex-direction:column;box-sizing:border-box;padding:4px;background:@surf@;border:1px solid @popbd@;border-radius:8px;box-shadow:0 8px 24px @popshadow@}
.mr{height:26px;border-radius:3px;display:flex;align-items:center;padding:0 8px;white-space:nowrap}
.mr.hl{background:@hov@}
.mr.off,.mr.off .ic,.mr.off .sc{color:@fg3@}
.ic{width:16px;margin-right:6px;display:flex;align-items:center;justify-content:center;color:@fg2@;flex:none}
.lb{flex:1}
.sc{margin-left:16px;color:@fg2@}
.ar{width:18px;display:flex;align-items:center;justify-content:center;margin-right:-2px}
.ms{height:9px;position:relative}
.ms::after{content:"";position:absolute;left:0;right:0;top:4px;height:1px;background:@div@}
.dot{width:6px;height:6px;border-radius:3px;background:@fg@;display:block}
.tab{position:absolute;height:24px;padding:0 10px;border-radius:3px;background:@prs@;display:flex;align-items:center;white-space:nowrap}
.cp{position:absolute;font-size:11px;line-height:16px;color:@fg2@;white-space:nowrap}
.cp b{font-weight:600;color:@fg@}
.seg{color:@fg2@;padding:3px 6px;border-radius:3px;white-space:nowrap}
.seg.cur{color:@fg@;font-weight:600}
.chv{width:16px;height:22px;display:flex;align-items:center;justify-content:center;color:@fg3@}
.lg{height:22px;border:1px solid @div@;border-radius:11px;color:@fg2@;font-size:11px;display:flex;align-items:center;gap:5px;padding:0 8px 0 6px;white-space:nowrap;box-sizing:border-box}
.lg b{font-weight:400;color:@fg@}
.lg i{width:10px;height:10px;border-radius:2px;box-sizing:border-box;display:inline-block}
.lg.on{background:@acctint@;border-color:@acc@;color:@fg@}
'''


def body():
    file_items = [
        item('작업 영역 열기…', 'O', 'Ctrl+O', 'EAF7'),
        item('폴더 열기(여러 작업 영역)…', 'F', 'Ctrl+Shift+O', 'EBDF'),
        item('최근 작업 영역', 'R', '', 'EA82', sub=True, hl=True),
        item('다시 스캔', 'S', 'F5', 'EB37', sep=True),
        item('스캔 중지', 'T', 'Esc', 'EAD7', off=True),
        item('휴지통으로 이동…', 'D', 'Ctrl+Shift+Delete', 'EA81', sep=True),
        item('탐색기에서 열기', 'E', '', 'EB14', sep=True),
        item('작업 영역 닫기', 'C', 'Ctrl+W'),
        item('설정…', 'P', 'Ctrl+,', 'EB51', sep=True),
        item('끝내기', 'X', 'Alt+F4', sep=True),
    ]
    recent_items = [
        item('luil', '1', 'S:\\Lusain', 'EBA0'),
        item('cyella', '2', 'S:\\Lusain', 'EBA0'),
        item('Lusain', '3', 'S:\\ · 작업 영역 12개', 'EBDF', sep=True),
        item('ahc-audio-manager', '4', 'S:\\Lusain', 'EB46'),
        item('workspace-cleaner', '5', 'S:\\Lusain', 'EB46'),
        item('목록 지우기', 'C', '', sep=True),
    ]
    edit_items = [
        item('선택한 항목 체크', 'K', 'Space'),
        item('모두 선택', 'A', 'Ctrl+A', sep=True),
        item('모두 체크', 'C', 'Ctrl+Shift+A', 'EBB1'),
        item('모두 체크 해제', 'U', 'Ctrl+Shift+D', 'EABF'),
        item('체크 반전', 'I', 'Ctrl+Shift+I'),
        item('분류별 체크', 'G', '', sub=True, hl=True),
        item('기본 체크로 되돌리기', 'R'),
        item('경로 복사', 'P', 'Ctrl+Shift+C', 'EBCC', sep=True),
        item('탐색기에서 보기', 'E', 'Ctrl+Shift+E', 'EB14'),
        item('찾기', 'F', 'Ctrl+F', 'EA6D', sep=True),
    ]
    class_items = [
        item('확실', 'C', '2개 · 6.8 GB', kind='check', checked=True),
        item('후보', 'H', '4개 · 5.3 GB', kind='check'),
        item('검토', 'M', '2개 · 1.3 GB', kind='check'),
        item('의존성', 'D', '4개 · 1.7 GB', kind='check'),
    ]
    view_items = [
        item('선택한 폴더로 확대', 'Z', 'Enter', 'EB81'),
        item('뒤로', 'B', 'Alt+←', 'EA9B'),
        item('앞으로', 'F', 'Alt+→', 'EA9C', off=True),
        item('위로', 'U', 'Alt+↑', 'EAA1'),
        item('처음으로', 'H', 'Alt+Home', 'EB06'),
        item('분류 강조', 'L', '', 'EAF1', sub=True, hl=True, sep=True),
        item('보호 행 숨기기', 'P', 'Ctrl+H', kind='check'),
        item('크기 기준', 'S', '', sub=True, sep=True),
        item('테마', 'T', '', 'EAC6', sub=True),
        item('오른쪽 패널', 'R', 'Ctrl+B', kind='check', checked=True, sep=True),
        item('작업 영역 목록', 'W', 'Ctrl+Shift+B', kind='check', off=True),
    ]
    highlight_items = [
        item('모두 보이기', '0', 'Ctrl+0'),
        item('확실', '1', 'Ctrl+1', kind='check', sep=True),
        item('후보', '2', 'Ctrl+2', kind='check'),
        item('검토', '3', 'Ctrl+3', kind='check'),
        item('의존성', '4', 'Ctrl+4', kind='check', checked=True),
        item('보호', '5', 'Ctrl+5', kind='check'),
        item('기타', '6', 'Ctrl+6', kind='check'),
    ]
    theme_items = [
        item('시스템 설정', 'S', kind='radio', checked=True),
        item('라이트', 'L', kind='radio'),
        item('다크', 'D', kind='radio'),
    ]
    basis_items = [
        item('할당 크기', 'A', kind='radio', checked=True),
        item('논리 크기', 'L', kind='radio'),
    ]
    rule_items = [
        item('산출물 조건 추가…', 'A', '', 'EA60'),
        item('예외 폴더 추가…', 'E', '', 'EB53'),
        item('선택한 폴더를 산출물로 지정…', 'M', 'Ctrl+M', sep=True),
        item('같은 이름 모두 산출물로…', 'N'),
        item('선택한 폴더를 예외로 지정…', 'X', 'Ctrl+E'),
        item('규칙·예외 관리…', 'R', 'Ctrl+Shift+R', 'EB12', sep=True),
        item('기본 규칙', 'B', '', sub=True, hl=True),
    ]
    builtin_items = [
        item('CMake 빌드 트리', 'C', 'CM-01~03', kind='check', checked=True),
        item('빌드 폴더 이름 추정', 'B', 'CM-06', kind='check', checked=True),
        item('설치 위치', 'I', 'CM-07', kind='check', checked=True),
        item('의존성 캐시', 'D', 'CM-11·12, OT-08', kind='check', checked=True),
        item('Visual Studio 캐시', 'V', 'VS-01·03·04', kind='check', checked=True),
        item('Visual Studio 출력', 'O', 'VS-07·08', kind='check', checked=True),
        item('Python 캐시', 'P', 'OT-09', kind='check'),
        item('규칙별로 켜고 끄기…', 'R', sep=True),
        # 끌 수 없는 규칙은 카탈로그 등급이 P인 규칙(PR-01·02·05·07, CM-04)이다. 관리 화면의 자물쇠 설명과 같은 글이다.
        item('보호(P) 규칙은 끌 수 없습니다', '', '', 'EA75', off=True, sep=True),
    ]
    help_items = [
        item('단축키', 'K', 'F1', 'EA65'),
        item('명령 찾기…', 'C', 'Ctrl+Shift+P'),
        item('판정 방식', 'J'),
        item('로그 폴더 열기', 'L', sep=True),
        item('Workspace Cleaner 정보', 'W', '', 'EA74', sep=True),
    ]
    context_items = [
        item('탐색기에서 보기', '', 'Ctrl+Shift+E', 'EB14'),
        item('경로 복사', '', 'Ctrl+Shift+C', 'EBCC'),
        item('여기로 확대', '', 'Enter', 'EB81', sep=True),
        item('체크', '', 'Space'),
        item('예외로 지정…', '', 'Ctrl+E', 'EB53', sep=True),
        item('이 폴더를 산출물로 지정…', '', 'Ctrl+M', 'EA60'),
        item('같은 이름 모두 산출물로…'),
        item('AI 판정 요청 (다음 판)', '', '', 'EC10', off=True, sep=True),
    ]
    multi_items = [
        item('5개 항목 체크', '', 'Space'),
        item('5개 항목 체크 해제'),
        item('경로 5개 복사', '', 'Ctrl+Shift+C', 'EBCC', sep=True),
    ]
    collapsed_items = [
        item('luil', '', '', 'EB46'),
        item('build', '', '', 'EA83'),
        item('wt-nodes', '', '', 'EA83'),
    ]

    row1 = 38
    row2 = 380
    out = ['<div class="root">']

    # 1행: 파일 + 최근, 편집 + 분류별, 도움말
    out.append('<div class="tab" style="left:12px;top:12px" aria-hidden="true">파일(F)</div>')
    out.append(menu(file_items, '파일', f'left:12px;top:{row1}px;width:296px'))
    out.append(menu(recent_items, '최근 작업 영역', f'left:304px;top:{row1 + item_top(file_items, 2) - PAD}px;width:270px'))
    out.append('<div class="cp" style="left:318px;top:16px">고정한 곳이 위, 그 아래가 최근 순 · 숫자가 접근 키</div>')

    out.append('<div class="tab" style="left:588px;top:12px" aria-hidden="true">편집(E)</div>')
    out.append(menu(edit_items, '편집', f'left:588px;top:{row1}px;width:252px'))
    out.append(menu(class_items, '분류별 체크', f'left:836px;top:{row1 + item_top(edit_items, 5) - PAD}px;width:188px'))
    out.append('<div class="cp" style="left:850px;top:150px">그 분류를 모두 체크했으면 켜짐</div>')

    out.append('<div class="tab" style="left:1036px;top:12px" aria-hidden="true">도움말(H)</div>')
    out.append(menu(help_items, '도움말', f'left:1036px;top:{row1}px;width:232px'))
    out.append('<div class="cp" style="left:1036px;top:206px"><b>보기 ▸ 크기 기준(S)</b></div>')
    out.append(menu(basis_items, '크기 기준', 'left:1036px;top:224px;width:104px'))
    out.append('<div class="cp" style="left:1148px;top:206px"><b>보기 ▸ 테마(T)</b></div>')
    out.append(menu(theme_items, '테마', 'left:1148px;top:224px;width:120px'))

    # 2행: 보기 + 분류 강조, 규칙 + 기본 규칙, 우클릭 메뉴
    out.append(f'<div class="tab" style="left:12px;top:{row2 - 26}px" aria-hidden="true">보기(V)</div>')
    out.append(menu(view_items, '보기', f'left:12px;top:{row2}px;width:222px'))
    out.append(menu(highlight_items, '분류 강조', f'left:230px;top:{row2 + item_top(view_items, 5) - PAD}px;width:170px'))

    out.append(f'<div class="tab" style="left:404px;top:{row2 - 26}px" aria-hidden="true">규칙(R)</div>')
    out.append(menu(rule_items, '규칙', f'left:404px;top:{row2}px;width:282px'))
    # 산출물로 지정 두 명령이 켜지는 곳이다(user_rule_overrides_builtin과 같은 기준). 보드는 MainV2의 선택(CM-06 검토 A)이라 켜져 있다.
    out.append(f'<div class="cp" style="left:698px;top:{row2 + item_top(rule_items, 2) + 5}px"><b>산출물로 지정</b> — 판정 없는 폴더와<br>짐작 판정(CM-06·CM-07)에서 켜짐</div>')
    out.append(menu(builtin_items, '기본 규칙', f'left:682px;top:{788 - menu_height(builtin_items)}px;width:262px'))
    out.append(f'<div class="cp" style="left:698px;top:{788 - menu_height(builtin_items) - 20}px">묶음 단위로 켜고 끔 · 오른쪽은 규칙 ID</div>')

    out.append(f'<div class="cp" style="left:952px;top:{row2 - 22}px"><b>크기 지도 칸 · 표 행 우클릭</b> (Shift+F10) — 접근 키 없음</div>')
    out.append(menu(context_items, '항목 메뉴', f'left:952px;top:{row2}px;width:316px'))

    out.append(f'<div class="cp" style="left:420px;top:{row2 + menu_height(rule_items) + 14}px"><b>표에서 여러 행을 골랐을 때</b> — 고른 행 전체에 적용</div>')
    out.append(menu(multi_items, '여러 항목 메뉴', f'left:420px;top:{row2 + menu_height(rule_items) + 34}px;width:250px'))

    # 경로 막대가 넘칠 때: 앞쪽 조각이 "…" 단추로 접히고, 누르면 접힌 조각이 메뉴로 열린다
    crumb_top = row2 + menu_height(context_items) + 14
    out.append(f'<div class="cp" style="left:952px;top:{crumb_top}px"><b>경로 막대가 넘칠 때</b> — 앞쪽을 “…”로 접음</div>')
    out.append(f'''<nav aria-label="경로" style="position:absolute;left:952px;top:{crumb_top + 18}px;width:316px;height:32px;box-sizing:border-box;border:1px solid @div@;border-radius:3px;display:flex;align-items:center;padding:0 6px">
<span class="seg" role="button" aria-label="앞 경로" aria-expanded="true" title="앞 경로" style="background:@prs@;color:@fg@">…</span>
<span class="chv">{ci('EAB6', 14)}</span><span class="seg">build</span>
<span class="chv">{ci('EAB6', 14)}</span><span class="seg">vs2026-tests</span>
<span class="chv">{ci('EAB6', 14)}</span><span class="seg">src</span>
<span class="chv">{ci('EAB6', 14)}</span><span class="seg cur" aria-current="location">luil.dir</span>
</nav>''')
    out.append(menu(collapsed_items, '앞 경로', f'left:952px;top:{crumb_top + 50}px;width:132px'))

    # 범례 칩으로 한 분류만 강조한 상태
    legend_top = 732
    out.append(f'<div class="cp" style="left:12px;top:{legend_top}px"><b>범례 칩 — ‘의존성’만 강조한 상태</b> · 보기 ▸ 분류 강조와 같은 값, 표도 그 분류만 보임 · 나머지 칩은 흐리게 하지 않음</div>')
    out.append(f'''<div role="group" aria-label="분류 강조" style="position:absolute;left:12px;top:{legend_top + 22}px;display:flex;align-items:center;gap:4px">
<span class="lg" role="switch" aria-checked="false"><i style="background:@cbg@;border:1px solid @cbd@"></i>확실 <b>6.8 GB</b></span>
<span class="lg" role="switch" aria-checked="false"><i style="background:@hbg@;border:1px solid @hbd@"></i>후보 <b>5.3 GB</b></span>
<span class="lg" role="switch" aria-checked="false"><i style="background:@ma@;border:1px solid @mbd@"></i>검토 <b>1.3 GB</b></span>
<span class="lg on" role="switch" aria-checked="true"><i style="background:@dbg@;border:1px solid @dbd@"></i>의존성 <b>1.7 GB</b></span>
<span class="lg" role="switch" aria-checked="false"><i style="background:@pbg@;border:1px dashed @pbd@"></i>보호 <b>1.9 GB</b></span>
<span class="lg" role="switch" aria-checked="false"><i style="background:@obg@;border:1px solid @obd@"></i>기타</span>
</div>''')
    out.append('</div>')
    return '\n'.join(out)


if __name__ == '__main__':
    write_board('Menus', '메뉴 — 메뉴 막대와 우클릭 메뉴', CSS, body(), DARK)
    shoot('Menus')
    print('ok')
