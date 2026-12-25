#pragma once

#include "Design.h"
#include "../colour/Scheme.h"

#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVector>

// Design templates and theme layouts — parity K's
//
//   - "Design templates, browsable by family and kind, with a preview"
//   - "Theme layouts: pick a theme, pick publication types and layout options
//      within it, use several layouts as new pages, fill picture placeholders
//      with your own pictures"
//
// The layouts are **Jan's own**, ported from `page_templates.py` in
// `just-a-collection-of-apps` — posters, flyers, newsletters, menus,
// stationery, certificates, invitations, business cards, social posts,
// vouchers and price lists. docs/CLEAN-ROOM.md puts no limit on that file:
// read it, port it, lift it outright.
//
// Two things changed on the way across, and both are deliberate:
//
//  - **Points, not pixels.** `page_templates.py` counts in CSS pixels at 96
//    dpi because the app it was written for does; a publication counts in
//    points. The conversion is exact (72/96) so an A4 template is still A4.
//  - **Scheme colours, not hex.** Every colour in the Python templates is an
//    `#rrggbb`. Here each template carries a five-colour scheme of its own and
//    its objects name a *slot*, so the template looks as it was drawn and a
//    theme swap repaints it — which is what makes a theme layout a theme
//    rather than eighteen redrawings (`X9` p. 97).
namespace Asset {

/** One design template. */
struct Template
{
    /** Stable: `poster-event`. What a preference or a startup-assistant
     *  selection names. */
    QString id;
    QString name;
    /** The Templates tree's top level — "Promotion", "Publications",
     *  "Stationery", "Personal", "Social". */
    QString family;
    /** The second level, and the publication type a theme layout is picked
     *  by: "Poster", "Flyer", "Newsletter", "Menu", "Business Card"… */
    QString kind;
    QStringList keywords;
    /** The page it was drawn for, in points. */
    QSizeF page;
    /** The five colours it was drawn in. A publication started from this
     *  template is given this scheme, so changing the scheme afterwards is
     *  the same operation a theme layout performs. */
    Ink::Scheme scheme;

