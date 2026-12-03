#pragma once

#include "../UiSpec.h"
#include "../doc/Publication.h"
// QPointer<Doc::UndoStack> needs the whole type, not a forward declaration.
#include "../doc/UndoStack.h"

#include <QHash>
#include <QMainWindow>
#include <QPointer>
#include <QSet>

class CanvasView;
class LayersPanel;
class PagesPanel;
class Ruler;
class RulerCorner;
class QAction;
class QActionGroup;
class QComboBox;
class QLabel;
class QSpinBox;
class QToolBar;
class QToolButton;

/** The application window.
 *
 *  Every region, menu, toolbar, Tools-rail slot, Studio panel and status
 *  segment comes out of `spec/ui-spec.json` — docs/UI-SPEC.md compiled. There
 *  is no menu written in C++ here, and adding one to the specification adds it
 *  to the window with no edit to this file.
 *
 *  An action the specification names but this phase does not implement yet is
 *  created and **disabled**, with the phase that owns it in its tooltip. That
 *  is deliberate: the window is the specified window from the first phase, and
 *  what is not built says so rather than being absent or, worse, present and
 *  silently doing nothing.
 */
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    Doc::Publication *publication() const { return m_publication; }
    Doc::UndoStack *undoStack() const { return m_undo; }
    CanvasView *canvas() const { return m_canvas; }

    /** The action registered for @a id — "file.save", "view.fit-page" — or
     *  nullptr. Tests drive the window through these. */
    QAction *action(const QString &id) const;
    /** Every action id the window built, for the test that proves the window
     *  covers the specification. */
    QStringList actionIds() const;

    /** Load @a path, picking the reader by extension: `.pagc` opens, `.ppp`
     *  imports onto a new publication. Returns false having told the user why. */
    bool openFile(const QString &path);

    /** Choose a tool by its id in the Tools rail. The rail buttons and the
     *  keyboard shortcuts both go through this, and so do the tests. */
    void setTool(const QString &id);
    QString activeTool() const { return m_tool; }

    bool save();
    bool saveAs();
    /** True when there was nothing to lose, or the user chose what to do with
     *  it. False means "stop what you were doing". */
    bool maybeSave();

    /** The hint bar's current line — the test reads it. */
    QString hintText() const;
    /** The status bar segment named in the specification, as text. */
    QString statusText(const QString &segment) const;

    /** Put the canvas on a master page, or back on the page when @a masterId
     *  is empty (§9.35). */
    void editMaster(const QString &masterId);
    /** Insert a page-number or page-count field as a small text object on the
     *  current page or master (`X5` p. 59). Returns the object's id. */
    QString insertField(Doc::Field field);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildMenus();
    void buildToolbars();
    void buildToolsRail();
    void buildStudio();
    void buildStatusBar();
    void buildCanvasArea();
    void buildContextToolbar();

    /** One action per specified menu item, keyed by its dotted path. */
    QAction *makeAction(const QString &id, const QString &label, const QString &shortcut,
                        const QString &icon);
    void connectActions();
    /** Disable every action nothing is connected to, and say which phase owns
     *  it. Called once the real connections are made. */
    void markUnimplemented();

    void refreshContextToolbar();
    /** Give a context-toolbar control the behaviour its row specifies, and say
     *  whether it got one. Everything else stays disabled with the phase that
     *  brings it, which is the rule the menus follow too. */
    bool wireContextControl(const QString &rowId, const QString &label, QWidget *widget);
    void refreshStatusBar();
    void refreshTitle();
    void refreshEditActions();
    /** Put the View menu's toggles back in step with the canvas. */
    void refreshViewActions();
    void showHint(const QString &text);
    /** Bring a Studio panel to the front of its group, and its dock back if it
     *  was hidden — what clicking through to a panel has to do. */
    void showPanel(QWidget *panel);
    /** Connect the View menu's toggles to the canvas's view options. */
    void connectViewOptions();

    void newPublication();
    void openDialog();
    void importPagePlus();
    void placePdf();
    void insertPicture();
    void publicationSetupDialog();
    void addRecent(const QString &path);
    void rebuildRecentMenu();

    /** Replace the publication the window shows. Takes ownership. */
    void adopt(Doc::Publication *publication);

    QHash<QString, QAction *> m_actions;
    /** Ids whose action is wired to something that works. */
    QSet<QString> m_implemented;
    /** Which phase owns an unimplemented action, from the parity document's
     *  section tags — used for the tooltip. */
    QString phaseFor(const QString &id) const;
    /** The menu action a toolbar control with this label is the same command
     *  as, so the two share one action rather than two connections. */
    QAction *actionForControl(const QString &label) const;

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;

    CanvasView *m_canvas = nullptr;
    Ruler *m_hRuler = nullptr;
    Ruler *m_vRuler = nullptr;
    QWidget *m_canvasArea = nullptr;

    QToolBar *m_standardBar = nullptr;
    QToolBar *m_attributesBar = nullptr;
    QToolBar *m_arrangeBar = nullptr;
    QToolBar *m_contextBar = nullptr;
    QToolBar *m_toolsRail = nullptr;

    QHash<QString, QToolButton *> m_toolButtons;
    QString m_tool = QStringLiteral("pointer");

    QLabel *m_hintBar = nullptr;
    QHash<QString, QWidget *> m_statusSegments;
    QLabel *m_statusTool = nullptr;
    QLabel *m_statusPointer = nullptr;
    QLabel *m_statusSelection = nullptr;
    QToolButton *m_statusLayer = nullptr;
    QToolButton *m_statusMaster = nullptr;
    QSpinBox *m_statusPage = nullptr;
    QLabel *m_statusPageOf = nullptr;
    QComboBox *m_statusUnits = nullptr;
    QComboBox *m_statusZoom = nullptr;
    /** The View mode run — Page, Spread, Booklet — keyed by its name. */
    QHash<QString, QToolButton *> m_statusViewMode;
    /** The three snapping toggles: snap, dynamic guides, lock guides. */
    QHash<QString, QToolButton *> m_statusSnap;

    QHash<QString, QWidget *> m_panels;
    PagesPanel *m_pagesPanel = nullptr;
    LayersPanel *m_layersPanel = nullptr;
};
