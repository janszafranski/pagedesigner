# Third-party code and data

`docs/CLEAN-ROOM.md`'s rule: every vendored dependency is listed here with its
licence, and **MIT / BSD / Apache-2.0 / ISC only in shipped code**.

Two kinds of thing are on this page and they are not the same kind of thing:
**libraries**, which are linked and are not in this repository, and **data**,
which is in it and is redistributed.

---

## 1. Libraries — linked, not vendored

Nothing here is copied into the repository. Each is a system library the build
finds, and every one but Qt is optional: the application says what it cannot do
rather than failing to build.

| Library | Licence | Linking | What it is for |
| --- | --- | --- | --- |
| **Qt 6** (Core, Gui, Widgets, Network, Svg, PrintSupport, Pdf, Test, Sql) | LGPL-3.0 | dynamic | the application. Dynamic linking is the condition of the LGPL and is what GRAPHICartist does too. |
| **zlib** | zlib licence | dynamic | the raw deflate streams a ZIP entry holds — EPUB and the Canva bridge's PowerPoint file (`out/Zip.cpp` explains why Qt's `qCompress` cannot be used) |
| **Hunspell** | LGPL-2.1 / GPL-2.0 / MPL-1.1 tri-licence | dynamic, **optional** | spell check. A build without it says it has no dictionary rather than passing everything. |
| **LittleCMS 2** | MIT | dynamic, **optional** | ICC colour management. A build without it uses the textbook conversions and **says so**. |

**No dictionary is shipped.** `docs/STACK.md` settles that: Hunspell
dictionaries are mostly LGPL/MPL and shipping them means shipping their
licences, so the application reads whatever the distribution provides and names
the directories it looked in when there is nothing there.

**No ICC profile is shipped**, for the same reason.

**No ink book is shipped.** A spot colour is defined by the user or read out of
a file; Pantone's and the other libraries' values are not ours to
redistribute (`docs/FORMATS.md` §2.6).

---

## 2. Data — in this repository, and redistributed

### 2.1 The bundled typefaces — `assets/fonts/`

**64 files**, compiled into the binary and installed into the session font
directory. Every one is freely redistributable under an open licence, and each
font file carries its own licence in its `name` table:

- **SIL Open Font License 1.1** — the great majority: Abril Fatface, Alegreya
  Sans SC, Alex Brush, Alfa Slab One, Amatic SC, Anton, Archivo Black, Arvo,
  Bangers, Bebas Neue, Berkshire Swash, Bitter, Bowlby One SC, Bungee, Carrois
  Gothic SC, Caveat, Chewy, Cinzel, Cinzel Decorative, Comfortaa, Cormorant,
  Courgette, Dancing Script, DM Serif Display, Finger Paint, Fjalla One,
  Flamenco, Fredericka the Great, Fredoka, Glegoo, Great Vibes, Henny Penny,
  Julius Sans One, Kaushan Script, Lato, Lobster, Lobster Two, Monoton,
  Montserrat, Nixie One, Nunito, Oswald, Pacifico, Passion One, Patrick Hand
  SC, Playfair Display, Poppins, Racing Sans One, Raleway, Righteous,
  Sacramento, Staatliches, Sue Ellen Francisco, Teko, Work Sans, Yeseva One,
  Zilla Slab.
- **Apache License 2.0** — Just Another Hand, Permanent Marker, Roboto Slab,
  Rock Salt, Special Elite.

Source: the open-licence faces Serif's own packages bundled, plus a curated set
from the Google Fonts project. `assets/fonts/README.txt` travels with them and
is installed beside them. **No commercial or non-redistributable face is
included**, and none of Jan's own licensed typefaces are in this repository —
those live on his disk and the collection's installer puts them in place
(`tools/install-common.sh`'s `jaca_install_licensed_fonts`).

Why they are compiled in rather than only installed: a publication carries a
family *name*, so a poster set in Bebas Neue reflows on a machine that has not
got it and nothing says why (`app/src/app/Fonts.h`).

### 2.2 What is **not** here

- **No Serif asset of any kind**: no icon, cursor, texture, border, gallery or
  asset-pack artwork, no sample publication, no help text, no UI string copied
  verbatim. `docs/CLEAN-ROOM.md` forbids it, and everything that would
  otherwise have come from one is generated instead — the 396 icons from a
  geometry table (`docs/ICONS.md`), the textures and borders from closed-form
  functions (`app/src/pic/Texture.h`), the assets, gallery items and design
  templates from the object model (`app/src/asset/Assets.h`).
- **Jan's 698 PagePlus X8 Premium templates**, and their catalogue. They are
  his licensed copies; the application reads them from `~/serif-archive` or
  wherever `PAGEDESIGNER_PAGEPLUS_TEMPLATES` points, and a machine without
  them simply has no PagePlus section (`app/src/asset/PagePlusPack.h`).
- **Serif's install-tree pictures** — the theme backgrounds, social icons and
  placeholders a `.ppp` can only *name*, fourteen files off Jan's own WebPlus
  X8 media. They are Serif's artwork and the first bullet above settles it, so
  they are **resolved and not shipped**: `tools/ppp-read.py`'s
  `theme_asset_roots()` searches for a copy, `$SERIF_THEME_ASSETS` overrides
  it, `install.sh` takes a copy off the machine it is run on, the CMake install
  of it is `OPTIONAL`, and `assets/theme-assets` is in `.gitignore` so a build
  tree can hold a local copy without one ever being committed. A machine with
  no copy leaves such a picture named and undrawn (`docs/FORMATS.md` §4.3).
- **The `.ppp` reader.** `tools/ppp-read.py` is a thin helper that calls the
  `serif` package out of Jan's own `serif-linux` project — his code, read
  rather than vendored (`docs/FORMATS.md` §4).

---

## 3. The rule, restated

If a change would add a dependency, it goes in the table above with its licence
**in the same commit**. If the licence is not MIT, BSD, Apache-2.0, ISC, zlib
or an OFL for data, it does not go in without a decision on the umbrella task.
Anything of unknown provenance — including anything that looks as though it was
lifted from a commercial product — does not go in at all.
