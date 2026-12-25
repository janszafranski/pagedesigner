#pragma once

// Theme Colours: the user's own company colours, which every new publication
// starts in (JAN-1018).
//
// Jan, 25 December 2026: *"add a feature 'theme colours' where the user can add
// a colour theme for his/her company to ensure the company colours are
// default. I believe that WEB does this on the welcome screen for a new site...
// can you do the same (and add it under file/new"*. It is on the File menu straight under New… and New from Template…. WEBcreator's welcome puts a
// colour-scheme choice beside its template gallery. So the company colours are
// a scheme like the fourteen presets — five slots — stored once in
// Preferences (`App::Preferences::companyScheme`), offered first in the
// Templates route's Theme list and selected there by default, and given to a
// blank File ▸ New publication too. Format ▸ Colour Schemes still changes any
// one publication afterwards.
//
// One editor, two places: the Startup Assistant's Theme Colours route holds it
// inline, and File ▸ Theme Colours… opens it in a dialog.

#include "../colour/Scheme.h"

#include <QWidget>

namespace Doc {
class Publication;
}

class QComboBox;
class QLabel;
class QObject;
class QLineEdit;
class QPushButton;

class ThemeColoursEditor : public QWidget
{
    Q_OBJECT

public:
    explicit ThemeColoursEditor(QWidget *parent = nullptr);

    /** What the editor holds now, saved or not. */
    Ink::Scheme scheme() const { return m_work; }
    void setScheme(const Ink::Scheme &scheme);

    /** What each of the five slots is for, in the words the editor uses. */
    static QString slotRole(int number);

    /** Write the editor's colours to Preferences as the company colours. */
    void save();
    /** Forget the company colours: new publications go back to the template's
     *  own. */
    void remove();

Q_SIGNALS:
    /** The company colours in Preferences changed — saved or removed. */
    void changed();

private:
    void refresh();
    void setSlot(int number, const QColor &colour);

    Ink::Scheme m_work;
    QLineEdit *m_name = nullptr;
    QComboBox *m_startFrom = nullptr;
    QPushButton *m_swatch[Ink::Scheme::Slots] = {};
    QLineEdit *m_hex[Ink::Scheme::Slots] = {};
    QLabel *m_strip = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_save = nullptr;
    QPushButton *m_remove = nullptr;
};

namespace ThemeColours {

/** File ▸ Theme Colours…: the editor in a dialog of its own. True when
 *  the company colours changed. */
bool edit(QWidget *parent);

/** A new, blank, unmodified publication — in the company colours when there
 *  are any. What File ▸ New, the Assistant's New Publication route and the
 *  window's first publication all start from. */
Doc::Publication *blankPublication(QObject *parent);

} // namespace ThemeColours
