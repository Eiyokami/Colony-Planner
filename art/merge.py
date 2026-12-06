"""Append a freshly packed sprite set (its own sprites.cpa + pages) to an existing library.
usage: python3 -I merge_cpa.py BASE_DIR NEW_DIR OUT_DIR
Copies the base pages, adds the new pages after them (renamed), and writes one merged index.
Entries of the base whose id also appears in NEW are dropped (replaced)."""
import sys, os, struct, shutil
B, N, O = sys.argv[1:4]
def read(d):
    f = open(os.path.join(d, 'sprites.cpa'), 'rb'); assert f.read(4) == b'CPSA'
    ver, ppu, np_, ne = struct.unpack('<IfII', f.read(16)); assert ver == 2
    pages = []
    for _ in range(np_):
        w, h, n = struct.unpack('<HHH', f.read(6)); pages.append((w, h, f.read(n).decode()))
    ents = []
    sz = struct.calcsize('<BBBHHHHHff')
    for _ in range(ne):
        k = f.read(f.read(1)[0]).decode(); ents.append([k] + list(struct.unpack('<BBBHHHHHff', f.read(sz))))
    return ppu, pages, ents
ppuB, pB, eB = read(B); ppuN, pN, eN = read(N)
assert abs(ppuB - ppuN) < 1e-6, 'pixels per unit differ'
newids = {e[0] for e in eN}
eB = [e for e in eB if e[0] not in newids]
os.makedirs(O, exist_ok=True)
pages = []
for (w, h, nm) in pB:
    if os.path.abspath(B) != os.path.abspath(O): shutil.copy(os.path.join(B, nm), os.path.join(O, nm))
    pages.append((w, h, nm))
off = len(pages)
for i, (w, h, nm) in enumerate(pN):
    nn = f'sprites_{off + i}.dds'; shutil.copy(os.path.join(N, nm), os.path.join(O, nn)); pages.append((w, h, nn))
for e in eN: e[4] += off   # page index
ents = eB + eN
with open(os.path.join(O, 'sprites.cpa'), 'wb') as f:
    f.write(b'CPSA'); f.write(struct.pack('<IfII', 2, ppuB, len(pages), len(ents)))
    for (w, h, nm) in pages: f.write(struct.pack('<HHH', w, h, len(nm))); f.write(nm.encode())
    for e in sorted(ents, key=lambda e: (e[0], e[1], e[2], e[4])):
        k = e[0].encode(); f.write(struct.pack('<B', len(k))); f.write(k); f.write(struct.pack('<BBBHHHHHff', *e[1:]))
print(f'{len(ents)} sprites ({len(eN)} new) on {len(pages)} pages')
