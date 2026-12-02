# Legal notice

KaiCanvas is free software: you can redistribute it and/or modify it under the
terms of the **GNU Affero General Public License** as published by the Free
Software Foundation, version 3 or (at your option) any later version. It comes
without any warranty. See `LICENSE`. Copyright (c) 2026 Mizuiro.

## Source code

The complete source of each released `KaiCanvas.nro` is at
<https://github.com/mizuiroame/kaicanvas>, under the tag with its version number, with the
build files (`Makefile`, `docker/`). The app says so in **Settings > About**.

## Not affiliated

KaiCanvas is not made by, endorsed by, or affiliated with Nintendo, nor with the
makers of any other notes or drawing app. "Nintendo Switch" and "Joy-Con" are
Nintendo's trademarks.

## Your notebooks

What you draw is yours, and it never leaves the console. The only thing KaiCanvas
sends is one question to GitHub's API, at most once a day, about its latest version
(Settings > About can turn it off); and, only if you ask it to install that version,
the download of `KaiCanvas.nro` from GitHub. See `SECURITY.md`.

## What KaiCanvas contains, and their licenses

The license texts are in `third_party/`.

| Component | Use | License |
|---|---|---|
| perfect-freehand (Stephen Ruiz) | `source/stroke.c` ports its stroke smoothing and simulated pressure to C | MIT (`perfect-freehand-MIT.txt`) |
| SQLite 3.54.1 | The notebooks' files | Public domain (`SQLite-public-domain.txt`) |
| stb_image, stb_truetype (Sean Barrett) | The background pictures, the text | Public domain / MIT (in the files) |
| Noto Sans | The app's text | SIL OFL 1.1 (`NotoSans-OFL.txt`) |
| libnx, libounce | The console | ISC (`libnx-ISC.txt`, `libounce-ISC.txt`) |
| Mesa | GPU drawing | MIT (`Mesa-MIT.txt`, `Mesa-license.rst`) |
| zlib | Pages saved as pictures (PNG) | zlib (`zlib-LICENSE.txt`) |
| curl | The update check | curl (`curl-LICENSE.txt`) |
| Jansson | GitHub's answer about the latest version | MIT (`Jansson-MIT.txt`) |

Japanese, Chinese and Korean titles use the console's own fonts, which are not part
of KaiCanvas. Parts of the interface come from the Kai apps, by the same author.

The strokes and notebooks in `tests/` and in the pictures are made by programs.
