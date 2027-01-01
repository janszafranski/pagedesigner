#pragma once

#include "../UiSpec.h"
#include "../doc/Publication.h"
// QPointer<Doc::UndoStack> needs the whole type, not a forward declaration.
#include "../doc/UndoStack.h"

#include <QHash>
#include <QMainWindow>
#include <QMargins>

#include "../app/Collection.h"
#include "../app/Glass.h"
#include "../app/Options.h"
#include "../asset/Assets.h"
#include "../asset/Gallery.h"
#include "../asset/HowTo.h"
#include "MergeDialogs.h"
#include "OutputDialogs.h"
#include "Presenter.h"
#include "PrintPreview.h"
#include "StartupAssistant.h"

#include <functional>
#include <QPointer>
#include <QSet>

class AlignPanel;
class AssetsPanel;
class CanvasView;
class GalleryPanel;
class HowToPanel;
class TemplatesPanel;
class ChartDataPanel;
class ChartsPanel;
class InkColourPanel;
class InkTransparencyPanel;
class LinePanel;
class SchemesPanel;
class StudioDock;
class StylesPanel;
class SwatchesPanel;
class CharacterPanel;
class FontsPanel;
class ImagesPanel;
class LayersPanel;
class PagesPanel;
class QPlainTextEdit;
class QScreen;
class PreflightPanel;
class ParagraphPanel;
class TextStylesPanel;
class StoryEditorWindow;
class StoryPanel;
class TransformPanel;
class Ruler;
class RulerCorner;
class QTimer;
class QMimeData;
class QAction;
class QFileSystemWatcher;
class QActionGroup;
class QComboBox;
class QLabel;
class QSpinBox;
class QMenu;
class QTabWidget;
class QToolBar;
class QStackedWidget;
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
    /** The current page's speaker notes, under the canvas (JAN-1089). */
    QPlainTextEdit *pageNotes() const { return m_pageNotes; }
    /** View ▸ Present while it runs, otherwise null. */
    Presenter *presenter() const { return m_presenter; }
    /** View ▸ Present from @a page; the rest as Presenter::start(). */
    void present(int page, QScreen *audience = nullptr,
                 Presenter::Layout layout = Presenter::Layout::Auto);
    /** The brand kits changed on disk (JAN-1086): the Swatches drop-down and
     *  Assets ▸ Brand Kit read them again. Every window's, after the dialog. */
    void refreshBrandKits();

    /** The action registered for @a id — "file.save", "view.fit-page" — or
     *  nullptr. Tests drive the window through these. */
    QAction *action(const QString &id) const;
    /** Every action id the window built, for the test that proves the window
     *  covers the specification. */
    QStringList actionIds() const;
    /** Whether @a id is wired to something that works, rather than created
     *  and disabled with the phase that owns it. The undo census iterates over
     *  these: an operation that is live and not in the census fails the
     *  test, which is what makes "no operation is missing from the stack" an
     *  assertion rather than a hope. */
    bool isImplemented(const QString &id) const { return m_implemented.contains(id); }
    /** Ids a `wire()` connected to a handler more than once. Every connection
     *  fires, so such an item does its job twice — File ▸ Export ▸ As Picture
     *  asked for the file twice (JAN-1050). Empty is the only right answer. */
    QStringList wiredTwice() const { return m_wiredTwice; }

    /** Load @a path, picking the reader by extension: `.pagc` opens, `.ppp`
     *  imports onto a new publication. Returns false having told the user why. */
    bool openFile(const QString &path);

    /** Turn to @a page and select @a objectId — the Images panel's Go to
     *  Picture, and what a preflight issue clicks through to in `P8`. Public
     *  because it is a way *into* the window from a panel rather than a
     *  command on it. */
    void goToObject(const QString &objectId, int page);

    /** Choose a tool by its id in the Tools rail. The rail buttons and the
     *  keyboard shortcuts both go through this, and so do the tests. */
    void setTool(const QString &id);
    /** setTool() as a person does it, from the rail, a flyout or the tool's
     *  key: the Picture tool asks for its picture first (JAN-1051). */
    void chooseTool(const QString &id);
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

    /** Fill the selected text frames, or the one being edited, with greeking
     *  copy — `F5`, carried over from the Python PAGEdesigner. Returns how
     *  many frames were filled. */
    int fillWithPlaceholderText();
    /** Link the selected frames into one chain, in selection order. Returns
     *  how many links were made. */
    int linkSelectedFrames();
    /** Regenerate every contents list and index in the publication — the
     *  Update command `X5` p. 165 describes as running the wizard again.
     *  Returns how many were rebuilt. Public because the test drives it. */
    int updateGeneratedText();

    /** Edit ▸ Edit Story, Text ▸ Edit Story and §9.11's own button: UI spec
     *  §14.5's Story Editor, on the story under the caret or in the selected
     *  text frame.
     *
     *  One window, re-pointed at whichever story is asked for, rather than one
     *  per story: a person editing a chapter wants the chapter, and a second
     *  window onto a second story is a thing to arrange rather than a thing to
     *  use. Returns null when nothing selected holds a story. Public because
     *  the test drives it. */
    StoryEditorWindow *editStory();
    /** The window, or null when it has never been opened — the test's way of
     *  asking whether Edit Story did anything without making one. */
    StoryEditorWindow *storyEditorWindow() const;

    /** Arm the Format Painter with the formatting of the selection, or apply
     *  it when it is already armed. X9's painter carries object formatting
     *  *and* text formatting and stays armed until dismissed (`X9` p. 66). */
    void toggleFormatPainter();
    bool isFormatPainterArmed() const { return m_painterArmed; }

    /** §8-§10's rows that this window has built at least once, in spec order.
     *  The census reads it to prove it reached every row rather than to prove
     *  the rows it happened to reach are clean. */
    QStringList contextRowsBuilt() const;
    /** Controls that @a rowId specifies and that nothing wired — "specified but
     *  inert", per row, as a list rather than a vibe.
     *
     *  Read off the bar itself: `wireContextControl` records every label it
     *  claimed as the row was built, and this subtracts those from the row's
     *  specification. A hand-kept list of wired labels could not tell a control
     *  nobody connected from one whose label the wiring compares against a
     *  literal that no longer matches it — and that second case is a control
     *  that is shown, disabled, and blamed on a phase that already shipped.
     *
     *  Empty for a row this window has never built, which is why the census
     *  checks `contextRowsBuilt()` first. */
    QStringList contextInertLabels(const QString &rowId) const;

    /** Everything the Help menu sends out of the application — the guides'
     *  PDFs, the collection's page, Buy Me a Coffee — goes through this.
     *  App::Collection::openExternal by default, which is `xdg-open` first; a
     *  seam so a test can assert *which* address without a browser opening on
     *  the build machine (JAN-980). */
    std::function<bool(const QString &url)> urlOpener = App::Collection::openExternal;
    /** Hand @a url to urlOpener and, when nothing takes it, say so with the
     *  address written out so it can still be typed into a browser. Returns
     *  whether it opened. */
    bool openUrl(const QString &url);
    /** Help ▸ User Guide and Help ▸ Quick Start Guide: the guide's own window
     *  (ui/GuideWindow.h); the PDF when only the PDF is installed; the
     *  collection's page when neither is. */
    void openGuide(App::Collection::Guide guide);

