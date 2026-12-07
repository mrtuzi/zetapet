# -*- coding: utf-8 -*-
"""Generate src/deskpet.ico: 泽塔 robot head, multi-size (256/48/32/16).

Design mirrors the pet's skin 1: white rounded head, light-blue outline,
dark navy visor, cyan eyes, antenna with glowing tip.
Requires Pillow. Falls back silently (exit 3) when unavailable - the build
then simply skips icon injection.
"""
from pathlib import Path

try:
    from PIL import Image, ImageDraw
except ImportError:
    print("Pillow not installed, icon not generated")
    raise SystemExit(3)

S = 256
img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)

WHITE = (255, 255, 255, 255)
OUTLINE = (218, 236, 255, 255)
VISOR = (14, 26, 51, 255)
EYE = (127, 227, 255, 255)
ANT = (255, 158, 64, 255)
SHADOW = (0, 0, 0, 40)

# 落影
d.ellipse((66, 224, 190, 246), fill=SHADOW)

# 天线杆 + 顶端圆球
d.line((128, 52, 128, 16), fill=OUTLINE, width=10)
d.ellipse((116, 2, 140, 26), fill=ANT)

# 头 (圆角矩形)
d.rounded_rectangle((36, 52, 220, 208), radius=58, fill=WHITE, outline=OUTLINE, width=8)

# 面罩
d.rounded_rectangle((64, 92, 192, 168), radius=34, fill=VISOR)

# 眼睛: 两条下弯弧用两个圆角胶囊模拟
d.rounded_rectangle((84, 116, 120, 148), radius=16, fill=EYE)
d.rounded_rectangle((136, 116, 172, 148), radius=16, fill=EYE)

# 侧耳
d.rounded_rectangle((18, 108, 42, 156), radius=10, fill=OUTLINE)
d.rounded_rectangle((214, 108, 238, 156), radius=10, fill=OUTLINE)

out = Path(__file__).resolve().parent.parent / "src" / "deskpet.ico"
img.save(out, format="ICO", sizes=[(256, 256), (48, 48), (32, 32), (16, 16)])
print("wrote %s" % out)
