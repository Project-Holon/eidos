"""host/ps4/art.py -- the PS4's icon (icon0.png) and start picture (pic1.png), from the project's own art (Pillow)."""
import os
from PIL import Image, ImageChops, ImageDraw, ImageFilter
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
OUT = os.path.join(R, 'host/ps4/sce_sys')

# the icon: the console's are square, so the background goes on where the frame and its round corners were
src = Image.open(os.path.join(R, 'assets/icon.png')).convert('RGBA')
n = src.width
px = src.load()
bg = Image.new('RGB', (n, n))
d = ImageDraw.Draw(bg)
top, bot = px[n // 2, 30][:3], px[n // 2, n - 30][:3]
for y in range(n):
    d.line((0, y, n, y), fill=tuple(round(a + (b - a) * y / n) for a, b in zip(top, bot)))
inner = Image.new('L', (n, n), 0)
ImageDraw.Draw(inner).rounded_rectangle((20, 20, n - 21, n - 21), 110, fill=255)
# the dragon: what is not the background's colour in it, black outline included
diff = ImageChops.difference(src.convert('RGB'), bg).convert('L').point(lambda v: 255 if v > 6 else 0)
dragon = ImageChops.multiply(diff, inner).filter(ImageFilter.MedianFilter(5))
# holes of the background's colour inside the outline: taken as the dragon's
flood = dragon.copy()
ImageDraw.floodfill(flood, (0, 0), 128)
dragon = flood.point(lambda v: 0 if v == 128 else 255)
icon = bg.copy()
icon.paste(src.convert('RGB'), (0, 0), dragon)
icon.resize((512, 512), Image.LANCZOS).save(os.path.join(OUT, 'icon0.png'))

# the start picture
W, H = 1920, 1080
pic = bg.resize((1, n)).resize((W, H), Image.BICUBIC)
glow = Image.new('L', (W, H), 0)
ImageDraw.Draw(glow).ellipse((180, 190, 900, 890), fill=70)
pic.paste((70, 110, 135), (0, 0), glow.filter(ImageFilter.GaussianBlur(150)))
box = dragon.getbbox()
w, h = box[2] - box[0], box[3] - box[1]
size = (820, round(820 * h / w))
at = (130, (H - size[1]) // 2)
pic.paste(src.convert('RGB').crop(box).resize(size, Image.LANCZOS), at, dragon.crop(box).resize(size, Image.LANCZOS))
word = Image.open(os.path.join(R, 'docs/banner.png')).convert('RGB').crop((700, 100, 1260, 330))
k = 1.4
word = word.resize((round(560 * k), round(230 * k)), Image.LANCZOS)
lum = Image.merge('RGB', word.split()).split()
m = ImageChops.lighter(ImageChops.lighter(lum[0], lum[1]), lum[2]).point(lambda v: max(0, min(255, (v - 44) * 255 // 170)))
pic.paste(word, (1030, (H - word.height) // 2), m)
pic.save(os.path.join(OUT, 'pic1.png'))
