"""Cielo de Ciudadela Cénit (equirectangular 1024x512, origen arriba): atardecer frío con un planeta anillado y torres lejanas."""
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
W, H = 1024, 512
rng = np.random.default_rng(11)
y = np.linspace(0, 1, H)[:, None]
stops = [(0.0, (8, 10, 26)), (0.3, (26, 30, 64)), (0.42, (92, 70, 110)), (0.485, (236, 150, 110)), (0.5, (60, 50, 70)), (1.0, (14, 14, 20))]
img = np.zeros((H, W, 3), np.float32)
for c in range(3):
    xs = [s[0] for s in stops]; vs = [s[1][c] for s in stops]
    img[:, :, c] = np.interp(y, xs, vs)
im = Image.fromarray(img.astype(np.uint8))
d = ImageDraw.Draw(im, "RGBA")
for _ in range(500):
    x, yy = rng.uniform(0, W), rng.uniform(0, H * 0.36)
    a = int(rng.uniform(60, 230)); d.point((x, yy), fill=(255, 245, 235, a))
# planeta anillado
px, py, pr = W * 0.32, H * 0.2, 46
d.ellipse((px - pr, py - pr, px + pr, py + pr), fill=(150, 120, 170, 255))
d.ellipse((px - pr + 10, py - pr - 4, px + pr + 6, py + pr - 8), fill=(110, 88, 140, 255))
d.ellipse((px - pr * 2.1, py - 9, px + pr * 2.1, py + 9), outline=(220, 200, 230, 200), width=3)
# nubes
cl = Image.new("RGBA", (W, H), (0, 0, 0, 0)); dc = ImageDraw.Draw(cl)
for _ in range(40):
    x, yy = rng.uniform(0, W), rng.uniform(H * 0.3, H * 0.47); rw, rh = rng.uniform(60, 170), rng.uniform(8, 18)
    dc.ellipse((x - rw, yy - rh, x + rw, yy + rh), fill=(180, 120, 140, 50))
im.paste(cl.filter(ImageFilter.GaussianBlur(6)), (0, 0), cl.filter(ImageFilter.GaussianBlur(6)))
d = ImageDraw.Draw(im, "RGBA")
# torres lejanas en el horizonte (y = H/2)
x = 0
while x < W:
    w = int(rng.uniform(8, 26)); h = int(rng.uniform(10, 60))
    d.rectangle((x, H * 0.5 - h, x + w, H * 0.5 + 4), fill=(22, 22, 36, 255))
    if h > 40: d.rectangle((x + w * 0.35, H * 0.5 - h - 6, x + w * 0.65, H * 0.5 - h), fill=(120, 220, 255, 230))
    x += w + int(rng.uniform(4, 40))
d.rectangle((0, H * 0.5, W, H * 0.56), fill=(18, 18, 28, 255))
im = im.transpose(Image.FLIP_TOP_BOTTOM)  # el cielo de los mapas va con el origen abajo (como el canvas de la web)
im.save("data/native/maps/zenith_sky.png")
