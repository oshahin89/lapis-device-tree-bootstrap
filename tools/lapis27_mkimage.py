#!/usr/bin/env python3
"""lapis27_mkimage.py OUT.apfs: hakios's darwin/tools/mkimage26.py --prune, with lapis's own exclusions.

The speaker's chains of effects (Library/Audio/Tunings/D431/VAD/d43_speaker_*.austrip) are left out: audiomxd ran them on
every I/O cycle of the speaker and took ~30 ms for each 21.3 ms of sound (device/lapis_ios27_plan.md, k36), so the
sound came at 0.69 of real time, choppy. Same environment as mkimage26.py (IOS, PACSTRIP, LAUNCHDAEMONS, WORK).
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
MK = os.path.join(HERE, '..', 'reference', 'hakios-xnu-kernel', 'darwin', 'tools', 'mkimage26.py')
LAPIS_PRUNED = ('Library/Audio/Tunings/D431/VAD/d43_speaker_',)

spec = importlib.util.spec_from_file_location('mkimage26', MK)
mk = importlib.util.module_from_spec(spec)
sys.argv = [MK, '--prune'] + sys.argv[1:]
spec.loader.exec_module(mk)
mk.PRUNED_PATHS = tuple(mk.PRUNED_PATHS) + LAPIS_PRUNED
print('lapis27_mkimage: also left out:', ', '.join(LAPIS_PRUNED))
mk.main()