protected:
    void closeEvent(QCloseEvent *event) override;
    /** While wearing glass, the window's own surface — the one sheet and its
     *  rim (`App::Glass::paintSheet`) — before QMainWindow paints its
     *  separators over it (JAN-1130). */
    bool event(QEvent *event) override;
    /** The first show is when the Studio's columns first have their real
     *  height, so it is when `StudioDock::fitColumns()` can share them out. */
    void showEvent(QShowEvent *event) override;
    /** The toolbar area's own right-click menu — Qt's, built from this
     *  window's toolbars and docks, and the fourteenth menu off §4's bar.
     *
     *  Overridden only to hint it (JAN-770). QMainWindow makes this one, so
     *  nothing in `app/src` had ever touched it: its items are our toolbars'
     *  and panels' own titles, and it carried neither a sentence per item nor
     *  the flag that would let one appear. Found by the guardrail rather than
     *  by reading the code — `grep "new QMenu"` cannot see a menu Qt builds. */
    QMenu *createPopupMenu() override;

private:
    void buildMenus();
    void buildToolbars();
    void buildToolsRail();
    void buildStudio();
    /** §12's bottom dock — Chart Data, Charts and Images — collapsed by
     *  default. */
    void buildBottomDock();
    void buildStatusBar();
    /** §4's three controls that are not a menu command — the zoom combo, the
     *  Workspace drop-down and the Find field. Each had been built from the
     *  specification and left disabled because `actionForControl()` can only
     *  adopt an action for a button; found by section M's audit of parity A. */
    void connectStandardControls();
    /** Take the "— P6" off every toolbar control that is live. The builder
     *  puts it on a control with nothing behind it; a control wired afterwards
     *  keeps it unless it is taken off, and a live control claiming to be
     *  waiting for a phase is a lie. */
    void tidyToolbarTooltips();
    /** Keep a checkable action's icon off the menus.
     *
     *  An action gets an icon so that a *toolbar button* adopting it comes out
     *  with one — "a menu shows words", `buildToolbars()`. Qt draws a checked
     *  menu item's icon with `QIcon::On`, which since JAN-775 is the tone
     *  knocked out of `--surface-active`, and a menu row has no such fill
     *  behind it. `TestTheme::aCheckedToolIsAnIconAndNotABlock` is the guard. */
    void keepCheckedIconsOffTheMenus();
    /** §4's Find field: the first match for @a what anywhere in the
     *  publication, turned to and selected. Returns false, having said so in
     *  the hint bar, when there is none. */
    bool findInPublication(const QString &what);
    /** Fill View ▸ Studio with one checkable item per Studio panel, and the
     *  two bulk items beside them. §3 specifies the submenu and leaves its
     *  contents to run time, because the panels are the specification's and
     *  not this file's. */
    void buildStudioMenu();
    /** Where a Studio panel lives, so a panel can be taken off its tab strip
     *  and put back where it was — §11.2's "View ▸ Studio re-adds it". */
    struct PanelSite
    {
        /** The widget the tab strip holds: the panel, or the scroll area it
         *  is wrapped in. */
        QWidget *page = nullptr;
        /** The strip it belongs to. Always set since JAN-509 — §16.7's
         *  three were the only panels that had no strip, and they are
         *  §11.1 group 4's tabs now. */
        QTabWidget *tabs = nullptr;
        int index = 0;
        QString name;
        QString icon;
    };
    void rememberPanelSite(const UiSpec::Panel *panel, const QString &name, QWidget *page,
                           QTabWidget *tabs, int index);
    void setPanelVisible(const QString &id, bool on);
    bool isPanelVisible(const QString &id) const;
    /** Put View ▸ Studio's ticks in step with which panels are on show. */
    void refreshStudioMenu();
    /** Light §13's preflight dot from the Preflight panel's last report, or
     *  dim it when the publication has changed since that report. */
    void refreshPreflightDot();
    /** §6.1's Publications toolbar: its publication chooser and its two
     *  stepping buttons. The other three controls are the File and Tools
     *  menus' own commands and `buildToolbars()` has already given them
     *  those actions. */
    void wirePublicationsToolbar();
    /** Put it in step with which publications are open — the list, which one
     *  is current, and whether there is more than one to step between. */
    void refreshPublicationsToolbar();
    void buildCanvasArea();
    void buildContextToolbar();

    /** One action per specified menu item, keyed by its dotted path. */
    QAction *makeAction(const QString &id, const QString &label, const QString &shortcut,
                        const QString &icon);
    void connectActions();
    /** The Format, Text, Insert and Edit menu items that act on text, and the
     *  four Studio panels that show it. Its own method because section E is
     *  half the menu bar and a function that wired all of it would be
     *  unreadable. */
    void connectTextActions();
    /** The Arrange menu, the Arrange toolbar, the Edit menu's object commands
     *  and the Transform and Align panels — section I. Defined in
     *  MainWindowObjects.cpp for the same reason: a menu's worth of commands
     *  is its own subject. */
    void connectObjectActions();
    /** Enable or disable the object commands for what is selected, and put the
     *  checkable ones in step with it. */
    void refreshObjectActions();
    /** The §9.2–§9.5, §9.21–§9.25, §9.29 and §9.33 context-toolbar controls:
     *  the object, rotate, drawing, curve, shape, warp and group bars. */
    bool wireObjectControl(const QString &rowId, const QString &label, QWidget *widget);
    /** The objects the Arrange commands act on — the canvas's selection. */
    QStringList objectTargets() const;
    /** Insert ▸ Hyperlink…, the Hyperlink tool's click and §9.32's Apply:
     *  §14.41's dialog over the selection, with a hint when there is nothing
     *  selected to link. */
    void editHyperlink();
    /** JAN-1028: the canvas's right-click menu, for the object @a id (already
     *  selected by the canvas) or, when @a id is empty, for the bare page.
     *  Made of the menu bar's own actions, so every item is enabled, checked
     *  and hinted exactly as it is there. */
    void showCanvasMenu(const QString &id, const QPoint &global);
    /** §9.32's Hyperlink Manager: the list of every link in the publication,
     *  which turns the window to the one chosen (parity I). */
    void openHyperlinkManager();
    /** Refill §9.32's Target with the targets of the kind its Target Kind
     *  names — the one control on that bar whose contents are not fixed. */
    void refreshHyperlinkBar();
    /** X9's multi-page view at @a columns × @a rows (§3's View menu, §9.7's
     *  control 10): the canvas lays the block out, the menu's tick follows and
     *  the hint bar says how many pages are on screen. */
    void showMultiPageGrid(int columns, int rows);

    // --- pictures (section G, `P5`; MainWindowPictures.cpp) ---------------
    /** The Insert, Edit, File and Tools menu items that act on a picture or a
     *  QR code, and the Images panel. Its own method for the same reason the
     *  text and object ones are. */
    void connectPictureActions();
    /** Enable or disable them for what is selected. */
    void refreshPictureActions();
    /** The §9.16–§9.20 context-toolbar controls: the picture-frame, picture,
     *  square-crop, irregular-crop and QR-code bars. */
    bool wirePictureControl(const QString &rowId, const QString &label, QWidget *widget);
    /** The selected picture, or empty. What every picture command acts on. */
    QString pictureTarget() const;
    /** Run one of the crop commands on the selected picture, and if it could
     *  not act, say why on the hint line rather than doing nothing (JAN-1076).
     *  `done` is the command; it returns false when there was nothing to do. */
    void cropCommand(const std::function<bool()> &done, const QString &whyNot);
    /** Remove Crop, from the Crop menu and all three bars that carry it. */
    void removeCropCommand();

    // --- structured content (section F, `P7`; MainWindowContent.cpp) ------
    /** The whole Table menu, the Insert and Tools items that make a chart, a
     *  calendar, a contents list, an index or a merge, and the Chart Data and
     *  Charts panels. Its own method for the same reason the text, object,
     *  picture and colour ones are. */
    void connectContentActions();
    /** Enable or disable them for what is selected, and for whether a cell is
     *  the sub-selection — §9.13's `sub` controls act on one. */
    void refreshContentActions();
    /** The §9.13, §9.14, §9.15, §9.30 and §9.31 context-toolbar controls. */
    bool wireContentControl(const QString &rowId, const QString &label, QWidget *widget);
    /** The selected table or calendar — what every Table command acts on. */
    QString tableTarget() const;

    void insertTable();
    void insertChart();
    void insertCalendar();
    void insertContents();
    void insertIndex();
    /** Parity A's tool feedback for the one case that is a command rather
     *  than a drag: what the grid has become after @a added rows or columns. */
    void reportTableShape(const QString &what, int added);
    void insertTableRows(bool above);
    void insertTableColumns(bool left);
    void deleteTableRows();
    void deleteTableColumns();
    void selectTableRow();
    void selectTableColumn();
    void selectWholeTable();
    void mergeTableCells();
    void splitTableCells();
    void autoFitTable();
    void chooseTableFormat();
    void saveTableFormat();
    /** §9.13's Insert Function split: the dialog, and the nine it names
     *  straight from the menu. */
    void insertFunction();
    void insertNamedFunction(const QString &name);
    void recalculateTables();
    void convertTextToTable();
    void convertTableToText();
    /** Insert ▸ Mail and Photo Merge Field. An empty @a field asks which. */
    void insertMergeField(const QString &field, MergeDialogs::FieldKind kind);
    /** Tools ▸ Mail and Photo Merge's three items: the dialog, then whatever
     *  it was asked for. */
    void runMerge(MergeDialogs::Action action);

    // --- colour, fills and effects (section H, `P6`; MainWindowColour.cpp) -
    /** The Format and Tools menu items that colour an object, and the Styles,
     *  Schemes, Colour, Swatches, Line and Transparency panels. Its own method
     *  for the same reason the text, object and picture ones are. */
    void connectColourActions();
    /** Enable or disable them for what is selected. */
    void refreshColourActions();
    /** §5's appearance controls: the Fill and Line Colour splits, the width,
     *  style and ends drop-downs, the Transparency and Shadow splits, the
     *  Instant 3D toggle and the Object Style split. They have no menu item of
     *  their own, so they are wired by hand rather than by `actionForControl`. */
    void connectAttributeControls();
    /** The §9.26, §9.27, §9.28 and §9.34 context-toolbar controls: the fill,
     *  transparency, shadow and Instant 3D bars. */
    bool wireColourControl(const QString &rowId, const QString &label, QWidget *widget);
    /** Instant 3D on or off across the selection, as one undo entry. */
    void toggleInstant3D();
    /** True when the selection's first object has Instant 3D on — which is
     *  what makes §9.34 the bar that is shown. */
    bool isInstant3DOn() const;
    /** The objects a colour command acts on — the canvas's selection. */
    QStringList colourTargets() const;
    /** Change every selected object's line, or its effects, as one undo
     *  entry. The two shapes every control on those bars needs. */
    bool applyLineChange(const QString &name, const std::function<void(Ink::Stroke &)> &change);
    /** As `applyLineChange`, for the selection's fill. */
    bool applyFillChange(const QString &name, const std::function<void(Ink::Fill &)> &change);
    bool applyEffectChange(const QString &name,
                           const std::function<void(Doc::Effects &)> &change);

    void insertPictureFromLibrary();
    void insertEmptyPictureFrame();
    void insertPictureFromScanner();
    /** Insert ▸ Picture ▸ Create with AI…, and the Assets panel's AI Image
     *  button: ask for the description, then createPictureWithAi(). Both ways
     *  in are this one method, because they are one feature. */
    void createPictureWithAiDialog();
    void insertQrCode();
    /** Insert ▸ Picture Grid… (§14.45, JAN-1083). */
    void insertPictureGrid();
    /** Insert ▸ Banner… (§14.54, JAN-1154). */
    void insertBanner();
    /** §9.40's Fill Cells: choose several files and put them into the grid's
     *  empty cells in reading order. */
    void fillPictureGrid(const QString &groupId);
    /** §9.16's AutoFlow Pictures: choose several files and fill the empty
     *  frames with them. */
    void autoFlowPictures();
    /** Tools ▸ Convert to ▸ Picture: replace the selection with an embedded
     *  picture of it. */
    void convertToPicture();
    void editInCutout();
    void editInPhotoFilters();
    /** Edit ▸ Magic Eraser…, and §9.17's button (JAN-1090): brush over
     *  something in the selected picture and have it filled in, §14.47. */
    void magicEraser();
    /** Edit ▸ Magic Expand…, and §9.17's button (JAN-1091): make the selected
     *  picture bigger past its edges, the new strip made up, §14.48. */
    void magicExpand();
    /** Edit ▸ Upscale…, and §9.17's button (JAN-1092): make the selected
     *  picture two or four times bigger and sharper, §14.49. */
    void upscalePicture();
    /** Edit ▸ Magic Grab…, and §9.17's button (JAN-1093): click on something
     *  in the selected picture to lift it out as a picture of its own, or to
     *  keep only it as a cutout, §14.50. */
    void magicGrab();
    /** The shared half of Magic Eraser and Magic Expand: @a pixels in place of
     *  @a objectId's picture, embedded, with @a also run inside the same undo
     *  entry @a undoName. */
    bool replacePicturePixels(const QString &objectId, const QImage &pixels,
                              const QString &undoName, const std::function<void()> &also);
    /** replacePicturePixels() without the undo entry, for a caller that is
     *  already inside one: false with @a error said when it could not. */
    bool putPicturePixels(const QString &objectId, const QImage &pixels, const QString &undoName,
                          QString *error);
    /** Edit ▸ Edit in PAINTcanvas…, and §9.17's button: hand the selected
     *  picture to the editor §14.26 names and take the saved result back.
     *
     *  The Python app's own round trip (`pagecreator.py:12467`), and the one
     *  item of its eight that §8 of the gap audit had no answer for — JAN-356.
     *  Three quarters of it was already here: a linked picture is edited in
     *  place and re-read the way Update Pictures re-reads it, and an embedded
     *  one goes out to a temporary file and comes back embedded. What this
     *  adds is the launch and the watch. */
    void editInPaintCanvas();
    /** Write @a object's embedded picture out to a file the editor can open,
     *  and answer where. Empty when it could not be written. */
    QString pictureEditPath(const Doc::PageObject &object);
    /** The watcher's answer: @a path has been saved in the editor, so put it
     *  back on the page as one undo entry. Deferred, because an editor writes
     *  a file in more than one step and the first of them is a truncation. */
    void pictureEditSaved(const QString &path);
    /** Re-read every linked picture whose file has changed. */
    void updateChangedPictures();

    /** Put the selection on the clipboard, in our own MIME type, and take it
     *  off the page when @a cut. */
    void copyObjects(bool cut);
    /** Put the clipboard's objects on the current page, with fresh ids. */
    void pasteObjects();
    void pastePixels(const QMimeData *data);
    /** Enable or disable the text actions for where the caret is and what is
     *  selected, and put the checkable ones in step with it. */
    void refreshTextActions();
    /** The text frames the text commands act on: the frame being edited, or
     *  the selected text frames. */
    QStringList textFrameTargets() const;

    // --- §9.9: formatting with no caret in the text -----------------------
    /** The stories the three text bars act on: the one being edited, or every
     *  selected textual object's. Distinct from `textFrameTargets()`, which
     *  answers in frames — two frames of one chain are one story, and a
     *  whole-object format has to apply once rather than twice. */
    QStringList textStoryTargets() const;
    /** Apply @a format and name the undo entry @a what. With a caret, this is
     *  `TextEditor::applyCharFormat` and nothing else — the selection, or the
     *  formatting armed for the next character typed. With no caret and a
     *  textual object selected it applies to **the whole story**, which is
     *  `X9`'s reading of §9.9: you pick the object, you pick 36 pt, all of it
     *  goes to 36 pt. Returns false when there is nothing to format.
     *
     *  `TextEditor` cannot answer this on its own — `applyCharFormat` starts
     *  from the caret's selection and there is no caret — but it stays the
     *  path whenever there *is* one, so the caret case keeps exactly one code
     *  path for its undo entry and its style resolution. */
    bool applyTextCharFormat(const Text::CharFormat &format, const QString &what);
    bool applyTextParaFormat(const Text::ParaFormat &format, const QString &what);
    /** Set the paragraph style the same way: over the selection, or over the
     *  whole of every selected object's story. */
    bool setTextParagraphStyle(const QString &style);
    /** Is there anything for the three text bars to format — a caret, or a
     *  selected textual object with words in it? What their arms ask instead of
     *  `caret`. The story has to be non-empty because the three apply paths
     *  above skip an empty one, and a claim that the handler then refuses is
     *  the thing JAN-662 settled this window does not do. */
    bool canFormatText() const;
    /** JAN-1106: the right-click menu's Properties… on text — its font, size,
     *  fill and outline, bold and italic, alignment and line spacing, each
     *  applied as it is changed and each one Undo. Over the whole of the
     *  selected text objects, or the letters selected in the one being
     *  edited. The dialog is `textPropertiesDialog`. */
    void openTextProperties();
    /** What those bars *show*, read from the same place they write to: the
     *  caret's resolved formatting, or the first paragraph of the selected
     *  object's story, which is what the Character panel shows for it. */
    Text::ResolvedChar shownTextChar() const;
    Text::ResolvedPara shownTextPara() const;
    QString shownTextStyle() const;
    /** Fill Format ▸ OpenType Features with the features the font under the
     *  caret — or on the selected text object — actually offers, each ticked
     *  for whether this run asks for it. Rebuilt every time the submenu opens,
     *  because which features exist is a property of the font and the font
     *  changes with the caret. */
    void rebuildOpenTypeMenu(QMenu *menu);
    /** Turn one OpenType feature on or off over the text the caret or the
     *  selection covers, as one named undo entry. */
    void setOpenTypeFeature(const QString &tag, bool on);
    /** Show @a family in the text on the page without changing the
     *  publication — the Fonts panel's in-situ preview on hover (`X9` p. 60).
     *  An empty family puts the real font back. */
    void previewFont(const QString &family);
    /** Paint the loaded formatting onto @a objectId, and onto the paragraph at
     *  @a pagePoint when the object holds text. Does nothing unless the
     *  painter is armed. */
    void applyFormatPainter(const QString &objectId, const QPointF &pagePoint);
    /** Font substitution on open (parity E): the publication names faces this
     *  machine has not got, so each is swapped for the nearest installed one
     *  and the user is told which. Returns how many were substituted. */
    int substituteMissingFonts();
    /** Disable every action nothing is connected to, and say which phase owns
     *  it. Called once the real connections are made. */
    void markUnimplemented();

    void refreshContextToolbar();
    /** True when the selection is exactly the members of one group — which is
     *  when §9.33's Group bar replaces §9.2's object bar. */
    bool isWholeGroupSelected() const;
    /** Give a context-toolbar control the behaviour its row specifies, and say
     *  whether it got one. Everything else stays disabled with the phase that
     *  brings it, which is the rule the menus follow too. */
    bool wireContextControl(const QString &rowId, const QString &label, QWidget *widget);
    /** The stroke and fill group — Line Colour, Line Width, Line Style, the
     *  line endings and their scale, and Fill — shared by every context row
     *  that draws: §9.21's Pencil, §9.22's Pen, §9.23's Straight Line,
     *  §9.24's Smart Shapes and §9.30's Connector (JAN-629). One helper rather
     *  than five copies, because the five rows want the same thing of it:
     *  change what is selected, if anything is, and in either case change what
     *  the tool draws with next.
     *
     *  Returns false for a label it does not own, so an arm can offer it every
     *  control and keep its own. */
    bool wireStrokeAndFillControl(const QString &rowId, const QString &label, QWidget *widget);
    /** Record what building one control of @a rowId came to, for
     *  `contextInertLabels()`. Called at the one place a context control is
     *  built, so the census cannot drift from the window. */
    void noteContextControl(const QString &rowId, const QString &label, bool wired);
    /** §1's `gallery`, for the rows whose gallery is a list of named entries:
     *  lay @a widget out as a strip that fits the 32px context bar, fill it
     *  with @a entries — `{shown name, id}` — pick @a current out, and call
     *  @a chose with the id of whatever is clicked. False when @a widget is
     *  not the list `widgetForControl` builds for a `gallery`, which is what
     *  every other arm's cast means too.
     *
     *  One arm rather than one per row (JAN-628): six gallery controls across
     *  four rows were asking for a combo or for nothing at all, and six copies
     *  of this is how that happened. The galleries that show *artwork* rather
     *  than names — §9.16's Frame Shape, §9.24's Shape, §9.29's Preset Warp,
     *  §9.21/§9.22's Bitmap, §9.34's Profile — build their own items and are
     *  not this.
     *
     *  @a current reads the entry the model holds, and is read again at each click
     *  rather than captured once — see the note on the double-click in the
     *  definition. */
    bool wireGallery(QWidget *widget, const QVector<QPair<QString, QString>> &entries,
                     const std::function<QString()> &current,
                     const std::function<void(const QString &)> &chose);
    void refreshStatusBar();
    /** What this window is showing, with no application name on it: the file
     *  name, or the publication's name when it has never been saved, plus `*`
     *  while it is modified.
     *
     *  Shared by the title bar, which adds the application name after it, and
     *  by the Publications toolbar's chooser, which must not — a switcher
     *  between two open publications that repeats "just a... PAGEdesigner"
     *  on every row says nothing on the rows and buries the part
     *  that differs (JAN-474). */
    QString documentLabel() const;
    void refreshTitle();
    void refreshEditActions();
    /** Put the View menu's toggles back in step with the canvas. */
    void refreshViewActions();
    void showHint(const QString &text);
    /** Put the canvas's live readout on the Hintline — the angle while a
     *  rotate drag turns, the parameter while a shape slider moves (§13.4's
     *  tool feedback, which X9 reports there). @a text empty means the gesture
     *  is over, and the line goes back to the hint it borrowed it from.
     *
     *  Whichever of this and `showHint()` spoke last holds the line. It is
     *  deliberately not a priority: one readout — §13.4's row and column
     *  insertion — reports a *command* and so has no release to clear it, and
     *  a readout that outranked hints would silence every hint after one of
     *  those for the rest of the session. */
    void showDragFeedback(const QString &text);
    /** Bring a Studio panel to the front of its group, and its dock back if it
     *  was hidden — what clicking through to a panel has to do. */
    void showPanel(QWidget *panel);
    /** Connect the View menu's toggles to the canvas's view options. */
    void connectViewOptions();

    // --- the output (section J, `P8`; MainWindowOutput.cpp) --------------
    /** The File menu's Preflight, Print, Print/PDF Preview, the five exports,
     *  Collect for Output and Send by Email, and the Canva import. Its own
     *  method for the same reason the text, object, picture, content and
     *  colour ones are: a menu's worth of commands is its own subject. */
    void connectOutputActions();
    /** §14.21, shown beside the page rather than over it so an issue can be
     *  clicked through to and then fixed. */
    void showPreflight();
    /** §14.22, and the run that follows it. */
    void printDialog();
    /** Send @a job to the printer it names. Returns false having said why. */
    bool runPrint(const Out::Job &job);
    /** §14.27's mode: the canvas is swapped out for the preview. */
    void enterPrintPreview(const Out::Job &job);
    void leavePrintPreview();
    bool isPreviewing() const;
    /** §14.23. */
    void publishPdfDialog();
    /** File ▸ Export ▸ As Picture, and §9.17's Export as Picture button: the
     *  options, then one file name — the selection, or the page when nothing
     *  is selected. The one handler for `file.export.picture` (JAN-1050). */
    void exportPictureDialog();
    void exportEbookDialog();
    void exportEpsDialog();
    void exportForCanvaDialog();
    void importFromCanvaDialog();
    void collectForOutputDialog();
    void sendByEmail();
    /** The job the dialogs open on: the publication's own imposition, the
     *  bleed it has, and press marks when it is a CMYK job. */
    Out::Job defaultJob() const;

    // --- assets, templates and the way in (section K, `P9`; MainWindowApp.cpp)
    /** The Help menu, the Startup Assistant, the three asset browsers, the
     *  Options dialog, the Resource Manager, BookPlus, the Window menu, the
     *  workspace layouts and the Insert items section E left to this phase.
     *  Its own method for the same reason the text, object, picture, content,
     *  colour and output ones are: a menu's worth of commands is its own
     *  subject. */
    void connectAppActions();
    /** Wire §11.1 group 4's three asset browsers. `buildStudio()` builds
     *  them with the other eighteen panels; this is a separate pass only
     *  because their connects reach for actions and dialogs that do not exist
     *  until the menus are up (JAN-509). */
    void wireAssetPanels();
    /** Bring the panel @a id to the front of whichever group holds it. */
    void raisePanel(const QString &id);
    /** Put every Studio group back on the side §11.1 gives it if a restored
     *  layout left it with none — the migration JAN-509's group 4 needs for a
     *  profile whose saved blob predates it. */
    void migrateDockAreas();
    /** Put the Insert and View items this phase owns in step with what is
     *  selected and what is open. */
    void refreshAppActions();

