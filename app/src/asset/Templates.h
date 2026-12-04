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
 *  with no second format. */
QString userTemplateDirectory();
/** The user's saved templates, by file name. */
QVector<Template> userTemplates();
/** Save @a publication as a template called @a name. Returns its path, or
 *  empty with the reason in @a error. */
QString saveAsTemplate(const Doc::Publication *publication, const QString &name,
                       QString *error = nullptr);
/** True when @a id names one of the user's rather than one of the built-in
 *  layouts. */
bool isUserTemplate(const QString &id);
/** The file a user template's id refers to. */
QString userTemplatePath(const QString &id);

} // namespace Asset
