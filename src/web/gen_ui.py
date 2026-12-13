#!/usr/bin/env python3
"""Regenerate cp_web_ui.h from ui.html (run from src/web)."""
import re
b = open('ui.html', 'rb').read()
rows = [', '.join(f'0x{x:02x}' for x in b[i:i + 16]) for i in range(0, len(b), 16)]
t = open('cp_web_ui.h').read()
head = t[:t.index('static const uint8_t CP_WEB_HTML')]
tail = t[t.index('};', t.index('CP_WEB_HTML')) + 2:]
open('cp_web_ui.h', 'w').write(head + f'static const uint8_t CP_WEB_HTML[{len(b)}] = {{\n    ' + ',\n    '.join(rows) + '\n};' + tail)
