#!/usr/bin/env python3
"""Apply the V61 display-only patch to a COPY of V56 GALAXY or V59 CHEYON source."""
import sys
from pathlib import Path

if len(sys.argv) != 3 or sys.argv[1] not in ('galaxy','cheyon'):
    sys.exit('Usage: python3 patch_display.py galaxy|cheyon SOURCE_DIR')
kind, root = sys.argv[1], Path(sys.argv[2])
changes = {'telemetry_display.h': [(
    'return dr_valid(s,t)&&(!raw_valid||t-s->last>.75);',
    'return dr_valid(s,t)&&s->value!=0&&(!raw_valid||t-s->last>.75);'
)]}
if kind == 'cheyon':
    changes['design_ui.h'] = [
        ('right(280,303,11,"x1000",muted());', 'right(280,303,11,"RPM",muted());'),
        ('snprintf(b,sizeof b,"%.1f",rpm/1000)', 'snprintf(b,sizeof b,"%.0f",rpm)'),
        ('cv_rpm_valid()?"RPM (live)":"No live RPM"', 'cv_rpm_valid()?"RPM":"No live RPM"'),
    ]
# Validate every match before writing any file. Do not touch masks, sensors or services.
outputs = {}
for filename, replacements in changes.items():
    path = root / filename
    if not path.is_file(): sys.exit(f'STOP: missing {path}')
    text = path.read_text()
    for old, new in replacements:
        if text.count(old) != 1:
            sys.exit(f'STOP: expected exactly one match in {path}: {old!r}; no files changed')
        text = text.replace(old, new, 1)
    outputs[path] = text
for path, text in outputs.items():
    path.write_text(text)
    print('PATCHED', path)
print('V61 DISPLAY PATCH COMPLETE; raw telemetry masks and motor safety unchanged')
