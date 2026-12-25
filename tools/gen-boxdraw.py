#!/usr/bin/env python3
"""Writes the table of the arms of the box drawing characters (U+2500..257F) into src/term/boxdraw.h, from the names in the Unicode data.
The drawing code of that header is kept as it is: only the table between `kBoxArms[128] = {` and `};` is replaced.
    python3 tools/gen-boxdraw.py"""
import re
import unicodedata
from pathlib import Path

WEIGHT = {'LIGHT': 1, 'SINGLE': 1, 'HEAVY': 2, 'DOUBLE': 3}
DIRECTIONS = {'LEFT': [0], 'RIGHT': [1], 'UP': [2], 'DOWN': [3], 'HORIZONTAL': [0, 1], 'VERTICAL': [2, 3]}


def arms_of(name):
    """[left, right, up, down] weights (0 none, 1 light, 2 heavy, 3 double) from a name such as 'DOWN LIGHT AND RIGHT HEAVY'."""
    n = name.replace('BOX DRAWINGS ', '')
    for junk in ('TRIPLE DASH ', 'QUADRUPLE DASH ', 'DOUBLE DASH ', 'ARC '):
        n = n.replace(junk, '')
    groups = []
    for part in n.split(' AND '):
        tokens = part.split()
        weights = [WEIGHT[t] for t in tokens if t in WEIGHT]
        directions = [i for t in tokens if t in DIRECTIONS for i in DIRECTIONS[t]]
        groups.append((weights[0] if weights else None, directions))
    known = [w for w, _ in groups if w]
    arms = [0, 0, 0, 0]
    for weight, directions in groups:  # a group without a weight takes the one of the other group ('LIGHT DOWN AND HORIZONTAL')
        for i in directions:
            arms[i] = weight or known[0]
    return arms


def main():
    values = []
    for cp in range(0x2500, 0x2580):
        name = unicodedata.name(chr(cp))
        if 'DIAGONAL' in name:
            values.append(0)
            continue
        a = arms_of(name)
        values.append(a[0] | a[1] << 2 | a[2] << 4 | a[3] << 6)
    rows = ['    ' + ', '.join('0x%02X' % v for v in values[i:i + 16]) + ',' for i in range(0, 128, 16)]
    path = Path(__file__).resolve().parent.parent / 'src' / 'term' / 'boxdraw.h'
    text = path.read_text()
    text = re.sub(r'(kBoxArms\[128\] = \{\n).*?(\};)', lambda m: m.group(1) + '\n'.join(rows) + '\n' + m.group(2), text, flags=re.S)
    path.write_text(text)


if __name__ == '__main__':
    main()
