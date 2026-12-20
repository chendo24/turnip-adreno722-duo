# SPDX-License-Identifier: MIT
"""Check that the excerpt cannot correlate different reports or contexts."""
import runpy
from pathlib import Path
tool=runpy.run_path(str(Path(__file__).resolve().parents[1]/'duo-logs'/'extract.py'))
clean, Summary=tool['clean'],tool['Summary']
def case(ts=12, retired=11, ctx=2, err='0/0/0', boundary=None, missing=False):
    a=Summary()
    def sample(msg):
        raw='[TurnipDuo] v=15.2.1 t_ms=10 event='+msg+' /private/game.bin'
        stripped=clean(raw)
        assert stripped and 'private' not in stripped
        a.add(stripped)
    if not missing:
        sample('incident ctx=2')
    sample('submit ctx=2 ts=13 submit=17')
    sample('submit ctx=2 ts=12 submit=16')
    sample('submit ctx=1 ts=12 submit=15')
    sample('submit ctx=2 ts=0 submit=14')
    if boundary:
        sample(boundary)
    sample(f'kgsl ctx={ctx} consumed={ts} retired={retired} read_errno={err}')
    return a.items.get('active-submit')
assert 'submit=16' in case()[0]
assert 'submit=15' in case(ctx=1)[0]
assert 'submit=14' in case(ts=0,retired=4294967295)[0]
for k in ('queue','incident','end-incident','history-busy'):
    assert not case(boundary=k)
assert not case(missing=True) and not case(ts=11) and not case(ts=10)
assert not case(ctx=3) and not case(err='0/0/5')
print('PASS context, timestamp, wrap, incomplete reads and incident isolation')

timing=tool['clean_timing']
assert timing('[dm] [vk] pace up to frame 321 (5.0 s): interval other 100 %; 29.8 fps; GPU busy p50/p90 19.3/23.1 ms, /private/test.bin')=='[Peanuts] pace through=321 fps=29.8 gpu_p50_ms=19.3 gpu_p90_ms=23.1'
assert timing('[dm] [nvn] pipelines up to frame 900: 11 graphics + 2 compute pipelines (0 failed, arbitrary additional text, draws skipped waiting 2, other tail')=='[Peanuts] pipelines through=900 failed=0 skipped_draws_total=2'
assert timing('[dm] [nvn] on-screen up to frame 600: 300 frames, dropped 2 (discarded 1), p99 66.7 ms; /private/user')=='[Peanuts] screen through=600 frames=300 dropped=2 discarded=1 p99_ms=66.7'
assert not timing('[dm] [nvn] pipelines up to frame 900: 1 graphics + 2 compute pipelines (0 failed, draws skipped waiting 5secret')
assert not timing('[dm] [vk] pace up to frame 1234567890123456 (5.0 s): interval other 100 %; 30 fps; GPU busy p50/p90 9/10 ms')
assert not timing('prefix [dm] [nvn] on-screen up to frame 600: 300 frames, dropped 2 (discarded 1), p99 66.7 ms')
print('PASS numeric performance reports, field limits and omitted text')