public:
    /** §14.1. Shown at launch when the preference says so, and from File ▸
     *  Startup Assistant and Help ▸ Welcome Screen — and from File ▸ New from
     *  Template, which is the same surface opened on @a route "Templates".
     *  Returns false when the user closed it without choosing. */
    bool showStartupAssistant(const QString &route = QString());
    /** Act on what the Startup Assistant was told: open the file, make the
     *  publication, import the template. Separate from the dialog so a test
     *  can drive it — the dialog is modal, and a choice nothing can act on
     *  outside a modal loop is a choice nothing can measure. */
    bool startFrom(const StartupAssistant::Choice &chosen);
    /** Open the Assets browser on @a category — Insert ▸ Asset, and the
     *  Studio's own way in. */
    void showAssets(Asset::Category category = Asset::Category::Graphics);
    void showGallery(Asset::GalleryCategory category = Asset::GalleryCategory::Logos);
    void showHowTo(const QString &topicId = QString());
    /** What How To would turn to for a left click on @a widget at @a global
     *  (JAN-1003 e): the topic for a Tools rail tool or flyout member, a Studio
     *  tab or panel, a menu-bar title or a menu command — null for anything
     *  else, the page included, so a click there keeps the topic. Public for
     *  the test. */
    Asset::HowToPlace howToPlaceAt(QWidget *widget, const QPoint &global) const;
    /** How To is the left column's open tab, whatever the layout last saved
     *  (JAN-1003 e). Leaves a How To panel the person closed closed. */
    void openHowToTab();
    /** §14.26, on @a page when one is named. */
    void showOptions(const QString &page = QString());
    /** The menu bar's Create with AI (JAN-994): the prompt box, and then the
     *  layout it returns built as ordinary objects, as one undo step. */
    void createWithAi();
    /** Apply the preferences to this window — the unit, the snapping
     *  tolerance, the hint bar, the crosshair. Called after the dialog and at
     *  construction. */
    void applyPreferences();

    /** Put the picture saved at @a path back into @a objectId as one undo
     *  entry, embedding it again when @a wasEmbedded. The operation half of
     *  Edit in PAINTcanvas, with the launch and the watch left out.
     *
     *  Public because the test drives it: the window's own route to here
     *  starts another application, which a test suite must not do, and the
     *  thing worth pinning is what happens to the document and to the undo
     *  stack rather than whether `startDetached()` works. */
    bool reimportEditedPicture(const QString &objectId, const QString &path,
                               bool wasEmbedded);
    /** Put @a erased — Magic Eraser's result, at the picture's own size — in
     *  place of @a objectId's pixels as one "Magic Eraser" undo entry. The
     *  picture keeps its frame, pan, zoom, crop and filters, and comes back
     *  embedded: a linked original on disk is never written over. Public for
     *  the same reason as the one above — the dialog is modal and the model
     *  is 208 MB, and what is worth pinning is the document and the undo. */
    bool applyMagicEraser(const QString &objectId, const QImage &erased);
    /** Put @a grown — Magic Expand's result, @a added pixels bigger than the
     *  picture on each side — in place of @a objectId's pixels as one "Magic
     *  Expand" undo entry. The frame grows by the new strips, at the scale the
     *  picture is shown at, and the picture is placed so that what was on the
     *  page stays exactly where it was. Embedded, as Magic Eraser's is. */
    bool applyMagicExpand(const QString &objectId, const QImage &grown, const QMargins &added);
    /** Put @a bigger — Upscale's result — in place of @a objectId's pixels as
     *  one "Upscale" undo entry. The picture stays exactly the size and place
     *  it was on the page, with more pixels in it. Embedded, as Magic
     *  Eraser's is. */
    bool applyUpscale(const QString &objectId, const QImage &bigger);
    /** Magic Grab's Lift Out, as one "Magic Grab" undo entry: @a objectId's
     *  pixels become @a filled (the object gone, the hole filled in), and a
     *  copy of the picture holding only @a piece (the object, transparent
     *  round it, at the picture's own size) goes just above it, exactly
     *  where the object was. When the picture has no turn, shear, flip,
     *  shape, crop outline or filters, the copy's frame is closed in round the
     *  object (and what the old frame hid stays hidden). Both are embedded.
     *  The copy is selected, and its id is put in @a liftedId. */
    bool applyMagicGrab(const QString &objectId, const QImage &piece, const QImage &filled,
                        QString *liftedId = nullptr);
    /** Magic Grab's Use as Cutout, as one "Cutout" undo entry: @a mask (the
     *  picture's own size, 255 for the object) becomes the picture's cutout,
     *  in Cutout's Object mode, so Cutout's brushes can adjust it after. */
    bool applyGrabCutout(const QString &objectId, const QImage &mask);

    /** A workspace layout: apply one, and take the current arrangement as
     *  one. Public because the test drives them. */
    void applyWorkspaceLayout(const QString &name);
    QString workspaceLayout() const { return m_workspaceLayout; }

    /** The version `saveState()` is stamped with for the window remembered
     *  between runs. Raise it when a change to the docks would make an old
     *  arrangement come back wrong: `restoreState()` then refuses the old
     *  blob and the window opens in its default arrangement instead.
     *
     *  2 since JAN-1104, which put Appearance at the top of the right-hand
     *  column: every arrangement saved before it has Document there, and
     *  restoring one would keep from Jan the very change he asked for. A
     *  layout he saved by name under View ▸ Workspace is not this blob and
     *  is still restored exactly as he saved it. */
    static constexpr int kWindowStateVersion = 2;
    /** Put the window back the size, place and arrangement it was closed in
     *  (JAN-981). False, with the window untouched, when there is nothing
     *  remembered or Qt cannot read what is — and an unreadable one is
     *  forgotten. Before `show()`, so the window does not open and then jump. */
    bool restoreLastWindow();

    /** Reopen the publications the last session had open. Returns how many
     *  windows it made. */
    int restoreLastSession();
    /** Offer whatever a run that did not close cleanly left behind. Returns
     *  how many were reopened. */
    int offerRecovery();
    /** Write this window's recovery copy now, whatever the timer is doing.
     *  Returns the copy's path. The test drives it; so does Save, which
     *  clears it. */
    QString writeRecoveryCopy();

    /** Create with AI (docs/CARRY-OVER.md §1): make a picture from @a prompt
     *  and put it where §9.17's Replace Picture would put one — into the
     *  selected picture frame, or on the page when no frame is selected.
     *  Returns the object's id, or empty with the sentence to show in
     *  @a error.
     *
     *  The prompt is a parameter and the failure comes back rather than being
     *  shown, so that the test drives the whole route — both ways in — with no
     *  dialog and no network. `createPictureWithAiDialog()` is the three lines
     *  that ask for the prompt and show the message. */
    QString createPictureWithAi(const QString &prompt, QString *error = nullptr);

    /** The Studio groups' own chrome — §12.1's float and §12.2's side, in
     *  §11's group order. The GUI test drives the real buttons through these: a
     *  `findChildren` sweep over a QDockWidget cannot tell the side button from
     *  the float button, and a test that clicks the wrong one proves nothing
     *  (JAN-333). */
    const QList<StudioDock *> &studioDocks() const { return m_studioDocks; }
    /** `StudioDock::fitColumns()` on this window, after the layout has
     *  settled — the next turn of the event loop. */
    void fitStudioColumnsSoon();
    /** The group of that name, or null. */
    StudioDock *studioDock(const QString &group) const;
    /** The canvas and its two rulers as one widget — what §12.1's floats and
     *  §12.1's float is laid over and clamped to — a child of it rather than
     *  a window of its own (JAN-269). */
    QWidget *canvasArea() const { return m_canvasArea; }

    /** §11.1 group 4's three, for the test. */
    AssetsPanel *assetsPanel() const { return m_assetsPanel; }
    GalleryPanel *galleryPanel() const { return m_galleryPanel; }
    HowToPanel *howToPanel() const { return m_howToPanel; }
    TemplatesPanel *templatesPanel() const { return m_templatesPanel; }
    /** Whether the panel @a id is on its group's tab strip, for the test.
     *
     *  These three used to be asked `overlay->isVisible()`, which is the one
     *  thing that stopped working when JAN-509 made them docked tabs: a tab is
     *  "visible" by being *on the strip*, and the dock around it is shown or
     *  hidden as a whole. */
    bool isPanelVisibleForTest(const QString &id) const { return isPanelVisible(id); }

    /** Every open window, oldest first — what the Window menu acts on. */
    static QList<MainWindow *> openWindows();

    /** A picture of @a surface — "window", "startup", "assets", "gallery" or
     *  "howto" — for `--screenshot`. A null image for a name that is not one
     *  of those.
     *
     *  Here rather than in a test because a screenshot is a thing a person
     *  asks the application for: for a review, a report, or the collection's
     *  site. It works offscreen, which is the point. */
    QImage screenshot(const QString &surface);
    /** Replace the publication for a screenshot: like `adopt()` but it does
     *  not ask to save, because there is nothing to lose and nobody to ask. */
    void adoptForScreenshot(Doc::Publication *publication) { adopt(publication); }
    /** One of the How To panel's pictures (JAN-998): @a target, as
     *  Asset::HowToShot spells it, staged in this window and cropped, with the
     *  thing to click ringed. A null image, and why in @a error, when the
     *  target names something this window has not got — which is what makes
     *  a picture list that has drifted from the application a failing test
     *  rather than a stale picture. `--howto-shots` and the test both call it;
     *  HowToShots.cpp. */
    QImage howToShot(const QString &target, QString *error = nullptr);
    /** The User Guide's pictures of this window (JAN-1121): with @a part
     *  empty, the whole window with a page open and every one of
     *  Asset::windowParts() outlined and numbered in that order; with a part's
     *  id, that part on its own. A null image, and why in @a error, for a part
     *  this window has not got or is not showing. HowToShots.cpp. */
    QImage guideShot(const QString &part = QString(), QString *error = nullptr);
    /** Insert ▸ Credits…'s Place as Text (JAN-1097): every online picture's
     *  and icon's credit, in a text frame along the foot of the current
     *  page's margins. Returns the frame's id, or empty when there are no
     *  credits. */
    QString placeCredits();

    /** Glass (JAN-1129). Whether this window is see-through and wearing glass
     *  right now: it was made see-through when it was built (the setting was
     *  on, on a Wayland desktop, not photographing), the setting is still on,
     *  the desktop says it is frosting it, and nothing is photographing it.
     *  Anything short of all four is today's solid look. */
    bool glassActive() const { return m_glassActive; }
    /** Why glass is or is not showing, in a few words. */
    QString glassWhy() const;
    /** What the Glass switch shows (JAN-1132): greyed out with a reason where
     *  glass cannot work on this run or this desktop, otherwise the stored
     *  setting — with a note when it is on and waits for the next start. */
    App::Glass::Switch glassSwitch() const;
    /** The Glass switch, flipped: store it and apply it in every window. */
    void setGlassWanted(bool on);
    /** Keeps the desktop's last answer for the next start (JAN-1152). */
    void rememberFrost();

