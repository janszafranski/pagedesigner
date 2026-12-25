#pragma once

// The one list of templates, shared by the Startup Assistant's Templates route
// and the Studio's Templates panel (JAN-1018).
//
// Jan, 25 December 2026: *"dont separate 'pageplusplus templates' from the
// rest... combine all the templates as one list with pulldowns"*. So there is
// no "Design Templates" branch and no "PagePlus Templates" branch any more:
// every template is filed under what it *is* — Brochure, Business Card,
// Greeting Card — and each of those is a pulldown that opens on a click. The
// PagePlus archive's Alpine brochure and our own event poster are neighbours
// when they are the same kind of thing. The theme layouts and the user's own
// saved templates are pulldowns in the same list rather than sections apart.
//
// And the Theme choice, which since JAN-1018 can be the user's own company
// colours (File ▸ Theme Colours…, `ThemeColours.h`).

#include "../asset/Templates.h"
#include "StartupAssistant.h"

#include <QImage>
#include <QSize>
#include <QString>

class QComboBox;
class QTreeWidget;

namespace TemplateList {

/** The Theme choice that means "the company colours in Preferences". */
QString companyId();

/** Fill @a tree with every template, one pulldown per kind, and select the
 *  first one. Returns how many of the leaves are PagePlus templates — 0 when
 *  the archive is not on this machine. */
int fill(QTreeWidget *tree);

/** The leaves under @a tree that are templates (not pulldowns). */
int leafCount(const QTreeWidget *tree);

/** "As designed", the company colours when there are any, then the preset
 *  themes. The company colours are selected when they are set — that is
 *  what makes them the default — and "As designed" otherwise. */
void fillThemes(QComboBox *combo);

/** The scheme a Theme choice means: empty for "As designed". */
Ink::Scheme schemeFor(const QString &themeId);

/** The theme @a id names, including the company colours as a theme. */
Asset::Theme themeFor(const QString &id);

/** Whether the Theme choice applies to the template @a id: it does to a
 *  design template, and not to a PagePlus import or a theme row (a theme row
 *  is already a theme). */
bool takesTheme(const QString &id);

/** What choosing @a id in @a themeId starts. Nothing for a pulldown. */
StartupAssistant::Choice choiceFor(const QString &id, const QString &themeId);

/** A picture of @a id in @a themeId, fitted to @a box, and its caption. */
QImage preview(const QString &id, const QString &themeId, const QSize &box,
               QString *caption);

} // namespace TemplateList
