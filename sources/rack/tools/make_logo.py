# SPDX-License-Identifier: MPL-2.0
"""The hand-drawn logo (logo.svg, by the author of RACK) as the boot screen shows it -> logo.h. How much ink each pixel has, 0..15,
in runs: a byte is ink << 4 | length - 1. Needs ffmpeg with librsvg, and Pillow."""
import subprocess, tempfile
from pathlib import Path
from PIL import Image
R = Path(__file__).resolve().parents[1]; H = 200
with tempfile.TemporaryDirectory() as d:
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", R / "tools/logo.svg", "-frames:v", "1", "-pix_fmt", "rgba", d + "/l.png"], check=True)
    a = Image.open(d + "/l.png").getchannel("A"); a = a.crop(a.getbbox())
W = round(a.width * H / a.height); px = [(v * 15 + 127) // 255 for v in a.resize((W, H), Image.LANCZOS).tobytes()]
o = []; i = 0
while i < len(px):
    n = 1
    while n < 16 and i + n < len(px) and px[i + n] == px[i]: n += 1
    o.append(px[i] << 4 | n - 1); i += n
(R / "logo.h").write_text(f"/* SPDX-License-Identifier: MPL-2.0 */\n/* made by tools/make_logo.py from tools/logo.svg */\n#define LOGO_W {W}\n#define LOGO_H {H}\nstatic const uint8_t LOGO[{len(o)}] = {{{','.join(map(str, o))}}};\n")
print(W, H, len(o), "bytes")
