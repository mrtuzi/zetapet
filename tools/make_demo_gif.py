# -*- coding: utf-8 -*-
"""把 --frameshot / --menushot 吐出的 32bpp BMP 采样帧拼成 README 用的演示素材。

输入（都来自 deskpet.exe 自带的取证模式，不需要录屏、不碰运行时）：
    frame-1..8   待机呼吸 + 眨眼
    wave-1..8    点击后的招手
    micro-1..8   空闲小动作
    yawn-1..8    打哈欠
    pet-skin1..4 四套皮肤
输出：
    docs/images/demo-pet.gif   动作循环（2x，浅色卡片底，README 首图）
    docs/images/skins.png      四套皮肤并排

BMP 是 GDI+ 的预乘 alpha（PARGB）。缩放/合成全程留在预乘空间做：
rgb_premul + bg*(1-a) 就是标准的 over，用 ImageChops 三条 C 级算子拼出来，
既没有黑边、也不用逐像素 python 循环。这也正是 PIL 直接读这种 BMP 会翻车的地方。
"""
import os
import struct
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

CARD_TOP = (253, 253, 251)
CARD_BOT = (242, 238, 230)
SHADOW = (120, 110, 95)

# 每段的采样时刻（与 main.c run_frameshot 的 times[] 一致），最后一个数是末帧停留
SEQ = [
    ("frame", [0.00, 0.22, 0.44, 0.66, 0.88, 1.10, 1.32, 1.54], 400),
    ("wave", [0.18, 0.42, 0.66, 0.90, 1.14, 1.38, 1.50, 1.58], 300),
    ("micro", [0.06, 0.20, 0.36, 0.52, 0.68, 0.84, 1.00, 1.36], 260),
    ("yawn", [0.10, 0.22, 0.34, 0.52, 0.72, 0.92, 1.16, 1.46], 480),
]


def read_bmp32(path):
    """读 32bpp BI_RGB BMP，返回预乘 alpha 的 RGBA 图（值未反预乘）。"""
    with open(path, "rb") as f:
        raw = f.read()
    off = struct.unpack_from("<I", raw, 10)[0]
    w, h = struct.unpack_from("<ii", raw, 18)
    bpp = struct.unpack_from("<H", raw, 28)[0]
    if bpp != 32:
        raise SystemExit("%s: 只支持 32bpp, 实际 %d" % (path, bpp))
    n = abs(h)
    body = raw[off:off + w * 4 * n]
    im = Image.frombytes("RGBA", (w, n), body)
    if h > 0:                      # 正高度 = 底朝上
        im = im.transpose(Image.FLIP_TOP_BOTTOM)
    return im


def over(bg, src, box):
    """预乘 alpha 的 over 合成，返回新的 RGB 图（bg 不被修改）。"""
    out = bg.copy()
    region = out.crop(box).convert("RGB")
    a = src.getchannel("A")
    inv = Image.merge("RGB", (a.point(lambda v: 255 - v),) * 3)
    dst = ImageChops.multiply(region, inv)
    rgb = ImageChops.add(src.convert("RGB"), dst)
    out.paste(rgb, (box[0], box[1]))
    return out


def card(w, h, top=CARD_TOP, bot=CARD_BOT):
    """竖直渐变底：只画 1 像素宽的柱再拉伸，640 行也不用逐个像素。"""
    strip = Image.new("RGB", (1, h))
    for y in range(h):
        t = y / float(max(1, h - 1))
        strip.putpixel((0, y), tuple(int(top[i] * (1 - t) + bot[i] * t + 0.5) for i in range(3)))
    return strip.resize((w, h), Image.BILINEAR)


def floor_shadow(img, cx, cy, rx, ry, alpha=52):
    pad = int(ry * 3) + 2
    sh = Image.new("L", (int(rx * 2) + pad * 2, int(ry * 2) + pad * 2), 0)
    d = ImageDraw.Draw(sh)
    d.ellipse((pad, pad, pad + rx * 2, pad + ry * 2), fill=alpha)
    sh = sh.filter(ImageFilter.GaussianBlur(ry * 0.55))
    img.paste(Image.new("RGB", sh.size, SHADOW), (int(cx - rx) - pad, int(cy - ry) - pad), sh)
    return img


def build_gif(root, scale):
    first = read_bmp32(os.path.join(root, "frame-1.bmp"))
    pw, ph = first.size[0] * scale, first.size[1] * scale
    pad_x, pad_top, pad_bot = int(pw * 0.10), int(ph * 0.05), int(ph * 0.06)
    cw, ch = pw + pad_x * 2, ph + pad_top + pad_bot
    box = (pad_x, pad_top, pad_x + pw, pad_top + ph)

    base = card(cw, ch)   # 角色自带脚下一圈暖色椭圆阴影，不再另加一层灰的

    frames, delays = [], []
    for tag, times, hold in SEQ:
        for i in range(len(times)):
            p = os.path.join(root, "%s-%d.bmp" % (tag, i + 1))
            if not os.path.exists(p):
                raise SystemExit("缺帧: %s（先跑 deskpet.exe --frameshot）" % p)
            src = read_bmp32(p).resize((pw, ph), Image.LANCZOS)
            frames.append(over(base, src, box))
            if i + 1 < len(times):
                delays.append(int(round((times[i + 1] - times[i]) * 100.0)) * 10)
            else:
                delays.append(hold)

    # 统一调色板：拿几张帧拼一张定死的 255 色，避免逐帧自适应导致颜色跳
    montage = frames[0].copy()
    for f in frames[1::6]:
        montage.paste(f, (0, 0))
    pal = montage.quantize(colors=255, method=Image.MEDIANCUT, dither=Image.NONE)

    out_dir = os.path.join(root, "docs", "images")
    os.makedirs(out_dir, exist_ok=True)
    gif = os.path.join(out_dir, "demo-pet.gif")
    pf = [f.quantize(palette=pal, dither=Image.NONE) for f in frames]
    pf[0].save(gif, save_all=True, append_images=pf[1:], duration=delays,
               loop=0, optimize=True, disposal=1)
    return gif, (cw, ch), len(frames), sum(delays)