    bool isNull() const { return id.isEmpty(); }
    bool isLandscape() const { return page.width() > page.height(); }
};

/** Every template, in browsing order. */
const QVector<Template> &templates();
/** The template @a id names, or a null one. */
Template templateFor(const QString &id);
/** The families, in order, and the kinds within one. The Templates tree. */
QStringList templateFamilies();
QStringList templateKinds(const QString &family = QString());
/** The templates whose name, family, kind, keywords or page size match every
 *  word of @a query — the Startup Assistant's search box, which parity K says
 *  filters "across publication names, page sizes and template names". */
QVector<Template> searchTemplates(const QString &query);

/** @a id's objects, at its own page size. */
Design templateDesign(const QString &id);

/** A new publication from @a id, with the template's own scheme — or
 *  @a schemeId's, when one is named. The caller owns it. */
Doc::Publication *createFromTemplate(const QString &id, const QString &schemeId = QString(),
                                     QObject *parent = nullptr);
/** The same, in @a scheme — or the template's own when @a scheme is empty.
 *  For a scheme that is not one of the presets, which is the user's own
 *  company colours (JAN-1018). */
Doc::Publication *createFromTemplateIn(const QString &id, const Ink::Scheme &scheme,
                                       QObject *parent = nullptr);

// --- theme layouts -------------------------------------------------------
/** A theme: a colour scheme and the two faces that go with it.
 *
 *  X9's Theme Layouts are "pick a theme, then pick what you want to make in
 *  it". The theme is therefore not a layout at all — it is the look every
 *  layout is rendered in, which here is exactly a scheme plus a type pairing.
 */
struct Theme
{
    QString id;
    QString name;
    Ink::Scheme scheme;
    QString headingFamily;
    QString bodyFamily;
};

/** The themes on offer: the preset schemes, each paired with a type pairing.
 *  Fourteen schemes and five pairings would be seventy themes nobody wants to
 *  read, so the pairing is chosen by the scheme's own position in the list —
 *  one theme per scheme, each distinct. */
const QVector<Theme> &themes();
Theme themeFor(const QString &id);

/** The layouts @a theme offers for @a kinds — an empty @a kinds means every
 *  kind. The templates, in the theme's colours. */
QVector<Template> layoutsFor(const Theme &theme, const QStringList &kinds = {});

/** A publication of several layouts, one page each, all in @a theme: parity
 *  K's "use several layouts as new pages". The page size is the first
 *  layout's, and a layout drawn for a different size is fitted to it. */
Doc::Publication *createFromTheme(const Theme &theme, const QStringList &templateIds,
                                  QObject *parent = nullptr);

/** Fill the empty picture frames in @a publication from @a paths, in page and
 *  then z-order — "fill picture placeholders with your own pictures". Returns
 *  how many were filled. */
int fillPicturePlaceholders(Doc::Publication *publication, const QStringList &paths);

// --- the user's own templates (File ▸ Save as Template…) -----------------
/** Where a saved template goes: the session data directory's `templates`
 *  folder. One `.pagc` per template, so a template is a publication and
 *  nothing else — which is what makes it openable, editable and re-savable
 *  with no second format. A category is a folder inside it (JAN-993), so a
 *  template filed under "Church" is `templates/Church/Name.pagc` and a file
 *  manager shows the same shape the Startup Assistant does. */
QString userTemplateDirectory();
/** The user's saved templates, by category and then name. A template's
 *  `kind` is its category: "General" for one saved straight into the
 *  directory, which is where every template saved before JAN-993 is. */
QVector<Template> userTemplates();
/** The categories the user has saved into, in order — what the Save as
 *  Template dialog offers before he types a new one. */
QStringList userTemplateCategories();
/** The category a template saved without one is filed under. */
QString defaultTemplateCategory();
/** Where saving @a name under @a category would write. Existing or not: the
 *  dialog asks before it overwrites. */
QString userTemplateFile(const QString &name, const QString &category = QString());
/** Save @a publication as a template called @a name, under @a category
 *  (empty: the default). Returns its path, or empty with the reason in
 *  @a error. Writes over a template of the same name and category; asking
 *  first is the dialog's job. */
QString saveAsTemplate(const Doc::Publication *publication, const QString &name,
                       QString *error = nullptr, const QString &category = QString());
/** File ▸ Import Templates… — copy each of @a paths into the user's
 *  templates under @a category, so a template downloaded or carried over on a
 *  stick is offered beside the ones he saved himself. A `.pagc` is copied as
 *  it is; a `.ppp` is imported once, here, and kept as a `.pagc`, which is
 *  what every later use of it then reads. The originals are only read.
 *  A name already taken gets " 2", " 3"… rather than replacing what is there.
 *  Returns the paths written; what could not be imported, and why, is
 *  appended to @a problems. */
QStringList importTemplates(const QStringList &paths, const QString &category,
                            QStringList *problems = nullptr);
/** True when @a id names one of the user's rather than one of the built-in
 *  layouts. */
bool isUserTemplate(const QString &id);
/** The file a user template's id refers to. */
QString userTemplatePath(const QString &id);

// --- a folder of the user's own (the My Templates route) -----------------
// The Python PAGEdesigner's Startup Assistant has a **My Templates** route
// pointing at a folder the user chooses (`pagecreator.py:9830`), holding a
// bought PagePlus library. This is that folder's model: the dialog asks what
// is in it, and everything that can go wrong with a folder on a drive that is
// not always plugged in is answered here rather than in the dialog.

/** One template found in the user's own folder. */
struct FolderTemplate
{
    /** Absolute path to the `.ppp` or `.pagc`. */
    QString path;
    /** What to call it: the file's base name, with the group it sits under
     *  taken off the front of it — `Pack__Name` and `Pack/Pack_Name` both read
     *  as `Name`, which are the two ways the bought libraries name files. */
    QString name;
    /** Where it sits, as a chain from the folder the user chose down to the
     *  folder holding it — `{"Templates", "Greeting Cards", "Happy Birthday",
     *  "0-10"}`.
     *
     *  A chain and not a single heading, because a single heading is not
     *  enough for a real library. Measured on Jan's own 713: they sit in 98
     *  folders across four depths, and three of those folders are called
     *  `0-10`, `18-21` and `30-80` — 21 templates whose heading, under a
     *  one-folder rule, would read as a bare number range telling him nothing.
     *  The other 692 would lose the level that says *Business Packs* rather
     *  than *Greeting Cards*, leaving 98 headings in one flat list. The chain
     *  is what he filed them under, so the chain is what the route shows.
     *
     *  A `Pack__Name` file name contributes its leading segments to the chain
     *  as well, so a library that ships flat and a library that ships in
     *  folders come out the same shape. Never empty. */
    QStringList groups;
    /** A `.ppp` is imported; a `.pagc` is read as a publication. */
    bool isPagePlus() const;
    /** The chain on one line, for a search result and a tooltip — the places
     *  with no tree to show the shape with. */
    QString groupLabel() const;
};

/** What @a folder is. The four cases the route has to say something about. */
enum class FolderState {
    /** No folder has ever been chosen. */
    Unset,
    /** A folder is remembered but is not there — typically an external drive
     *  that is not plugged in, which is why the path is kept rather than
     *  cleared. */
    Missing,
    /** It is there and holds no template this application can read. */
    Empty,
    /** It is there and holds templates. */
    Ready,
};

FolderState folderState(const QString &folder);

/** Every template in @a folder and below it, by group and then name. Empty
 *  for any state but `Ready`.
 *
 *  Bounded, in both directions: at most `maxFolderTemplates()` are returned,
 *  and only so many files are looked at to find them. The folder a person
 *  points at may be on a 5.5 TB drive, and a recursive walk of one of those is
 *  not something a dialog can do while somebody waits. `*capped` says whether
 *  either limit was reached, so the route can say so. */
QVector<FolderTemplate> folderTemplates(const QString &folder, bool *capped = nullptr);
int maxFolderTemplates();

/** A preview for @a one, no larger than @a box, or a null image when there is
 *  none to be had cheaply.
 *
 *  "Cheaply" is the whole rule. A `.pagc` is this application's own format and
 *  page one renders in milliseconds. A `.ppp` is not: importing one to draw a
 *  thumbnail is seconds of work per file, so a `.ppp` gets a preview only where
 *  the library already ships one — beside the file, or in the parallel
 *  `gallery/` tree Serif's packs actually use — and otherwise gets none, and
 *  the route says why. */
QImage folderTemplatePreview(const FolderTemplate &one, const QSize &box);

} // namespace Asset
