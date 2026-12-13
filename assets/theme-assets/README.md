# theme-assets/ — the pictures a `.ppp` can only name

**14 files, 253 KiB, Serif's own artwork.** They are in this repository by a
deliberate, written exception to "no Serif content ships" — see **Why these are
committed** below, `docs/THIRD-PARTY.md` §2.2 and `docs/CLEAN-ROOM.md`.

## What the problem is

A Serif publication stores a picture one of two ways. One of Jan's own is
**embedded**: the bytes are a part of the ZIP and the document is
self-contained. One of Serif's own — a theme background, a social-media icon, a
placeholder — is **linked**: the document records `Embedded="0"` and an absolute
Windows path into the install directory, and nothing else. The pixels were never
in the file.

So this is the one case where a *filename* recovers a picture, because the file
it names is a file Serif shipped. Without a copy of that install tree the import
has nothing to resolve against and the picture arrives as an empty frame
carrying its filename.

## What is here

Not a selection by judgement: it is the complete set of install-tree paths named
by *any* document in `~/serif-archive/documents` — found by scanning all 35
SerifXML containers for `FileName="C:\Program Files\Serif\…"`.

| file | what it is |
| --- | --- |
| `MR10005`–`MR10008`, `MR10010` (`.smf`) | five coloured background bands |
| `MR10009.jpg` | a 1×54 gradient strip |
| `Alleberry_*.png` | five social-media icons |
| `Placeholder_1`–`3.jpg` | Serif's own picture placeholders |

**Where they came from.** Mined 7 November 2026 from Jan's own WebPlus X8
install media, on his Seagate Backup Plus drive (JAN-107). Nothing was executed
to get them: each `ESDPK-*.exe` on the media is a PE with a solid 7z appended
and `7z x` reads it — no Wine, no installer run, no network, no activation. The
bookkeeping about the media stays in the archive and not here:
`~/serif-archive/theme-assets/` holds `INDEX.tsv` (every file on the media,
including the 437 MB of Serif stock photography deliberately *not* kept),
`CAB-ENTRIES.tsv`, `MEDIA-SHA256.txt` and the before-and-after renders in
`proof/`.

## The layout is the lookup

One directory per installed product, named `<product>-<version>` in lower case,
holding that product's own tree verbatim:

```
theme-assets/webplus-x8/Images/MR10005.smf
```

so `C:\Program Files\Serif\WebPlus\X8\Images\MR10005.smf` resolves **by rule**
rather than by a hand-written table. `serif.themeassets` is the join;
`tools/ppp-read.py`'s `theme_asset_roots()` is the list of places this root is
looked for, and `$SERIF_THEME_ASSETS` overrides it.

The anchor is `Program Files`, deliberately, and not the `Serif` component
alone: `C:\Users\Jan\Documents\Serif\WebPlus\Art\Beka.jpg` is Jan's own
painting, in his own documents folder, and reading it as install media would
send the import looking for his art inside a copy of Serif's.

**`webplus-x8` is all there is.** 27 of the 713 PagePlus templates name
`PagePlus\X4` and `PagePlus\X4Template` paths, whose media has never been mined
— JAN-273. The day it is, it drops in here as `pageplus-x4/` and the import
lights up with no code change.

## `.smf` is not a picture

Five of the fourteen are Serif Metafiles: a SerifXML container holding a flat
display list of drawing records, not pixels and not any format a browser opens.
`serif.metafile` draws one as SVG, and the fill is usually a *scheme* colour —
the file carries an index beside a baked value, and the ink is whatever that
index means in the publication the graphic is used in — so the hosting
document's scheme goes in with it. `MR10005` carries `SchemeIndex="6"`, and
entry 6 of `ITLtd2015.wpp`'s scheme is `#50484b`, which is the band you see.
`docs/FORMATS.md` §4.3 is the standing description of how they come across.

## Why these are committed

`docs/CLEAN-ROOM.md` says no Serif content ships, and the 698 PagePlus
templates and Jan's 817 licensed typefaces both live by that rule — on his
disk, installed rather than committed. These fourteen are the **one named
exception**, decided by Jan on 5 December 2026 (JAN-251):

- They are Jan's own licensed install media, and they are tiny — 253 KiB
  against the templates' gigabytes, which is why the same bargain does not have
  to be struck twice.
- They are *load-bearing for correctness*, not decoration. Every other piece of
  Serif content the app touches is content the user chose to open; these are the
  only files without which a file the user **did** choose to open comes in
  wrong — silently, as blank frames.
- Resolving them at run time made the import's behaviour depend on which
  machine it ran on, which is the opposite of what an importer should do.
- It aligns this repository with the Python collection, which has committed its
  copy at `assets/theme-assets` since the X8 media was mined. The two projects
  disagreeing about the same fourteen files was itself part of the problem.

The exception is **these files and this directory**. It is not a licence to add
Serif icons, cursors, textures, borders, asset-pack artwork, sample
publications, help text or UI strings — `docs/THIRD-PARTY.md` §2.3 still
forbids every one of those, and everything the app draws is still its own.
