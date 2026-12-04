# KaiCanvas menus (1.1)

The owner said the menus were very bad. Saving and changing layers were too hidden, and the
menus were jumbled. The 1.1 menus are ordered by how often things are used:

- What's used all the time is on the canvas's bar, one tap away, and has a **ZL** chord.
  This covers exporting, the layers, a new page, undo and redo.
- The **+** menu keeps everything, in four groups.
- The **−** panel is only for the tool in hand.

Every control works by touch and by buttons. The right stick acts as the d-pad in panels and menus.

## Before (1.0)

```
Canvas bar:  ≡  < Back  Title ............  Saved  ‹ 2/5 ›  − 100% +  clock
Toolbar:     7 tools · undo · redo · 8 colors · width −/+ · guides · ··· (tools panel)

+ menu (canvas)
├─ Undo
├─ Redo
├─ Hide the guides
├─ Symmetry
├─ Layers
├─ Page ›
│  ├─ Add a page after this one
│  ├─ This page's paper
│  ├─ Save it as a picture
│  ├─ Save it as a PDF
│  ├─ Clear this page
│  └─ Delete this page
├─ Notebook ›
│  ├─ Rename
│  ├─ Save the notebook as a PDF
│  └─ Save every page as a picture
├─ Back to the library
├─ Settings
└─ Exit

− "Tools and page" panel
   Tool · Brush · Shape · Color · Hue/Sat/Bright · Original · Width · Erases ·
   (lasso / text actions) · Symmetry · Layers · This page's paper · Fit the page

Settings > Library
   New page size (Screen 16:9 / A4 / Letter) · New paper · Folder · Pictures · Backups ·
   Guides in pictures and PDFs

New notebook:  Title · Create   (size and paper only in Settings)
```

## After (1.1)

```
Canvas bar:  ≡  < Back  Title ...  [Export]  [▤ Layer name 2/3][▲][▼][eye][+layer]  Saved
             [‹ 2/5 ›][+page]  − 100% +  clock
Toolbar:     unchanged (7 tools · undo · redo · 8 colors · width −/+ · guides · ···)

+ menu (canvas)
├─ Export ›
│  ├─ This page as a picture (PNG)
│  ├─ This page as a PDF
│  ├─ Every page as a picture (PNG)
│  └─ The whole notebook as a PDF
├─ Layers                       (the Layers panel; Back returns here)
├─ Page ›
│  ├─ Add a page after this one
│  ├─ This page's paper ›       (Paper · Cell size · Cells · Page size; Back returns here)
│  ├─ Clear this page
│  └─ Delete this page          (when there is more than one)
├─ View ›
│  ├─ Hide / Show the guides
│  ├─ Symmetry ›
│  └─ Fit the page to the screen
├─ Rename the notebook
├─ ─────────
├─ Back to the library
├─ Settings
└─ Exit KaiCanvas

+ menu (library): New notebook · Notebook › (Rename, Duplicate, Trash / Put back,
                  Delete for good) · Settings · Exit          (unchanged)

− panel, titled with the tool's name: only that tool's rows
   (Tool · Brush · Shape · Color · Hue/Sat/Bright · Original · Width · Erases ·
    lasso / text actions · Symmetry ›)

New notebook
   Title · Format · Page width · Page height · Keep proportion · Paper · Cell size* · Cells* · Create
   (* only on paper with cells; the panel remembers the last size and paper)

Settings > Library:  Folder · Pictures · Backups · Guides in pictures and PDFs
```

The **ZL** chords on the canvas work while ZL is held. The help line shows them then.

| Chord | Does |
|---|---|
| ZL + ↑ / ↓ | the layer above / below |
| ZL + ← | show or hide the layer |
| ZL + → | a new layer above this one |
| ZL + R | a new page after this one |
| ZL + − | the Layers panel |
| ZL + + | the Export group |

The help line otherwise ends `[-] Tool  [ZL] More  [+] Menu`. **B** still goes back to the library.

## Presses, before and after

| Action | 1.0 buttons | 1.0 touch | 1.1 buttons | 1.1 touch |
|---|---|---|---|---|
| Page as a picture | + , 5 downs, A, 2 downs, A (≈10) | 3 taps | ZL + +, A (2) | Export, row (2) |
| Notebook as a PDF | + , 6 downs, A, 1 down, A (≈10) | 3 taps | ZL + +, 3 downs, A (5) | Export, row (2) |
| Layer above / below | −, ≈8 downs, A, ← / → (≈11) | 3 taps | ZL + ↑ / ↓ (1) | ▲ / ▼ (1) |
| Show / hide the layer | −, ≈8 downs, A, 1 down, ← (≈12) | 4 taps | ZL + ← (1) | eye (1) |
| New layer | −, ≈8 downs, A, A (≈11) | 3 taps | ZL + → (1) | + layer (1) |
| New page after this one | + , 5 downs, A, A (8); R only at the last | 3 taps | ZL + R (1) | + page (1) |
| Undo / redo | Y / X (1) | 1 tap | Y / X (1) | 1 tap |
| Page's paper | −, ≈9 downs, ← / → | 2 taps | + , 2 downs, A, 1 down, A, ← / → | 3 taps |

Saving needs no press: every stroke is saved when it ends, and the bar says **Saved**.
"Save" in the owner's sense is Export, which is now the accent-colored button on the bar.

## Page sizes and cells: limits and memory

- A page is from **144 to 2048 pixels** each way in its exported picture, which has 2 px per
  point. That is 72 to 1024 pt. KaiCanvas 1.0 already accepts 72 to 2000 pt, so notebooks
  with custom sizes keep the same file format.
- 2048 is the export's own limit (`EXPORT_SIDE_MAX`). Exporting needs about 8 bytes per
  pixel while the PNG is written:
  - about **32 MB** at 2048 × 2048;
  - about **16.6 MB** at 1920 × 1080, the 1.0 default;
  - about **2.5 MB** at 512 × 512.
- The canvas itself draws in fixed-size tiles, so a bigger page costs no more screen memory.
- Width and height step by 10 px, or by one cell on paper with cells. A types the number with
  the system keyboard. **Keep proportion** holds the ratio the sides had when it was turned on.
  When one side would pass a limit, both stop there.
- Cells can be any whole size from **4 to 256 px**. 8, 12, 16 and 24 are kept as the old
  values, so 1.0 notebooks open as before. Other sizes are saved in store format 6 (the
  format pixel paper with cells already used). KaiCanvas 1.0 refuses those notebooks
  instead of misreading them.
- Settings written by 1.0 (`new_size`, `new_paper`) are read into the new width, height and paper.
