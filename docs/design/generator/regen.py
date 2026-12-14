# v0.2 시안 보드를 모두 다시 뽑는다: python docs/design/generator/regen.py
# 보드(.dc.html)는 docs/design에, 미리보기 PNG는 docs/design/preview에 쓴다. Edge(headless)가 있어야 PNG가 나온다.
# 미리보기 없이 보드만 쓰려면 WSC_NOSHOOT=1, 다른 폴더에 쓰려면 WSC_DESIGN을 준다.
# 순서가 있다: kit.py가 main_v2.py의 화면을 모달 뒤에 깔므로 앞 묶음이 먼저다.
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPTS = [
    'main_v2.py', 'menus.py', 'welcome.py',
    'rules.py', 'quick_rule.py', 'settings_v2.py', 'workspaces_v2.py', 'states.py',
    'help.py', 'scan_errors.py', 'settings_trouble.py', 'settings_carry.py', 'compact_card.py',
]

for script in SCRIPTS:
    print('·', script, flush=True)
    result = subprocess.run([sys.executable, os.path.join(HERE, script)], cwd=HERE)
    if result.returncode != 0:
        raise SystemExit(f'{script} 실패({result.returncode})')
print('끝')
