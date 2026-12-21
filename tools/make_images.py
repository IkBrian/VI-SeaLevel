# Draws the README art: python tools/make_images.py <repo folder>
# From docs/screenshots/*-src.png (in-game shots) and docs/menu.png: docs/banner.png (1280x720),
# docs/flood-night.png and docs/flood-fog.png (1280x720, the HUD cropped off), docs/gallery-menu.png (1280x720)
# and docs/icon.png (256x256). Needs Pillow and Windows fonts.
import sys

from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageFont

root = sys.argv[1]
docs = root + '/docs/'
PURPLE, MAGENTA, ORANGE = (0x8a, 0x24, 0x8f), (0xc9, 0x34, 0x9b), (0xf7, 0x8f, 0x5a)
BOLD, REG = 'C:/Windows/Fonts/segoeuib.ttf', 'C:/Windows/Fonts/segoeui.ttf'
S = 3  # supersampling for smooth text


def font(path, size):
    return ImageFont.truetype(path, size * S)


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))


def cover(img, w, h, box=None):
    """Crops (to box first, if given) and scales img to fill w x h."""
    if box:
        img = img.crop(box)
    scale = max(w / img.width, h / img.height)
    img = img.resize((round(img.width * scale), round(img.height * scale)), Image.LANCZOS)
    x, y = (img.width - w) // 2, (img.height - h) // 2
    return img.crop((x, y, x + w, y + h))


def text(canvas, xy, s, f, fill=(255, 255, 255), anchor='la'):
    big = Image.new('RGBA', (canvas.size[0] * S, canvas.size[1] * S), (0, 0, 0, 0))
    ImageDraw.Draw(big).text((xy[0] * S, xy[1] * S), s, font=f, fill=fill, anchor=anchor)
    canvas.alpha_composite(big.resize(canvas.size, Image.LANCZOS))


def shadow(canvas, box, radius, blur, alpha=140):
    layer = Image.new('RGBA', canvas.size, (0, 0, 0, 0))
    x0, y0, x1, y1 = box
    ImageDraw.Draw(layer).rounded_rectangle([x0, y0 + blur // 3, x1, y1 + blur // 3], radius, fill=(0, 0, 0, alpha))
    canvas.alpha_composite(layer.filter(ImageFilter.GaussianBlur(blur)))


def rounded(img, radius):
    mask = Image.new('L', img.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, img.width - 1, img.height - 1], radius, fill=255)
    out = img.convert('RGBA')
    out.putalpha(mask)
    return out


night = Image.open(docs + 'screenshots/night-src.png').convert('RGB')
fog = Image.open(docs + 'screenshots/fog-src.png').convert('RGB')
fog_box = (300, 150, 1536, 845)  # leaves out the minimap in the corner

cover(night, 1280, 720).save(docs + 'flood-night.png')
cover(fog, 1280, 720, fog_box).save(docs + 'flood-fog.png')

# banner: the flooded street, brightened, under the sunset gradient that fades out to the right
c = ImageEnhance.Brightness(cover(night, 1280, 720)).enhance(1.6).convert('RGBA')
tint = Image.new('RGBA', c.size)
d = ImageDraw.Draw(tint)
for x in range(c.width):
    t = x / (c.width - 1)
    colour = lerp(PURPLE, MAGENTA, t * 2) if t < 0.5 else lerp(MAGENTA, ORANGE, t * 2 - 1)
    d.line([(x, 0), (x, c.height)], fill=colour + (int(235 * max(0.0, 1 - t * 1.35) + 40),))
c.alpha_composite(tint)
text(c, (80, 170), 'VI-SeaLevel', font(BOLD, 96))
text(c, (86, 312), 'Flood Leonida, or drain the sea', font(REG, 36))
for i, line in enumerate(['From -40 m to +120 m', 'Streets flood around you as you go', 'Let it creep up like a real flood',
                          'Press F8 for the menu']):
    y = 385 + i * 54
    ImageDraw.Draw(c).ellipse([92, y + 17, 106, y + 31], fill=(0xff, 0xd8, 0x6b))
    text(c, (122, y), line, font(REG, 30))
menu = Image.open(docs + 'menu.png').convert('RGB')
w = 380
menu = rounded(menu.resize((w, round(menu.height * w / menu.width)), Image.LANCZOS), 14)
x, y = 1280 - w - 70, (720 - menu.height) // 2
shadow(c, (x, y, x + w, y + menu.height), 14, 30)
c.alpha_composite(menu, (x, y))
c.convert('RGB').save(docs + 'banner.png')

def gradient(w, h):
    img = Image.new('RGBA', (w, h))
    d = ImageDraw.Draw(img)
    for x in range(w):
        t = x / (w - 1) * 2
        d.line([(x, 0), (x, h)], fill=lerp(PURPLE, MAGENTA, t) if t < 1 else lerp(MAGENTA, ORANGE, t - 1))
    return img


# gallery: both menu pages on the gradient
g = gradient(1280, 720)
text(g, (640, 48), 'Press F8 for the menu', font(BOLD, 52), anchor='ma')
text(g, (640, 122), 'Pick a height or a preset, and how fast the water moves', font(REG, 26), anchor='ma')
for i, name in enumerate(['menu.png', 'menu-settings.png']):
    m = Image.open(docs + name).convert('RGB')
    h = 520
    m = rounded(m.resize((round(m.width * h / m.height), h), Image.LANCZOS), 14)
    x = 640 - m.width - 30 if i == 0 else 670
    shadow(g, (x, 178, x + m.width, 178 + h), 14, 26)
    g.alpha_composite(m, (x, 178))
g.convert('RGB').save(docs + 'gallery-menu.png')

# icon: the gradient tile with three waves, the top one rising
import math
n, k = 256, 4
big = Image.new('RGBA', (n * k, n * k), (0, 0, 0, 0))
mask = Image.new('L', big.size, 0)
ImageDraw.Draw(mask).rounded_rectangle([0, 0, n * k - 1, n * k - 1], 46 * k, fill=255)
big.paste(gradient(n * k, n * k), (0, 0), mask)
for row, y in enumerate([90, 136, 182]):
    # a smooth stroke: dense round dabs along the curve, on its own layer, then faded for the lower waves
    layer = Image.new('L', big.size, 0)
    d = ImageDraw.Draw(layer)
    r = 8.5 * k
    for i in range(0, 1601):
        x = 50 + i / 1600 * 156
        yy = y + 12 * math.sin((x - 50) / 156 * 3 * math.pi)
        d.ellipse([x * k - r, yy * k - r, x * k + r, yy * k + r], fill=255)
    white = Image.new('RGBA', big.size, (255, 255, 255, 255))
    big.paste(white, (0, 0), layer.point(lambda v: v * (255 - row * 60) // 255))
big.resize((n, n), Image.LANCZOS).save(docs + 'icon.png')
print('done')
