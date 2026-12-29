"""Ghép trang điện thoại thành một file: python obs/aoe-multiview/phone/make.py  ->  obs/aoe-multiview/phone.html
Phông chỉ giữ những chữ trang có dùng, để trang nhẹ và mở được khi không có mạng ngoài."""
import base64, re, struct
from pathlib import Path

here = Path(__file__).parent


def subset(path, text):
    d = path.read_bytes()
    tables = {}
    for i in range(struct.unpack('>H', d[4:6])[0]):
        tag, _, at, size = struct.unpack('>4sIII', d[12 + 16 * i:28 + 16 * i])
        tables[tag.decode()] = d[at:at + size]
    cmap, best = tables['cmap'], None
    for i in range(struct.unpack('>H', cmap[2:4])[0]):
        at = struct.unpack('>HHI', cmap[4 + 8 * i:12 + 8 * i])[2]
        if struct.unpack('>H', cmap[at:at + 2])[0] == 4:
            best = cmap[at:]
    segs = struct.unpack('>H', best[6:8])[0] // 2
    row = lambda k, kind='H': struct.unpack(f'>{segs}{kind}', best[k:k + 2 * segs])
    ends, starts, deltas, offs = row(14), row(16 + 2 * segs), row(16 + 4 * segs), row(16 + 6 * segs)

    def glyph(c):
        for i in range(segs):
            if starts[i] <= c <= ends[i]:
                if not offs[i]:
                    return (c + deltas[i]) & 0xffff
                at = 16 + 6 * segs + 2 * i + offs[i] + 2 * (c - starts[i])
                g = struct.unpack('>H', best[at:at + 2])[0]
                return (g + deltas[i]) & 0xffff if g else 0
        return 0

    chars = {ord(c): glyph(ord(c)) for c in sorted(set(text)) if ord(c) >= 32}
    missing = [chr(c) for c, g in chars.items() if not g]
    assert not missing, (path.name, missing)
    count, long = struct.unpack('>H', tables['maxp'][4:6])[0], struct.unpack('>h', tables['head'][50:52])[0]
    loca = struct.unpack(f'>{count + 1}{"I" if long else "H"}', tables['loca'][:(count + 1) * (4 if long else 2)])
    loca = [x if long else 2 * x for x in loca]
    outline = lambda g: tables['glyf'][loca[g]:loca[g + 1]]

    def parts(b):  # vị trí mã chữ con trong chữ ghép (chữ có dấu)
        if not b or struct.unpack('>h', b[:2])[0] >= 0:
            return
        at = 10
        while True:
            flags = struct.unpack('>H', b[at:at + 2])[0]
            yield at + 2
            at += 4 + (4 if flags & 1 else 2) + (2 if flags & 8 else 4 if flags & 0x40 else 8 if flags & 0x80 else 0)
            if not flags & 0x20:
                return

    keep = [0]
    todo = list(chars.values())
    while todo:
        g = todo.pop(0)
        if g not in keep:
            keep.append(g)
            b = outline(g)
            todo += [struct.unpack('>H', b[p:p + 2])[0] for p in parts(b)]
    new = {g: i for i, g in enumerate(keep)}
    wide = struct.unpack('>H', tables['hhea'][34:36])[0]
    glyf, where, hmtx = b'', [0], b''
    for g in keep:
        b = bytearray(outline(g))
        for p in list(parts(bytes(b))):
            b[p:p + 2] = struct.pack('>H', new[struct.unpack('>H', b[p:p + 2])[0]])
        glyf += bytes(b) + b'\0' * (-len(b) % 4)
        where.append(len(glyf))
        adv = tables['hmtx'][4 * min(g, wide - 1):][:2]
        lsb = tables['hmtx'][4 * g + 2:4 * g + 4] if g < wide else tables['hmtx'][4 * wide + 2 * (g - wide):][:2]
        hmtx += adv + lsb
    groups = b''.join(struct.pack('>III', c, c, new[g]) for c, g in chars.items())
    head = bytearray(tables['head']); head[50:52] = b'\0\1'; head[8:12] = b'\0' * 4
    out = {
        'OS/2': tables['OS/2'],
        'cmap': struct.pack('>HHHHI', 0, 1, 3, 10, 12) + struct.pack('>HHIII', 12, 0, 16 + len(groups), 0, len(chars)) + groups,
        'glyf': glyf, 'head': bytes(head), 'hhea': tables['hhea'][:34] + struct.pack('>H', len(keep)), 'hmtx': hmtx,
        'loca': struct.pack(f'>{len(where)}I', *where), 'maxp': tables['maxp'][:4] + struct.pack('>H', len(keep)) + tables['maxp'][6:],
        'name': struct.pack('>HHH', 0, 0, 6), 'post': struct.pack('>I', 0x30000) + tables['post'][4:32],
    }
    for t in ('cvt ', 'fpgm', 'prep'):
        if t in tables:
            out[t] = tables[t]
    names, power = sorted(out), 1
    while power * 2 <= len(out):
        power *= 2
    body, dirs, at = b'', b'', 12 + 16 * len(out)
    total = lambda b: sum(struct.unpack(f'>{(len(b) + 3) // 4}I', b + b'\0' * (-len(b) % 4))) & 0xffffffff
    for t in names:
        dirs += struct.pack('>4sIII', t.encode(), total(out[t]), at + len(body), len(out[t]))
        body += out[t] + b'\0' * (-len(out[t]) % 4)
    font = struct.pack('>IHHHH', 0x10000, len(out), power * 16, power.bit_length() - 1, len(out) * 16 - power * 16) + dirs + body
    spot = font.index(bytes(head)) + 8
    return font[:spot] + struct.pack('>I', (0xB1B0AFBA - total(font)) & 0xffffffff) + font[spot + 4:]


b64 = lambda b: base64.b64encode(b).decode()
page = (here / 'page.html').read_text(encoding='utf-8')
visible = re.sub(r'<style>.*?</style>', '', page, flags=re.S)
text = ''.join(c for c in visible + visible.upper() if c.isprintable())
for mark, data in (('@OSWALD@', subset(here / 'Oswald-Bold.ttf', text)), ('@GROTESK@', subset(here / 'SpaceGrotesk-Regular.ttf', text)),
                   ('@CANH@', (here / 'canh.webp').read_bytes())):
    assert page.count(mark) == 1
    page = page.replace(mark, b64(data))
    print(mark, len(data))
(here.parent / 'phone.html').write_text(page, encoding='utf-8', newline='\n')
print('phone.html', len(page.encode()))
