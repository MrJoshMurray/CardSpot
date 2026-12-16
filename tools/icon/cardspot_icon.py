# CardSpot icon: 64x64 pixel art in the style of the other Cardputer apps (an MMDVM hat with an OLED and an antenna).
from PIL import Image, ImageDraw
import sys
W = 64
im = Image.new('RGB', (W, W), '#dbe5e4')
d = ImageDraw.Draw(im)
def r(x, y, w, h, c): d.rectangle([x, y, x + w - 1, y + h - 1], fill=c)
def px(x, y, c): d.point((x, y), fill=c)

FONT = {  # 3x5 glyphs
 'C': ['111','100','100','100','111'], 'A': ['010','101','111','101','101'], 'R': ['110','101','110','101','101'],
 'D': ['110','101','101','101','110'], 'S': ['111','100','111','001','111'], 'P': ['110','101','110','100','100'],
 'O': ['111','101','101','101','111'], 'T': ['111','010','010','010','010'], 'M': ['101','111','111','101','101'],
}
def text(x, y, s, c):
    for ch in s:
        if ch != ' ':
            for j, row in enumerate(FONT[ch]):
                for i, b in enumerate(row):
                    if b == '1': px(x + i, y + j, c)
        x += 4

# frame bands and shadow, as on the other icons
r(0, 0, 64, 3, '#b9ccca'); r(0, 61, 64, 3, '#b9ccca')
r(6, 50, 52, 3, '#a5b8b6'); r(10, 53, 44, 2, '#a5b8b6')

# antenna on an SMA socket, top right
ax = 49
r(ax, 8, 3, 9, '#343b3c'); r(ax + 1, 9, 1, 7, '#6b7b79')   # whip with a highlight
r(ax - 1, 7, 5, 2, '#171d1e')                                # tip
r(ax - 2, 17, 7, 2, '#343b3c')                               # collar
r(ax - 1, 19, 5, 3, '#d8ad5a'); r(ax - 1, 19, 1, 3, '#f5cb4e')   # gold SMA

# PCB: blue board with a dark outline and rounded corners
x0, y0, x1, y1 = 5, 22, 58, 47
r(x0, y0, x1 - x0 + 1, y1 - y0 + 1, '#0f1f3d')
r(x0 + 1, y0 + 1, x1 - x0 - 1, y1 - y0 - 1, '#24467a')
r(x0 + 1, y0 + 1, x1 - x0 - 1, 1, '#3d64a0')                   # top edge light
r(x0 + 1, y1 - 1, x1 - x0 - 1, 1, '#1b3660')                   # bottom edge shade
for (cx, cy) in [(x0, y0), (x1, y0), (x0, y1), (x1, y1)]: px(cx, cy, '#dbe5e4')
for (hx, hy) in [(x0 + 2, y0 + 2), (x1 - 2, y0 + 2), (x0 + 2, y1 - 2), (x1 - 2, y1 - 2)]:
    px(hx, hy, '#c9d6d4')                                      # mounting holes

# name along the top of the board
text(9, 25, 'CARDSPOT', '#f2f5f2')

# OLED with a bezel, showing DMR and signal bars
r(8, 32, 29, 13, '#7f8e8d'); r(9, 33, 27, 11, '#08131a')
text(12, 36, 'DMR', '#63e2b7')
for i, h in enumerate([2, 4, 6]):
    r(27 + i * 2, 41 - h, 1, h, '#63e2b7')

# status LEDs: modem, network, TX
for i, (on, glow) in enumerate([('#78cc83', '#b7ecc0'), ('#5aa7f0', '#b3d8fa'), ('#e05050', '#f2a8a8')]):
    lx = 41 + i * 5
    r(lx, 34, 3, 3, on); px(lx, 34, glow)

# chip and the pin header
r(41, 39, 7, 6, '#171d1e'); r(41, 39, 7, 1, '#343b3c')
for i in range(4):
    px(50 + i * 2, 41, '#d8ad5a'); px(50 + i * 2, 43, '#d8ad5a')

out = sys.argv[1]
big = im.resize((256, 256), Image.NEAREST)
big.save(out + '.png')
big.resize((100, 100), Image.LANCZOS).save(out + '_100.png')
big.resize((80, 80), Image.LANCZOS).save(out + '_80.png')

