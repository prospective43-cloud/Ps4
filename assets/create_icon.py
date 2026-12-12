from PIL import Image, ImageDraw, ImageFilter
import math, os

SIZE = 512
base = Image.new("RGB", (SIZE, SIZE), (7, 8, 22))
px = base.load()
for y in range(SIZE):
    for x in range(SIZE):
        nx = (x - 250) / 360
        ny = (y - 250) / 360
        glow = max(0.0, 1.0 - math.sqrt(nx*nx + ny*ny))
        violet = max(0.0, 1.0 - math.sqrt(((x-365)/280)**2 + ((y-110)/280)**2))
        px[x, y] = (
            int(7 + 24*glow + 16*violet),
            int(8 + 8*glow + 5*violet),
            int(22 + 62*glow + 28*violet)
        )

# Soft orbital glow behind the monogram.
glow = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
gd = ImageDraw.Draw(glow)
gd.ellipse((92, 86, 420, 414), outline=(156, 111, 255, 100), width=10)
gd.ellipse((122, 116, 390, 384), outline=(70, 224, 239, 65), width=3)
glow = glow.filter(ImageFilter.GaussianBlur(18))
base = Image.alpha_composite(base.convert("RGBA"), glow)

# Crisp orbital arcs and central NOVA mark.
d = ImageDraw.Draw(base)
d.arc((72, 72, 440, 440), 205, 330, fill=(70, 224, 239, 220), width=5)
d.arc((72, 72, 440, 440), 25, 150, fill=(239, 111, 195, 210), width=5)
# N monogram, deliberately geometric and readable at small size.
d.rounded_rectangle((166, 155, 222, 357), radius=15, fill=(70, 224, 239, 255))
d.polygon([(214, 155), (274, 155), (346, 357), (286, 357)], fill=(156, 111, 255, 255))
d.rounded_rectangle((290, 155, 346, 357), radius=15, fill=(239, 111, 195, 255))
# Small star points.
for cx, cy, r, color in [
    (105, 175, 5, (70,224,239,255)),
    (405, 325, 5, (239,111,195,255)),
    (365, 105, 4, (156,111,255,255)),
    (128, 370, 3, (220,225,255,255))
]:
    d.ellipse((cx-r, cy-r, cx+r, cy+r), fill=color)

os.makedirs("package-assets", exist_ok=True)
base.convert("RGB").save("package-assets/icon0.png", optimize=True)
