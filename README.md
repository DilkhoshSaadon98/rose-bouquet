# Rose bouquet, made of code

A 16-second animation generated entirely by code. Loose letters gather into a
3D rose, which opens and grows into a bouquet of nine. No images or ready-made
models: every petal is a computed surface covered in letters.

![Preview](preview.jpg)

## Build

Linux, with gcc, ffmpeg and Python 3:

```bash
pip install numpy pillow
bash build.sh              # Arabic captions
LANG_CODE=en bash build.sh     # English (or: no)
```

The result is `rose_animation.mp4`, 1080×1920 at 30 fps.

## Files

| File | What it does |
|---|---|
| `flower.c` | The renderer: petals, leaves, wrapping, bow, light, glow |
| `prep.py` | Letters, captions, gift tag and the scrolling code panel |
| `music.py` | The music, synthesised with NumPy |
| `build.sh` | Compiles, renders and encodes |

Change the texts in `TEXTS` at the top of `prep.py`.

## Fonts

Aref Ruqaa (SIL Open Font License 1.1) and DejaVu Sans Mono (DejaVu licence).
