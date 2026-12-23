"""Turns files into C arrays: embed.py OUT.c NAME=FILE ..."""
import sys

with open(sys.argv[1], 'w') as out:
    for arg in sys.argv[2:]:
        name, path = arg.split('=', 1)
        data = open(path, 'rb').read()
        out.write('const unsigned char %s[] = {%s};\nconst unsigned %s_size = %d;\n' % (name, ','.join(map(str, data)), name, len(data)))