def build_skins(root, scale):
    names = ["白瓷", "夜幕", "奶油", "薄荷"]
    first = read_bmp32(os.path.join(root, "pet-skin1.bmp"))
    pw, ph = first.size[0] * scale, first.size[1] * scale
    gap, label_h, pad = int(pw * 0.10), 46, int(pw * 0.06)
    cw = len(names) * pw + (len(names) - 1) * gap + pad * 2
    ch = ph + label_h + pad * 2

    img = card(cw, ch)   # 整张一次铺底，别按格子铺，否则格子边界会有接缝

    for i in range(len(names)):
        src = read_bmp32(os.path.join(root, "pet-skin%d.bmp" % (i + 1))).resize((pw, ph), Image.LANCZOS)
        x0 = pad + i * (pw + gap)
        img = over(img, src, (x0, pad, x0 + pw, pad + ph))

    font = None
    for fp in (r"C:\Windows\Fonts\msyhbd.ttc", r"C:\Windows\Fonts\msyh.ttc"):
        if os.path.exists(fp):
            font = ImageFont.truetype(fp, 30)
            break
    d = ImageDraw.Draw(img)
    for i, name in enumerate(names):
        cx = pad + i * (pw + gap) + pw // 2
        if font:
            tb = d.textbbox((0, 0), name, font=font)
            d.text((cx - (tb[2] - tb[0]) // 2, pad + ph + 12), name, font=font, fill=(70, 82, 100))
        else:
            d.text((cx - 6, pad + ph + 12), str(i + 1), fill=(70, 82, 100))
    d.rectangle((0, 0, cw - 1, ch - 1), outline=(228, 222, 210))

    out_dir = os.path.join(root, "docs", "images")
    os.makedirs(out_dir, exist_ok=True)
    png = os.path.join(out_dir, "skins.png")
    img.save(png, optimize=True)
    return png, img.size


def _label_font(size):
    for fp in (r"C:\Windows\Fonts\msyhbd.ttc", r"C:\Windows\Fonts\msyh.ttc"):
        if os.path.exists(fp):
            try:
                return ImageFont.truetype(fp, size)
            except OSError:
                pass
    return None


def build_features(root):
    """把菜单 / 提醒面板 / 快捷面板三张取证截图并排拼成一张功能总览图。"""
    items = [("menu-right.bmp", "右键菜单"),
             ("reminder.bmp", "定时提醒"),
             ("quick-panel.bmp", "快捷管理")]
    imgs = [read_bmp32(os.path.join(root, f)) for f, _ in items]
    gap, pad, label_h = 40, 32, 44
    cw = sum(i.size[0] for i in imgs) + gap * (len(imgs) - 1) + pad * 2
    ch = max(i.size[1] for i in imgs) + label_h + pad * 2

    canvas = card(cw, ch)
    font = _label_font(23)
    d = ImageDraw.Draw(canvas)
    x = pad
    for im, (_, label) in zip(imgs, items):
        y = pad + (max(i.size[1] for i in imgs) - im.size[1])   # 底对齐，视觉更稳
        canvas = over(canvas, im, (x, y, x + im.size[0], y + im.size[1]))
        d = ImageDraw.Draw(canvas)
        if font:
            tb = d.textbbox((0, 0), label, font=font)
            d.text((x + (im.size[0] - (tb[2] - tb[0])) // 2,
                    pad + max(i.size[1] for i in imgs) + 12),
                   label, font=font, fill=(80, 92, 110))
        x += im.size[0] + gap

    d = ImageDraw.Draw(canvas)
    d.rectangle((0, 0, cw - 1, ch - 1), outline=(228, 222, 210))
    out_dir = os.path.join(root, "docs", "images")
    os.makedirs(out_dir, exist_ok=True)
    png = os.path.join(out_dir, "features.png")
    canvas.save(png, optimize=True)
    return png, canvas.size


def main():
    root, scale = ".", 2
    args = sys.argv[1:]
    for i, a in enumerate(args):
        if a == "--scale" and i + 1 < len(args):
            scale = int(args[i + 1])
        elif a == "--root" and i + 1 < len(args):
            root = args[i + 1]
    gif, size, n, ms = build_gif(root, scale)
    print("gif  %s  %dx%d  %d frames  %.1fs  %.0f KB" %
          (gif, size[0], size[1], n, ms / 1000.0, os.path.getsize(gif) / 1024.0))
    png, size = build_skins(root, scale)
    print("png  %s  %dx%d  %.0f KB" % (png, size[0], size[1], os.path.getsize(png) / 1024.0))
    png, size = build_features(root)
    print("png  %s  %dx%d  %.0f KB" % (png, size[0], size[1], os.path.getsize(png) / 1024.0))


if __name__ == "__main__":
    main()
