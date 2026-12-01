# Security policy

## Supported versions

Only the [latest release](https://github.com/mizuiroame/kaicanvas/releases/latest)
gets security fixes. Please check that a problem still happens with it before
reporting.

## Reporting a vulnerability

Please don't open a public issue for a security problem. Report it privately
instead: on this repository's **Security** tab, choose **Report a
vulnerability**. Say which version you used, what you did and what happened,
and, if you can, attach the notebook (`.kcv`) that shows it.

KaiCanvas is a hobby project kept by one person. Reports are read and answered
as time allows; once a fix is released, the report can be made public, and
you're credited in the release notes unless you'd rather not be.

## Scope

In scope: KaiCanvas' own code and how it uses its libraries. For instance, a
notebook that can crash KaiCanvas or make it run code, or read or write files
outside its own folder, or something that loses what was already saved.

Out of scope: kaiHEN, the console's system software, and bugs that belong to a
bundled library alone (please report those upstream too; KaiCanvas updates them
when there's a fix).

## How KaiCanvas handles your data

- **No network.** KaiCanvas has no network code and opens no connection: there
  are no statistics, and it doesn't check for new versions.
- **What it writes**, in the `config` folder next to its NRO: the notebooks
  (`notebooks/nb-XXXXXXXX.kcv`, SQLite files), their backups (`.bak1` to `.bak3`),
  damaged ones that were replaced (`.bad1`...), the trash, the settings, and
  `kaicanvas.log`, which lists failures (file names, error numbers; not your
  notes). `error.txt` says why it couldn't start. Nothing is encrypted: whoever
  has the card can see your notes.
- **What it reads** besides: pictures you put in `Backgrounds` and language files in
  `lang`, in that folder.
- **Measurements** (frame and saving times, only numbers) are written only if you put a
  file named `measure.txt` in that folder; they stay there.

## Untrusted input

- **Notebooks** may come from anyone. Triggers, views and extensions are off,
  and the file's tables must be exactly KaiCanvas' own, or it isn't opened. Page
  sizes, strokes, history and pictures read from it are checked, with limits on
  their number and size. A file that fails is left as it was.
- **Pictures** for the background are read by stb_image, with limits on the file's and the
  picture's size. Only use pictures you trust: it isn't hardened.
- **Language files** can't change what a text prints: one with other placeholders isn't used.
- **Hardening.** The `.nro` is built with `-fstack-protector-strong` and `-fwrapv`. The
  host tests run under AddressSanitizer, UndefinedBehaviorSanitizer and ThreadSanitizer, with
  damaged and hostile notebooks, and power cuts and full cards simulated.

Under kaiHEN, homebrew runs with broad system access, so a bug in an app that
reads untrusted files could affect the whole console. The main remaining risks are the
libraries that parse files: SQLite and stb_image.