private:
    /** Put glass on or take it off to match `glassActive()`'s four conditions. */
    void applyGlass();
    /** Around every picture this window takes of itself: a photograph has no
     *  desktop behind it, so it is always taken solid. Counted, because one
     *  picture can be taken inside another. */
    void holdSolid(bool hold);
    /** Paint the glass surfaces again, after the backdrop changed how solid
     *  the sheet is (JAN-1131). */
    void repaintGlass();
    /** Match View ▸ Appearance ▸ Glass to `glassSwitch()`. */
    void refreshGlassSwitch();
    QAction *m_glassSwitch = nullptr;
    QAction *m_glassNote = nullptr;
    App::Glass::FrostWatch *m_frost = nullptr;
    App::Glass::BackdropWatch *m_backdrop = nullptr;
    bool m_glassActive = false;
    int m_solidHolds = 0;

    void saveAsTemplate();
    void insertAsset();
    void insertCredits();
    void insertGalleryItem();
    void insertDateAndTime();
    void insertUserDetail(const QString &field);
    void insertVariable(const QString &name);
    /** Insert ▸ Footnote… and Insert ▸ Endnote… (§14.43), and §9.12's Insert
     *  Note. Edits the note the caret is already on rather than adding a
     *  second mark beside it. */
    void insertNote(bool endnote);
    void insertSymbol();
    void insertCrossReference();
    /** Tools ▸ Update Object Default and Save Defaults: the selected object's
     *  appearance becomes what a new one starts with (`X9` p. 20). */
    void updateObjectDefault();
    void saveDefaults();
    /** Rebuild the Insert ▸ User Detail, Insert ▸ Variable, Tools ▸ Launch
     *  Another just a… App, View ▸ Workspace and Window ▸ Open Publications
     *  submenus, which are built from something that changes. */
    void rebuildAppMenus();
    /** Put @a text where the caret is, or into a new artistic-text object in
     *  the middle of the margins when nothing is being edited — which is how
     *  X9's Insert items behave. */
    bool insertTextHere(const QString &text, const QString &undoName);

    void newPublication();
    void openDialog();
    void importPagePlus();
    void placePdf();
    void insertPicture();
    /** Ask for a picture file and check it can be read, saying why not if it
     *  cannot. Empty when cancelled or unreadable; @a pixels is its size. */
    QString choosePictureFile(QSize *pixels);
    void publicationSetupDialog();
    /** File ▸ Resize Publication (§14.44, JAN-1082): this publication at
     *  another size, or a copy of it at that size in a new window. */
    void resizePublicationDialog();
    /** Text ▸ Translate Publication… (§14.51, JAN-1095): a copy of this
     *  publication with every story, note, table cell and alt text in
     *  another language, in a new window, and the frames whose text no
     *  longer fits listed. */
    void translatePublicationDialog();
    /** After a save: keep what was just written as a version of this
     *  publication, and prune (JAN-1096). Never fails the save. */
    void keepVersion();
    /** File ▸ Version History… (§14.52, JAN-1096): every kept version of
     *  this publication, and Restore opens one as a copy in a new window. */
    void versionHistoryDialog();
    void addRecent(const QString &path);
    void rebuildRecentMenu();

    /** Replace the publication the window shows. Takes ownership. */
    void adopt(Doc::Publication *publication);

    QHash<QString, QAction *> m_actions;
    /** Ids whose action is wired to something that works. */
    QSet<QString> m_implemented;
    /** What the `wire()` helpers have connected, and what they connected
     *  again: see wiredTwice(). */
    QSet<QString> m_wired;
    QStringList m_wiredTwice;
    void noteWired(const QString &id)
    {
        if (m_wired.contains(id))
            m_wiredTwice << id;
        m_wired.insert(id);
    }
    /** Which phase owns an unimplemented action, from the parity document's
     *  section tags — used for the tooltip. */
    QString phaseFor(const QString &id) const;
    /** The menu action a toolbar control with this label is the same command
     *  as, so the two share one action rather than two connections. */
    QAction *actionForControl(const QString &label) const;
    /** Give the ruler corner the icon and tooltip of the cursor now in use. */
    void refreshRulerCorner();
    /** Put the current page's notes in the field, unless they are already. */
    void refreshPageNotes();

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;

    CanvasView *m_canvas = nullptr;
    Ruler *m_hRuler = nullptr;
    Ruler *m_vRuler = nullptr;
    /** The square between the rulers: the mouse/crosshair switch (JAN-992). */
    RulerCorner *m_rulerCorner = nullptr;
    QWidget *m_canvasArea = nullptr;
    /** The canvas and §14.27's preview, one at a time. The preview is a mode
     *  rather than a window (UI spec §14.27), so it replaces the canvas in
     *  the central widget rather than floating over it. */
    QStackedWidget *m_centre = nullptr;
    QWidget *m_pageNotesRow = nullptr;
    QPlainTextEdit *m_pageNotes = nullptr;
    /** Set while refreshPageNotes() fills the field, so filling it is not
     *  taken for typing. */
    bool m_fillingNotes = false;
    QPointer<Presenter> m_presenter;
    PrintPreview *m_preview = nullptr;
    QPointer<OutputDialogs::PreflightDialog> m_preflight;

    QToolBar *m_standardBar = nullptr;
    QToolBar *m_attributesBar = nullptr;
    QToolBar *m_arrangeBar = nullptr;
    QToolBar *m_publicationsBar = nullptr;
    QHash<QString, PanelSite> m_panelSites;
    QToolBar *m_contextBar = nullptr;
    /** §8.1, JAN-476: the context bar is hidden while it would be §9.1's
     *  publication bar. View ▸ Toolbars ▸ Context takes it off the selection's
     *  hands — once a person has said whether they want the row, it stays
     *  where they put it. */
    bool m_contextBarFollowsSelection = true;
    /** The context row was due to appear or go while a button was down on the
     *  canvas, and waits for the release (JAN-1055). */
    bool m_contextBarDeferred = false;
    /** The control census for §8-§10, by row id: every label the wiring claimed
     *  as the row was built. Accumulated for the life of the window — a row is
     *  rebuilt on every selection change, and what one build claims is what any
     *  build of it claims, so the set only grows. */
    QHash<QString, QSet<QString>> m_contextClaimed;
    /** Rows built at least once, so the census can tell "clean" from "never
     *  looked at". */
    QSet<QString> m_contextBuilt;
    QToolBar *m_toolsRail = nullptr;

    QHash<QString, QToolButton *> m_toolButtons;
    QList<class ToolFlyout *> m_toolFlyouts;
    QString m_tool = QStringLiteral("pointer");

    QLabel *m_hintBar = nullptr;
    /** The row the hint bar is carried in. A toolbar and not a dock, because
     *  the dock layout reserves `--region-studio-gap` above whatever is in the
     *  bottom dock area — see `buildStatusBar()` for the measurement. */
    QToolBar *m_hintBarRow = nullptr;
    /** The last hint the Hintline was given, kept so a drag can borrow the
     *  line and hand it back rather than leaving it blank. */
    QString m_hint;
    QHash<QString, QWidget *> m_statusSegments;
    QLabel *m_statusTool = nullptr;
    QLabel *m_statusPointer = nullptr;
    /** Where the pointer last was, in page points, for §13's cursor readout.
     *  Kept here rather than read back off the ruler because the status bar is
     *  rebuilt from the specification and the ruler is not its model. */
    QPointF m_pointerPage;
    bool m_hasPointerPage = false;
    QLabel *m_statusSelection = nullptr;
    QToolButton *m_statusLayer = nullptr;
    QToolButton *m_statusMaster = nullptr;
    QSpinBox *m_statusPage = nullptr;
    QLabel *m_statusPageOf = nullptr;
    QComboBox *m_statusUnits = nullptr;
    /** §13's preflight dot, and whether the last check is still current. */
    QToolButton *m_statusPreflight = nullptr;
    bool m_preflightCurrent = false;
    QComboBox *m_statusZoom = nullptr;
    /** The View mode run — Page, Spread, Booklet — keyed by its name. */
    QHash<QString, QToolButton *> m_statusViewMode;
    /** The three snapping toggles: snap, dynamic guides, lock guides. */
    QHash<QString, QToolButton *> m_statusSnap;

    QHash<QString, QWidget *> m_panels;
    PagesPanel *m_pagesPanel = nullptr;
    /** JAN-1028: refilled on every right-click; kept so it is a child of the
     *  window the hint sweep can reach. */
    QMenu *m_canvasMenu = nullptr;
    LayersPanel *m_layersPanel = nullptr;
    PreflightPanel *m_preflightPanel = nullptr;
    ImagesPanel *m_imagesPanel = nullptr;
    /** One picture handed to an outside editor by Edit in PAINTcanvas. */
    struct PictureEdit
    {
        QString objectId;
        /** Embedded when it went out, so it comes back embedded: the round
         *  trip must not quietly turn a self-contained publication into one
         *  that links to a file in /tmp. */
        bool wasEmbedded = false;
        /** What the editor is called, so the hint on the way back names the
         *  application the person was just in. */
        QString editorName;
    };
    /** The pictures out at an editor, by the path being watched. Kept for the
     *  life of the window because a person may edit, save, look, and save
     *  again — which is two undo entries and not one, the same as doing it
     *  twice by hand. */
    QHash<QString, PictureEdit> m_pictureEdits;
    QFileSystemWatcher *m_pictureEditWatcher = nullptr;
    /** Where an embedded picture goes out to: one directory under the
     *  session's temporary folder, made on the first edit and removed with
     *  the window. A temporary file and not the shared Pictures folder,
     *  because the publication keeps the bytes — the file is a courier. */
    QString m_pictureEditDir;
    CharacterPanel *m_characterPanel = nullptr;
    ParagraphPanel *m_paragraphPanel = nullptr;
    TextStylesPanel *m_textStylesPanel = nullptr;
    FontsPanel *m_fontsPanel = nullptr;
    TransformPanel *m_transformPanel = nullptr;
    AlignPanel *m_alignPanel = nullptr;
    InkColourPanel *m_colourPanel = nullptr;
    SwatchesPanel *m_swatchesPanel = nullptr;
    LinePanel *m_linePanel = nullptr;
    InkTransparencyPanel *m_transparencyPanel = nullptr;
    StylesPanel *m_stylesPanel = nullptr;
    SchemesPanel *m_schemesPanel = nullptr;
    ChartDataPanel *m_chartDataPanel = nullptr;
    ChartsPanel *m_chartsPanel = nullptr;
    /** §11.3's Story panel — the bottom dock's live galley onto whatever story
     *  the caret is in. The same widget §14.5's window holds, because a
     *  preview that laid the text out its own way would be a third answer to
     *  "where does this line break". */
    StoryPanel *m_storyPanel = nullptr;
    /** §14.5's window, made on the first Edit Story and kept. A `QPointer`
     *  because it is a top-level window the person may close, and a closed
     *  one is deleted on close rather than hidden — a hidden window that is
     *  still showing a story of a publication that has since been closed is
     *  exactly the dangling the `QPointer` makes visible. */
    QPointer<StoryEditorWindow> m_storyEditor;

    // --- section K's surfaces (`P9`) --------------------------------------
    AssetsPanel *m_assetsPanel = nullptr;
    GalleryPanel *m_galleryPanel = nullptr;
    HowToPanel *m_howToPanel = nullptr;
    TemplatesPanel *m_templatesPanel = nullptr;
    /** §12's Studio groups, in the order §11 lists them. */
    QList<StudioDock *> m_studioDocks;
    bool m_studioFitted = false; // fitColumns() has had its first-show run
    /** The autosave timer, and the key this window's recovery copy is kept
     *  under — stable for the life of the window, so two unsaved
     *  publications cannot overwrite one another's copy. */
    QTimer *m_autosave = nullptr;
    QString m_recoveryKey;
    QString m_workspaceLayout;
    /** The arrangement "Default" restores: taken once, before anything has
     *  been dragged, because a built-in layout is a preset and not a blob. */
    QByteArray m_defaultState;
    /** The object a new one takes its appearance from — Tools ▸ Update Object
     *  Default (`X9` p. 20). */
    Doc::PageObject m_objectDefault;
    bool m_hasObjectDefault = false;
    /** View ▸ Previous Zoom's memory. A menu item's, not the canvas's. */
    double m_previousZoom = 0.0;

    // --- the Format Painter (X9 new feature) ------------------------------
    /** Armed, and what it is carrying: the object formatting of the object it
     *  was picked up from, and the character and paragraph formatting of the
     *  text. It stays armed until it is dismissed, which is what makes it
     *  worth having. */
    bool m_painterArmed = false;
    Doc::PageObject m_painterObject;
    bool m_painterHasObject = false;
    Text::CharFormat m_painterChar;
    Text::ParaFormat m_painterPara;
    QString m_painterStyle;
    bool m_painterHasText = false;

    /** The story the Fonts panel is previewing a face in, and what it looked
     *  like before. A preview is not an edit: it never goes through undo and
     *  it does not leave the publication modified. */
    QString m_previewStoryId;
    Text::Story m_previewBefore;
    bool m_previewWasModified = false;
};
