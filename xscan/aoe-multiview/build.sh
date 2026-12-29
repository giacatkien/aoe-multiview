#!/bin/bash
# Bien dich aoe-multiview.dll. Cach dung: bash xscan/aoe-multiview/build.sh [thu-muc-xuat] [co them, vi du -DAOE_TEST]
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd -W)"
OUT="${1:-$ROOT/_build/out-xscan-aoe-multiview}"; shift || true
TOOLS="${AOE_TOOLS:-$ROOT/_build}" # noi chua zig/ va cache/; dat tren SSD thi nhanh hon nhieu
ZIG="$(ls -d "$TOOLS"/zig/*/ | head -1)zig.exe"
SRC="$(ls -d "$ROOT"/_build/obs-src/*/ | head -1)"
LIB="$ROOT/_build/lib-xscan-aoe-multiview"; INC="$ROOT/_build/include"
mkdir -p "$OUT" "$LIB" "$INC"
export ZIG_GLOBAL_CACHE_DIR="$TOOLS/cache" ZIG_LOCAL_CACHE_DIR="$TOOLS/cache"
printf '#pragma once\n#define OBS_RELEASE_CANDIDATE 0\n#define OBS_BETA 0\n' > "$INC/obsconfig.h"

FLAGS=(-target x86_64-windows-gnu -std=gnu17 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-c23-extensions
  -DAOE_VERSION='"1.1"' -I "$INC" -I "${SRC}libobs" -I "${SRC}frontend/api")
"$ZIG" cc "${FLAGS[@]}" "$@" -c "$ROOT/xscan/aoe-multiview/aoe-multiview.c" -o "$OUT/aoe-multiview.o"

# Thu vien nhap: chi gom cac ham plugin thuc su goi, doc tu file .o
python -X utf8 - "$OUT/aoe-multiview.o" "$LIB" <<'E'
import struct, sys
d = open(sys.argv[1], 'rb').read()
symoff, n = struct.unpack_from('<II', d, 8)
strs = symoff + n * 18
names, i = set(), 0
while i < n:
    e = symoff + i * 18
    raw = d[e:e + 8]
    sect, cls, aux = struct.unpack_from('<h2xBB', d, e + 12)
    if raw[:4] == b'\0\0\0\0':
        o = strs + struct.unpack('<I', raw[4:])[0]
        name = d[o:d.index(b'\0', o)].decode()
    else:
        name = raw.rstrip(b'\0').decode()
    if sect == 0 and cls == 2:
        names.add(name.removeprefix('__imp_'))
    i += 1 + aux
front = sorted(x for x in names if x.startswith('obs_frontend_'))
core = sorted(x for x in names if x not in front and (x.startswith(('obs_', 'gs_')) or x in
       ('blog', 'bfree', 'bmalloc', 'brealloc', 'bmemdup', 'bzalloc') or x.startswith(('dstr_', 'os_'))))
for dll, syms in (('obs', core), ('obs-frontend-api', front)):
    open(f'{sys.argv[2]}/{dll}.def', 'w').write(f'LIBRARY {dll}.dll\nEXPORTS\n' + '\n'.join(syms) + '\n')
E
for l in obs obs-frontend-api; do "$ZIG" dlltool -m i386:x86-64 -d "$LIB/$l.def" -l "$LIB/$l.lib"; done
"$ZIG" cc -target x86_64-windows-gnu -shared -s -O2 -o "$OUT/aoe-multiview.dll" "$OUT/aoe-multiview.o" \
  "$LIB/obs.lib" "$LIB/obs-frontend-api.lib" -luser32 -lgdi32 -lws2_32 -liphlpapi -lole32
rm -f "$OUT"/aoe-multiview.{o,lib,pdb}
ls -la "$OUT"
