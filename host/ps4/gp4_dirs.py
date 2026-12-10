#!/usr/bin/env python3
"""host/ps4/gp4_dirs.py <file.gp4> -- the .gp4's folder list, from the files it names (create-gp4 writes a fixed one)."""
import re
import sys

path = sys.argv[1]
with open(path) as f:
    text = f.read()
tree = {}
for target in re.findall(r'targ_path="([^"]+)"', text):
    d = tree
    for part in target.split('/')[:-1]:
        d = d.setdefault(part, {})


def xml(d, depth):
    pad = '\t' * depth
    return ''.join('%s<dir targ_name="%s">\n%s%s</dir>\n' % (pad, k, xml(v, depth + 1), pad) if v
                   else '%s<dir targ_name="%s" />\n' % (pad, k) for k, v in d.items())


text = re.sub(r'<rootdir>.*</rootdir>', lambda m: '<rootdir>\n' + xml(tree, 2) + '\t</rootdir>', text, flags=re.S)
with open(path, 'w') as f:
    f.write(text)
