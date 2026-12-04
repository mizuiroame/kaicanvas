# KaiCanvas

Notes and drawing for Switch 2 homebrew under [kaiHEN](https://github.com/ouncebrew/kaihen),
a sibling of KaiPlayer, KaiRadio, KaiVideo, KaiReader and KaiCards. Notebooks
with pages, drawn with a finger, the sticks or a Joy-Con 2 as a mouse, and saved
as you draw.

![A page of notes about waves, drawn by hand on grid paper](docs/screenshots/canvas.png)

| Notebooks | Tools |
|---|---|
| ![The library, with a picture of each notebook's first page](docs/screenshots/library.png) | ![The tools panel: tool, color, width, paper and pages](docs/screenshots/tools.png) |

The notes in these pictures are made up, and drawn by a program.

> KaiCanvas is an independent project. It is not affiliated with, endorsed by
> or sponsored by Nintendo. See the [legal notice](docs/legal.md).

## What it does

- **Pen, highlighter and eraser**, eight colors and eight widths of each, and
  **colors of your own** (hue, saturation, brightness). The pen's lines are smoothed,
  and can be thinner when fast; the highlighter lets the ink under it show through.
- **Brushes** for the pen: pen, pencil (with grain), marker, soft brush and
  calligraphy nib. They are lines, not pictures: sharp at any zoom and in PDFs.
- **The eraser** takes whole strokes, or cuts them only where it goes.
- **Text** on the page with the system keyboard: several lines, any color and size;
  move it and edit it later.
- **Shapes**: lines, rectangles, ellipses and arrows.
- **Layers**: up to 16 per page, each with a name, shown or hidden, and an opacity.
  The bar above the page shows the one you draw on, with buttons for the one above or
  below, showing or hiding it, and a new one; **ZL** with the d-pad does the same.
- **Symmetry**: a vertical axis, a horizontal one or both, that you can move.
- **Lasso**: draw around strokes, texts or cells of a layer to choose them, then move
  them, make them bigger or smaller with the corner's handle, or delete them; one undo
  takes each change back. On pixel paper cells move by whole cells.
- **Pixel art**: pixel paper 8, 16, 32 or 64 cells across, or with cells of any size
  from 4 to 256 pixels (of the exported picture), where the pen and the highlighter fill
  whole cells; it's saved also as a PNG at one pixel per cell.
- **Pages of any size**: from 144 to 2048 pixels each way, typed or stepped, keeping the
  proportion if you like, or one of the formats suggested (screen 16:9 and 4:3, square,
  phone 9:16, A4, Letter, pixel art 16 x 16 to 160 x 144). Blank, ruled, grid, dotted or
  pixel paper, page by page. The guides can be hidden.
- **Saved as you draw**: each stroke when it ends, grouped within half a second, in a
  database that simulated power cuts couldn't break on the PC. If the card is full
  KaiCanvas says so, keeps what you draw and saves it when there's room.
- **Undo and redo**, 500 steps per page, kept after closing.
- **Zoom** with two fingers up to 16 times: strokes are lines, not dots, and stay sharp.
- **A library** with covers, sorting, recents and a trash. Titles in any alphabet.
- **Backups**: three per notebook, a day apart. A damaged notebook offers its last one,
  and the damaged file is kept.
- **Pages as pictures and PDFs**: **Export** on the bar (or **ZL + +**) saves the page, or every page, as a PNG
  (twice the page's size in points: 1920 x 1080 for a 16:9 page) or as a vector PDF
  whose text can be searched, in the `exports` folder, never over another file.
- **Nine languages**: English, Español, Deutsch, Français, Italiano, Português,
  日本語, 한국어 and 中文 (Settings > Display > Language); the Kai apps' + menu, Settings,
  accent colors and backgrounds; touch and buttons everywhere. Drawn at 1080p on the
  console's screen, sharper on a 4K TV.
- **Says when there's a new version**: once a day it asks GitHub (see below), and
  from `sdmc:/switch/` it can install it for you, checked against GitHub's SHA-256.

## What it doesn't do (yet)

- **No writing on a PDF**: KaiCanvas exports PDFs, but doesn't open them.
- **No palm rejection**: the screen can't tell a stylus from a finger and feels no
  pressure. KaiCanvas leaves out touches that come after a stroke began, and
  Settings can keep the bottom of the canvas for your hand; that's all.
- **No pictures on a page or infinite canvas** yet.
- **The Joy-Con mouse is new** and hardly tried: it's off until you turn it on.

## Install

1. A Switch 2 with **kaiHEN** running.
2. Copy `KaiCanvas.nro` to `sdmc:/switch/kaicanvas/`.
3. Open KaiCanvas and press **Y** (New).

> **Don't take the microSD card out while kaiHEN is running.** Copy the
> `notebooks` folder to your PC now and then: a card can fail. FAT32 stands a power
> cut better than exFAT.

Notebooks (`.kcv` files), the pictures you save and the settings are in a `config`
folder next to the NRO.

## Network

KaiCanvas sends one thing: once a day at most, a question to GitHub's API about
its latest release. Settings > About > **Look for new versions** turns it off, and
**New version** asks now. Installed from Brewstore, it only says that a new version
is out (Brewstore updates it); copied to `sdmc:/switch/`, it can download the new
`KaiCanvas.nro` when you ask, check it against GitHub's SHA-256, and put it in place
of its own (never another file). Your notebooks never leave the console. See
[SECURITY.md](SECURITY.md).

## Controls

| Screen | Buttons |
|---|---|
| Library | **A** open · **X** options · **Y** new · **−** sort · **ZL/ZR** tabs · **+** menu |
| Canvas | **Left stick** cursor · hold **ZR** or **A** to draw (with the left stick pressed in, a straight line) · **right stick** move the page · **ZL + right stick** zoom · **right stick pressed** fit · **Y/X** undo, redo · **L/R** pages · **↑/↓** width · **←/→** color (with the lasso, the d-pad moves what's chosen) · **−** tools · **B** back |

By touch: one finger draws, two move and zoom, and every button is on the screen.
**R** after the last page adds one. Holding **ZL** on the canvas: **↑/↓** the layer
above or below, **←** show or hide it, **→** a new layer, **R** a new page after this
one, **−** the Layers panel, **+** Export. The help line shows them while ZL is held.

**Joy-Con 2 as a mouse** (Settings > Drawing > Joy-Con mouse, off at first): slide a
Joy-Con on the table. **L** or **ZL** on the left one, **R** or **ZR** on the right one,
draws and clicks; its stick zooms. While it's on the table those aren't the pad's buttons.

## Building

KaiCanvas builds with Docker. The console's image is the Kai apps' devkit (libounce
with OunceVK's OpenGL ES); another can be given with `--build-arg DEVKIT_IMAGE=...`.

```powershell
docker build -t kaicanvas-devkit -f docker/Dockerfile.devkit docker
docker build -t kaicanvas-host -f docker/Dockerfile.host docker
.\build.ps1           # KaiCanvas.nro
.\build.ps1 test      # units, simulated power cuts, damaged files
.\build.ps1 preview   # the screens, to tests\preview\build\shots
```

`inputtest/` is a separate program that measures the touch panel, the Joy-Con
mouse and the card; nothing of it is in KaiCanvas.

## License

KaiCanvas is free software under the **GNU Affero General Public License 3.0 or
later** (`LICENSE`); its source is at <https://github.com/mizuiroame/kaicanvas>.
Copyright (c) 2026 Mizuiro. See [docs/legal.md](docs/legal.md) for every
component and its license.
