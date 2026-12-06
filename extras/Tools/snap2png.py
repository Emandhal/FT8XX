"""Convertit le dump texte de FT8XX_HwTest (commande 's') en PNG : snap2png.py snap.txt snap.png"""
import sys
from PIL import Image

txt = open(sys.argv[1], encoding='ascii', errors='replace').read().replace('\r', '')
if 'SNAP_ERROR' in txt:
    sys.exit('Le chip a renvoye une erreur : ' + txt[txt.index('SNAP_ERROR'):].split('\n')[0])
lines = txt.split('\n')
b = next(i for i, l in enumerate(lines) if l.startswith('SNAP_BEGIN'))
e = next(i for i, l in enumerate(lines) if l.startswith('SNAP_END'))
w, h = map(int, lines[b].split()[1:3])
expected_sum = int(lines[e].split()[1])
data = ''.join(lines[b + 1:e]).strip()
if len(data) % 8:
    sys.exit('Dump tronque : %d caracteres' % len(data))
pix, total = [], 0
for i in range(0, len(data), 8):
    n, v = int(data[i:i + 4], 16), int(data[i + 4:i + 8], 16)
    total += n * v
    r, g, bl = (v >> 11) & 31, (v >> 5) & 63, v & 31
    pix.extend([((r << 3) | (r >> 2), (g << 2) | (g >> 4), (bl << 3) | (bl >> 2))] * n)
if len(pix) != w * h:
    sys.exit('Nombre de pixels recus %d, attendu %d' % (len(pix), w * h))
if (total & 0xFFFFFFFF) != expected_sum:
    sys.exit('Somme de controle fausse : %d / %d' % (total & 0xFFFFFFFF, expected_sum))
img = Image.new('RGB', (w, h)); img.putdata(pix); img.save(sys.argv[2])
print('OK %dx%d, somme de controle bonne, %d plages -> %s' % (w, h, len(data) // 8, sys.argv[2]))
