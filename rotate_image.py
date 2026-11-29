import os
from pathlib import Path
from PIL import Image

# Source: original uploaded image (upside‑down)
src = Path(r"C:/Users/Barış/.gemini/antigravity/brain/d8f4fd7f-3c75-4d04-a406-72047e563c13/.user_uploaded/media_1795991810302_f02058a0.png")
# Destination inside the repo – the corrected wiring diagram
dst = Path(r"e:/Projects/NULLGARDEN/wiring_diagram.png")

if not src.is_file():
    raise FileNotFoundError(f"Source image not found: {src}")

# Open, rotate 180° (same as flip vertically + horizontally), save as PNG
with Image.open(src) as img:
    rotated = img.rotate(180, expand=True)
    rotated.save(dst)
    print(f"Saved corrected image to {dst}")
