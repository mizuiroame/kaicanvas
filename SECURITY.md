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

- **Network: one question, at most once a day.** Unless you turn it off in
  Settings > About, KaiCanvas asks GitHub's API (`api.github.com`) for its latest
  release, once a day at most, when it starts or when you ask in Settings >
  About. The request carries only what any web request does (the address, and
  KaiCanvas' name and version as its user agent). Your notebooks, pictures and
  settings never leave the console, and there are no statistics. The network is
  started only for that request.
- **Updates** install only when you ask (Settings > About > New version), from
  this repository's releases, over `KaiCanvas.nro` in `sdmc:/switch/` (never
  another file), after checking the size and the SHA-256 GitHub gives; then
  GitHub's download hosts are reached too. Installed from Brewstore
  (`sdmc:/brewstore/apps/kaicanvas/`), KaiCanvas only says a new version is out:
  Brewstore updates it. The releases aren't signed.
- **What it writes**, in the `config` folder next to its NRO: the notebooks
  (`notebooks/nb-XXXXXXXX.kcv`, SQLite files), their backups (`.bak1` to `.bak3`),
  damaged ones that were replaced (`.bad1`...), the trash, the pages you save as
  pictures (`exports/`, PNG, never over an existing file), the settings, and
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
- **GitHub's answer** is read by Jansson, at most 512 KB of it. The download address must be
  exactly this repository's release file for that tag, and a release that isn't `x.y.z`, a
  pre-release, or a file over 96 MB is ignored.
- **Hardening.** The `.nro` is built with `-fstack-protector-strong` and `-fwrapv`. The
  host tests run under AddressSanitizer, UndefinedBehaviorSanitizer and ThreadSanitizer, with
  damaged and hostile notebooks, and power cuts and full cards simulated.

Under kaiHEN, homebrew runs with broad system access, so a bug in an app that
reads untrusted files could affect the whole console. The main remaining risks are the
libraries that parse files: SQLite and stb_image; and curl with the console's TLS for the
update check.
