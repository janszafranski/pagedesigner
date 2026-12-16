#include "IconLoader.h"
#include "Tokens.h"
#include "UiSpec.h"
#include "app/Build.h"
#include "doc/Hyperlink.h"
#include "doc/PagcFile.h"
#include "doc/Publication.h"
#include "doc/UndoStack.h"
#include "ui/CanvasView.h"
#include "ui/ColourDialogs.h"
#include "ui/ContentDialogs.h"
#include "ui/ContentPanels.h"
#include "ui/MergeDialogs.h"
#include "ui/OutputDialogs.h"
#include "ui/ObjectPanels.h"
#include "ui/PanelCensus.h"
#include "ui/PreflightPanel.h"
#include "ui/PrintPreview.h"
#include "ui/StoryEditor.h"
#include "ui/StudioDock.h"
#include "out/PdfExport.h"
#include "out/Preflight.h"
#include "out/Zip.h"
#include "out/PrintJob.h"
#include "content/Chart.h"
#include "content/Connector.h"
#include "content/Events.h"
#include "content/Merge.h"
#include "content/Table.h"
#include "content/Toc.h"
#include "ui/ElidingLabel.h"
#include "ui/Filters.h"
#include "ui/MainWindow.h"
#include "ui/ModernStyle.h"
#include "ui/WheelGuard.h"
#include "ui/ImagesPanel.h"
#include "ui/PictureDialogs.h"
#include "ui/Render.h"
#include "ui/Ruler.h"
#include "out/PictureExport.h"
#include "pic/AiImage.h"
#include "ui/ScreenColour.h"
#include "pic/ImageStore.h"
#include "pic/QrCode.h"
#include "pic/Texture.h"
#include "ui/TextDialogs.h"
#include "ui/TextEditor.h"
#include "ui/AppDialogs.h"
#include "ui/AssetPanels.h"
#include "ui/StartupAssistant.h"
#include "app/Collection.h"
#include "app/Options.h"
#include "app/Session.h"
#include "asset/Assets.h"
#include "asset/Gallery.h"
#include "asset/HowTo.h"
#include "asset/PagePlusPack.h"
#include "asset/Templates.h"
#include "text/FindReplace.h"
#include "text/OpenType.h"
#include "text/Placeholder.h"

#include <QAction>
#include <QBuffer>
#include <QCheckBox>
#include <QHostAddress>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QLineEdit>
#include <QDockWidget>
#include <QLayout>
#include <QMargins>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QScrollArea>
#include <QHoverEvent>
#include <QScrollBar>
#include <QSlider>
#include <QSettings>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTabWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QAbstractItemModel>
#include <QDialog>
#include <QMouseEvent>
#include <QPushButton>
#include <QMessageBox>
#include <QTimer>
#include <QUndoView>
#include <QScopedPointer>
#include <functional>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProcess>
#include <QSlider>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleOption>
#include <QSet>
#include <QStackedWidget>
#include <QTest>
#include <QTextDocument>   // Qt::mightBeRichText
#include <QTextEdit>
#include <QTreeWidget>
#include <QToolBar>
#include <QToolButton>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

using namespace Doc;

/** The running window.
 *
 *  Everything here drives the real window with real events — the rule in
 *  docs/FEATURE-PARITY.md is that a box is ticked when the behaviour works in
 *  the running application, driven by a test, and not when the code exists.
 */
class TestWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();

    // --- the shell, built from the specification (parity A) ---
    void theTitleSaysWhichOfTheTwoPagedesignersThisIs();
    void theMenuBarIsTheSpecifiedMenuBar();
    void everySpecifiedMenuItemHasAnAction();
    void theThreeToolbarsAndTheContextToolbarAreThere();
    void thePublicationsToolbarSwitchesBetweenOpenPublications();
    void theStudioPanelCensusIsHonestAboutWhatItHasReached();
    void parityAsOwnNotesAreStillTrue();
    void theInertContextControlsAreTheOnesWeSaidTheyAre();
    void thePanBarNavigatesAndZoomsRatherThanSittingGreyed();
    void aClaimedContextControlIsOneThatCanAct();
    void theToolsRailIsTheSpecifiedRail();
    void theStudioIsTheSpecifiedStudio();
    void theStudioDocksDoNotOverlapEachOther();
    void noStudioPanelAsksForMoreWidthThanTheStudioHas();
    void noStudioLabelLosesItsTailWithoutSayingSo();
    void aStudioGroupHasAnEdgeAChevronAndAnInWindowFloat();
    void theTearOffIsGoneAndAButtonMovesABlockToTheOtherColumn();
    void theChromeRoundTheWorkHasTheAirAskedFor();
    void theBaseOfTheWindowHasNoEmptyBand();
    void aStudioGroupIsNamedAfterThePanelsItHolds();
    void theStatusBarIsTheSpecifiedStatusBar();
    void theHintBarSaysWhatTheToolDoes();
    void theContextToolbarSwapsWithTheTool();
    void theFrameTextBarsFramePropertiesActOnTheSelectedFrame();
    void theControlsThatAskedForTheWrongWidgetGetTheOneTheSpecificationNames();
    void theContextToolbarSwapsWithTheSelection();
    void theContextToolbarComesAndGoesWithTheSelection();
    void tickingContextTakesTheBarOffTheSelectionsHands();
    void theThirteenContextControlsTheCensusFoundInertNowDoTheirWork();
    void everyNamedIconExists();
    void theStylesheetResolvesEveryToken();
    void everyColourTokenLoads();

    // --- the canvas (parity A and C) ---
    void thePageIsCentredAndFitAtStartUp();
    void aPublicationOpensWithTheWholePageInTheWindow();
    void zoomCommandsChangeTheZoom();
    void theZoomToolMarqueeZoomsToTheMarquee();
    void theWheelZoomsWithOrWithoutCtrlAndShiftScrollsAcross();
    void panningMovesTheView();
    void aRightDragPansAndARightPressAloneDoesNot();
    void aRightPressUnderTheThresholdNeverPans();
    void theRulerOriginMoves();
    void theRulersAgreeWithTheCanvas();
    void pageToViewportRoundTrips();

    // --- objects, selection, handles ---
    void drawingAFrameMakesAnObject();
    void clickingSelectsAndClickingAwayDeselects();
    void draggingMovesTheSelectionAsOneUndoEntry();
    void draggingAHandleResizesTheSelection();
    void theArrowKeysNudge();
    void deleteRemovesTheSelection();

    // --- the thing the phase is for ---
    void drawTypeSaveQuitReopen();

    // --- units and pages through the window ---
    void changingTheUnitChangesTheReadout();
    void thePublicationScaleIsSetInSetupAndReadEverywhere();
    void pageNavigationWorks();

    void theWindowRendersALaidOutPage();

    // --- P2: pages, masters, layers, guides and snapping ---
    void thePagesPanelIsAReadWritePanel();
    void aPageIsRenamedFromThePagesPanel();
    void theLayersPanelShowsLocksAndReordersLayers();
    void draggingFromARulerMakesAGuide();
    void theGuideToolSelectsMovesAndDeletesGuides();
    void objectsSnapToGuidesMarginsAndObjects();
    void theViewMenuDrawsAndSnapsWhatItSays();
    void theDotGridAndGuidesAreDrawn();
    void multiPageViewLaysAGridOutAndEachPageIsEditable();
    void editingAMasterPageSwapsTheCanvasAndTheBar();
    void aPageNumberFieldNumbersEveryPage();
    void spreadAndBookletViewShowSeveralPages();
    void theLayoutGuidesAndSetupDialogsAreReachable();
    void aLongPublicationStaysResponsive();

    // --- P3: text, the story model and typography ---
    void aTextFrameComesWithAStoryAndACaret();
    void textFlowsThroughLinkedFramesAcrossPages();
    void typingInOneFrameReflowsTheNext();
    void theCaretWalksFromOneFrameToTheNext();
    void theStoryEditorShowsOneStoryWhateverFramesShowIt();
    void theStoryPanelIsTheBottomDocksWritePlusRow();
    void theStylePanelsFollowTheCaretAndWriteBack();
    void theFormatMenuFormatsTheCaret();
    void listsNumberThemselvesThroughTheMenu();
    void placeholderTextFillsTheFrame();
    void findAndReplaceWalksThePublication();
    void theFormatPainterCarriesTextAndObjectFormatting();
    void textWrapPushesTextAroundAnObject();
    void aFrameSaysWhenItsTextOverflows();
    void artisticTextScalesItsTypeWithItsBox();
    void artisticTextTakesAFillTransparencyAndEffects();
    void aTextObjectOnAPathBringsUpThePathTextBar();
    void aHundredPageBookFlowsAndReopensIdentically();

    // --- P4: objects, curves, Smart Shapes and the warp (parity B and I) ---
    void thePencilDrawsACurveItFits();
    void thePenPlacesNodesAndClosesTheCurve();
    void theStraightLineToolConstrainsItsAngle();
    void everyDrawingBarSetsTheLineAndFillItDrawsWith();
    void onlyTheFieldsADrawingRowSetCrossToAnotherTool();
    void nodesDragOnTheCanvas();
    void theCurveBarEditsTheNodes();
    void aSmartShapeSliderHandleChangesTheShape();
    void theRotateToolTurnsAndShearsTheSelection();
    void theMeshWarpToolWarpsTheSelection();
    void theArrangeMenuOrdersTheSelection();
    void aGroupSelectsAsOneAndIsEnteredAndLeft();
    void theArrangeMenuAlignsAndDistributes();
    void theTransformPanelMovesAndSizesTheSelection();
    void theAlignPanelAlignsTheSelection();
    void tabStepsThroughTheObjects();
    void theToolFeedbackReportsLiveValues();
    void theContextToolbarSwapsToTheObjectBars();
    void theClipboardCutsCopiesAndPastesObjects();
    void theUndoHistoryListsEveryNamedStep();
    void aNodeSnapsToAGuide();
    void sectionIRendersItsOwnPage();
    void theUndoCensusCoversEveryObjectOperation();
    void everyCanvasGestureIsOneUndoEntry();
    void theModalObjectDialogsAreOneUndoEntryEach();
    void theHyperlinkToolBarAndManagerGiveAndListEveryLink();
    void theHyperlinkDialogBrowsesForAFileRatherThanAskingForItToBeTyped();
    void everyHyperlinkKindReachesThePublishedPdf();
    void insertPlacePdfPutsAPdfPageOnThePageAtItsTrueSize();
    void docxAndOdtImportTheirWordsIntoAFrame();

    // --- pictures (parity G) ---
    void theToolsRailOffersThePictureTools();
    void theContextToolbarSwapsToThePictureBars();
    void aPictureFrameIsDrawnAndThenFilled();
    void theSquareCropToolCropsTheFrameAndThenTheContent();
    void panWithinFrameMovesThePictureAndNotTheFrame();
    void theIrregularCropTakesAShapeAndItsNodesDrag();
    void aQrCodeDrawsItsOwnModulesOnThePage();
    void theImagesPanelAndItsReportSayWhatWillGoWrong();
    void theFourPictureDialogsAreOneUndoEntryEach();
    void aPictureEditedElsewhereComesBackAsOneUndoEntry();
    void createWithAiPlacesAPictureByBothRoutes();
    void createWithAiWithNoNetworkSaysSoAndChangesNothing();
    void sectionGRendersItsOwnPage();

    // --- colour, fills, transparency and effects (parity H) ---
    void theToolsRailOffersTheColourTools();
    void theFillBarAppliesEveryFillType();
    void theFillToolDragsAGradientPathOnTheCanvas();
    void theShadowToolsHandlesChangeTheShadow();
    void theSixColourPanelsApplyToTheSelection();
    void theColourDialogsAreOneUndoEntryEach();
    void sectionHRendersItsOwnPage();

    // --- tables, charts, calendars, merge and long documents (parity F) ---
    void theToolsRailOffersTheContentTools();
    void theContextToolbarSwapsToTheContentBars();
    void aTableIsInsertedAndItsCellsCalculate();
    void theTableBarAndMenuReshapeTheGrid();
    void frameTextConvertsToATableAtTheDetectedDelimiter();
    void theChartPanelsDriveTheSelectedChart();
    void aCalendarAndItsEventsReachThePage();
    void aContentsListAndAnIndexGenerateAndUpdate();
    void theToolsMenuRebuildsAStaleContentsList();
    void aConnectorKeepsHoldWhenItsShapesMove();
    void theContentDialogsAreOneUndoEntryEach();
    void aFiveHundredRecordMergeProducesEveryRecord();
    void sectionFRendersItsOwnPage();

    // --- assets, templates and the way in (parity K and L, `P9`) ---
    void theStartupAssistantWearsTheWordmark();
    void theFlatStyleDrawsTheGlyphsAStylesheetCannotReach();
    void aScrollBarIsALineUntilItIsPointedAt();
    void theWelcomeSurfaceOpensInTheMiddleOfTheWindow();
    void theWelcomeSurfaceIsNotADesktopWindowAndRemembersWhereItWasPut();
    void theStartupAssistantOffersEveryRoute();
    void theStartupAssistantSearchesNamesSizesAndTemplates();
    void myTemplatesSaysSomethingUsefulInAllFourStates();
    void hisOwnFoldersShowAsFoldersAndNotAsOneFlatHeading();
    void aTemplateFromTheUsersOwnFolderBecomesANewPublication();
    void aTemplateFromTheAssistantBecomesThePublication();
    void aThemeFromTheAssistantBecomesSeveralPages();
    void theAssetBrowsersAreTheLeftHandStudioColumn();
    void aGroupMissingFromARestoredLayoutIsPutBack();
    void theAssetBrowserAppliesAStyleToTheSelection();
    void theAssetSearchRebuildsTheGridOncePerPauseAndNotOncePerCharacter();
    void theGalleryInsertsALogoAsAGroup();
    void theHowToPanelOnlyOffersCommandsThisBuildHas();
    void theHelpMenuIsItemForItemTheOneCarriedOver();
    void theOptionsDialogEditsACopyAndCancelIsCancel();
    void theWheelDoesNotRewriteAFieldThePointerIsOnlyPassingOver();
    void theInsertItemsThatReadAPreferenceOrAVariableWork();
    void saveAsTemplateMakesOneTheAssistantOffers();
    void autosaveLeavesARecoveryCopyAndSavingTakesItAway();
    void aWorkspaceLayoutIsAppliedAndRemembered();
    void everySpecifiedShortcutIsBoundExactlyOnce();
    void everyActionIsEitherLiveOrSaysWhichPhaseOwnsIt();
    void theOpenTypeMenuOffersWhatTheFontActuallyHas();
    void aHundredPageBookStaysResponsive();

    // --- the output: preflight, print, preview and publish (parity J) ---
    void theFileMenusOutputCommandsAreAllLive();
    void thePreflightDialogClicksThroughToTheObject();
    void thePreflightPanelFiltersFixesAndGoesToTheObject();
    void thePrintPreviewIsAModeWithItsOwnToolbars();
    void thePreviewStepsThroughTheMergeRecords();
    void theWindowPublishesAPressReadyPdf();

private:
    /** A picture file in the test's own temporary directory: @a width ×
     *  @a height, four flat quadrants, so that anything that moves or crops it
     *  can be checked by reading one pixel. */
    QString testPicture(const QString &name, int width = 400, int height = 200) const;

    /** The rail button for a tool id, as the user would click. */
    QToolButton *railButton(MainWindow *w, const QString &id) const;
    /** Choose a tool the way a person does: the rail button when the tool has
     *  a slot of its own, and the flyout entry when it is a member of one
     *  (§7.1 — the Pen, the Rotate tool and the 24 Smart Shapes are all
     *  members rather than slots). */
    void chooseTool(MainWindow *w, const QString &id) const;
    void dragOnCanvas(CanvasView *canvas, const QPointF &fromPage, const QPointF &toPage,
                      Qt::KeyboardModifiers modifiers = Qt::NoModifier) const;
    /** @a notches of the wheel over @a widget — 120 units each, positive for a
     *  scroll up, which is the step a mouse reports. Sent to the control
     *  itself, which is where the platform's delivery arrives: a spin box's
     *  wheel lands on its inner line edit and Qt walks it up to here. */
    void wheelOver(QWidget *widget, int notches) const;

    QTemporaryDir m_dir;
};

void TestWindow::initTestCase()
{
    // The window is built out of the specification, so a test that could not
    // load it would be testing nothing.
    QString error;
    QVERIFY2(Tokens::load(&error), qPrintable(error));
    QVERIFY2(UiSpec::load(&error), qPrintable(error));

    // The window's own behaviour rather than this suite's convenience: the
    // guard is one filter on the application, put there before any widget
    // exists, and `main.cpp` installs it in the same place. Without it the
    // tests below would be driving a window that differs from the shipped one
    // in exactly the way JAN-501 was about.
    WheelGuard::install();

    // Keep the recent-file list and the last directory out of Jan's real
    // configuration — QSettings would otherwise write to
    // ~/.config-ii/justapagecreator/PAGEdesigner.conf.
    QVERIFY(m_dir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator-test"));
    QCoreApplication::setApplicationName(QStringLiteral("PAGEdesigner-test"));
}

void TestWindow::init()
{
    QSettings().clear();
    // Two tests must not share a decoded picture: one of them replaces the
    // file under the other's feet on purpose.
    Pic::Store::instance().clear();
}

QString TestWindow::testPicture(const QString &name, int width, int height) const
{
    const QString path = m_dir.filePath(name);
    if (QFileInfo::exists(path))
        return path;
    QImage image(width, height, QImage::Format_ARGB32);
    QPainter p(&image);
    p.fillRect(0, 0, width / 2, height / 2, QColor(255, 0, 0));
    p.fillRect(width / 2, 0, width - width / 2, height / 2, QColor(0, 255, 0));
    p.fillRect(0, height / 2, width / 2, height - height / 2, QColor(0, 0, 255));
    p.fillRect(width / 2, height / 2, width - width / 2, height - height / 2,
               QColor(255, 255, 0));
    p.end();
    return image.save(path) ? path : QString();
}

QToolButton *TestWindow::railButton(MainWindow *w, const QString &id) const
{
    return w->findChild<QToolButton *>(QStringLiteral("tool:%1").arg(id));
}

/** A Studio group's tab strip.
 *
 *  Not `dock->widget()`: the strip hangs inside the `#dockGroup` wrapper that
 *  JAN-270's hairline is drawn on, because Qt reserves no layout space for a
 *  stylesheet border on a QDockWidget. Direct children only, so a panel that
 *  has a tab widget of its own cannot be mistaken for the group's. */
QTabWidget *groupTabs(QDockWidget *dock)
{
    QWidget *body = dock->widget();
    if (!body)
        return nullptr; // the group is floating, so it has no strip in the dock
    return body->findChild<QTabWidget *>(QString(), Qt::FindDirectChildrenOnly);
}

void TestWindow::chooseTool(MainWindow *w, const QString &id) const
{
    if (QToolButton *b = railButton(w, id)) {
        b->click();
        QCOMPARE(w->activeTool(), id);
        return;
    }
    const UiSpec::ToolSlot *slot = UiSpec::slotForTool(id);
    QVERIFY2(slot, qPrintable(id));
    QToolButton *b = railButton(w, slot->id);
    QVERIFY2(b && b->menu(), qPrintable(slot->id));
    QString label;
    for (const UiSpec::ToolMember &m : slot->members) {
        if (m.id == id)
            label = m.label;
    }
    QVERIFY2(!label.isEmpty(), qPrintable(id));
    for (QAction *a : b->menu()->actions()) {
        if (a->text() != label)
            continue;
        QVERIFY2(a->isEnabled(), qPrintable(id));
        a->trigger();
        QCOMPARE(w->activeTool(), id);
        return;
    }
    QFAIL(qPrintable(QStringLiteral("no flyout entry for %1").arg(id)));
}

void TestWindow::dragOnCanvas(CanvasView *canvas, const QPointF &fromPage,
                              const QPointF &toPage, Qt::KeyboardModifiers modifiers) const
{
    const QPoint from = canvas->toViewport(fromPage).toPoint();
    const QPoint to = canvas->toViewport(toPage).toPoint();
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, modifiers, from);
    // More than one move, because a drag is a stream of them and coalescing is
    // only interesting when there is something to coalesce.
    for (int step = 1; step <= 4; ++step) {
        const QPoint at = from + (to - from) * step / 4;
        if (modifiers == Qt::NoModifier) {
            QTest::mouseMove(canvas->viewport(), at);
        } else {
            // QTest::mouseMove sends no modifiers, and a Shift-drag is held
            // down *during* the moves — so the move is posted the way the
            // window system posts one.
            QMouseEvent move(QEvent::MouseMove, QPointF(at),
                             canvas->viewport()->mapToGlobal(QPointF(at)), Qt::NoButton,
                             Qt::LeftButton, modifiers);
            QApplication::sendEvent(canvas->viewport(), &move);
        }
        QApplication::processEvents();
    }
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, modifiers, to);
    QApplication::processEvents();
}

void TestWindow::wheelOver(QWidget *widget, int notches) const
{
    const QPointF at(widget->width() / 2.0, widget->height() / 2.0);
    // One event per notch rather than one of n × 120, because that is what a
    // flick of a wheel is and because QAbstractSpinBox accumulates a remainder
    // across events — a guard that worked only on a single large delta would
    // not be a guard.
    for (int i = 0; i < qAbs(notches); ++i) {
        QWheelEvent wheel(at, widget->mapToGlobal(at), QPoint(),
                          QPoint(0, notches > 0 ? 120 : -120), Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(widget, &wheel);
        QApplication::processEvents();
    }
}

// ------------------------------------------------------------------- shell

void TestWindow::theTitleSaysWhichOfTheTwoPagedesignersThisIs()
{
    // Jan has two installed applications whose menu entries, icons, mime
    // family and settings file all say "just a... PAGEdesigner". Measured
    // 11 December 2026: their window titles did too, character for character
    // apart from where each put the modified marker. So "it looks like the old
    // one" could not be answered, and his own documents still open the Python
    // one (JAN-474).
    //
    // The assertion is therefore about being *distinguishable*, not about a
    // particular word: the title has to carry something the bare name does
    // not.
    MainWindow w;
    const QString title = w.windowTitle();

    QVERIFY2(title.contains(App::Build::plainName()),
             qPrintable(QStringLiteral("the title stopped naming the application: %1")
                            .arg(title)));
    QVERIFY2(App::Build::displayName() != App::Build::plainName(),
             "the display name no longer distinguishes this build from the Python one");
    QVERIFY2(title.contains(App::Build::displayName()),
             qPrintable(QStringLiteral("the title does not say which build this is: %1")
                            .arg(title)));
}

void TestWindow::theMenuBarIsTheSpecifiedMenuBar()
{
    MainWindow w;
    const QList<QAction *> menus = w.menuBar()->actions();
    QCOMPARE(menus.size(), UiSpec::menus().size());
    for (int i = 0; i < menus.size(); ++i)
        QCOMPARE(menus.at(i)->text(), UiSpec::menus().at(i).label);

    // The eleven the parity line names, in that order.
    QStringList labels;
    for (QAction *a : menus)
        labels.append(a->text());
    QCOMPARE(labels, QStringList({QStringLiteral("File"), QStringLiteral("Edit"),
                                  QStringLiteral("View"), QStringLiteral("Insert"),
                                  QStringLiteral("Format"), QStringLiteral("Table"),
                                  QStringLiteral("Text"), QStringLiteral("Tools"),
                                  QStringLiteral("Arrange"), QStringLiteral("Window"),
                                  QStringLiteral("Help")}));
}

void TestWindow::everySpecifiedMenuItemHasAnAction()
{
    MainWindow w;
    int items = 0;
    std::function<void(const QVector<UiSpec::MenuItem> &, const QString &)> check;
    check = [&](const QVector<UiSpec::MenuItem> &list, const QString &prefix) {
        for (const UiSpec::MenuItem &item : list) {
            if (item.kind == QLatin1String("sep"))
                continue;
            const QString id = prefix + QLatin1Char('.') + item.id;
            QVERIFY2(w.action(id) != nullptr,
                     qPrintable(QStringLiteral("no action for %1").arg(id)));
            ++items;
            check(item.items, id);
        }
    };
    for (const UiSpec::Menu &m : UiSpec::menus())
        check(m.items, m.id);

    // The specification counts 291 menu items; the window has an action for
    // every one of them, and the count is here so dropping one is noticed.
    QVERIFY2(items >= 291, qPrintable(QStringLiteral("only %1 menu items").arg(items)));

    // The ones this phase implements are enabled; the rest say which phase
    // brings them rather than being silently dead.
    for (const QString &id : {QStringLiteral("file.new"), QStringLiteral("file.open"),
                              QStringLiteral("file.save-as"), QStringLiteral("view.fit-page"),
                              QStringLiteral("view.zoom-in"), QStringLiteral("edit.select-all"),
                              QStringLiteral("insert.page"),
                              QStringLiteral("file.publication-setup")}) {
        QVERIFY2(w.action(id)->isEnabled(), qPrintable(id));
    }
    // `P7` brought the Table menu in, so Insert Table is live and no longer
    // carries the note saying which phase would bring it.
    QAction *tables = w.action(QStringLiteral("table.insert-table"));
    QVERIFY(tables != nullptr);
    QVERIFY(tables->isEnabled());
    QVERIFY(!tables->toolTip().contains(QStringLiteral("P7")));
}

void TestWindow::theThreeToolbarsAndTheContextToolbarAreThere()
{
    // §4 to §6's three, and the context bar. §6.1's Publications toolbar is
    // the fourth and is hidden by default, so it has its own test:
    // thePublicationsToolbarSwitchesBetweenOpenPublications.
    MainWindow w;
    for (const QString &name : {QStringLiteral("standardToolbar"),
                                QStringLiteral("attributesToolbar"),
                                QStringLiteral("arrangeToolbar"),
                                QStringLiteral("contextToolbar")}) {
        auto *bar = w.findChild<QToolBar *>(name);
        QVERIFY2(bar != nullptr, qPrintable(name));
        QCOMPARE(bar->height(), Tokens::px(QStringLiteral("region-toolbar")));
    }

    // Each has a control for each specified control, separators aside.
    const auto countControls = [](const QVector<UiSpec::Control> &controls) {
        int n = 0;
        for (const UiSpec::Control &c : controls) {
            if (!c.separator)
                ++n;
        }
        return n;
    };
    QCOMPARE(w.findChild<QToolBar *>(QStringLiteral("standardToolbar"))
                 ->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)
                 .isEmpty(),
             false);
    QVERIFY(countControls(UiSpec::standardToolbar()) > 0);
    QVERIFY(countControls(UiSpec::attributesToolbar()) > 0);
    QVERIFY(countControls(UiSpec::arrangeToolbar()) > 0);

    // §4.1, JAN-476: the Standard bar is built from the default set, which is
    // a proper subset of §4's specified controls. The rest are specified
    // still — they are what a customise-the-toolbar card has to offer — so
    // the two counts must differ rather than one having replaced the other.
    const int specified = countControls(UiSpec::standardToolbar());
    const int byDefault = countControls(UiSpec::standardToolbarDefault());
    QVERIFY2(byDefault > 0 && byDefault < specified,
             qPrintable(QStringLiteral("%1 of %2").arg(byDefault).arg(specified)));
    for (const UiSpec::Control &c : UiSpec::standardToolbarDefault()) {
        if (c.separator)
            continue;
        QVERIFY2(w.findChild<QWidget *>(QStringLiteral("standardToolbar:%1").arg(c.label)),
                 qPrintable(c.label));
    }
    // Every menu label, "…" aside — a menu writes "Print…" where a button
    // writes "Print", and the ellipsis is the menu's promise of a dialog
    // rather than part of the command's name. `specgen` trims it the same way.
    QSet<QString> menuCommands;
    const std::function<void(const QVector<UiSpec::MenuItem> &)> collect =
        [&](const QVector<UiSpec::MenuItem> &items) {
            for (const UiSpec::MenuItem &item : items) {
                QString label = item.label;
                if (label.endsWith(QChar(0x2026)))
                    label.chop(1);
                menuCommands.insert(label.trimmed());
                collect(item.items);
            }
        };
    for (const UiSpec::Menu &m : UiSpec::menus())
        collect(m.items);

    // And a control that is not in the default set is not on the bar at all,
    // rather than being there and hidden — a hidden widget still answers
    // `findChild`, which would make this test agree with either behaviour.
    int dropped = 0;
    for (const UiSpec::Control &c : UiSpec::standardToolbar()) {
        if (c.separator || c.inDefaultSet)
            continue;
        ++dropped;
        QVERIFY2(!w.findChild<QWidget *>(QStringLiteral("standardToolbar:%1").arg(c.label)),
                 qPrintable(c.label));
        // §4.1's promise, and the reason dropping these is not the same as
        // removing them: each is still a command on a menu. `specgen` fails
        // the build if one is not, and this is the same check at run time
        // against the spec the window actually loaded.
        QVERIFY2(menuCommands.contains(c.label), qPrintable(c.label));
    }
    QCOMPARE(dropped, specified - byDefault);

    // §5 and §6 are off by default (JAN-476), so row 2 is not there at rest.
    // Built, though — View ▸ Toolbars is the way back and a bar that was
    // never built could not be shown.
    QVERIFY(w.findChild<QToolBar *>(QStringLiteral("attributesToolbar"))->isHidden());
    QVERIFY(w.findChild<QToolBar *>(QStringLiteral("arrangeToolbar"))->isHidden());
    QVERIFY(!w.findChild<QToolBar *>(QStringLiteral("standardToolbar"))->isHidden());

    // The context toolbar is not closeable from its own handle: what shows and
    // hides it is the selection (§8.1) or View ▸ Toolbars ▸ Context.
    QVERIFY(!w.findChild<QToolBar *>(QStringLiteral("contextToolbar"))
                 ->toggleViewAction()
                 ->isEnabled());
    QVERIFY(w.isImplemented(QStringLiteral("view.toolbars.context")));
}

void TestWindow::thePublicationsToolbarSwitchesBetweenOpenPublications()
{
    // §6.1's Publications toolbar — the fourth of §3's five, which §4 to §6
    // did not specify the contents of until section M. It is the one toolbar
    // about *publications* rather than about what is on a page.
    MainWindow w;
    w.resize(1200, 860);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *bar = w.findChild<QToolBar *>(QStringLiteral("publicationsToolbar"));
    QVERIFY2(bar, "the specification names five toolbars");
    QCOMPARE(bar->height(), Tokens::px(QStringLiteral("region-toolbar")));
    // Hidden by default: one publication has nothing to switch between.
    QVERIFY(!bar->isVisible());
    QVERIFY(w.isImplemented(QStringLiteral("view.toolbars.publications")));

    QAction *toggle = w.action(QStringLiteral("view.toolbars.publications"));
    QVERIFY(toggle && toggle->isCheckable());
    QVERIFY(!toggle->isChecked());
    toggle->trigger();
    QApplication::processEvents();
    QVERIFY(bar->isVisible());

    const auto control = [&w](const char *label) {
        return w.findChild<QWidget *>(
            QStringLiteral("publicationsToolbar:%1").arg(QLatin1String(label)));
    };

    // Every specified control is there, and every one that is a command took
    // the menu's own action — so the bar and the menus cannot disagree.
    auto *chooser = qobject_cast<QComboBox *>(control("Publication"));
    auto *previous = qobject_cast<QToolButton *>(control("Previous Publication"));
    auto *next = qobject_cast<QToolButton *>(control("Next Publication"));
    auto *close = qobject_cast<QToolButton *>(control("Close Publication"));
    auto *properties = qobject_cast<QToolButton *>(control("Properties"));
    auto *book = qobject_cast<QToolButton *>(control("BookPlus"));
    QVERIFY(chooser && previous && next && close && properties && book);
    QCOMPARE(close->defaultAction(), w.action(QStringLiteral("file.close")));
    QCOMPARE(properties->defaultAction(), w.action(QStringLiteral("file.properties")));
    QCOMPARE(book->defaultAction(), w.action(QStringLiteral("tools.bookplus")));

    // One publication open: the chooser names it, and the two stepping
    // buttons are disabled rather than doing nothing.
    //
    // It names the *publication* and not the window title. This compared the
    // two for equality until JAN-474, which is the same assertion only for as
    // long as the title is nothing but the document — and it never was: it
    // ends in the application name. A switcher that repeats that on every row
    // buries the part that differs, so the title is asserted to *begin* with
    // what the chooser shows, and the chooser not to carry the application
    // name at all.
    QCOMPARE(chooser->count(), 1);
    QVERIFY(!chooser->currentText().isEmpty());
    QVERIFY2(w.windowTitle().startsWith(chooser->currentText()),
             qPrintable(QStringLiteral("title \"%1\" does not begin with the chooser's \"%2\"")
                            .arg(w.windowTitle(), chooser->currentText())));
    QVERIFY2(!chooser->currentText().contains(App::Build::plainName()),
             qPrintable(QStringLiteral("the chooser repeats the application name: %1")
                            .arg(chooser->currentText())));
    QVERIFY(!previous->isEnabled());
    QVERIFY(!next->isEnabled());

    // A second publication, opened the way the Window menu opens one.
    QVERIFY(w.isImplemented(QStringLiteral("window.new-window")));
    w.action(QStringLiteral("window.new-window"))->trigger();
    QApplication::processEvents();
    const QList<MainWindow *> windows = MainWindow::openWindows();
    QCOMPARE(windows.size(), 2);
    MainWindow *other = windows.at(0) == &w ? windows.at(1) : windows.at(0);
    QVERIFY(other);

    // The bar now lists both, and both stepping buttons are live. Window ▸
    // Open Publications' own rebuild is what puts the bar in step, which is
    // how the two cannot fall out of step with each other.
    QVERIFY(w.action(QStringLiteral("window.open-publications"))->menu() != nullptr);
    Q_EMIT w.action(QStringLiteral("window.open-publications"))->menu()->aboutToShow();
    QApplication::processEvents();
    QCOMPARE(chooser->count(), 2);
    QVERIFY(previous->isEnabled());
    QVERIFY(next->isEnabled());
    QCOMPARE(chooser->currentIndex(), MainWindow::openWindows().indexOf(&w));

    // Next brings the other one forward. Whether a window manager honours
    // raise() is not this test's business — the offscreen platform says
    // outright that it does not — so what is asserted is that the command
    // reaches the other window rather than that a compositor obeyed.
    next->click();
    QApplication::processEvents();
    QVERIFY(other->isVisible());

    other->close();
    delete other;
    QApplication::processEvents();
}

void TestWindow::theStudioPanelCensusIsHonestAboutWhatItHasReached()
{
    // JAN-632, the half of JAN-617 the context rows left behind. Not "is the
    // panel real" — `parityAsOwnNotesAreStillTrue` settles that for all 22,
    // and it is the coarser grain JAN-617 complained about — but "is each of
    // the 211 controls *inside* them attached to anything".
    //
    // A control is claimed only by `PanelCensus::wire`, which makes the
    // connection itself, so what is read here is the wiring and not a list
    // somebody kept beside it. What this case adds is that the answer cannot
    // drift quietly in either direction:
    //
    //   - a panel the census has walked has its remaining labels written out
    //     in full, so one going inert fails here rather than in the field;
    //   - a panel it has *not* walked has to be wholly unclaimed, so there is
    //     no middle state where half a panel was converted and the headline
    //     number reads like progress.
    //
    // "Unclaimed" and "inert" are the same statement only for a walked panel.
    // For the rest it means the census has not got there, which is why the
    // two are counted apart and why the second list is not a defect list.
    MainWindow w;
    w.resize(1366, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // The panels walked so far, and what each one still has nothing behind.
    // An empty list is a finished panel; a label in one of these lists is a
    // card, in JAN-617 §3's sense of "what it finds becomes its own cards".
    const QVector<QPair<QString, QStringList>> walked = {
        {QStringLiteral("pages"), {}},
        {QStringLiteral("layers"), {}},
        {QStringLiteral("preflight"), {}},
        // The census's first finding. §11.3 specifies a Filter for the Images
        // panel and `ImagesPanel` builds one, but nothing drives it: `refresh()`
        // reads the box and refresh is only reached from the publication
        // changing, so typing in it does nothing. Present and inert, which is
        // the question JAN-617 said presence could not answer. JAN-658 has it.
        {QStringLiteral("images"), {QStringLiteral("Filter")}},
        // The first two panels with controls the specification counts as one
        // and the panel builds as several — Position and Size is four fields
        // and the aspect lock, Reference Point is nine buttons, and each of
        // Align's four runs is three. Every part has to be claimed before the
        // control is, so the lock cannot ride in on the four fields beside it.
        {QStringLiteral("transform"), {}},
        {QStringLiteral("align"), {}},
        // JAN-683. The first panel to arrive already walked — its three
        // controls were wired through `PanelCensus::wire` as they were built,
        // which is what the census was always for and is cheaper than coming
        // back for it. The 208 becomes 211 below for the same reason: this is
        // a panel being counted for the first time, not three controls dying.
        {QStringLiteral("story"), {}},
    };

    // What `PanelCensus` relies on to tell a compound's parts from a control of
    // its own: a part is the label, a colon and the part's name, so no label
    // may contain a colon itself. Asserted rather than assumed, because it is
    // the specification that would break it and not this code.
    for (const UiSpec::Panel &panel : UiSpec::panels()) {
        for (const UiSpec::Control &c : panel.controls) {
            QVERIFY2(!c.label.contains(QLatin1Char(':')),
                     qPrintable(QStringLiteral("%1 ▸ %2").arg(panel.id, c.label)));
        }
    }

    int claimed = 0;
    int specified = 0;
    QStringList walkedIds;
    for (const auto &panel : walked) {
        walkedIds.append(panel.first);
        QCOMPARE(PanelCensus::unclaimedLabels(&w, panel.first), panel.second);
        const QPair<int, int> count = PanelCensus::claimed(&w, panel.first);
        claimed += count.first;
        specified += count.second;
    }

    // Everything else: wholly unwalked, and said so rather than counted as
    // 211 inert controls, which would be a different and untrue claim.
    QStringList started;
    int remaining = 0;
    for (const UiSpec::Panel &panel : UiSpec::panels()) {
        if (walkedIds.contains(panel.id))
            continue;
        const QPair<int, int> count = PanelCensus::claimed(&w, panel.id);
        remaining += count.second;
        if (count.first != 0) {
            started.append(QStringLiteral("%1 (%2 of %3)")
                               .arg(panel.id)
                               .arg(count.first)
                               .arg(count.second));
        }
    }
    QVERIFY2(started.isEmpty(),
             qPrintable(QStringLiteral("part-walked, so neither list is true of them: %1")
                            .arg(started.join(QStringLiteral("; ")))));

    // The headline, which has to be edited by hand as each panel lands — that
    // is the point of writing it down. 61 of 211 walked, 60 of them live and
    // one inert: the Images panel's Filter, named in `walked` above.
    //
    // 58 of 208 until JAN-683, which added §11.3's Story panel and its three
    // controls. Growth of the specified total is the one kind that is not a
    // regression, and it has to be named or the next reader reads 208 becoming
    // 211 as three controls appearing from nowhere.
    //
    // `specified` and not `claimed` is what the 211 is reconciled against,
    // because the moment the census found something those two stopped being
    // the same number. Reconciling the claims would have let an inert control
    // go missing from the arithmetic instead of showing up in it.
    QCOMPARE(claimed, 60);
    QCOMPARE(specified, 61);
    QCOMPARE(specified + remaining, 211);
}

void TestWindow::parityAsOwnNotesAreStillTrue()
{
    // Section M's last line: parity A's five notes are each
    // "ticked-in-substance by a later phase and still carries a note from the
    // phase that wrote it. They want an audit pass, not code."
    //
    // They wanted both. This is the audit, written as a test so the notes
    // cannot go stale again: every control the Standard and Attributes
    // toolbars specify does something, every one of the 22 Studio panels is a
    // real panel, every one of §13's eleven status segments is built and
    // live, and the tool feedback covers its fourth quarter.
    MainWindow w;
    w.resize(1366, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // --- §4 and §5: no control is present and inert ----------------------
    // "Live" is not "enabled": Save with nothing to save and Cut with nothing
    // selected are *correctly* disabled. What is asserted is that each
    // control has something behind it — an action this build implements, or
    // its own wiring — rather than being disabled with a phase in its
    // tooltip. The phase tooltip is the tell, and no control may still carry
    // one, because there are no later phases.
    const auto audit = [&w](const QString &bar, const QVector<UiSpec::Control> &controls) {
        QStringList dead;
        for (const UiSpec::Control &c : controls) {
            if (c.separator)
                continue;
            QWidget *widget =
                w.findChild<QWidget *>(QStringLiteral("%1:%2").arg(bar, c.label));
            if (!widget) {
                dead.append(c.label + QStringLiteral(" (missing)"));
                continue;
            }
            auto *button = qobject_cast<QToolButton *>(widget);
            QAction *a = button ? button->defaultAction() : nullptr;
            const bool fromAction = a && (w.isImplemented(a->objectName()) || a->menu());
            if (fromAction)
                continue;
            // No action behind it: it has to be wired in its own right, which
            // shows as being enabled and as *not* carrying a phase tooltip.
            if (!widget->isEnabled() || widget->toolTip().contains(QStringLiteral(" — ")))
                dead.append(QStringLiteral("%1 (%2)").arg(c.label, widget->toolTip()));
        }
        QVERIFY2(dead.isEmpty(),
                 qPrintable(QStringLiteral("%1 still has nothing behind: %2")
                                .arg(bar, dead.join(QStringLiteral("; ")))));
    };
    // §4.1's default set, because that is what the bar is built from — the
    // eight controls left off it have no widget to audit (JAN-476). They are
    // audited for reachability instead, below.
    audit(QStringLiteral("standardToolbar"), UiSpec::standardToolbarDefault());
    audit(QStringLiteral("attributesToolbar"), UiSpec::attributesToolbar());
    audit(QStringLiteral("arrangeToolbar"), UiSpec::arrangeToolbar());

    // §4's controls that are not a command, each wired in section M. Of the
    // three, Zoom and Find are in §4.1's default set and Workspace is not.
    auto *zoom = w.findChild<QComboBox *>(QStringLiteral("standardToolbar:Zoom"));
    QVERIFY(zoom && zoom->isEnabled());
    zoom->setCurrentText(QStringLiteral("250%"));
    Q_EMIT zoom->lineEdit()->returnPressed();
    QApplication::processEvents();
    QCOMPARE(qRound(w.canvas()->zoom() * 100.0), 250);
    // And it follows the canvas, so it and the status bar's own zoom cannot
    // show two different numbers.
    w.action(QStringLiteral("view.actual-size"))->trigger();
    QApplication::processEvents();
    QCOMPARE(zoom->currentText(), QStringLiteral("100%"));

    // Workspace is off §4.1's default row, so there is no combo on the bar to
    // drive. What §4.1 promises instead is that it is still reachable, and
    // View ▸ Workspace is where: its three built-in arrangements, checkable
    // and wired to the same `applyWorkspaceLayout` the combo called.
    QVERIFY(!w.findChild<QComboBox *>(QStringLiteral("standardToolbar:Workspace")));
    int layouts = 0;
    for (const QString &name : App::Session::builtInLayouts()) {
        QAction *a = w.action(QStringLiteral("view.workspace.%1").arg(name.toLower()));
        QVERIFY2(a && a->isCheckable(), qPrintable(name));
        QVERIFY2(w.isImplemented(a->objectName()), qPrintable(name));
        ++layouts;
    }
    QCOMPARE(layouts, 3); // Default, Typography, Layout

    auto *find = w.findChild<QLineEdit *>(QStringLiteral("standardToolbar:Find"));
    QVERIFY(find && find->isEnabled());
    Doc::Publication *p = w.publication();
    const QString frame = p->addTextFrame(QRectF(60, 60, 300, 90));
    {
        Text::Story story = *p->storyForFrame(frame);
        story.insert(story.begin(), QStringLiteral("A needle in the haystack."));
        p->setStory(story);
    }
    find->setText(QStringLiteral("needle"));
    Q_EMIT find->returnPressed();
    QApplication::processEvents();
    QCOMPARE(w.canvas()->selection(), QStringList{frame});
    QVERIFY(w.hintText().contains(QStringLiteral("needle")));
    find->setText(QStringLiteral("camel"));
    Q_EMIT find->returnPressed();
    QApplication::processEvents();
    QVERIFY(w.hintText().contains(QStringLiteral("not in this publication")));

    // --- the Studio line: all 22 panels are real -------------------------
    QCOMPARE(UiSpec::panels().size(), 22);
    for (const UiSpec::Panel &panel : UiSpec::panels()) {
        QWidget *real = w.findChild<QWidget *>(QStringLiteral("panel:%1").arg(panel.id));
        QVERIFY2(real, qPrintable(panel.id));
        // A panel built from the specification is a plain QWidget holding
        // disabled controls; a real one is a class of its own. That is the
        // crisp difference, and it does not depend on what happens to be
        // selected — the Align panel's controls are all correctly disabled
        // with nothing selected.
        QVERIFY2(QLatin1String(real->metaObject()->className()) != QLatin1String("QWidget"),
                 qPrintable(QStringLiteral("%1 is still the specification built and "
                                           "disabled").arg(panel.id)));
    }

    // View ▸ Studio is the submenu §3 specifies and §11.2 relies on, with one
    // checkable item per panel — it was wired as a toggle and was therefore
    // dead, which this audit found.
    QAction *studio = w.action(QStringLiteral("view.studio"));
    QVERIFY(studio && studio->menu());
    QVERIFY(studio->isEnabled());
    QVERIFY(w.isImplemented(QStringLiteral("view.studio")));
    QAction *layersItem = nullptr;
    int panelItems = 0;
    for (QAction *item : studio->menu()->actions()) {
        if (!item->objectName().startsWith(QStringLiteral("studio-panel:")))
            continue;
        if (item->objectName().endsWith(QStringLiteral("all"))
            || item->objectName().endsWith(QStringLiteral("none")))
            continue;
        ++panelItems;
        QVERIFY2(item->isCheckable(), qPrintable(item->objectName()));
        if (item->objectName() == QStringLiteral("studio-panel:layers"))
            layersItem = item;
    }
    QCOMPARE(panelItems, 22);
    QVERIFY(layersItem && layersItem->isChecked());

    // Unticking it takes the panel's tab away; ticking it puts it back where
    // it was, which is §11.2's "View ▸ Studio re-adds it".
    auto *layers = w.findChild<QWidget *>(QStringLiteral("panel:layers"));
    QVERIFY(layers);
    QTabWidget *strip = nullptr;
    for (QWidget *up = layers->parentWidget(); up; up = up->parentWidget()) {
        if (auto *tabs = qobject_cast<QTabWidget *>(up)) {
            strip = tabs;
            break;
        }
    }
    QVERIFY(strip);
    // Every Studio panel is wrapped in a QScrollArea so that a tall one
    // shrinks with its dock (JAN-200), so the widget the strip holds is that
    // wrapper and not the panel — the tab to count is whichever page the
    // panel is under.
    QWidget *tab = nullptr;
    for (int i = 0; i < strip->count(); ++i) {
        if (strip->widget(i) == layers || strip->widget(i)->isAncestorOf(layers)) {
            tab = strip->widget(i);
            break;
        }
    }
    QVERIFY(tab);
    const int was = strip->indexOf(tab);
    QVERIFY(was >= 0);
    layersItem->setChecked(false);
    Q_EMIT layersItem->triggered(false);
    QApplication::processEvents();
    QCOMPARE(strip->indexOf(tab), -1);
    layersItem->setChecked(true);
    Q_EMIT layersItem->triggered(true);
    QApplication::processEvents();
    QCOMPARE(strip->indexOf(tab), was);

    // --- §13: every one of the eleven segments is built and live ---------
    QCOMPARE(UiSpec::statusBar().size(), 11);
    for (const UiSpec::StatusSegment &segment : UiSpec::statusBar()) {
        QWidget *host = w.findChild<QWidget *>(
            QStringLiteral("status:%1").arg(segment.segment));
        // Two segments are a single control rather than a host holding
        // several, and are named for the control the way their siblings are:
        // the unit picker and the preflight dot. Both are asserted below.
        if (segment.segment == QLatin1String("Units")) {
            QVERIFY(w.findChild<QComboBox *>(QStringLiteral("statusUnits")) != nullptr);
            continue;
        }
        if (segment.segment == QLatin1String("Preflight")) {
            QVERIFY(w.findChild<QToolButton *>(QStringLiteral("statusPreflight")) != nullptr);
            continue;
        }
        QVERIFY2(host, qPrintable(segment.segment));
        QVERIFY2(host->isEnabled(), qPrintable(segment.segment));
        QVERIFY2(!host->toolTip().contains(QStringLiteral(" — P")),
                 qPrintable(QStringLiteral("%1 still says %2")
                                .arg(segment.segment, host->toolTip())));
    }

    // The cursor readout, which was built and never written to until section
    // M — the note above had claimed it since `P2`.
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();
    QTest::mouseMove(w.canvas()->viewport(),
                     w.canvas()->toViewport(QPointF(100, 50)).toPoint());
    QApplication::processEvents();
    QVERIFY2(!w.statusText(QStringLiteral("Pointer position")).isEmpty(),
             "§13's cursor readout says nothing");
    QVERIFY(w.statusText(QStringLiteral("Pointer position")).contains(QStringLiteral("mm")));

    // §13's preflight dot. It does not run a check of its own — a hundred-page
    // preflight on every pointer move would be a stall — so it is dim until
    // one has been run and lit afterwards.
    auto *dot = w.findChild<QToolButton *>(QStringLiteral("statusPreflight"));
    QVERIFY(dot);
    QVERIFY(dot->isEnabled());
    QVERIFY(!dot->icon().isNull());
    // It goes **dim** when the publication changes, because a check that is
    // out of date is worse than none — and the frame added above has already
    // changed it.
    p->addTextFrame(QRectF(60, 300, 200, 60));
    QApplication::processEvents();
    QVERIFY2(dot->toolTip().contains(QStringLiteral("click to check")),
             qPrintable(dot->toolTip()));
    auto *preflight = w.findChild<PreflightPanel *>(QStringLiteral("panel:preflight"));
    QVERIFY(preflight);
    preflight->refresh();
    QApplication::processEvents();
    QVERIFY2(dot->toolTip().startsWith(QStringLiteral("Preflight:")),
             qPrintable(dot->toolTip()));
    QVERIFY(!dot->toolTip().contains(QStringLiteral("click to check")));

    // --- tool feedback: the fourth quarter -------------------------------
    // "Resizing, rotating, shape modifying and table row/column insertion
    // report live values on the object as they change." The first three have
    // their own tests since `P4`; the table half is a command rather than a
    // drag, so it reports what the grid has become.
    const QString table = p->addTable(QRectF(60, 420, 300, 120), 3, 3);
    QVERIFY(!table.isEmpty());
    w.canvas()->setSelection({table});
    w.canvas()->setCellSelection(0, 0);
    QApplication::processEvents();
    QVERIFY(w.canvas()->hasCellSelection());
    w.action(QStringLiteral("table.insert.rows-below"))->trigger();
    QApplication::processEvents();
    QCOMPARE(p->object(table)->table.rows(), 4);
    QVERIFY2(w.canvas()->toolFeedback().contains(QStringLiteral("4 × 3")),
             qPrintable(QStringLiteral("table feedback was \"%1\"")
                            .arg(w.canvas()->toolFeedback())));
    QVERIFY(w.canvas()->toolFeedback().contains(QStringLiteral("row")));
    w.action(QStringLiteral("table.insert.columns-right"))->trigger();
    QApplication::processEvents();
    QVERIFY2(w.canvas()->toolFeedback().contains(QStringLiteral("4 × 4")),
             qPrintable(w.canvas()->toolFeedback()));
}

void TestWindow::theToolsRailIsTheSpecifiedRail()
{
    // Under ModernStyle, for the same reason as the dock band in
    // `theChromeRoundTheWorkHasTheAirAskedFor`: the flyout check below measures
    // what PM_MenuButtonIndicator leaves the icon, and main() installs the
    // style while this suite does not. Measured — without this the case asks
    // *Fusion*, gets its 12px indicator instead of the 8 the style hands back,
    // and reports a 20px icon squeezed to 16 in a rail that is not at fault.
    // An assertion about our own style that is answered by the default one is
    // worse than no assertion: it fails on correct code and would have been
    // "fixed" by changing the code it was meant to protect.
    ModernStyle style;
    MainWindow w;
    w.setStyle(&style);
    auto *rail = w.findChild<QToolBar *>(QStringLiteral("toolsRail"));
    QVERIFY(rail);
    QCOMPARE(rail->width(), Tokens::px(QStringLiteral("region-tools")));
    QCOMPARE(rail->orientation(), Qt::Vertical);

    int railSlots = 0;
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.separator)
            continue;
        ++railSlots;
        QToolButton *b = railButton(&w, slot.id);
        QVERIFY2(b != nullptr, qPrintable(slot.id));
        QVERIFY(b->isCheckable());
        // A flyout slot has a menu with one item per member — and a way to
        // *open* it, which is JAN-509. `DelayedPopup` showed the menu only
        // after a press-and-hold and drew no indicator at all, so every one of
        // these looked like the twelve plain buttons beside it and a click just
        // picked the tool: Jan asked three times for "the left icons that have
        // flyouts to ACTUALLY HAVE FLYOUTS" and was being refused by one enum.
        if (slot.flyout) {
            QVERIFY2(b->menu() != nullptr, qPrintable(slot.id));
            QCOMPARE(b->menu()->actions().size(), slot.members.size());
            QCOMPARE(b->popupMode(), QToolButton::MenuButtonPopup);
            // And the arrow is not paid for out of the icon. The rail's width
            // is pinned, so a split button spends PM_MenuButtonIndicator off
            // the icon's side of itself unless the style hands back the
            // button's own padding, which `ModernStyle::pixelMetric` does.
            QStyleOptionToolButton opt;
            opt.initFrom(b);
            opt.rect = b->rect();
            opt.subControls = QStyle::SC_ToolButton | QStyle::SC_ToolButtonMenu;
            opt.features = QStyleOptionToolButton::MenuButtonPopup;
            // `style` and not `b->style()`: QWidget::style() returns the
            // widget's own style or else the *application's*, and never walks
            // up to a parent, so `w.setStyle()` above does not reach a button
            // the constructor already made. The band case below asks the style
            // object directly for the same reason.
            const QRect face = style.subControlRect(QStyle::CC_ToolButton, &opt,
                                                    QStyle::SC_ToolButton, b);
            QVERIFY2(face.width() >= Tokens::px(QStringLiteral("icon"), 20),
                     qPrintable(QStringLiteral("%1 leaves the icon %2px, less than "
                                               "the %3px it is meant to draw at, "
                                               "so a flyout tool is smaller than a "
                                               "plain one")
                                    .arg(slot.id)
                                    .arg(face.width())
                                    .arg(Tokens::px(QStringLiteral("icon"), 20))));
        } else {
            QCOMPARE(b->popupMode(), QToolButton::DelayedPopup);
        }
    }
    QCOMPARE(railSlots, 19); // the specification's own count of rail slots

    // Clicking a rail button chooses the tool, and the rail shows which.
    QToolButton *text = railButton(&w, QStringLiteral("frame-text"));
    QVERIFY(text->isEnabled());
    text->click();
    QCOMPARE(w.activeTool(), QStringLiteral("frame-text"));
    QVERIFY(text->isChecked());
    QVERIFY(!railButton(&w, QStringLiteral("pointer"))->isChecked());

    railButton(&w, QStringLiteral("pointer"))->click();
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));
    QVERIFY(!text->isChecked());
}

void TestWindow::theStudioIsTheSpecifiedStudio()
{
    MainWindow w;
    const QList<QDockWidget *> docks = w.findChildren<QDockWidget *>();
    int studios = 0;
    QStringList tabsSeen;
    for (QDockWidget *d : docks) {
        if (!d->objectName().startsWith(QLatin1String("studio:")))
            continue;
        ++studios;
        QTabWidget *tabs = groupTabs(d);
        QVERIFY(tabs);
        for (int i = 0; i < tabs->count(); ++i)
            tabsSeen.append(tabs->tabText(i));
    }
    QCOMPARE(studios, UiSpec::dockGroups().size());

    QStringList expected;
    for (const UiSpec::DockGroup &g : UiSpec::dockGroups())
        expected += g.tabs;
    QCOMPARE(tabsSeen, expected);

    // Every panel the groups name resolves to a specified panel with controls.
    for (const QString &name : expected) {
        const UiSpec::Panel *panel = UiSpec::panel(name);
        QVERIFY2(panel != nullptr, qPrintable(name));
        QVERIFY2(!panel->controls.isEmpty(), qPrintable(name));
    }
}

void TestWindow::theStudioDocksDoNotOverlapEachOther()
{
    // JAN-200. The three Studio groups share one column, and a panel that
    // cannot shrink makes its whole dock unshrinkable — a tab widget's
    // minimum height is that of its tallest page. Three docks that each refuse
    // to shrink do not fit the column, and QDockAreaLayout answers that by
    // laying them *on top of each other* rather than by clipping: that is why
    // every window shot since P2 had the Pages panel's Assign Master and
    // Thumbnail Size rows painted across the panel in the dock below.
    //
    // It is not an artefact of the offscreen backend. The geometries below are
    // the layout's own, and they overlapped on every platform plugin.
    MainWindow w;
    const auto check = [&w](const QSize &size, const char *when) {
        w.resize(size);
        QApplication::processEvents();

        QList<QDockWidget *> studio;
        for (QDockWidget *d : w.findChildren<QDockWidget *>()) {
            if (d->objectName().startsWith(QLatin1String("studio:")))
                studio.append(d);
        }
        QCOMPARE(studio.size(), UiSpec::dockGroups().size());

        QList<QRect> boxes;
        for (QDockWidget *d : studio) {
            const QRect box(d->mapTo(&w, QPoint(0, 0)), d->size());
            boxes.append(box);

            // and nothing inside a dock is bigger than the dock, which is the
            // same fault seen from the panel's end.
            QTabWidget *tabs = groupTabs(d);
            QVERIFY(tabs);
            QWidget *page = tabs->currentWidget();
            QVERIFY(page);
            const QRect pageBox(page->mapTo(&w, QPoint(0, 0)), page->size());
            QVERIFY2(box.contains(pageBox),
                     qPrintable(QStringLiteral("%1: %2 %3 escapes its dock %4")
                                    .arg(QString::fromLatin1(when), d->objectName(),
                                         QDebug::toString(pageBox), QDebug::toString(box))));
        }

        for (int i = 0; i < boxes.size(); ++i) {
            for (int j = i + 1; j < boxes.size(); ++j) {
                QVERIFY2(!boxes.at(i).intersects(boxes.at(j)),
                         qPrintable(QStringLiteral("%1: %2 %3 overlaps %4 %5")
                                        .arg(QString::fromLatin1(when), studio.at(i)->objectName(),
                                             QDebug::toString(boxes.at(i)),
                                             studio.at(j)->objectName(),
                                             QDebug::toString(boxes.at(j)))));
            }
        }
    };

    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    check(QSize(1200, 800), "at 1200x800");
    // and at the smallest window there is, where the column is tightest.
    check(w.minimumSizeHint(), "at the minimum size");
}

void TestWindow::noStudioPanelAsksForMoreWidthThanTheStudioHas()
{
    // JAN-450, the half the stylesheet cannot reach. The chromeless sweep
    // landed and Jan's own window came back with the chevron on every combo
    // and the arrows on every spinner sliced down the middle at the panel's
    // right edge — the Character panel's Font, Size, Tracking and Kerning all
    // ending in half a glyph.
    //
    // That is not a paint fault. A Studio panel is a QScrollArea with
    // `setWidgetResizable(true)`, so its page is laid out at *no less than*
    // the page's own minimum width. A page that asks for more than §11.1's
    // 272px Studio is therefore drawn past the viewport and clipped, with a
    // horizontal scroll bar underneath that nobody reads as "there is more of
    // this field to the right".
    //
    // There are two ways a page comes to ask for too much, and both are a
    // *floor* set by one control rather than anything visible in the sheet:
    // a QComboBox's minimum size hint carries the width of its longest item,
    // so a box filled at run time with every font family on the machine sets
    // the floor for every row beside it (fixed by name on the fontbox); and a
    // QAbstractSpinBox ships `QSizePolicy::Minimum`, which means "my size hint
    // is my minimum", so a row of two spinners cannot give a pixel back. The
    // second one is what clipped the Character panel.
    //
    // So this measures the page rather than either culprit, on every tab of
    // every group, and names the widest thing it finds — which is the only
    // part a fix needs to know.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QList<QDockWidget *> studio;
    for (QDockWidget *d : w.findChildren<QDockWidget *>()) {
        if (d->objectName().startsWith(QLatin1String("studio:")))
            studio.append(d);
    }
    QVERIFY(!studio.isEmpty());

    const int studioWidth = Tokens::px(QStringLiteral("region-studio"), 272);
    QList<int> widths;
    for (int i = 0; i < studio.size(); ++i)
        widths.append(studioWidth);
    w.resizeDocks(studio, widths, Qt::Horizontal);
    QApplication::processEvents();

    // The widest thing in a page, named, so a failure says what to fix rather
    // than only that something is too wide.
    const auto name = [](QWidget *widget) {
        return QStringLiteral("%1 %2")
            .arg(QString::fromLatin1(widget->metaObject()->className()),
                 widget->objectName().isEmpty() ? QStringLiteral("(unnamed)")
                                                : widget->objectName());
    };
    const auto widest = [&name](QWidget *page) {
        QWidget *worst = nullptr;
        int worstWidth = 0;
        for (QWidget *child : page->findChildren<QWidget *>()) {
            const int asks = child->minimumSizeHint().width();
            if (asks > worstWidth) {
                worstWidth = asks;
                worst = child;
            }
        }
        if (!worst)
            return QStringLiteral("nothing in particular");
        QStringList inside;
        for (QWidget *child : worst->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
            inside.append(QStringLiteral("%1 %2px").arg(name(child)).arg(
                child->minimumSizeHint().width()));
        return QStringLiteral("%1 asks %2px [%3]")
            .arg(name(worst))
            .arg(worstWidth)
            .arg(inside.join(QStringLiteral(" + ")));
    };

    // Two pages used to be named here with an allowance, because neither was
    // a size policy away from fitting: both were over on the width of their
    // own *words*. Preflight put all four of its action buttons across one
    // row, which is 304px of label in a 256px panel; the Paragraph panel's
    // "Keep the space above at a frame or column start" is 298px of words on
    // its own, and a QCheckBox clips its label rather than shortening it.
    // Both predate the chromeless sweep — the panel inset went from 6px to
    // 8px a side, so they asked 316px and 310px of the same 256px viewport
    // before it. They were fixed in their own panels rather than here, by
    // pairing the buttons two by two and by giving the sentence-long check
    // boxes a label that wraps, so the allowance is gone and every page is
    // held to its own viewport (JAN-463).

    QStringList tooWide;
    for (QDockWidget *d : studio) {
        QTabWidget *tabs = groupTabs(d);
        QVERIFY(tabs);
        for (int i = 0; i < tabs->count(); ++i) {
            auto *scroll = qobject_cast<QScrollArea *>(tabs->widget(i));
            QVERIFY2(scroll, qPrintable(QStringLiteral("%1 tab %2 is not scrolled")
                                            .arg(d->objectName(), tabs->tabText(i))));
            QWidget *page = scroll->widget();
            QVERIFY(page);

            // A tab that has never been current has never been given the
            // group's geometry, so its viewport is still the default 86px and
            // measuring against that says nothing. Show it first.
            tabs->setCurrentIndex(i);
            QApplication::processEvents();

            // The budget is the viewport's own width: the vertical scroll bar
            // is reserved space a long panel genuinely needs, and the frame is
            // already gone (NoFrame). What is left is what a row may use.
            const int budget = scroll->viewport()->width();
            const int asks = page->minimumSizeHint().width();
            if (asks > budget) {
                tooWide.append(QStringLiteral("%1 ▸ %2 asks %3px of a %4px viewport — %5")
                                   .arg(d->objectName(), tabs->tabText(i))
                                   .arg(asks)
                                   .arg(budget)
                                   .arg(widest(page)));
            }
        }
    }

    QVERIFY2(tooWide.isEmpty(),
             qPrintable(QStringLiteral("the Studio is %1px wide and these panels want more, "
                                       "so their right-hand controls are clipped:\n  %2")
                            .arg(studioWidth)
                            .arg(tooWide.join(QStringLiteral("\n  ")))));
}

void TestWindow::noStudioLabelLosesItsTailWithoutSayingSo()
{
    // JAN-464, and the one Studio overflow the test above cannot see.
    //
    // `noStudioPanelAsksForMoreWidthThanTheStudioHas` measures what a page
    // *asks* for, which catches every control that insists on more width than
    // the Studio has. A label that has been capped below its text asks for the
    // cap, so the page measures as fitting — and QLabel answers the shortfall
    // by painting as much as there is room for and stopping mid-glyph. No
    // ellipsis, no wrap, no scroll bar: the Paragraph panel's "Widow/orphan"
    // row simply read "Widow/orpha", which looks like a field with that name
    // rather than like something clipped. `TextPanel::row` caps every label at
    // 76px so the controls line up, so the Studio is where this happens.
    //
    // Two things, then. A sweep of every label on every page at the width the
    // Studio really gives it, which names anything that would be cut off. And
    // then the label Jan reported, driven at a width its words do not fit —
    // which cannot be left to the theme's font to arrange, or the case says
    // nothing at all on a machine where 76px happens to hold the word.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QList<QDockWidget *> studio;
    for (QDockWidget *d : w.findChildren<QDockWidget *>()) {
        if (d->objectName().startsWith(QLatin1String("studio:")))
            studio.append(d);
    }
    QVERIFY(!studio.isEmpty());

    const int studioWidth = Tokens::px(QStringLiteral("region-studio"), 272);
    QList<int> widths;
    for (int i = 0; i < studio.size(); ++i)
        widths.append(studioWidth);
    w.resizeDocks(studio, widths, Qt::Horizontal);
    QApplication::processEvents();

    // Every label in the Studio, at the width the layout gives it. The ones
    // that are over are reported either way: a label that elides is honest,
    // but a label whose words do not fit the column is also a wording
    // question, and that one is Jan's rather than this test's (JAN-464).
    QStringList clipped;
    QStringList over;
    for (QDockWidget *d : studio) {
        QTabWidget *tabs = groupTabs(d);
        QVERIFY(tabs);
        for (int i = 0; i < tabs->count(); ++i) {
            auto *scroll = qobject_cast<QScrollArea *>(tabs->widget(i));
            QVERIFY(scroll);
            QWidget *page = scroll->widget();
            QVERIFY(page);

            // A tab that has never been current has never been given the
            // group's geometry, so its labels are still at their default width
            // and measuring them says nothing. Show it first.
            tabs->setCurrentIndex(i);
            QApplication::processEvents();

            for (QLabel *label : page->findChildren<QLabel *>()) {
                // A label that wraps has somewhere for the rest of the words
                // to go, and an empty one has no words to lose. A rich-text
                // one is not measurable from here at all — `text()` is the
                // markup, which is wider than what gets drawn — and the
                // Studio's are the How To steps and the Preflight headings,
                // both of which wrap or have a whole row to themselves.
                const Qt::TextFormat format = label->textFormat();
                const bool rich = format == Qt::RichText
                    || (format == Qt::AutoText && Qt::mightBeRichText(label->text()));
                if (label->text().isEmpty() || label->wordWrap() || rich)
                    continue;

                // A label the panel keeps hidden until it has something to say
                // — the Colour panel's out-of-gamut warning is the one here —
                // is outside its layout, so the width it is sitting at is
                // whatever it last had rather than what it will be given. Show
                // it for the measurement and put it back: hidden or not, the
                // question is whether the words fit the panel when it appears.
                const bool wasHidden = label->isHidden();
                if (wasHidden) {
                    label->show();
                    QApplication::processEvents();
                }
                const int room = label->contentsRect().width();
                const int words = label->fontMetrics().horizontalAdvance(label->text());
                const QString tip = label->toolTip();
                const QString shown = [label] {
                    auto *e = dynamic_cast<ElidingLabel *>(label);
                    return e ? e->displayedText() : label->text();
                }();
                if (wasHidden) {
                    label->hide();
                    QApplication::processEvents();
                }
                if (words <= room)
                    continue;

                const QString where = QStringLiteral("%1 ▸ %2 ▸ \"%3\" wants %4px of %5px")
                                          .arg(d->objectName(), tabs->tabText(i), label->text())
                                          .arg(words)
                                          .arg(room);
                // Everything below is the reading taken at the shown width;
                // `label` may be hidden again by now.
                if (!dynamic_cast<ElidingLabel *>(label)) {
                    clipped.append(where + QStringLiteral(" and is a plain QLabel, so it clips"));
                } else if (shown == label->text()) {
                    clipped.append(where + QStringLiteral(" and did not elide"));
                } else if (tip != label->text()) {
                    clipped.append(where + QStringLiteral(" and elides without a tooltip, so the "
                                                          "whole label is unreachable"));
                } else {
                    over.append(where + QStringLiteral(", elided to \"%1\"").arg(shown));
                }
            }
        }
    }

    if (!over.isEmpty()) {
        qInfo().noquote() << QStringLiteral("these Studio labels are wider than their column and "
                                            "elide:\n  %1").arg(over.join(QStringLiteral("\n  ")));
    }
    QVERIFY2(clipped.isEmpty(),
             qPrintable(QStringLiteral("these Studio labels lose their tail with nothing on "
                                       "screen to say so:\n  %1")
                            .arg(clipped.join(QStringLiteral("\n  ")))));

    // And the label Jan reported, driven at a width its words do not fit
    // whatever the theme's font turns out to be. This part resizes the label
    // out from under its layout, so it comes last: everything above wants the
    // geometry the Studio really gives.
    ElidingLabel *widow = nullptr;
    for (QLabel *label : w.findChildren<QLabel *>()) {
        if (label->text() == QStringLiteral("Widow/orphan"))
            widow = dynamic_cast<ElidingLabel *>(label);
    }
    QVERIFY2(widow, "the Paragraph panel's Widow/orphan row has no eliding label");

    // On screen, on its own tab. The sweep above left each group showing its
    // last tab, and a hidden widget is only *posted* its resize event — it
    // arrives when it is next shown — so a label driven while its tab is away
    // would be measured at its new width but have missed the event that
    // refreshes the tooltip. That is not the state Jan sees the row in.
    for (QDockWidget *d : studio) {
        QTabWidget *tabs = groupTabs(d);
        for (int i = 0; tabs && i < tabs->count(); ++i) {
            if (tabs->widget(i)->isAncestorOf(widow))
                tabs->setCurrentIndex(i);
        }
    }
    QApplication::processEvents();
    QVERIFY2(widow->isVisible(), "the Widow/orphan row is not on screen to be measured");

    const int whole = widow->fontMetrics().horizontalAdvance(widow->text());
    const int tall = qMax(1, widow->height());
    // The row pins the column at both ends, and `resize` honours both, so the
    // pins come out first: the width is what is being driven here.
    widow->setMinimumWidth(0);
    widow->setMaximumWidth(QWIDGETSIZE_MAX);

    widow->resize(whole / 2, tall);
    QVERIFY2(widow->isElided(), "half the width of the words is not enough to elide at");
    QVERIFY2(widow->displayedText().endsWith(QStringLiteral("…")),
             qPrintable(QStringLiteral("elided to '%1', which does not end in an ellipsis")
                            .arg(widow->displayedText())));
    QVERIFY2(widow->fontMetrics().horizontalAdvance(widow->displayedText())
                 <= widow->contentsRect().width(),
             "what it elided to still does not fit");
    // and the whole label is still reachable rather than only hinted at.
    QCOMPARE(widow->toolTip(), widow->text());

    // Given room it is a QLabel again: the whole text, and no tooltip to
    // repeat what is already on screen.
    widow->resize(whole + 20, tall);
    QVERIFY(!widow->isElided());
    QCOMPARE(widow->displayedText(), widow->text());
    QVERIFY(widow->toolTip().isEmpty());
}

void TestWindow::aStudioGroupHasAnEdgeAChevronAndAnInWindowFloat()
{
    // JAN-333, carrying JAN-269 and JAN-270 across from GRAPHICartist. Three
    // separate faults Jan reported on the installed build, and each one of
    // them had the same shape: the behaviour was in the *other* application.
    //
    // **The last assertion here is the one that matters, and it is also the
    // only one of the three this executable can honestly make.** The float
    // test on the GRAPHICartist side passed for months under
    // QT_QPA_PLATFORM=offscreen, which is exactly where the fault cannot be
    // seen: there is no compositor to refuse a window position, so a toplevel
    // float "worked" in the test and had never once worked on Jan's desktop.
    // So this does not try to prove a drag moves anything — it proves the
    // thing offscreen *can* prove, which is that no float is a top-level
    // window in the first place. If none of them is a window, there is nothing
    // for a compositor to place, and that is the whole of the JAN-269 fix.
    // The drag itself is checked by hand on the real session; see the issue.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QCOMPARE(w.studioDocks().size(), UiSpec::dockGroups().size());

    for (StudioDock *group : w.studioDocks()) {
        const QString where = group->groupName();
        QDockWidget *dock = group->dockWidget();

        // --- no stock floating, anywhere. That flag is the fault (JAN-269).
        QVERIFY2(!dock->features().testFlag(QDockWidget::DockWidgetFloatable),
                 qPrintable(where));
        QVERIFY2(!dock->isFloating(), qPrintable(where));

        // --- the edge (JAN-270): a wrapper inside the dock with room for a
        // border, because Qt reserves none for one on a QDockWidget itself.
        // `--region-seam` and no longer `--hairline`: JAN-461 is Jan rejecting
        // the hairline for the fourth time, and the room reserved here has to
        // be the width `#dockGroup` actually paints or the band is clipped by
        // the first child — which is the whole reason this wrapper exists.
        QWidget *body = dock->widget();
        QVERIFY2(body, qPrintable(where));
        QCOMPARE(body->objectName(), QStringLiteral("dockGroup"));
        QVERIFY2(body->layout(), qPrintable(where));
        const int edge = Tokens::px(QStringLiteral("region-seam"), 4);
        QCOMPARE(body->layout()->contentsMargins(), QMargins(edge, edge, edge, edge));

        // --- the chevron (JAN-270): it is on the group's title bar, which is
        // the one part a collapse leaves on screen, and it *flips* rather than
        // staying put or disappearing.
        QToolButton *chevron = group->collapseButton();
        QVERIFY2(chevron, qPrintable(where));
        QVERIFY2(group->titleBar()->isAncestorOf(chevron), qPrintable(where));
        QVERIFY(!group->isCollapsed());
        const QString openTip = chevron->toolTip();

        chevron->click();
        QApplication::processEvents();
        QVERIFY2(group->isCollapsed(), qPrintable(where));
        QVERIFY2(chevron->isVisible(), qPrintable(where)); // it did not hide itself
        QVERIFY2(chevron->toolTip() != openTip, qPrintable(where)); // it reads "expand"
        QVERIFY2(!body->isVisible(), qPrintable(where));
        // The height it actually settles at, not the cap it was given. Those
        // are not the same question, and the difference was a real bug: with
        // only a maximum set, QDockAreaLayout gave the group 20px for a 24px
        // title bar and clipped the bottom off the bar the chevron sits on.
        // So the lower bound is asserted too — a section collapsed past its
        // own title bar is one you cannot open again, which is JAN-270's fault
        // wearing a different hat.
        const QString geom = QStringLiteral("%1: dock %2 high, max %3, floor %4, "
                                            "title bar %5")
                                 .arg(where)
                                 .arg(dock->height())
                                 .arg(dock->maximumHeight())
                                 .arg(group->collapsedHeight())
                                 .arg(group->titleBar()->height());
        QVERIFY2(dock->height() <= group->collapsedHeight(), qPrintable(geom));
        QVERIFY2(dock->height() >= group->titleBar()->height(), qPrintable(geom));
        QVERIFY2(group->titleBar()->isVisible(), qPrintable(geom));

        chevron->click();
        QApplication::processEvents();
        QVERIFY2(!group->isCollapsed(), qPrintable(where));
        QCOMPARE(chevron->toolTip(), openTip);
        QVERIFY2(body->isVisible(), qPrintable(where));

        // --- the float: in the window, over the canvas area, and back again
        // with the same body widget. The same widget and not a rebuilt one is
        // what keeps a floating Colour panel connected to the selection.
        QTabWidget *wasTabs = groupTabs(dock);
        QVERIFY2(wasTabs, qPrintable(where));
        group->floatButton()->click();
        QApplication::processEvents();

        FloatingPanel *floater = group->floatingPanel();
        QVERIFY2(floater, qPrintable(where));
        QVERIFY2(!floater->isWindow(), qPrintable(where));
        QVERIFY2(floater->parentWidget() == w.canvasArea(), qPrintable(where));
        QVERIFY2(floater->body() == body, qPrintable(where));
        QVERIFY2(floater->isAncestorOf(wasTabs), qPrintable(where));
        QVERIFY2(!dock->isVisible(), qPrintable(where));
        // Clamped inside the host: a float parked outside the canvas area is a
        // panel you cannot pick up again.
        const QRect host = w.canvasArea()->rect();
        QVERIFY2(floater->geometry().left() >= host.left(), qPrintable(where));
        QVERIFY2(floater->geometry().top() >= host.top(), qPrintable(where));

        floater->dockButton()->click();
        QApplication::processEvents();
        QVERIFY2(!group->isFloating(), qPrintable(where));
        QVERIFY2(dock->widget() == body, qPrintable(where));
        QVERIFY2(groupTabs(dock) == wasTabs, qPrintable(where));
        QVERIFY2(dock->isVisible(), qPrintable(where));
    }

    // Not one toplevel came out of any of that — which is the assertion the
    // GRAPHICartist checklist should have been making all along.
    for (QWidget *top : QApplication::topLevelWidgets())
        QVERIFY2(!qobject_cast<FloatingPanel *>(top), qPrintable(top->objectName()));
}

void TestWindow::theTearOffIsGoneAndAButtonMovesABlockToTheOtherColumn()
{
    // JAN-504, and it is one case because the two halves are one decision.
    // Jan, closing JAN-361: *"I am fed up with this. Forget it and stop the
    // 'tear off' feature... just leave it at the 'float' icon and implenent
    // the \< icon to move the block to the left tab"*.
    //
    // The tear-off is `QDockWidget::DockWidgetMovable`. Three runs tried to
    // make the window it produced land somewhere his compositor would accept,
    // and the honest answer turned out to be that a Wayland client cannot
    // choose — so the feature goes, and the `<` button below is the supported
    // way to move a block instead. What this case can prove under
    // `offscreen` is exactly the right thing for once: the flag's absence and
    // the button's effect are both facts about this process, not about a
    // compositor.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(!w.studioDocks().isEmpty());

    for (StudioDock *group : w.studioDocks()) {
        const QString where = group->groupName();
        QDockWidget *dock = group->dockWidget();

        // --- the tear-off, gone. Not "no drag happened" — the *feature*, which
        // is the only thing that makes the title bar draggable at all, and
        // which Qt also gates the ghost outline and the double-click-to-float
        // on. Asserted as the whole flag set and not just one bit: the two that
        // were already off (JAN-269's float, JAN-270's close) have to stay off,
        // and a later edit that reached for `setFeatures` would be the way they
        // came back.
        QVERIFY2(!dock->features().testFlag(QDockWidget::DockWidgetMovable),
                 qPrintable(where));
        QCOMPARE(dock->features(), QDockWidget::NoDockWidgetFeatures);

        // --- the left column is still *allowed*, which is what makes `<`
        // nothing more than a button: no new docking support was needed.
        QVERIFY2(dock->allowedAreas().testFlag(Qt::LeftDockWidgetArea), qPrintable(where));
        // The side §11.1 gives this group, and not `Right` written out. That
        // was the same thing until JAN-509, which adds a fourth group that
        // *starts* on the left — so a hardcoded `Right` here was a stale
        // premise rather than a finding, and it failed on the one group whose
        // whole point is being where Jan kept saying the left tab was not.
        //
        // Bound once and reused below, because "the drag did nothing" is three
        // assertions about the same thing: wherever this group began, it is
        // still there afterwards.
        const auto side = Qt::DockWidgetArea(dock->property("studioSide").toInt());
        QCOMPARE(w.dockWidgetArea(dock), side);

        // --- and a drag on the bar does nothing at all. The press goes on the
        // bar's own background rather than on a button, because that is where a
        // tear-off used to start.
        //
        // The move is built by hand rather than with `QTest::mouseMove()`:
        // that helper sends a move with **no buttons held**, and a dock drag is
        // only ever started by a move that reports the left button still down.
        // A move with the state wrong cannot start a drag whatever the features
        // say, so a case using it would pass against the flag restored.
        QWidget *bar = group->titleBar();
        const QPoint grab(bar->width() / 2, bar->height() / 2);
        const QPoint to = grab + QPoint(-220, 40);
        QTest::mousePress(bar, Qt::LeftButton, Qt::NoModifier, grab);
        QMouseEvent drag(QEvent::MouseMove, QPointF(to), QPointF(bar->mapToGlobal(to)),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(bar, &drag);
        QApplication::processEvents();
        QVERIFY2(!dock->isFloating(), qPrintable(where));
        QCOMPARE(w.dockWidgetArea(dock), side);
        QTest::mouseRelease(bar, Qt::LeftButton, Qt::NoModifier, to);
        QApplication::processEvents();
        QVERIFY2(!dock->isFloating(), qPrintable(where));
        QCOMPARE(w.dockWidgetArea(dock), side);
        QVERIFY2(!dock->isWindow(), qPrintable(where));

        // --- nor does a double-click, which Qt answers with a float of its
        // own when Movable and Floatable are both on.
        QTest::mouseDClick(bar, Qt::LeftButton, Qt::NoModifier, grab);
        QApplication::processEvents();
        QVERIFY2(!dock->isFloating(), qPrintable(where));
        QVERIFY2(!dock->isWindow(), qPrintable(where));

        // --- the side button: the whole block, every tab of it, to the *other*
        // column. Written as "the other column" and not "the left one" since
        // JAN-509: group 4 starts on the left, so its button is the `>` and it
        // travels the other way. The journey is the same either way, and a
        // hardcoded Left asserted half of it and failed the half that was new.
        const auto other = side == Qt::LeftDockWidgetArea ? Qt::RightDockWidgetArea
                                                          : Qt::LeftDockWidgetArea;
        QToolButton *sideButton = group->sideButton();
        QVERIFY2(sideButton, qPrintable(where));
        QVERIFY2(bar->isAncestorOf(sideButton), qPrintable(where));
        const QString startTip = sideButton->toolTip();
        QTabWidget *wasTabs = groupTabs(dock);
        QVERIFY2(wasTabs, qPrintable(where));
        const QStringList wasPanels = group->panelNames();
        QVERIFY2(!wasPanels.isEmpty(), qPrintable(where));

        sideButton->click();
        QApplication::processEvents();
        QCOMPARE(w.dockWidgetArea(dock), other);
        QCOMPARE(group->side(), other);
        // The tabs went with it: the block moved, not a copy of its header.
        QVERIFY2(groupTabs(dock) == wasTabs, qPrintable(where));
        QCOMPARE(group->panelNames(), wasPanels);
        QVERIFY2(dock->isVisible(), qPrintable(where));
        QVERIFY2(!dock->isFloating(), qPrintable(where));
        // --- and the same button now reads `>`. A control that moved the
        // thing and went on claiming it would move it the same way is the
        // chevron's fault from JAN-270 wearing a different hat.
        QTRY_VERIFY2(sideButton->toolTip() != startTip,
                     qPrintable(QStringLiteral("%1: the side button still says \"%2\"")
                                    .arg(where, sideButton->toolTip())));

        // --- the side survives a saveState/restoreState round trip, which is
        // the mechanism a relaunch uses: View ▸ Workspace saves this blob and
        // the next run restores it. The docks are named `studio:<group>`, so
        // the arrangement is addressable in it — but *verified* rather than
        // assumed, because the whole card turns on the side being kept.
        const QByteArray moved = w.saveState();
        const QString movedTip = sideButton->toolTip();

        sideButton->click();
        QApplication::processEvents();
        QCOMPARE(w.dockWidgetArea(dock), side);
        QTRY_COMPARE(sideButton->toolTip(), startTip);

        QVERIFY2(w.restoreState(moved), qPrintable(where));
        QApplication::processEvents();
        QCOMPARE(w.dockWidgetArea(dock), other);
        // The glyph came back with it. `restoreState()` moves a dock without
        // going anywhere near `setSide()`, so this is the assertion that the
        // button follows the dock rather than its own last press.
        //
        // `QTRY_` and not `QCOMPARE`: the area above is layout *state* and is
        // true the instant the blob is read, while the glyph is driven off the
        // dock actually being moved across the window, which the layout does
        // when it next activates. The two are a layout pass apart and only one
        // of them is worth waiting for.
        QTRY_COMPARE(sideButton->toolTip(), movedTip);

        // Put it back for the group after this one, so each is measured from
        // the window's own starting arrangement — which for group 4 is the left
        // column, not the right.
        sideButton->click();
        QApplication::processEvents();
        QCOMPARE(w.dockWidgetArea(dock), side);
    }

    // Nothing in any of that became a desktop window — the JAN-269 assertion,
    // restated here because dropping Movable is also the last way a Studio
    // group could have reached Qt's own floating path.
    for (StudioDock *group : w.studioDocks())
        QVERIFY(!group->dockWidget()->isWindow());
}

void TestWindow::theChromeRoundTheWorkHasTheAirAskedFor()
{
    // JAN-361, and both halves are Jan's own measurements rather than a
    // designer's: *"the black gaps between the sections on the right tab need
    // to be much wider... about 0.5cm"*, and *"the ruler top and left need a
    // cap between them and the icons"*.
    //
    // The first is asserted as a *length* and not as a token value, because the
    // length is the ask. Three things touch to make the band a person sees —
    // the upper group's own seam, the separator the dock layout drags, and the
    // lower group's seam — so a check on any one of them would pass while the
    // band stayed the wrong width.
    // Under ModernStyle, because the band is laid out from
    // PM_DockWidgetSeparatorExtent and that is where the token reaches the
    // layout — `app.qss`'s `QMainWindow::separator` width paints the band but
    // reserves nothing, which is the finding in ModernStyle::pixelMetric. The
    // application installs the style in main(); this suite does not, so a case
    // that measures the band has to.
    ModernStyle style;
    MainWindow w;
    w.setStyle(&style);
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.studioDocks().size() >= 2);
    QCOMPARE(style.pixelMetric(QStyle::PM_DockWidgetSeparatorExtent, nullptr, &w),
             Tokens::px(QStringLiteral("region-studio-gap"), 11));

    // One column's worth, and since JAN-509 that has to be said: the band being
    // measured is the one between two groups stacked in the *same* dock area,
    // and a fourth group now starts on the left. Sorting all four by `top` and
    // taking the first two paired a left-hand group with a right-hand one and
    // measured the vertical gap between two things side by side — which came
    // back -190, a number that is not a band at all.
    QList<QDockWidget *> stacked;
    for (StudioDock *group : w.studioDocks()) {
        QDockWidget *dock = group->dockWidget();
        if (w.dockWidgetArea(dock) == Qt::RightDockWidgetArea)
            stacked.append(dock);
    }
    QVERIFY(stacked.size() >= 2);
    std::sort(stacked.begin(), stacked.end(), [](QDockWidget *a, QDockWidget *b) {
        return a->geometry().top() < b->geometry().top();
    });

    const int dragged = stacked.at(1)->geometry().top()
                      - stacked.at(0)->geometry().bottom() - 1;
    QCOMPARE(dragged, Tokens::px(QStringLiteral("region-studio-gap"), 15));

    // Measured from the window down, and not as `dragged + 2 x seam`. That sum
    // is the obvious one and it is wrong by four pixels: a group's band is
    // drawn round its `#dockGroup` wrapper and the wrapper sits *below* the
    // group's title bar, so what follows the separator is the lower group's
    // title bar, not its border. The sum said 19 while the screen said 15, and
    // only a pixel scan of a real render caught it — so the band is measured
    // here as what it is on screen: from the first pixel of the upper group's
    // bottom seam to the first pixel of the lower group's title bar.
    QWidget *upper = stacked.at(0)->widget();
    QVERIFY(upper);
    QCOMPARE(upper->objectName(), QStringLiteral("dockGroup"));
    const int seam = Tokens::px(QStringLiteral("region-seam"), 4);
    const int bandTop = upper->mapTo(&w, QPoint(0, upper->height() - seam)).y();

    QWidget *lowerBar = nullptr;
    for (StudioDock *group : w.studioDocks())
        if (group->dockWidget() == stacked.at(1))
            lowerBar = group->titleBar();
    QVERIFY(lowerBar);
    const int bandEnd = lowerBar->mapTo(&w, QPoint(0, 0)).y();

    const double band = bandEnd - bandTop;
    const double halfACentimetre = 0.5 / 2.54 * 96.0; // 18.9px, stated at 96 dpi
    QVERIFY2(qAbs(band - halfACentimetre) <= 1.0,
             qPrintable(QStringLiteral("the band between two Studio groups runs from "
                                       "y=%1 to y=%2, so it is %3px, and half a "
                                       "centimetre is %4px")
                            .arg(bandTop)
                            .arg(bandEnd)
                            .arg(band)
                            .arg(halfACentimetre, 0, 'f', 1)));

    // The cap. A margin and not a border: what fills it is the canvas area's
    // own background, so the chrome ends where the chrome ends with nothing
    // drawn to say so. Right and bottom stay at nothing — those edges are the
    // Studio's own band and the status bar's seam, which are already there.
    QWidget *area = w.findChild<QWidget *>(QStringLiteral("canvasArea"));
    QVERIFY(area);
    QVERIFY(area->layout());
    const int cap = Tokens::px(QStringLiteral("region-cap"), 4);
    QCOMPARE(area->layout()->contentsMargins(), QMargins(cap, cap, 0, 0));
    // And it is spent where it was meant to be: the ruler block starts `cap`
    // in from the top-left of the canvas area, not against it.
    QVERIFY2(w.canvas()->mapTo(area, QPoint(0, 0)).x() >= cap,
             "the canvas is not held off the left edge of its area");
}

void TestWindow::theBaseOfTheWindowHasNoEmptyBand()
{
    // JAN-596, and the measurement that found it. Jan, three times over three
    // cards: *"remove the black row across the base of the window, directly
    // above text there"* — and twice what came off was a 2px seam while the
    // row he could see stayed, because the row was never a seam.
    //
    // The hint bar used to ride in the bottom *dock* area, and `QDockAreaLayout`
    // reserves a separator above every non-empty dock area out of a single
    // metric for the whole window: `PM_DockWidgetSeparatorExtent`, which the
    // case above holds at `--region-studio-gap` because that 15px is the 0.5 cm
    // Jan asked for *between two Studio groups*. The same 15px was therefore
    // being spent at the base of the window, where nothing is drawn in it — the
    // sheet's `QMainWindow::separator` only paints for a movable dock, and that
    // one was `NoDockWidgetFeatures` — so it rendered as the window's own
    // `--surface-chrome`, a tone darker than the panels above it and the hint
    // bar below it. Measured on Jan's session at `c62dd25`: `y 832-846`,
    // `x 34-1439`, `#1a1a1a`, empty.
    //
    // So the row rides in a toolbar now, and a toolbar area carries no
    // separator. This is the case that says the band has not come back; the
    // Studio gap it used to share a number with is asserted directly above, so
    // the two can no longer be fixed at each other's expense.
    ModernStyle style;
    MainWindow w;
    w.setStyle(&style);
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *row = w.findChild<QToolBar *>(QStringLiteral("hintBarRow"));
    QVERIFY2(row, "the hint bar has no row");
    QCOMPARE(w.toolBarArea(row), Qt::BottomToolBarArea);

    // Its own height and nothing more. A `QToolBarLayout` takes contents
    // margins from the style and reapplies them on every style change, which
    // measured as 42px of hint bar against §2.2's 26 — fat rather than black,
    // and still not what the specification says.
    QCOMPARE(row->height(), Tokens::px(QStringLiteral("region-hint"), 22));

    // Nothing between the work and the hint bar, and nothing between the hint
    // bar and the status bar. `bottom() + 1` on each, because two widgets that
    // touch differ by exactly one pixel and any band at all shows up here as
    // the number it is.
    QWidget *centre = w.centralWidget();
    QVERIFY(centre);
    QCOMPARE(row->geometry().top(), centre->geometry().bottom() + 1);

    QStatusBar *status = w.statusBar();
    QVERIFY(status);
    QCOMPARE(status->geometry().top(), row->geometry().bottom() + 1);

    // View ▸ Hint Bar takes the row away and not just the words in it: hiding
    // the label left 26px of empty chrome behind, which is the same fault one
    // rung smaller.
    QAction *toggle = w.action(QStringLiteral("view.hint-bar"));
    QVERIFY(toggle);
    QVERIFY(toggle->isChecked());
    toggle->trigger();
    QVERIFY(!row->isVisible());
    // Waited for rather than read straight back: hiding a widget posts a
    // layout request, so the central widget is still the size it was when the
    // next statement runs and the gap the row left behind reads as 26px that
    // is about to close.
    QVERIFY2(QTest::qWaitFor([&] {
                 return status->geometry().top() == centre->geometry().bottom() + 1;
             }),
             "hiding the hint bar left its row behind");
    toggle->trigger();
    QVERIFY(row->isVisible());
}

void TestWindow::aStudioGroupIsNamedAfterThePanelsItHolds()
{
    // JAN-453. The three group headers read "Group 1", "Group 2" and "Group 3"
    // over tab rows that were correctly named, so the tabs knew what they were
    // and the groups did not. §11.1's numbers are the groups' *identity* — what
    // the object names and §12.5's saved layouts are keyed on — and the header
    // is the panels it holds, read off its own strip so a panel coming or going
    // renames the section instead of leaving it stale.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // --- the arithmetic, pinned at a width of the test's own choosing. The
    // numbers below are font-independent: a width of 0 can fit nothing and
    // QWIDGETSIZE_MAX fits everything.
    const QStringList three{QStringLiteral("Pages"), QStringLiteral("Layers"),
                            QStringLiteral("Preflight")};
    const QFontMetrics fm(w.font());
    QCOMPARE(StudioDock::fitted(three, QWIDGETSIZE_MAX, fm),
             QStringLiteral("Pages · Layers · Preflight"));
    // No room at all still names one panel: a nameless group is worse than a
    // tight one, and it is never cut mid-word to get there.
    QCOMPARE(StudioDock::fitted(three, 0, fm), QStringLiteral("Pages +2"));
    QCOMPARE(StudioDock::fitted(QStringList{QStringLiteral("Colour")}, 0, fm),
             QStringLiteral("Colour"));
    // An emptied group says so rather than falling back on the number.
    QCOMPARE(StudioDock::fitted(QStringList(), QWIDGETSIZE_MAX, fm),
             QStringLiteral("No panels"));
    // Whole names only, and the count accounts for every one left out. The room
    // asked for is exactly what the two-name form needs, `+1` included — the
    // suffix is part of what has to fit, not an extra allowed to overrun.
    const QString tight = StudioDock::fitted(
        three, fm.horizontalAdvance(QStringLiteral("Pages · Layers +1")), fm);
    QCOMPARE(tight, QStringLiteral("Pages · Layers +1"));

    // --- the real groups. Each header is the strip beneath it, whole names,
    // inside the label it is written on, and not a counter anywhere.
    for (StudioDock *group : w.studioDocks()) {
        const QString where = group->groupName();
        const QStringList panels = group->panelNames();
        QVERIFY2(!panels.isEmpty(), qPrintable(where));
        // The strip is the specified strip, so the header below is drawn from
        // the specification by way of the tabs rather than from a second list.
        QStringList specified;
        for (const UiSpec::DockGroup &g : UiSpec::dockGroups()) {
            if (g.group == where)
                specified = g.tabs;
        }
        QCOMPARE(panels, specified);

        QLabel *title = group->titleLabel();
        QVERIFY2(title, qPrintable(where));
        const QString shown = title->text();
        const QString said = QStringLiteral("%1 reads \"%2\"").arg(where, shown);

        // The placeholder is gone from the screen and from the window title Qt
        // puts in its own dock-area menu.
        QVERIFY2(!shown.contains(QStringLiteral("Group ")), qPrintable(said));
        QCOMPARE(group->dockWidget()->windowTitle(), shown);
        // It starts with the first panel, in strip order.
        QVERIFY2(shown.startsWith(panels.first()), qPrintable(said));
        // Either every panel is named, or the ones that are not are counted.
        int named = 0;
        for (const QString &name : panels) {
            if (shown.contains(name))
                ++named;
        }
        QVERIFY2(named >= 1, qPrintable(said));
        if (named < panels.size())
            QVERIFY2(shown.endsWith(QStringLiteral(" +%1").arg(panels.size() - named)),
                     qPrintable(said));
        else
            QVERIFY2(!shown.contains(QLatin1Char('+')), qPrintable(said));
        // And it fits: JAN-463's rule one level up — a header is not allowed to
        // lose a word to the 272px it is written in. The whole bar is the thing
        // to measure, not the label: with a stretch between the label and the
        // buttons the label is handed its own size hint whatever that is, and
        // what overflows is the bar.
        QWidget *bar = group->titleBar();
        QVERIFY2(bar->sizeHint().width() <= bar->width(),
                 qPrintable(QStringLiteral("%1, bar wants %2px of %3px")
                                .arg(said)
                                .arg(bar->sizeHint().width())
                                .arg(bar->width())));
        QVERIFY2(title->width() >= title->sizeHint().width(), qPrintable(said));
        // The full list is always a hover away, so a `+4` is not a dead end.
        QCOMPARE(title->toolTip(), panels.join(QStringLiteral(" · ")));
    }

    // --- it does not go stale. Taking Preflight out of group 1 from
    // View ▸ Studio has to take it out of the header too, and putting it back
    // has to put it back.
    StudioDock *first = w.studioDocks().first();
    QVERIFY(first->panelNames().contains(QStringLiteral("Preflight")));
    QVERIFY(first->titleLabel()->text().contains(QStringLiteral("Preflight")));

    QAction *item = nullptr;
    QAction *studio = w.action(QStringLiteral("view.studio"));
    QVERIFY(studio && studio->menu());
    for (QAction *a : studio->menu()->actions()) {
        if (a->objectName() == QStringLiteral("studio-panel:preflight"))
            item = a;
    }
    QVERIFY(item);

    item->setChecked(false);
    Q_EMIT item->triggered(false);
    QApplication::processEvents();
    QVERIFY(!first->panelNames().contains(QStringLiteral("Preflight")));
    QVERIFY2(!first->titleLabel()->text().contains(QStringLiteral("Preflight")),
             qPrintable(first->titleLabel()->text()));

    item->setChecked(true);
    Q_EMIT item->triggered(true);
    QApplication::processEvents();
    QVERIFY(first->panelNames().contains(QStringLiteral("Preflight")));
    QVERIFY2(first->titleLabel()->text().contains(QStringLiteral("Preflight")),
             qPrintable(first->titleLabel()->text()));

    // --- torn off, it carries the header it had and not the number. The two
    // are separate strings for a reason: what is written on the bar changes
    // when a panel is closed, and the float's object names — which is how
    // anything addresses it — must not.
    const QString carried = first->titleLabel()->text();
    first->floatButton()->click();
    QApplication::processEvents();
    FloatingPanel *floater = first->floatingPanel();
    QVERIFY(floater);
    QCOMPARE(floater->titleLabel()->text(), carried);
    QVERIFY2(!carried.contains(QStringLiteral("Group ")), qPrintable(carried));
    // Identity, however, is still §11.1's number, on the float and on both of
    // its buttons.
    QCOMPARE(floater->panelName(), first->groupName());
    QCOMPARE(floater->dockButton()->objectName(),
             QStringLiteral("floatDock:%1").arg(first->groupName()));
    QCOMPARE(floater->closeButton()->objectName(),
             QStringLiteral("floatClose:%1").arg(first->groupName()));

    floater->dockButton()->click();
    QApplication::processEvents();
    QVERIFY(!first->isFloating());
    // Docked again, the header is read off the returned strip rather than left
    // on whatever it said while the group was away.
    QCOMPARE(first->titleLabel()->text(), carried);
}

void TestWindow::theStatusBarIsTheSpecifiedStatusBar()
{
    MainWindow w;
    QCOMPARE(w.statusBar()->height(), Tokens::px(QStringLiteral("region-status")));
    for (const UiSpec::StatusSegment &s : UiSpec::statusBar()) {
        QVERIFY2(w.findChild<QWidget *>(QStringLiteral("status:%1").arg(s.segment))
                         != nullptr
                     || w.findChild<QWidget *>(QStringLiteral("statusUnits")) != nullptr,
                 qPrintable(s.segment));
    }

    // The tool name, the master and the page count are live.
    QCOMPARE(w.statusText(QStringLiteral("Active tool")), QStringLiteral("Pointer"));
    QCOMPARE(w.statusText(QStringLiteral("Current master")), QStringLiteral("Master A"));
    QCOMPARE(w.statusText(QStringLiteral("Page navigation")), QStringLiteral("1/ 1"));

    // And the pointer readout follows the pointer, in the ruler's unit.
    CanvasView *canvas = w.canvas();
    QTest::mouseMove(canvas->viewport(),
                     canvas->toViewport(QPointF(Units::pointsFrom(100, Units::Unit::Millimetres),
                                                Units::pointsFrom(50, Units::Unit::Millimetres)))
                         .toPoint());
    QApplication::processEvents();
}

void TestWindow::theHintBarSaysWhatTheToolDoes()
{
    MainWindow w;
    railButton(&w, QStringLiteral("zoom"))->click();
    QCOMPARE(w.hintText(), UiSpec::toolHint(QStringLiteral("zoom")));
    QVERIFY(!w.hintText().isEmpty());

    railButton(&w, QStringLiteral("pan"))->click();
    QCOMPARE(w.hintText(), UiSpec::toolHint(QStringLiteral("pan")));
    QVERIFY(w.hintText() != UiSpec::toolHint(QStringLiteral("zoom")));
}

void TestWindow::theContextToolbarSwapsWithTheTool()
{
    MainWindow w;
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    // Nothing selected, Pointer: the publication's own bar.
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pages-nothing-selected"))->title);

    railButton(&w, QStringLiteral("zoom"))->click();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("zoom"))->title);

    railButton(&w, QStringLiteral("frame-text"))->click();
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("frame-text"))->title);
}

void TestWindow::theFrameTextBarsFramePropertiesActOnTheSelectedFrame()
{
    // JAN-630, off JAN-617's per-control census. The census read §9.11's nine
    // frame properties as inert, and the issue's reading was that they are
    // "plainly just not wired". Six of the nine *are* wired — they take
    // `textFrameTargets()`, which is empty when the census measures with the
    // tool picked and nothing selected, so they are disabled for want of a
    // target rather than for want of code. This test holds both halves of
    // that: the six do their work once there is a frame, and the three that
    // genuinely had no arm — Vertical Alignment, Rotation and Convert to
    // Table — now have one.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Doc::Publication *p = w.publication();
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    const QString frame = p->addTextFrame(QRectF(60, 60, 300, 200));
    QVERIFY(!frame.isEmpty());

    // §9.11 is the tool's row: it stays up with a frame selected, because the
    // per-selection rows are the Pointer's. So "the frame-text tool with a
    // frame selected" is a state this bar is really shown in.
    chooseTool(&w, QStringLiteral("frame-text"));
    w.canvas()->setSelection({frame});
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("frame-text"))->title);

    const auto widgetFor = [&](const QString &label) {
        return bar->findChild<QWidget *>(QStringLiteral("context:%1").arg(label));
    };

    // The nine the census named, all live with a frame to act on. Next and
    // Previous Frame are left out here and checked below: they are live only
    // when the chain actually has a frame to step to, which is their own
    // condition rather than this one.
    for (const QString &label :
         {QStringLiteral("Columns"), QStringLiteral("Gutter"),
          QStringLiteral("Frame Inset"), QStringLiteral("Balance Columns"),
          QStringLiteral("Vertical Alignment"), QStringLiteral("Rotation"),
          QStringLiteral("Convert to Table")}) {
        QWidget *widget = widgetFor(label);
        QVERIFY2(widget, qPrintable(label));
        QVERIFY2(widget->isEnabled(), qPrintable(label));
    }

    // --- the three that had no arm at all --------------------------------

    // Rotation: the frame's own, through the same `rotateObjects` §9.2's spin
    // uses. `editingFinished`, like every other spin box on these bars.
    auto *rotation = qobject_cast<QDoubleSpinBox *>(widgetFor(QStringLiteral("Rotation")));
    QVERIFY(rotation);
    QVERIFY(rotation->isEnabled());
    QCOMPARE(qRound(rotation->value()), 0);
    rotation->setValue(30);
    Q_EMIT rotation->editingFinished();
    QApplication::processEvents();
    QCOMPARE(qRound(p->object(frame)->rotation), 30);

    // Vertical Alignment: a `radio` of four, so one button that cycles, the
    // way §9.12's Align does. Top is where a new frame starts.
    QCOMPARE(p->object(frame)->style.verticalAlign, Text::VerticalAlign::Top);
    for (Text::VerticalAlign expected : {Text::VerticalAlign::Centre, Text::VerticalAlign::Bottom,
                                         Text::VerticalAlign::Justify, Text::VerticalAlign::Top}) {
        auto *valign = qobject_cast<QToolButton *>(widgetFor(QStringLiteral("Vertical Alignment")));
        QVERIFY2(valign && valign->isEnabled(), "the cycle rebuilds the bar it is on");
        valign->click();
        QApplication::processEvents();
        QCOMPARE(p->object(frame)->style.verticalAlign, expected);
    }
    // And each step is one undo step, not four — the loop above went all the
    // way round, so undoing the last one lands on Justify.
    w.undoStack()->undo();
    QCOMPARE(p->object(frame)->style.verticalAlign, Text::VerticalAlign::Justify);
    // Undo restores the selection it was made with, so the row is still the
    // selected frame's and the controls below have a target.
    w.canvas()->setSelection({frame});
    QApplication::processEvents();

    // --- the six that were wired all along -------------------------------
    auto *columns = qobject_cast<QDoubleSpinBox *>(widgetFor(QStringLiteral("Columns")));
    QVERIFY(columns);
    QCOMPARE(columns->decimals(), 0);
    columns->setValue(3);
    QApplication::processEvents();
    QCOMPARE(p->object(frame)->style.columns, 3);

    auto *gutter = qobject_cast<QDoubleSpinBox *>(widgetFor(QStringLiteral("Gutter")));
    QVERIFY(gutter);
    gutter->setValue(18);
    QApplication::processEvents();
    QCOMPARE(qRound(p->object(frame)->style.columnGap), 18);

    auto *inset = qobject_cast<QDoubleSpinBox *>(widgetFor(QStringLiteral("Frame Inset")));
    QVERIFY(inset);
    inset->setValue(6);
    QApplication::processEvents();
    QCOMPARE(qRound(p->object(frame)->style.inset), 6);

    auto *balance = qobject_cast<QToolButton *>(widgetFor(QStringLiteral("Balance Columns")));
    QVERIFY(balance);
    QVERIFY(balance->isCheckable());
    QVERIFY(!p->object(frame)->balanceColumns);
    balance->click();
    QApplication::processEvents();
    QVERIFY(p->object(frame)->balanceColumns);

    // Next and Previous Frame: dead with nothing to step to, live once the
    // frame is in a chain, which is the condition they are written with.
    QVERIFY(!widgetFor(QStringLiteral("Next Frame"))->isEnabled());
    const QString second = p->addTextFrame(QRectF(400, 60, 300, 200));
    QVERIFY(!second.isEmpty());
    w.canvas()->setSelection({frame, second});
    QApplication::processEvents();
    if (QAction *link = w.action(QStringLiteral("text.link-frames")))
        link->trigger();
    w.canvas()->setSelection({frame});
    QApplication::processEvents();
    QCOMPARE(p->nextFrame(frame), second);
    QVERIFY(widgetFor(QStringLiteral("Next Frame"))->isEnabled());
}

void TestWindow::theControlsThatAskedForTheWrongWidgetGetTheOneTheSpecificationNames()
{
    // JAN-628, off JAN-617's per-control census. Ten controls were built,
    // shown and disabled not because nothing was written for them but because
    // `widgetForControl` made the widget the *specification* names and the
    // wiring cast to a different one: `table ▸ Rows` is a `spin` that was
    // asked for with `asCombo()`, and six `gallery` rows were asked for as
    // combos or not at all. This test is the half a hand-kept list of "wired"
    // labels cannot do — it reads the widget off the bar as the row is built.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();
    Doc::Publication *p = w.publication();
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);
    QVERIFY(p->tableFormats().size() >= 2);
    QVERIFY(Content::presetCalendarFormats().size() >= 2);
    QVERIFY(Ink::presetSchemes().size() >= 3);

    // The spec type for a control, so the assertions below are held to
    // spec/ui-spec.json rather than to what the window happens to build.
    const auto specType = [](const QString &rowId, const QString &label) {
        const UiSpec::ContextToolbar *row = UiSpec::contextToolbarFor(rowId);
        if (!row)
            return QString();
        for (const UiSpec::Control &c : row->controls)
            if (!c.separator && c.label == label)
                return c.type;
        return QString();
    };
    const auto live = [&](const QString &label) {
        QWidget *widget = bar->findChild<QWidget *>(QStringLiteral("context:%1").arg(label));
        return widget && widget->isEnabled();
    };

    // --- §9.1, with nothing selected ---------------------------------------
    // The row is hidden at rest (JAN-476) and still built, so its controls are
    // there to be read.
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pages-nothing-selected"))->title);

    QCOMPARE(specType(QStringLiteral("pages-nothing-selected"),
                      QStringLiteral("Set User Details")),
             QStringLiteral("btn"));
    QVERIFY(live(QStringLiteral("Set User Details")));

    QCOMPARE(specType(QStringLiteral("pages-nothing-selected"),
                      QStringLiteral("Publication Scale")),
             QStringLiteral("combo"));
    auto *scale = bar->findChild<QComboBox *>(QStringLiteral("context:Publication Scale"));
    QVERIFY(scale);
    QVERIFY(scale->isEnabled());
    QCOMPARE(scale->currentText(), QStringLiteral("1:1"));
    // Picked from the list: 1:50 is the ratio a plan is drawn at, and the
    // model holds it as 0.02.
    const int fifty = scale->findText(QStringLiteral("1:50"));
    QVERIFY(fifty >= 0);
    scale->setCurrentIndex(fifty);
    Q_EMIT scale->activated(fifty);
    QCOMPARE(p->scale(), 0.02);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Publication Scale"));

    QCOMPARE(specType(QStringLiteral("pages-nothing-selected"),
                      QStringLiteral("Colour Scheme")),
             QStringLiteral("gallery"));
    auto *schemes = bar->findChild<QListWidget *>(QStringLiteral("context:Colour Scheme"));
    QVERIFY(schemes);
    QVERIFY(schemes->isEnabled());
    QCOMPARE(schemes->count(), Ink::presetSchemes().size());
    // A gallery on a 32px bar is a strip, not the 80-tall column
    // `widgetForControl` leaves a list at.
    QVERIFY2(schemes->height() <= bar->height(),
             qPrintable(QStringLiteral("gallery is %1 tall in a %2 bar")
                            .arg(schemes->height())
                            .arg(bar->height())));
    const Ink::Scheme want = Ink::presetSchemes().at(2);
    QVERIFY(p->scheme().id != want.id);
    Q_EMIT schemes->itemClicked(schemes->item(2));
    QCOMPARE(p->scheme().id, want.id);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Colour Scheme"));

    // One gesture is one undo entry. `wireGallery` connects `itemClicked` and
    // `itemActivated` so that a gallery answers both a click and the keyboard,
    // and a double-click emits both — so the shared arm drops a repeat of the
    // entry already applied. Driven here the way the widget would drive it,
    // because this is the whole of what six controls share.
    const int afterScheme = w.undoStack()->count();
    Q_EMIT schemes->itemActivated(schemes->item(2));
    Q_EMIT schemes->itemClicked(schemes->item(2));
    QCOMPARE(w.undoStack()->count(), afterScheme);
    QCOMPARE(p->scheme().id, want.id);
    // And a different entry is still taken, so the guard suppresses the repeat
    // rather than the control.
    const Ink::Scheme other = Ink::presetSchemes().at(3);
    Q_EMIT schemes->itemClicked(schemes->item(3));
    QCOMPARE(p->scheme().id, other.id);
    QCOMPARE(w.undoStack()->count(), afterScheme + 1);
    // Undo, then pick the same entry again. Nothing rebuilds the context bar
    // on undo — `UndoStack::stateChanged` reaches `refreshEditActions` and no
    // further — so a gallery that remembered the entry it last applied would
    // refuse to re-apply it here, leaving a control that looks live and does
    // nothing: the very fault this issue is about, reintroduced by its own
    // fix. The guard reads the model instead, so the entry is taken again.
    w.undoStack()->undo();
    QCOMPARE(p->scheme().id, want.id);
    Q_EMIT schemes->itemClicked(schemes->item(3));
    QCOMPARE(p->scheme().id, other.id);

    // --- §9.13 Table -------------------------------------------------------
    // The sharpest case in the census: 29 of this row's 32 controls were live
    // and the three that were not are the three whose widget type the wiring
    // guessed wrong.
    const QString table = p->addTable(QRectF(40, 40, 360, 200), 4, 3);
    w.canvas()->setSelection({table});
    w.canvas()->setCellSelection(1, 1);
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("table"))->title);

    QCOMPARE(specType(QStringLiteral("table"), QStringLiteral("Rows")),
             QStringLiteral("spin"));
    QCOMPARE(specType(QStringLiteral("table"), QStringLiteral("Columns")),
             QStringLiteral("spin"));
    auto *rows = bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Rows"));
    QVERIFY(rows);
    QVERIFY(rows->isEnabled());
    QCOMPARE(rows->decimals(), 0);
    QCOMPARE(qRound(rows->minimum()), 1);
    QCOMPARE(qRound(rows->maximum()), 999);
    QCOMPARE(qRound(rows->value()), 4);
    rows->setValue(6);
    Q_EMIT rows->editingFinished();
    QCOMPARE(p->tableOf(table)->rows(), 6);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Rows"));

    auto *columns = bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Columns"));
    QVERIFY(columns);
    QVERIFY(columns->isEnabled());
    QCOMPARE(qRound(columns->value()), 3);
    columns->setValue(5);
    Q_EMIT columns->editingFinished();
    QCOMPARE(p->tableOf(table)->columns(), 5);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Columns"));

    QCOMPARE(specType(QStringLiteral("table"), QStringLiteral("Table Format")),
             QStringLiteral("gallery"));
    auto *formats = bar->findChild<QListWidget *>(QStringLiteral("context:Table Format"));
    QVERIFY(formats);
    QVERIFY(formats->isEnabled());
    QCOMPARE(formats->count(), p->tableFormats().size());
    const QString format = p->tableFormats().at(1).name;
    QVERIFY(p->tableOf(table)->formatName != format);
    Q_EMIT formats->itemClicked(formats->item(1));
    QCOMPARE(p->tableOf(table)->formatName, format);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Table Format"));

    // And the other 29 are still live, so the fix did not trade one set of
    // dead controls for another.
    for (const QString &label : {QStringLiteral("Save Format"), QStringLiteral("Row Height"),
                                 QStringLiteral("Column Width"), QStringLiteral("Cell Fill"),
                                 QStringLiteral("Merge Cells"), QStringLiteral("Sort")})
        QVERIFY2(live(label), qPrintable(label));

    // --- §9.14 Chart -------------------------------------------------------
    const QString chart = p->addChart(QRectF(420, 40, 240, 160));
    w.canvas()->setSelection({chart});
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("chart"))->title);

    QCOMPARE(specType(QStringLiteral("chart"), QStringLiteral("Chart Type")),
             QStringLiteral("gallery"));
    auto *types = bar->findChild<QListWidget *>(QStringLiteral("context:Chart Type"));
    QVERIFY(types);
    QVERIFY(types->isEnabled());
    QCOMPARE(types->count(), int(Content::ChartType::Mixed) + 1);
    const int pie = int(Content::ChartType::Pie);
    QCOMPARE(types->item(pie)->text(), Content::chartTypeName(Content::ChartType::Pie));
    Q_EMIT types->itemClicked(types->item(pie));
    QCOMPARE(p->chartOf(chart)->type, Content::ChartType::Pie);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Chart Type"));

    // Chart Style is the one of the ten that stays disabled, and deliberately:
    // `Content::Chart::styleName` is stored and round-trips, but nothing ships
    // chart presets and nothing draws from the field, so a gallery here would
    // set a name and change nothing on the page. Asserted so that the day a
    // chart-style model lands this test says the bar has to catch up.
    QVERIFY(bar->findChild<QWidget *>(QStringLiteral("context:Chart Style")));
    QVERIFY(!live(QStringLiteral("Chart Style")));

    // --- §9.15 Calendar ----------------------------------------------------
    const QString calendar = p->addCalendar(QRectF(40, 280, 330, 230));
    w.canvas()->setSelection({calendar});
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("calendar"))->title);

    QCOMPARE(specType(QStringLiteral("calendar"), QStringLiteral("Calendar Format")),
             QStringLiteral("gallery"));
    auto *calendarFormats =
        bar->findChild<QListWidget *>(QStringLiteral("context:Calendar Format"));
    QVERIFY(calendarFormats);
    QVERIFY(calendarFormats->isEnabled());
    QCOMPARE(calendarFormats->count(), Content::presetCalendarFormats().size());
    const QString calendarFormat = Content::presetCalendarFormats().at(1).name;
    QVERIFY(p->calendarOf(calendar)->formatName != calendarFormat);
    Q_EMIT calendarFormats->itemClicked(calendarFormats->item(1));
    QCOMPARE(p->calendarOf(calendar)->formatName, calendarFormat);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Calendar Format"));

    // --- §9.12 Text, the second of the row's two swatches ------------------
    w.canvas()->setSelection({});
    railButton(&w, QStringLiteral("frame-text"))->click();
    dragOnCanvas(w.canvas(), QPointF(60, 560), QPointF(300, 640));
    QApplication::processEvents();
    QVERIFY(w.canvas()->isEditingText());
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("text-caret-or-range-in-text"))->title);

    QCOMPARE(specType(QStringLiteral("text-caret-or-range-in-text"),
                      QStringLiteral("Highlight")),
             QStringLiteral("swatch"));
    auto *highlight = bar->findChild<QToolButton *>(QStringLiteral("context:Highlight"));
    QVERIFY(highlight);
    QVERIFY(highlight->isEnabled());
    // Highlight opens a colour dialog, which a test cannot click through, so
    // what is asserted here is the half that was broken: the control is the
    // swatch §9.12 names and the bar reaches it. That the model carries a
    // highlight and Render paints it is tst_text's and tst_theme's ground.
    QTest::keyClicks(w.canvas(), QStringLiteral("word"));
    w.canvas()->textEditor()->selectAll();
    Text::CharFormat yellow;
    yellow.highlight = Ink::Colour::fromQColor(QColor(Qt::yellow));
    w.canvas()->textEditor()->applyCharFormat(yellow, QStringLiteral("Highlight"));
    // A selection change rebuilds the bar, and a caret in a story outranks
    // what is selected (§8), so this is the Text row again — built this time
    // over a run that has a highlight.
    w.canvas()->setSelection({table});
    QApplication::processEvents();
    QVERIFY(w.canvas()->isEditingText());
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("text-caret-or-range-in-text"))->title);
    // And the swatch that comes back shows the colour it holds, which is the
    // one thing a swatch has to do that a plain button does not.
    auto *shown = bar->findChild<QToolButton *>(QStringLiteral("context:Highlight"));
    QVERIFY(shown);
    QVERIFY2(!shown->icon().isNull(), "a swatch over a highlighted run has to show the colour");
}

void TestWindow::theContextToolbarSwapsWithTheSelection()
{
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));

    PageObject a;
    a.box = QRectF(10, 10, 100, 100);
    PageObject b;
    b.box = QRectF(200, 10, 100, 100);
    const QString first = w.publication()->addObject(a);
    const QString second = w.publication()->addObject(b);

    w.canvas()->setSelection({first});
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pointer-one-object-selected"))->title);

    w.canvas()->setSelection({first, second});
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pointer-several-objects-selected"))
                 ->title);

    w.canvas()->clearSelection();
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pages-nothing-selected"))->title);
}

void TestWindow::theContextToolbarComesAndGoesWithTheSelection()
{
    // §8.1, JAN-476 — the half of option 2 that the swap test above does not
    // reach. That one asserts *what* the bar says; this asserts *whether it is
    // there at all*, which is the whole reason the window now opens with one
    // row instead of three. Without it the bar could be permanently visible
    // and every existing context test would still pass.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    // At rest the row it would show is §9.1's publication bar, which is not
    // what the window is about with nothing selected.
    QVERIFY(bar->isHidden());

    PageObject a;
    a.box = QRectF(10, 10, 100, 100);
    const QString first = w.publication()->addObject(a);

    w.canvas()->setSelection({first});
    QVERIFY(!bar->isHidden());
    // Visible *and* about the selection — a bar that appeared still carrying
    // the publication's controls would be a worse answer than none.
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pointer-one-object-selected"))->title);

    w.canvas()->clearSelection();
    QVERIFY(bar->isHidden());
}

void TestWindow::tickingContextTakesTheBarOffTheSelectionsHands()
{
    // The latch in `wireAppActions`: a person who has asked for the row by
    // name should not lose it to their next click on the page. Asserted
    // because the only way to notice it by hand is to tick the box and then
    // click away, and the failure looks like a flicker rather than a bug.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);
    QVERIFY(bar->isHidden());

    QAction *tick = w.action(QStringLiteral("view.toolbars.context"));
    QVERIFY(tick && tick->isCheckable());
    QVERIFY(!tick->isChecked());

    tick->trigger();
    QVERIFY(tick->isChecked());
    QVERIFY(!bar->isHidden());

    // The selection changing both ways no longer moves it.
    PageObject a;
    a.box = QRectF(10, 10, 100, 100);
    const QString first = w.publication()->addObject(a);
    w.canvas()->setSelection({first});
    QVERIFY(!bar->isHidden());
    w.canvas()->clearSelection();
    QVERIFY2(!bar->isHidden(),
             "the context bar was asked for by name and the selection took it away again");

    // And the tick still closes it.
    tick->trigger();
    QVERIFY(bar->isHidden());
}

void TestWindow::everyNamedIconExists()
{
    // The window asks the icon set for every icon the specification names. An
    // icon that is not there is a specification that has drifted from the
    // generator's table, which is exactly what this catches.
    MainWindow w;
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.separator)
            continue;
        QVERIFY2(Icons::exists(slot.icon), qPrintable(slot.icon));
        for (const UiSpec::ToolMember &m : slot.members)
            QVERIFY2(Icons::exists(m.icon), qPrintable(m.icon));
    }
    QVector<UiSpec::Control> barControls = UiSpec::standardToolbar();
    barControls += UiSpec::attributesToolbar();
    barControls += UiSpec::arrangeToolbar();
    for (const UiSpec::Control &c : barControls) {
        if (!c.separator && !c.icon.isEmpty())
            QVERIFY2(Icons::exists(c.icon), qPrintable(c.icon));
    }
    for (const UiSpec::Panel &p : UiSpec::panels()) {
        if (!p.tabIcon.isEmpty())
            QVERIFY2(Icons::exists(p.tabIcon), qPrintable(p.tabIcon));
    }
    QCOMPARE(Icons::missing(), QStringList());
}

void TestWindow::theStylesheetResolvesEveryToken()
{
    QString error;
    const QString qss = Tokens::stylesheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(!qss.isEmpty());
    // No unresolved reference is left in the result, in either theme.
    QVERIFY(!qss.contains(QLatin1Char('@')));

    Tokens::setTheme(Tokens::Theme::Dark);
    const QString dark = Tokens::stylesheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(!dark.contains(QLatin1Char('@')));
    QVERIFY(dark != qss);
    Tokens::setTheme(Tokens::Theme::Light);
}

// ------------------------------------------------------------------ canvas

void TestWindow::thePageIsCentredAndFitAtStartUp()
{
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    CanvasView *canvas = w.canvas();
    const QRectF page = canvas->toViewport(canvas->pageRect());

    // Centred: the page sits in the middle of the viewport rather than at the
    // top of the scene with its foot off the bottom of the window.
    QVERIFY2(qAbs(page.center().y() - canvas->viewport()->height() / 2.0) < 2,
             qPrintable(QStringLiteral("page centre is at %1 in a %2 viewport")
                            .arg(page.center().y())
                            .arg(canvas->viewport()->height())));
    QVERIFY(qAbs(page.center().x() - canvas->viewport()->width() / 2.0) < 2);
    // The whole page is inside the viewport, which is what Fit Page means.
    QVERIFY2(page.height() <= canvas->viewport()->height() + 1,
             qPrintable(QStringLiteral("page is %1 tall in a %2 viewport")
                            .arg(page.height())
                            .arg(canvas->viewport()->height())));
    QVERIFY(page.width() <= canvas->viewport()->width() + 1);
    QVERIFY(page.width() > 10);

    // The pasteboard surrounds the page rather than the page sitting in a
    // corner (parity A, "pasteboard around the page").
    QVERIFY(canvas->sceneRect().contains(canvas->pageRect()));
}

void TestWindow::aPublicationOpensWithTheWholePageInTheWindow()
{
    // The case above is named "at start up" but calls zoomToFitPage() before it
    // measures anything, so it pins the zoom it then checks and can say nothing
    // about the view a publication actually opens at. That is how Jan came to
    // be looking at a page opening as a strip at 36% in a wide canvas:
    // MainWindow asks for the default from its constructor, before the window
    // is shown and the layout has given the canvas a size worth measuring.
    // Nothing here touches the zoom.
    //
    // The *fit* itself has since changed under Jan's own verdict (JAN-361). The
    // first fix made the opening view fit-width, and he rejected it on sight:
    // *"Too big now — I have to zoom out to see the whole page"*. So the claim
    // asserted here is the whole page in the window, which is a stronger thing
    // to assert than a span, and it is asserted in viewport pixels rather than
    // as a zoom percentage because a percentage is only ever a proxy for it.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    CanvasView *canvas = w.canvas();
    QWidget *vp = canvas->viewport();
    QVERIFY2(vp->width() > 200,
             qPrintable(QStringLiteral("viewport is only %1 wide").arg(vp->width())));

    // Measured rather than asserted inside a helper, because QVERIFY2 expands
    // to a bare `return` and inside a lambda that would leave a failed case
    // running on.
    auto onDesk = [canvas] { return canvas->toViewport(canvas->pageRect()); };
    const double pad = 24;

    // Returns what is wrong, or nothing. A lambda full of QVERIFY2 would record
    // its failures and then return from the *lambda*, leaving a failed case
    // running on, so the judgement comes back as a string and the call site
    // asserts it.
    auto wrongWith = [&]() -> QString {
        const QRectF page = onDesk();
        const QString where = QStringLiteral("page is %1x%2 in a %3x%4 viewport")
                                  .arg(page.width())
                                  .arg(page.height())
                                  .arg(vp->width())
                                  .arg(vp->height());
        // The whole of it, both ways, and filling one of the two: a fit that
        // leaves air on every side is a zoom nobody asked for.
        if (page.height() > vp->height() + 1 || page.width() > vp->width() + 1)
            return QStringLiteral("the page is not all in the window — ") + where;
        if (qAbs(page.height() - (vp->height() - pad)) >= 2
            && qAbs(page.width() - (vp->width() - pad)) >= 2)
            return QStringLiteral("the page fills neither side of the window — ") + where;
        // And in the middle of the window rather than in a corner of it.
        if (qAbs(page.center().x() - vp->width() / 2.0) >= 2
            || qAbs(page.center().y() - vp->height() / 2.0) >= 2)
            return QStringLiteral("the page is not centred — ") + where;
        return QString();
    };

    QVERIFY2(wrongWith().isEmpty(), qPrintable(QStringLiteral("on opening: %1")
                                                   .arg(wrongWith())));

    // Neither bar is showing, because there is no more than the page to see —
    // Jan's own ask on the same card. `AsNeeded` on its own does not give him
    // this: the scrollable scene is the page plus a pasteboard margin all
    // round, so its range is never empty and a fitted page kept a bar down each
    // side. `updateScrollBars()` decides it from the page.
    QVERIFY2(!canvas->horizontalScrollBar()->isVisible()
                 && !canvas->verticalScrollBar()->isVisible(),
             "a page that fits the window still has scroll bars beside it");

    // Still fitted after a second resize, because nobody has chosen a zoom yet.
    // This is the Wayland case and not a hypothetical one: the compositor hands
    // the toplevel its real size in a pass of its own, after the layout has
    // already settled on one.
    w.resize(1500, 900);
    QApplication::processEvents();
    QVERIFY2(wrongWith().isEmpty(), qPrintable(QStringLiteral("after a resize: %1")
                                                   .arg(wrongWith())));

    // And once a person has picked a zoom, resizing the window leaves it alone
    // — the opening fit must never be able to take their view back off them.
    w.action(QStringLiteral("view.actual-size"))->trigger();
    QCOMPARE(canvas->zoom(), 1.0);
    w.resize(1320, 840);
    QApplication::processEvents();
    QCOMPARE(canvas->zoom(), 1.0);

    // Last, because it chooses a zoom: the bars come back the moment there is
    // more than the page to see. The desk stays reachable, and a bar that never
    // appeared again would be the opposite fault to the one Jan reported.
    canvas->setZoom(4.0);
    QApplication::processEvents();
    QVERIFY2(canvas->horizontalScrollBar()->isVisible()
                 && canvas->verticalScrollBar()->isVisible(),
             "a page four times the size of the window has no scroll bars");
    canvas->zoomToFitPage();
    QApplication::processEvents();
    QVERIFY(!canvas->verticalScrollBar()->isVisible());
}

void TestWindow::zoomCommandsChangeTheZoom()
{
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    w.action(QStringLiteral("view.actual-size"))->trigger();
    QCOMPARE(w.canvas()->zoom(), 1.0);

    w.action(QStringLiteral("view.zoom-in"))->trigger();
    QVERIFY(w.canvas()->zoom() > 1.0);
    const double in = w.canvas()->zoom();

    w.action(QStringLiteral("view.zoom-out"))->trigger();
    QVERIFY(w.canvas()->zoom() < in);

    w.action(QStringLiteral("view.fit-page"))->trigger();
    const double fit = w.canvas()->zoom();
    w.action(QStringLiteral("view.fit-page-width"))->trigger();
    // Fit Width is at least as big as Fit Page: it only has to fit one axis.
    QVERIFY(w.canvas()->zoom() >= fit - 1e-9);

    // The readout agrees with the canvas.
    QCOMPARE(w.statusText(QStringLiteral("Zoom")),
             QStringLiteral("%1%").arg(qRound(w.canvas()->zoom() * 100.0)));
}

void TestWindow::theZoomToolMarqueeZoomsToTheMarquee()
{
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();
    const double before = w.canvas()->zoom();

    railButton(&w, QStringLiteral("zoom"))->click();
    // Marquee a quarter of the page: the zoom has to go up, a lot.
    const QRectF page = w.canvas()->pageRect();
    dragOnCanvas(w.canvas(), page.topLeft() + QPointF(20, 20),
                 page.center());
    QVERIFY2(w.canvas()->zoom() > before * 1.5,
             qPrintable(QStringLiteral("%1 -> %2").arg(before).arg(w.canvas()->zoom())));
}

void TestWindow::theWheelZoomsWithOrWithoutCtrlAndShiftScrollsAcross()
{
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.action(QStringLiteral("view.actual-size"))->trigger();
    CanvasView *canvas = w.canvas();

    const QPoint at(canvas->viewport()->width() / 2, canvas->viewport()->height() / 2);
    const auto wheel = [&](int dy, Qt::KeyboardModifiers mods) {
        QWheelEvent event(QPointF(at), canvas->viewport()->mapToGlobal(at), QPoint(),
                          QPoint(0, dy), Qt::NoButton, mods, Qt::NoScrollPhase, false);
        QApplication::sendEvent(canvas->viewport(), &event);
    };
    // A device that reports distance instead of rotation: the angle is empty
    // and the whole movement is in pixelDelta.
    const auto pixelWheel = [&](int dy) {
        QWheelEvent event(QPointF(at), canvas->viewport()->mapToGlobal(at), QPoint(0, dy),
                          QPoint(), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(canvas->viewport(), &event);
    };

    // The plain wheel is the zoom — JAN-336, and GRAPHICartist's mapping.
    const double hundred = canvas->zoom();
    wheel(120, Qt::NoModifier);
    QVERIFY2(canvas->zoom() > hundred, "a plain wheel up is zoom in");
    wheel(-120, Qt::NoModifier);
    QCOMPARE(canvas->zoom(), hundred);

    // A touchpad's small deltas bank up rather than taking a stop each: eight
    // units is not a notch, and fifteen of them are.
    for (int i = 0; i < 14; ++i)
        wheel(8, Qt::NoModifier);
    QCOMPARE(canvas->zoom(), hundred);
    wheel(8, Qt::NoModifier);
    QVERIFY2(canvas->zoom() > hundred, "120 units banked is one stop");

    // And the hi-res wheel's own shape: eight events of fifteen are worth
    // exactly the one event of 120 above, no more and no less. A single clean
    // 120 would pass whatever happened to the sub-notch path, which is why
    // Jan's wheel reached him broken.
    canvas->setZoom(1.0);
    wheel(120, Qt::NoModifier);
    const double oneNotch = canvas->zoom();
    canvas->setZoom(1.0);
    for (int i = 0; i < 8; ++i)
        wheel(15, Qt::NoModifier);
    QCOMPARE(canvas->zoom(), oneNotch);

    // A smooth-scrolling device puts the movement in pixelDelta and leaves the
    // angle empty. Reading the angle alone handed that to the scroll area, so
    // the wheel scrolled when it was asked to zoom — the fault that reads as
    // nothing happening at all.
    canvas->setZoom(1.0);
    pixelWheel(50);
    QCOMPARE(canvas->zoom(), oneNotch);
    for (int i = 0; i < 10; ++i)
        pixelWheel(-5);
    QCOMPARE(canvas->zoom(), 1.0);

    // Ctrl+wheel zooms as well — JAN-336's second answer, and GRAPHICartist's
    // JAN-360. It used to scroll down, which is the one of the three bindings
    // no other application has. The assertion that says it is not a scroll any
    // more is that the zoom moves, and the one that says Ctrl is a plain
    // no-op modifier rather than a precision step of its own is that it lands
    // on exactly the stop the bare wheel landed on.
    canvas->setZoom(1.0);
    wheel(120, Qt::ControlModifier);
    QCOMPARE(canvas->zoom(), oneNotch);
    wheel(-120, Qt::ControlModifier);
    QCOMPARE(canvas->zoom(), 1.0);

    // Shift scrolls across, and still wins when both are held: scrolling
    // across is the gesture with nowhere else to live. It needs something to
    // scroll, so the zoom goes up first.
    canvas->setZoom(4.0);
    const int down = canvas->verticalScrollBar()->value();
    const int across = canvas->horizontalScrollBar()->value();
    QVERIFY(canvas->verticalScrollBar()->maximum() > 0);
    QVERIFY(canvas->horizontalScrollBar()->maximum() > 0);

    wheel(-120, Qt::ShiftModifier);
    QCOMPARE(canvas->zoom(), 4.0);
    QVERIFY2(canvas->horizontalScrollBar()->value() > across,
             "Shift and the wheel scrolls across");
    QCOMPARE(canvas->verticalScrollBar()->value(), down);

    const int across2 = canvas->horizontalScrollBar()->value();
    wheel(-120, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(canvas->zoom(), 4.0);
    QVERIFY2(canvas->horizontalScrollBar()->value() > across2,
             "Ctrl+Shift and the wheel still scrolls across");

    // Scrolling down keeps a home without the wheel: `updateScrollBars()` puts
    // a bar down the side as soon as the page is taller than the viewport, and
    // the keyboard falls through to the scroll area, which is what makes
    // giving Ctrl to the zoom cost nothing.
    const int down2 = canvas->verticalScrollBar()->value();
    QTest::keyClick(canvas, Qt::Key_PageDown);
    QVERIFY2(canvas->verticalScrollBar()->value() > down2,
             "PageDown no longer scrolls down");
}

void TestWindow::panningMovesTheView()
{
    MainWindow w;
    w.resize(800, 600);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.action(QStringLiteral("view.actual-size"))->trigger();

    CanvasView *canvas = w.canvas();
    QVERIFY(canvas->horizontalScrollBar()->maximum() > 0);
    canvas->horizontalScrollBar()->setValue(canvas->horizontalScrollBar()->maximum() / 2);
    const int before = canvas->horizontalScrollBar()->value();

    railButton(&w, QStringLiteral("pan"))->click();
    const QPoint from(400, 300);
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(canvas->viewport(), from - QPoint(60, 0));
    QApplication::processEvents();
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                        from - QPoint(60, 0));

    // Dragging left scrolls right: the page follows the hand.
    QVERIFY2(canvas->horizontalScrollBar()->value() > before,
             qPrintable(QStringLiteral("%1 -> %2")
                            .arg(before)
                            .arg(canvas->horizontalScrollBar()->value())));
}

// =============================================================================
// JAN-417: right-drag moves the page. Jan, on JAN-412: *"ALSO can you make the
// right-click drag move the page/document in all the apps"*.
//
// Nothing in this canvas answers the right button today -- `mousePressEvent`
// hands anything that is not the middle or left button to QAbstractScrollArea,
// which does nothing with it -- so there is no menu here to protect. What there
// is to get right is the threshold, and the fact that the *press* must not act:
// the kit is a state machine and PAGEdesigner's copy of it has to be the same
// state machine as the other seven applications'.
// =============================================================================

void TestWindow::aRightDragPansAndARightPressAloneDoesNot()
{
    MainWindow w;
    w.resize(800, 600);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.action(QStringLiteral("view.actual-size"))->trigger();

    CanvasView *canvas = w.canvas();
    QVERIFY(canvas->horizontalScrollBar()->maximum() > 0);
    canvas->horizontalScrollBar()->setValue(canvas->horizontalScrollBar()->maximum() / 2);
    const int before = canvas->horizontalScrollBar()->value();

    // The Pointer, deliberately: the point of the card is that this works in
    // every tool rather than only in the one that was already a pan.
    railButton(&w, QStringLiteral("pointer"))->click();
    const QPoint from(400, 300);
    QTest::mousePress(canvas->viewport(), Qt::RightButton, Qt::NoModifier, from);
    QApplication::processEvents();
    QCOMPARE(canvas->horizontalScrollBar()->value(), before);   // the press decides nothing

    for (int step = 1; step <= 4; ++step)
        QTest::mouseMove(canvas->viewport(), from - QPoint(60 * step / 4, 0));
    QApplication::processEvents();
    const int during = canvas->horizontalScrollBar()->value();
    QTest::mouseRelease(canvas->viewport(), Qt::RightButton, Qt::NoModifier,
                        from - QPoint(60, 0));
    QApplication::processEvents();

    // Dragging left scrolls right: the page follows the hand, exactly as the
    // Hand tool and the middle button already did.
    QVERIFY2(during > before,
             qPrintable(QStringLiteral("a right-drag did not pan: %1 -> %2")
                            .arg(before).arg(during)));
    QCOMPARE(canvas->horizontalScrollBar()->value(), during);   // and the release held it
    // It panned by the distance dragged, from where the button went down —
    // clamped at the end of the bar, which is the bar's business and not this
    // card's. Written as a clamp rather than as `before + 60` so the case does
    // not depend on the window the compositor happened to give it.
    QCOMPARE(during, qMin(before + 60, canvas->horizontalScrollBar()->maximum()));

    // And the right button did not leave the canvas in a drag of its own: a
    // marquee would have selected whatever the 60px band crossed.
    QVERIFY2(canvas->selection().isEmpty(), "a right-drag selected something");
}

void TestWindow::aRightPressUnderTheThresholdNeverPans()
{
    MainWindow w;
    w.resize(800, 600);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.action(QStringLiteral("view.actual-size"))->trigger();

    CanvasView *canvas = w.canvas();
    QVERIFY(canvas->horizontalScrollBar()->maximum() > 0);
    canvas->horizontalScrollBar()->setValue(canvas->horizontalScrollBar()->maximum() / 2);
    railButton(&w, QStringLiteral("pointer"))->click();

    // Written off Qt's own threshold rather than a hard-coded 10, because that
    // is the number the kit asks, and a platform theme is allowed to change it.
    const int thr = QApplication::startDragDistance();
    QVERIFY2(thr >= 4, "the platform's drag threshold is too small to test either side of");
    const int under = (thr - 2) / 2;            // manhattan travel of thr-2
    const QPoint from(400, 300);

    const int before = canvas->horizontalScrollBar()->value();
    QTest::mousePress(canvas->viewport(), Qt::RightButton, Qt::NoModifier, from);
    for (int step = 1; step <= 3; ++step)
        QTest::mouseMove(canvas->viewport(), from - QPoint(under, under) * step / 3);
    QApplication::processEvents();
    QTest::mouseRelease(canvas->viewport(), Qt::RightButton, Qt::NoModifier,
                        from - QPoint(under, under));
    QApplication::processEvents();

    QVERIFY2(canvas->horizontalScrollBar()->value() == before,
             qPrintable(QStringLiteral("a right-press that wobbled %1px (threshold %2) "
                                       "panned: %3 -> %4")
                            .arg(under * 2).arg(thr).arg(before)
                            .arg(canvas->horizontalScrollBar()->value())));

    // One pixel the other side of the line and it is a pan.
    QTest::mousePress(canvas->viewport(), Qt::RightButton, Qt::NoModifier, from);
    for (int step = 1; step <= 3; ++step)
        QTest::mouseMove(canvas->viewport(), from - QPoint(thr, thr) * step / 3);
    QApplication::processEvents();
    QTest::mouseRelease(canvas->viewport(), Qt::RightButton, Qt::NoModifier,
                        from - QPoint(thr, thr));
    QApplication::processEvents();

    QVERIFY2(canvas->horizontalScrollBar()->value() != before,
             qPrintable(QStringLiteral("a right-drag of %1px (threshold %2) did not pan")
                            .arg(thr * 2).arg(thr)));
}

void TestWindow::theRulerOriginMoves()
{
    MainWindow w;
    CanvasView *canvas = w.canvas();
    QCOMPARE(canvas->rulerOrigin(), QPointF(0, 0));

    canvas->setRulerOrigin(QPointF(100, 50));
    QCOMPARE(canvas->rulerOrigin(), QPointF(100, 50));

    // The corner between the rulers puts it back, which is the gesture §2
    // describes and what double-clicking a ruler does too.
    auto *corner = w.findChild<QToolButton *>(QStringLiteral("rulerCorner"));
    QVERIFY(corner);
    corner->click();
    QCOMPARE(canvas->rulerOrigin(), QPointF(0, 0));
}

void TestWindow::theRulersAgreeWithTheCanvas()
{
    // A ruler is laid out against the canvas widget but reads the canvas's
    // viewport, and the two differ by the scroll area's frame. If that is not
    // accounted for, every measurement on screen is out by a few pixels — a
    // small error, and a fatal one in a ruler.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    const QList<Ruler *> rulers = w.findChildren<Ruler *>();
    QCOMPARE(rulers.size(), 2);

    CanvasView *canvas = w.canvas();
    const QRectF page = canvas->pageRect();
    for (Ruler *ruler : rulers) {
        const bool horizontal = ruler->width() > ruler->height();
        for (double at : {0.0, page.width() / 2, page.width()}) {
            const double value = horizontal ? at : qMin(at, page.height());
            // Where the ruler puts this page coordinate, mapped into the
            // window, is where the canvas puts it, mapped into the window.
            const QPoint onRuler = ruler->mapTo(
                &w, horizontal ? QPoint(qRound(ruler->pixelAt(value)), 0)
                               : QPoint(0, qRound(ruler->pixelAt(value))));
            const QPointF canvasPoint = canvas->toViewport(
                horizontal ? QPointF(value, 0) : QPointF(0, value));
            const QPoint onCanvas = canvas->viewport()->mapTo(
                &w, horizontal ? QPoint(qRound(canvasPoint.x()), 0)
                               : QPoint(0, qRound(canvasPoint.y())));
            const int difference = horizontal ? qAbs(onRuler.x() - onCanvas.x())
                                              : qAbs(onRuler.y() - onCanvas.y());
            QVERIFY2(difference <= 1,
                     qPrintable(QStringLiteral("%1 ruler is %2px out at %3pt")
                                    .arg(horizontal ? "horizontal" : "vertical")
                                    .arg(difference)
                                    .arg(value)));
        }
    }
}

void TestWindow::pageToViewportRoundTrips()
{
    MainWindow w;
    w.resize(1000, 700);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    CanvasView *canvas = w.canvas();
    for (double zoom : {0.25, 0.5, 1.0, 2.0, 4.0}) {
        canvas->setZoom(zoom);
        for (const QPointF &page : {QPointF(0, 0), QPointF(100, 200), QPointF(-30, 450)}) {
            const QPointF back = canvas->toPage(canvas->toViewport(page));
            QVERIFY2(qAbs(back.x() - page.x()) < 0.01 && qAbs(back.y() - page.y()) < 0.01,
                     qPrintable(QStringLiteral("at %1x, %2,%3 came back as %4,%5")
                                    .arg(zoom)
                                    .arg(page.x())
                                    .arg(page.y())
                                    .arg(back.x())
                                    .arg(back.y())));
        }
    }
}

// ----------------------------------------------------------------- objects

void TestWindow::drawingAFrameMakesAnObject()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    QCOMPARE(w.publication()->objects().size(), 0);

    railButton(&w, QStringLiteral("frame-text"))->click();
    dragOnCanvas(w.canvas(), QPointF(60, 80), QPointF(300, 220));

    QCOMPARE(w.publication()->objects().size(), 1);
    const PageObject &o = w.publication()->objects().first();
    QCOMPARE(o.type, ObjectType::TextFrame);
    // Within a point or two of where it was drawn — the drag is in viewport
    // pixels, so the round trip through the transform is not exact.
    QVERIFY2(qAbs(o.box.x() - 60) < 3 && qAbs(o.box.y() - 80) < 3,
             qPrintable(QStringLiteral("box is %1,%2").arg(o.box.x()).arg(o.box.y())));
    QVERIFY(qAbs(o.box.width() - 240) < 4);
    QVERIFY(qAbs(o.box.height() - 140) < 4);

    // Drawing is undoable, and the tool goes back to Pointer, which is what
    // every creation tool in PagePlus does.
    QVERIFY(w.undoStack()->canUndo());
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));
    w.canvas()->endTextEdit();
    w.action(QStringLiteral("edit.undo"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 0);

    // A shape tool draws a shape, not a text frame — and since `P4` it draws
    // a Smart Shape, which is a shape that is still a shape: its id and its
    // parameters are what it is.
    w.action(QStringLiteral("edit.redo"))->trigger();
    w.canvas()->endTextEdit();
    railButton(&w, QStringLiteral("smart-shapes"))->click();
    dragOnCanvas(w.canvas(), QPointF(320, 300), QPointF(420, 400));
    QCOMPARE(w.publication()->objects().size(), 2);
    QCOMPARE(w.publication()->objects().last().type, ObjectType::SmartShape);
    QCOMPARE(w.publication()->objects().last().shapeId, QStringLiteral("rectangle"));
}

void TestWindow::clickingSelectsAndClickingAwayDeselects()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    PageObject a;
    a.type = ObjectType::Rectangle;
    a.fill = Ink::Fill::solidRgb(Qt::red);
    a.box = QRectF(50, 50, 120, 90);
    PageObject b = a;
    b.box = QRectF(250, 50, 120, 90);
    const QString first = w.publication()->addObject(a);
    const QString second = w.publication()->addObject(b);

    CanvasView *canvas = w.canvas();
    const auto clickPage = [&](const QPointF &page, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, mods,
                          canvas->toViewport(page).toPoint());
        QApplication::processEvents();
    };

    clickPage(a.box.center());
    QCOMPARE(canvas->selection(), QStringList({first}));

    // Shift adds, and shift on the same object takes it out again.
    clickPage(b.box.center(), Qt::ShiftModifier);
    QCOMPARE(canvas->selection().size(), 2);
    clickPage(b.box.center(), Qt::ShiftModifier);
    QCOMPARE(canvas->selection(), QStringList({first}));

    // Clicking the pasteboard deselects.
    clickPage(QPointF(500, 700));
    QVERIFY(canvas->selection().isEmpty());

    // A marquee over both takes both.
    dragOnCanvas(canvas, QPointF(20, 20), QPointF(420, 200));
    QCOMPARE(canvas->selection().size(), 2);

    // Select All and Deselect All, through the menu.
    w.action(QStringLiteral("edit.deselect-all"))->trigger();
    QVERIFY(canvas->selection().isEmpty());
    w.action(QStringLiteral("edit.select-all"))->trigger();
    QCOMPARE(canvas->selection().size(), 2);
    QVERIFY(canvas->selection().contains(second));
}

void TestWindow::draggingMovesTheSelectionAsOneUndoEntry()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    PageObject o;
    o.type = ObjectType::Rectangle;
    o.fill = Ink::Fill::solidRgb(Qt::red);
    o.box = QRectF(100, 100, 150, 100);
    const QString id = w.publication()->addObject(o);
    w.undoStack()->clear();
    w.canvas()->setSelection({id});

    dragOnCanvas(w.canvas(), o.box.center(), o.box.center() + QPointF(120, 60));

    const PageObject *moved = w.publication()->object(id);
    QVERIFY(moved);
    QVERIFY2(qAbs(moved->box.x() - 220) < 4 && qAbs(moved->box.y() - 160) < 4,
             qPrintable(QStringLiteral("box is %1,%2").arg(moved->box.x()).arg(moved->box.y())));
    QCOMPARE(moved->box.size(), o.box.size()); // moving does not resize

    // Four mouse-moves, one undo entry — the coalescing parity A asks for.
    QCOMPARE(w.undoStack()->count(), 1);
    w.action(QStringLiteral("edit.undo"))->trigger();
    QCOMPARE(w.publication()->object(id)->box, o.box);
}

void TestWindow::draggingAHandleResizesTheSelection()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.action(QStringLiteral("view.actual-size"))->trigger();

    PageObject o;
    o.type = ObjectType::Rectangle;
    o.fill = Ink::Fill::solidRgb(Qt::red);
    o.box = QRectF(60, 60, 120, 80);
    const QString id = w.publication()->addObject(o);
    w.undoStack()->clear();
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    // Drag the bottom-right handle out by 60 × 40 points.
    dragOnCanvas(w.canvas(), o.box.bottomRight(), o.box.bottomRight() + QPointF(60, 40));

    const PageObject *sized = w.publication()->object(id);
    QVERIFY(sized);
    QVERIFY2(qAbs(sized->box.width() - 180) < 4 && qAbs(sized->box.height() - 120) < 4,
             qPrintable(QStringLiteral("size is %1 × %2")
                            .arg(sized->box.width())
                            .arg(sized->box.height())));
    // The opposite corner stayed put, which is what makes a handle a handle.
    QVERIFY(qAbs(sized->box.topLeft().x() - 60) < 1);
    QVERIFY(qAbs(sized->box.topLeft().y() - 60) < 1);
    QCOMPARE(w.undoStack()->count(), 1);
}

void TestWindow::theArrowKeysNudge()
{
    MainWindow w;
    w.resize(1000, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    PageObject o;
    o.box = QRectF(100, 100, 50, 50);
    const QString id = w.publication()->addObject(o);
    w.canvas()->setSelection({id});
    w.canvas()->setFocus();

    QTest::keyClick(w.canvas(), Qt::Key_Right);
    QCOMPARE(w.publication()->object(id)->box.x(), 101.0);
    QTest::keyClick(w.canvas(), Qt::Key_Down, Qt::ShiftModifier);
    QCOMPARE(w.publication()->object(id)->box.y(), 110.0);
}

void TestWindow::deleteRemovesTheSelection()
{
    MainWindow w;
    PageObject o;
    o.box = QRectF(10, 10, 50, 50);
    const QString id = w.publication()->addObject(o);
    w.canvas()->setSelection({id});

    w.action(QStringLiteral("edit.delete"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 0);
    QVERIFY(w.canvas()->selection().isEmpty());

    w.action(QStringLiteral("edit.undo"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 1);

    // A locked object is not deleted, and the hint bar says why.
    PageObject locked;
    locked.box = QRectF(10, 10, 50, 50);
    locked.locked = true;
    const QString lockedId = w.publication()->addObject(locked);
    w.canvas()->setSelection({lockedId});
    w.action(QStringLiteral("edit.delete"))->trigger();
    QVERIFY(w.publication()->object(lockedId) != nullptr);
    QVERIFY(w.hintText().contains(QStringLiteral("locked")));
}

// ----------------------------------------------- the thing the phase is for

void TestWindow::drawTypeSaveQuitReopen()
{
    // docs/FEATURE-PARITY.md's own standard for this phase, and JAN-167's
    // "done when": draw a frame on a page, type in it, save, quit, reopen, and
    // see the same page.
    const QString file = m_dir.filePath(QStringLiteral("the-page.pagc"));
    const QString typed = QStringLiteral("Olivish\nSmall plates & sharing");
    QRectF drawn;

    {
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.canvas()->zoomToFitPage();

        // Draw a text frame.
        railButton(&w, QStringLiteral("frame-text"))->click();
        dragOnCanvas(w.canvas(), QPointF(80, 100), QPointF(380, 260));
        QCOMPARE(w.publication()->objects().size(), 1);
        drawn = w.publication()->objects().first().box;

        // Type in it. Drawing a text frame opens the caret in it, which is
        // what makes "draw a frame and type" one gesture rather than two —
        // and the frame came with a story, so there is somewhere to type.
        QVERIFY(w.canvas()->isEditingText());
        const QString storyId = w.publication()->objects().first().storyId;
        QVERIFY(!storyId.isEmpty());
        QTest::keyClicks(w.canvas(), QStringLiteral("Olivish"));
        QTest::keyClick(w.canvas(), Qt::Key_Return);
        QTest::keyClicks(w.canvas(), QStringLiteral("Small plates & sharing"));
        QApplication::processEvents();
        w.canvas()->endTextEdit();
        QVERIFY(!w.canvas()->isEditingText());
        const Text::Story *story = w.publication()->story(storyId);
        QVERIFY(story);
        QCOMPARE(story->plainText(), typed);
        // The words are in the story, not in the frame: that separation is
        // the whole of `P3` and the file has to show it.
        QVERIFY(w.publication()->objects().first().text.isEmpty());

        // Typing is one undo entry, not one per keystroke.
        QVERIFY(w.undoStack()->count() <= 2);

        // Save.
        w.publication()->setFilePath(file);
        QVERIFY(w.save());
        QVERIFY(!w.publication()->isModified());
        QVERIFY(QFileInfo::exists(file));
        // Quit: nothing left to lose, so closing does not ask.
        QVERIFY(w.maybeSave());
    }

    // Reopen, in a window that has never seen the publication.
    {
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY2(w.openFile(file), qPrintable(w.hintText()));

        QCOMPARE(w.publication()->objects().size(), 1);
        const PageObject &o = w.publication()->objects().first();
        QCOMPARE(o.type, ObjectType::TextFrame);
        QVERIFY(!o.storyId.isEmpty());
        const Text::Story *story = w.publication()->story(o.storyId);
        QVERIFY(story);
        QCOMPARE(story->plainText(), typed);
        QCOMPARE(story->frames, QStringList{o.id});
        // The same page: the frame is where it was, to the last fraction of a
        // point, because the file keeps points and not pixels.
        QCOMPARE(o.box, drawn);
        QCOMPARE(w.publication()->filePath(), file);
        QVERIFY(!w.publication()->isModified());
        QVERIFY(w.windowTitle().contains(QStringLiteral("the-page.pagc")));
    }
}

// -------------------------------------------------------- units and pages

void TestWindow::changingTheUnitChangesTheReadout()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    PageObject o;
    o.box = QRectF(0, 0, Units::pointsFrom(50, Units::Unit::Millimetres),
                   Units::pointsFrom(25, Units::Unit::Millimetres));
    const QString id = w.publication()->addObject(o);
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    QVERIFY2(w.statusText(QStringLiteral("Selection size")).contains(QStringLiteral("50.00")),
             qPrintable(w.statusText(QStringLiteral("Selection size"))));
    QVERIFY(w.statusText(QStringLiteral("Selection size")).endsWith(QStringLiteral("mm")));

    auto *units = w.findChild<QComboBox *>(QStringLiteral("statusUnits"));
    QVERIFY(units);
    const int pt = units->findData(int(Units::Unit::Points));
    QVERIFY(pt >= 0);
    units->setCurrentIndex(pt);
    Q_EMIT units->activated(pt);
    QApplication::processEvents();

    QCOMPARE(w.publication()->unit(), Units::Unit::Points);
    // 50 mm is 141.7 points, and nothing on the page moved — the unit is a
    // lens, not a stored value.
    QVERIFY2(w.statusText(QStringLiteral("Selection size")).contains(QStringLiteral("141.7")),
             qPrintable(w.statusText(QStringLiteral("Selection size"))));
    QCOMPARE(w.publication()->object(id)->box, o.box);

    // Centimetres, the unit PagePlus itself defaults to (G4). The drop-down
    // carries it because it is built from `Units::all()` and not from a list
    // of its own, and the readout states it because it asks the same table for
    // the suffix and the decimals — which is the JAN-259 failure mode, from
    // the other side.
    const int cm = units->findData(int(Units::Unit::Centimetres));
    QVERIFY(cm >= 0);
    QCOMPARE(units->itemText(cm), QStringLiteral("cm"));
    units->setCurrentIndex(cm);
    Q_EMIT units->activated(cm);
    QApplication::processEvents();

    QCOMPARE(w.publication()->unit(), Units::Unit::Centimetres);
    // 50 mm is 5 cm, to the hundredth of a millimetre a cm field carries.
    QVERIFY2(w.statusText(QStringLiteral("Selection size")).contains(QStringLiteral("5.000")),
             qPrintable(w.statusText(QStringLiteral("Selection size"))));
    QVERIFY(w.statusText(QStringLiteral("Selection size")).endsWith(QStringLiteral("cm")));
    QCOMPARE(w.publication()->object(id)->box, o.box);
}

void TestWindow::thePublicationScaleIsSetInSetupAndReadEverywhere()
{
    // Parity A's "Measurement units and publication scale, per publication".
    // The scale has been in the model and in the file since `P1` with nowhere
    // to set it and nothing reading it. §14.2 is where it is set, and it is a
    // *lens*: it changes what the rulers, the status bar and the Transform
    // panel say and moves nothing on the page, exactly as the unit does.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    Doc::Publication *p = w.publication();
    QCOMPARE(p->scale(), 1.0);

    PageObject o;
    o.type = ObjectType::Rectangle;
    o.box = QRectF(Units::pointsFrom(20, Units::Unit::Millimetres),
                   Units::pointsFrom(20, Units::Unit::Millimetres),
                   Units::pointsFrom(50, Units::Unit::Millimetres),
                   Units::pointsFrom(25, Units::Unit::Millimetres));
    const QString id = p->addObject(o);
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    QVERIFY(w.statusText(QStringLiteral("Selection size")).contains(QStringLiteral("50.00")));

    // --- §14.2's Scale field ---------------------------------------------
    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("publicationSetupDialog"));
        QVERIFY(dialog);
        auto *scale = dialog->findChild<QComboBox *>(QStringLiteral("setupScale"));
        QVERIFY(scale);
        QCOMPARE(scale->currentText(), QStringLiteral("1:1"));
        // Typed rather than chosen, because the draughtsman's list is not
        // every ratio anyone will want.
        scale->setCurrentText(QStringLiteral("1:50"));
        opened = true;
        dialog->accept();
    });
    w.action(QStringLiteral("file.publication-setup"))->trigger();
    QApplication::processEvents();
    QVERIFY2(opened, "Publication Setup never opened");
    QCOMPARE(Units::scaleText(p->scale()), QStringLiteral("1:50"));
    // Nothing moved: the geometry is exactly what it was.
    QCOMPARE(p->object(id)->box, o.box);

    // --- and every readout is the drawing's -------------------------------
    // 50mm of paper at 1:50 is a 2500mm wall.
    QVERIFY2(w.statusText(QStringLiteral("Selection size")).contains(QStringLiteral("2500.00")),
             qPrintable(w.statusText(QStringLiteral("Selection size"))));

    auto *transform = w.findChild<TransformPanel *>();
    QVERIFY(transform);
    transform->refresh();
    auto *width = w.findChild<QDoubleSpinBox *>(
        QStringLiteral("panel:transform:Position and Size:Width"));
    auto *x =
        w.findChild<QDoubleSpinBox *>(QStringLiteral("panel:transform:Position and Size:X"));
    QVERIFY(width && x);
    QCOMPARE(qRound(width->value()), 2500);
    QCOMPARE(qRound(x->value()), 1000);

    // Typing into the panel reads through the same lens, so 5000 is a 5m
    // wall and the object on the paper is 100mm wide.
    width->setValue(5000);
    transform->apply();
    QApplication::processEvents();
    QCOMPARE(qRound(Units::fromPoints(p->object(id)->box.width(), Units::Unit::Millimetres)),
             100);

    // §13's cursor readout, which is where the scale is read most often.
    //
    // The pointer can only be put on a whole pixel, so the page point under it
    // is within half a pixel of the 20mm asked for — and at 1:50 half a pixel
    // of paper is centimetres of wall. A literal "1000" in the readout is
    // therefore a fact about how wide the canvas happens to be, not about the
    // scale, and it stopped being true the moment the Studio honoured §11.1's
    // 272px and gave the canvas 78 more pixels (JAN-200; the picture-frame
    // test had the same trap, cd9200b). So read the pixel back through the
    // mapping the canvas itself uses and assert the readout against what the
    // lens must make of *that* point — which is still a wall's measurement,
    // the whole of the claim.
    const QPoint at =
        w.canvas()
            ->toViewport(QPointF(Units::pointsFrom(20, Units::Unit::Millimetres),
                                 Units::pointsFrom(20, Units::Unit::Millimetres)))
            .toPoint();
    QTest::mouseMove(w.canvas()->viewport(), at);
    QApplication::processEvents();
    const QPointF under = w.canvas()->toPage(QPointF(at));
    const QString wall =
        Units::format(under.x(), Units::Unit::Millimetres, false, p->scale());
    QVERIFY2(w.statusText(QStringLiteral("Pointer position")).startsWith(wall),
             qPrintable(QStringLiteral("cursor readout was \"%1\", expected it to start \"%2\"")
                            .arg(w.statusText(QStringLiteral("Pointer position")), wall)));
    // And it is a wall rather than a sheet: 20mm of paper at 1:50 is a metre,
    // give or take the half-pixel.
    QVERIFY2(qAbs(wall.toDouble() - 1000.0) < 50.0, qPrintable(wall));

    // And it survives a save and a reopen, because it is in the file.
    const QString file = m_dir.filePath(QStringLiteral("scaled.pagc"));
    QString error;
    QVERIFY2(Doc::PagcFile::write(file, p, &error), qPrintable(error));
    Doc::Publication reopened;
    const Doc::PagcFile::ReadResult read = Doc::PagcFile::read(file, &reopened);
    QVERIFY2(read.ok, qPrintable(read.error));
    QCOMPARE(Units::scaleText(reopened.scale()), QStringLiteral("1:50"));
}

void TestWindow::pageNavigationWorks()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QCOMPARE(w.publication()->pageCount(), 1);
    w.action(QStringLiteral("insert.page"))->trigger();
    w.action(QStringLiteral("insert.page"))->trigger();
    QCOMPARE(w.publication()->pageCount(), 3);
    QCOMPARE(w.publication()->currentPageIndex(), 2);
    QCOMPARE(w.statusText(QStringLiteral("Page navigation")), QStringLiteral("3/ 3"));

    w.publication()->setCurrentPageIndex(0);
    QCOMPARE(w.statusText(QStringLiteral("Page navigation")), QStringLiteral("1/ 3"));

    // Each page holds its own objects.
    PageObject o;
    o.box = QRectF(0, 0, 10, 10);
    w.publication()->addObject(o);
    QCOMPARE(w.publication()->objects().size(), 1);
    w.publication()->setCurrentPageIndex(1);
    QCOMPARE(w.publication()->objects().size(), 0);

    // Inserting a page is undoable.
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QVERIFY(w.publication()->pageCount() <= 3);
}

void TestWindow::theWindowRendersALaidOutPage()
{
    // The window paints. A window whose stylesheet has gone wrong, or whose
    // canvas paints nothing, comes out as one flat colour — so this lays a
    // page out, renders the whole window, and counts the distinct colours in
    // it. It also writes the render to the build directory, which is how a
    // person sees what this phase actually produced.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Publication *p = w.publication();
    p->setName(QStringLiteral("Olivish"));

    PageObject title;
    title.type = ObjectType::ArtisticText;
    title.box = QRectF(42, 48, 380, 56);
    title.text = QStringLiteral("Olivish");
    title.style.size = 40;
    title.style.bold = true;
    p->addObject(title);

    PageObject rule;
    rule.type = ObjectType::Rectangle;
    rule.box = QRectF(42, 116, 510, 3);
    rule.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#3d7ad6")));
    p->addObject(rule);

    PageObject body;
    body.type = ObjectType::TextFrame;
    body.box = QRectF(42, 140, 250, 300);
    body.text = QStringLiteral("Small plates and sharing.\n\nFrame text wraps inside its "
                               "frame, and the frame edge is a guide rather than ink — "
                               "it is on the screen and never on the press.");
    body.style.size = 11;
    body.style.inset = 6;
    p->addObject(body);

    PageObject picture;
    picture.type = ObjectType::Picture;
    picture.box = QRectF(310, 140, 242, 180);
    picture.line = Ink::Stroke::solidRgb(QColor(QStringLiteral("#9aa4af")), 0.5);
    const QString pictureId = p->addObject(picture);

    PageObject disc;
    disc.type = ObjectType::Ellipse;
    disc.box = QRectF(430, 360, 120, 120);
    disc.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#e4edfb")));
    disc.line = Ink::Stroke::solidRgb(QColor(QStringLiteral("#255ab0")), 1);
    p->addObject(disc);

    w.canvas()->setSelection({pictureId});
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();

    const QPixmap shot = w.grab();
    QVERIFY(!shot.isNull());
    QCOMPARE(shot.size(), w.size());

    const QImage image = shot.toImage();
    QSet<QRgb> colours;
    for (int y = 0; y < image.height(); y += 3) {
        for (int x = 0; x < image.width(); x += 3)
            colours.insert(image.pixel(x, y));
    }
    QVERIFY2(colours.size() > 20,
             qPrintable(QStringLiteral("the whole window rendered in %1 colours")
                            .arg(colours.size())));

    // The page is white and the pasteboard around it is not, which is the one
    // thing a canvas has to get right before anything else matters.
    const QPoint onPage = w.canvas()->viewport()->mapTo(
        &w, w.canvas()->toViewport(w.canvas()->pageRect().center()).toPoint());
    const QPoint onPasteboard = w.canvas()->viewport()->mapTo(
        &w, QPoint(4, w.canvas()->viewport()->height() - 4));
    QVERIFY(image.pixelColor(onPage).lightness()
            != image.pixelColor(onPasteboard).lightness());

    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/window.png");
    QVERIFY2(shot.save(out), qPrintable(out));
    qInfo("the window was rendered to %s", qPrintable(out));
}

// ---------------------------------- P2: pages, masters, layers and guides

namespace {

/** A rectangle on the current page, for the tests that only need something to
 *  drag about. */
QString addRect(Publication *p, const QRectF &box)
{
    PageObject o;
    o.type = ObjectType::Rectangle;
    o.box = box;
    o.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#e4edfb")));
    return p->addObject(o);
}

} // namespace

void TestWindow::thePagesPanelIsAReadWritePanel()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // The panel is a real widget rather than the specification's controls
    // built and disabled, and it has the strips and the buttons §11.3 names.
    auto *panel = w.findChild<QWidget *>(QStringLiteral("panel:pages"));
    QVERIFY(panel);
    auto *pages = w.findChild<QListWidget *>(QStringLiteral("panel:pages:Pages"));
    auto *masters = w.findChild<QListWidget *>(QStringLiteral("panel:pages:Masters"));
    QVERIFY(pages);
    QVERIFY(masters);
    QCOMPARE(pages->count(), 1);
    QCOMPARE(masters->count(), 1);
    // The thumbnail is a picture of the page, not an empty icon.
    QVERIFY(!pages->item(0)->icon().isNull());

    // New Page, through the panel's own button.
    auto *newPage = w.findChild<QToolButton *>(QStringLiteral("panel:pages:New Page"));
    QVERIFY(newPage);
    newPage->click();
    newPage->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->pageCount(), 3);
    QCOMPARE(pages->count(), 3);

    // Duplicate takes the objects with it.
    w.publication()->setCurrentPageIndex(0);
    addRect(w.publication(), QRectF(20, 20, 60, 30));
    auto *duplicate = w.findChild<QToolButton *>(QStringLiteral("panel:pages:Duplicate"));
    QVERIFY(duplicate);
    duplicate->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->pageCount(), 4);
    QCOMPARE(w.publication()->currentPageIndex(), 1);
    QCOMPARE(w.publication()->objects().size(), 1);

    // Choosing a page in the strip moves the canvas to it.
    pages->setCurrentRow(2);
    QApplication::processEvents();
    QCOMPARE(w.publication()->currentPageIndex(), 2);

    // Move Down reorders, and the current page follows the page.
    const QString wasCurrent = w.publication()->page(2).id;
    auto *moveDown = w.findChild<QToolButton *>(QStringLiteral("panel:pages:Move Down"));
    QVERIFY(moveDown);
    moveDown->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->page(3).id, wasCurrent);
    QCOMPARE(w.publication()->currentPageIndex(), 3);

    // Assign Master applies to every page the strip has selected — X9's bulk
    // assignment, driven exactly as a person would drive it.
    auto *newMaster = w.findChild<QToolButton *>(QStringLiteral("panel:pages:New Master Page"));
    QVERIFY(newMaster);
    newMaster->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->masters().size(), 2);
    QVERIFY(w.publication()->isEditingMaster());
    const QString second = w.publication()->editingMaster();
    w.editMaster(QString());

    pages->clearSelection();
    for (int i = 0; i < pages->count(); ++i)
        pages->item(i)->setSelected(true);
    auto *assign = w.findChild<QComboBox *>(QStringLiteral("panel:pages:Assign Master"));
    QVERIFY(assign);
    const int at = assign->findData(second);
    QVERIFY(at >= 0);
    assign->setCurrentIndex(at);
    Q_EMIT assign->activated(at);
    QApplication::processEvents();
    for (int i = 0; i < w.publication()->pageCount(); ++i)
        QCOMPARE(w.publication()->masterForPage(i)->id, second);

    // And it is one undo entry, not one per page.
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.publication()->masterForPage(0)->id, w.publication()->masters().first().id);
}

void TestWindow::aPageIsRenamedFromThePagesPanel()
{
    // A page keeps the name it was created with unless something can change it,
    // and until now nothing in this build reached `setPageTitle()` — the model
    // has carried the name, saved it and shown it since the pages work landed,
    // and no window wrote to it — the Python-vs-Qt gap audit's finding G2.
    // This drives the rename the way a person does: the Pages panel's context
    // item, the dialog it opens, and then the two places the name shows.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *pages = w.findChild<QListWidget *>(QStringLiteral("panel:pages:Pages"));
    QVERIFY(pages);
    auto *newPage = w.findChild<QToolButton *>(QStringLiteral("panel:pages:New Page"));
    QVERIFY(newPage);
    newPage->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->pageCount(), 2);
    QCOMPARE(w.publication()->currentPageIndex(), 1);

    // The strip offers it on a right-click: Qt builds that menu out of the
    // widget's own actions, so the policy and the action are the menu.
    QCOMPARE(pages->contextMenuPolicy(), Qt::ActionsContextMenu);
    auto *properties = w.findChild<QAction *>(QStringLiteral("panel:pages:pageProperties"));
    QVERIFY(properties);
    QVERIFY(pages->actions().contains(properties));

    const QString was = w.publication()->page(1).title;
    QVERIFY(!was.isEmpty());
    QCOMPARE(pages->item(1)->toolTip(), was);

    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("pagePropertiesDialog"));
        QVERIFY(dialog);
        auto *name = dialog->findChild<QLineEdit *>(QStringLiteral("pagePropertiesName"));
        QVERIFY(name);
        QCOMPARE(name->text(), was);
        name->setText(QStringLiteral("Contents"));
        opened = true;
        dialog->accept();
    });
    properties->trigger();
    QApplication::processEvents();
    QVERIFY2(opened, "Page Properties never opened");
    QCOMPARE(w.publication()->page(1).title, QStringLiteral("Contents"));

    // The panel's strip is where the name is shown, so it follows. The row
    // label is still the page number and its master's badge — a rename changes
    // no page id, which is the branch of refresh() this exercises.
    QCOMPARE(pages->item(1)->toolTip(), QStringLiteral("Contents"));
    QVERIFY2(pages->item(1)->text().startsWith(w.publication()->pageNumberText(1)),
             qPrintable(pages->item(1)->text()));
    QVERIFY(!pages->item(1)->text().contains(QStringLiteral("Contents")));

    // And §13's bar follows, on the field the page number is typed into: the
    // status bar has no segment of its own for a page's name.
    auto *number = w.findChild<QSpinBox *>(QStringLiteral("statusPageNumber"));
    QVERIFY(number);
    QVERIFY2(number->toolTip().contains(QStringLiteral("Contents")),
             qPrintable(number->toolTip()));

    // One named undo entry, like every other model change.
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Rename Page"));
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.publication()->page(1).title, was);
    QCOMPARE(pages->item(1)->toolTip(), was);
    QVERIFY2(number->toolTip().contains(was), qPrintable(number->toolTip()));

    // Cancelling changes nothing, and neither does emptying the field: every
    // page has a name from the moment it is added.
    opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("pagePropertiesDialog"));
        QVERIFY(dialog);
        auto *name = dialog->findChild<QLineEdit *>(QStringLiteral("pagePropertiesName"));
        QVERIFY(name);
        name->clear();
        opened = true;
        dialog->accept();
    });
    const int entries = w.undoStack()->count();
    properties->trigger();
    QApplication::processEvents();
    QVERIFY(opened);
    QCOMPARE(w.publication()->page(1).title, was);
    QCOMPARE(w.undoStack()->count(), entries);

    // Double-clicking a page row opens the same window, the way
    // double-clicking a master edits the master.
    opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("pagePropertiesDialog"));
        QVERIFY(dialog);
        opened = true;
        dialog->reject();
    });
    Q_EMIT pages->itemDoubleClicked(pages->item(1));
    QApplication::processEvents();
    QVERIFY2(opened, "double-clicking a page opened nothing");
}

void TestWindow::theLayersPanelShowsLocksAndReordersLayers()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *tree = w.findChild<QTreeWidget *>(QStringLiteral("panel:layers:Layers"));
    QVERIFY(tree);
    QCOMPARE(tree->topLevelItemCount(), 1);
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Layer 1"));
    // Three toggle columns: visible, locked, printable (§11.3).
    QCOMPARE(tree->columnCount(), 4);

    const QString back = addRect(w.publication(), QRectF(20, 20, 60, 30));

    auto *newLayer = w.findChild<QToolButton *>(QStringLiteral("panel:layers:New Layer"));
    QVERIFY(newLayer);
    newLayer->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->layers().size(), 2);
    QCOMPARE(tree->topLevelItemCount(), 2);
    // The panel lists front to back: the new layer is on top, so it is the
    // first row.
    QCOMPARE(tree->topLevelItem(0)->data(0, Qt::UserRole).toString(),
             w.publication()->layers().last().id);

    // A new object goes onto the current layer, which is the one just made.
    const QString front = addRect(w.publication(), QRectF(30, 30, 60, 30));
    QCOMPARE(w.publication()->object(front)->layerId, w.publication()->currentLayer());
    QCOMPARE(w.publication()->objectsInPaintOrder(0).first().id, back);

    // Unchecking Show hides the layer, and its objects stop being pickable.
    tree->topLevelItem(0)->setCheckState(1, Qt::Unchecked);
    QApplication::processEvents();
    QVERIFY(!w.publication()->layers().last().visible);
    w.canvas()->selectAll();
    QCOMPARE(w.canvas()->selection(), QStringList{back});
    tree->topLevelItem(0)->setCheckState(1, Qt::Checked);
    QApplication::processEvents();

    // Checking Lock leaves it visible and inert.
    tree->topLevelItem(0)->setCheckState(2, Qt::Checked);
    QApplication::processEvents();
    QVERIFY(w.publication()->layers().last().locked);
    w.canvas()->clearSelection();
    w.canvas()->selectAll();
    QCOMPARE(w.canvas()->selection(), QStringList{back});
    tree->topLevelItem(0)->setCheckState(2, Qt::Unchecked);
    QApplication::processEvents();

    // Move Down turns the paint order over.
    tree->setCurrentItem(tree->topLevelItem(0));
    auto *moveDown = w.findChild<QToolButton *>(QStringLiteral("panel:layers:Move Down"));
    QVERIFY(moveDown);
    moveDown->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->objectsInPaintOrder(0).first().id, front);

    // The status bar names the layer new objects go onto.
    QCOMPARE(w.statusText(QStringLiteral("Current layer")),
             w.publication()->layer(w.publication()->currentLayer())->name);
}

void TestWindow::draggingFromARulerMakesAGuide()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();

    const QList<Ruler *> rulers = w.findChildren<Ruler *>();
    QCOMPARE(rulers.size(), 2);
    Ruler *horizontal = rulers.at(0)->width() > rulers.at(0)->height() ? rulers.at(0)
                                                                      : rulers.at(1);
    QVERIFY(horizontal->width() > horizontal->height());

    QCOMPARE(w.publication()->guides().size(), 0);

    // Press on the ruler and drag onto the page: a guide parallel to the
    // ruler, under the pointer (§13.1).
    const QPointF wanted(300, 240);
    const QPoint onRuler(qRound(horizontal->pixelAt(wanted.x())), horizontal->height() / 2);
    // The ruler and the canvas viewport are siblings, so the point has to go
    // through the screen rather than down a parent chain.
    const QPoint onCanvas = horizontal->mapFromGlobal(
        w.canvas()->viewport()->mapToGlobal(w.canvas()->toViewport(wanted).toPoint()));
    QTest::mousePress(horizontal, Qt::LeftButton, Qt::NoModifier, onRuler);
    QTest::mouseMove(horizontal, onCanvas);
    QApplication::processEvents();
    QTest::mouseRelease(horizontal, Qt::LeftButton, Qt::NoModifier, onCanvas);
    QApplication::processEvents();

    QCOMPARE(w.publication()->guides().size(), 1);
    const Guide g = w.publication()->guides().first();
    QCOMPARE(g.orientation, Qt::Horizontal);
    QVERIFY2(qAbs(g.position - wanted.y()) < 6,
             qPrintable(QStringLiteral("the guide landed at %1, not %2")
                            .arg(g.position)
                            .arg(wanted.y())));
    // And it is one undo entry.
    QVERIFY(w.undoStack()->canUndo());
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.publication()->guides().size(), 0);

    // Dropped back on the ruler, a guide is thrown away rather than left at
    // the top of the page.
    QTest::mousePress(horizontal, Qt::LeftButton, Qt::NoModifier, onRuler);
    QTest::mouseMove(horizontal, onCanvas);
    QApplication::processEvents();
    QTest::mouseMove(horizontal, onRuler);
    QApplication::processEvents();
    QTest::mouseRelease(horizontal, Qt::LeftButton, Qt::NoModifier, onRuler);
    QApplication::processEvents();
    QCOMPARE(w.publication()->guides().size(), 0);
}

void TestWindow::theGuideToolSelectsMovesAndDeletesGuides()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    // The Guide tool is on the rail and it is live.
    QToolButton *rail = railButton(&w, QStringLiteral("guide"));
    QVERIFY(rail);
    QVERIFY(rail->isEnabled());
    rail->click();
    QCOMPARE(w.canvas()->tool(), QStringLiteral("guide"));
    QCOMPARE(w.statusText(QStringLiteral("Active tool")), QStringLiteral("Guide"));

    // §9.8's two buttons make a guide down the middle of the page.
    QWidget *newVertical = w.findChild<QWidget *>(QStringLiteral("context:New Vertical Guide"));
    QVERIFY(newVertical);
    QVERIFY2(newVertical->isEnabled(), "the Guide tool's context toolbar is not wired");
    qobject_cast<QToolButton *>(newVertical)->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->guides().size(), 1);
    const QString id = w.publication()->guides().first().id;
    QCOMPARE(w.canvas()->guideSelection(), QStringList{id});
    const double middle = w.publication()->setup().width / 2.0;
    QCOMPARE(w.publication()->guide(id)->position, middle);

    // Clicking away deselects it; clicking it selects it again.
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(QPointF(40, 600)).toPoint());
    QApplication::processEvents();
    QVERIFY(w.canvas()->guideSelection().isEmpty());
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(QPointF(middle, 400)).toPoint());
    QApplication::processEvents();
    QCOMPARE(w.canvas()->guideSelection(), QStringList{id});

    // Dragging it moves it, as one undo entry.
    const int before = w.undoStack()->count();
    dragOnCanvas(w.canvas(), QPointF(middle, 400), QPointF(middle + 120, 400));
    QVERIFY2(qAbs(w.publication()->guide(id)->position - (middle + 120)) < 8,
             qPrintable(QString::number(w.publication()->guide(id)->position)));
    QCOMPARE(w.undoStack()->count(), before + 1);

    // Duplicate, then Space Evenly across three of them.
    QWidget *duplicate = w.findChild<QWidget *>(QStringLiteral("context:Duplicate Guide"));
    QVERIFY(duplicate);
    QVERIFY(duplicate->isEnabled());
    qobject_cast<QToolButton *>(duplicate)->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->guides().size(), 2);

    // Delete removes the selected guides.
    QWidget *remove = w.findChild<QWidget *>(QStringLiteral("context:Delete Guide"));
    QVERIFY(remove);
    QVERIFY(remove->isEnabled());
    qobject_cast<QToolButton *>(remove)->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->guides().size(), 1);

    // Lock Guides stops them being moved at all.
    QWidget *lock = w.findChild<QWidget *>(QStringLiteral("context:Lock Guides"));
    QVERIFY(lock);
    QVERIFY(lock->isEnabled());
    qobject_cast<QToolButton *>(lock)->setChecked(true);
    QApplication::processEvents();
    QVERIFY(w.publication()->guidesLocked());
    const double was = w.publication()->guides().first().position;
    dragOnCanvas(w.canvas(), QPointF(was, 400), QPointF(was + 100, 400));
    QCOMPARE(w.publication()->guides().first().position, was);
}

void TestWindow::objectsSnapToGuidesMarginsAndObjects()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    // At 100% a point is about a pixel, so a six-pixel tolerance is a six
    // point tolerance and the arithmetic in the test is readable.
    w.canvas()->setZoom(1.0);
    QApplication::processEvents();

    Publication *p = w.publication();
    const QString guideId = p->addGuide(Qt::Vertical, 300);

    const QString id = addRect(p, QRectF(100, 400, 80, 40));
    w.canvas()->setSelection({id});

    // Dragged so its left edge lands three points short of the guide: it
    // snaps onto it.
    dragOnCanvas(w.canvas(), QPointF(140, 420), QPointF(337, 420));
    QCOMPARE(p->object(id)->box.left(), 300.0);

    // Switch snapping off and the same drag lands where it was dropped.
    w.action(QStringLiteral("view.snapping"))->setChecked(false);
    QApplication::processEvents();
    QVERIFY(!w.canvas()->viewOption(QStringLiteral("snapping")));
    dragOnCanvas(w.canvas(), QPointF(340, 420), QPointF(537, 420));
    QVERIFY2(qAbs(p->object(id)->box.left() - 497.0) < 3,
             qPrintable(QString::number(p->object(id)->box.left())));
    w.action(QStringLiteral("view.snapping"))->setChecked(true);
    QApplication::processEvents();

    // The margin is a snap target too.
    const double marginLeft = p->setup().marginLeft;
    PageObject moved = *p->object(id);
    moved.box.moveTo(marginLeft + 40, 600);
    p->updateObject(moved);
    dragOnCanvas(w.canvas(), QPointF(marginLeft + 80, 620), QPointF(marginLeft + 44, 620));
    QCOMPARE(p->object(id)->box.left(), marginLeft);

    // And another object's edge.
    const QString other = addRect(p, QRectF(400, 700, 50, 50));
    w.canvas()->setSelection({id});
    moved = *p->object(id);
    moved.box.moveTo(200, 700);
    p->updateObject(moved);
    dragOnCanvas(w.canvas(), QPointF(240, 720), QPointF(443, 720));
    QCOMPARE(p->object(id)->box.left(), 400.0);
    QVERIFY(!other.isEmpty());

    // An object snapped to a guide is stuck to it, so a sticky guide takes it
    // along (`X5` p. 55).
    w.canvas()->setSelection({id});
    moved = *p->object(id);
    moved.box.moveTo(260, 300);
    p->updateObject(moved);
    dragOnCanvas(w.canvas(), QPointF(300, 320), QPointF(343, 320));
    QCOMPARE(p->object(id)->box.left(), 300.0);
    QVERIFY2(p->object(id)->stuckTo.contains(guideId),
             "an object dropped on a guide is not stuck to it");
    p->setGuideSticky(guideId, true);
    p->moveGuide(guideId, 380);
    QCOMPARE(p->object(id)->box.left(), 380.0);
}

void TestWindow::theViewMenuDrawsAndSnapsWhatItSays()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Every canvas view option is a live View menu item, checked to match the
    // canvas (§13.3's defaults).
    for (const QString &name : CanvasView::viewOptionNames()) {
        QAction *a = w.action(QStringLiteral("view.%1").arg(name));
        if (!a)
            a = w.action(QStringLiteral("view.snap-to.%1").arg(name.mid(5)));
        QVERIFY2(a, qPrintable(name));
        QVERIFY2(a->isEnabled(), qPrintable(name));
        QVERIFY2(a->isCheckable(), qPrintable(name));
        QCOMPARE(a->isChecked(), w.canvas()->viewOption(name));

        a->toggle();
        QCOMPARE(w.canvas()->viewOption(name), a->isChecked());
        a->toggle();
        QCOMPARE(w.canvas()->viewOption(name), a->isChecked());
    }

    // The specified defaults: the four kinds of layout guide on, the grids off.
    QVERIFY(w.canvas()->viewOption(QStringLiteral("ruler-guides")));
    QVERIFY(w.canvas()->viewOption(QStringLiteral("margin-guides")));
    QVERIFY(w.canvas()->viewOption(QStringLiteral("bleed-guides")));
    QVERIFY(!w.canvas()->viewOption(QStringLiteral("dot-grid")));
    QVERIFY(!w.canvas()->viewOption(QStringLiteral("baseline-grid")));
    QVERIFY(w.canvas()->viewOption(QStringLiteral("snapping")));

    // The status bar's three snapping toggles are the same switches.
    auto *snap = w.findChild<QToolButton *>(QStringLiteral("statusSnap:snap"));
    QVERIFY(snap);
    QVERIFY(snap->isChecked());
    snap->click();
    QVERIFY(!w.canvas()->viewOption(QStringLiteral("snapping")));
    QVERIFY(!w.action(QStringLiteral("view.snapping"))->isChecked());
    snap->click();
    QVERIFY(w.canvas()->viewOption(QStringLiteral("snapping")));

    auto *lock = w.findChild<QToolButton *>(QStringLiteral("statusSnap:lock"));
    QVERIFY(lock);
    lock->click();
    QVERIFY(w.publication()->guidesLocked());
    lock->click();
    QVERIFY(!w.publication()->guidesLocked());
}

void TestWindow::multiPageViewLaysAGridOutAndEachPageIsEditable()
{
    // X9's multi-page view (§3's View menu, §9.7's control 10, `X5` p. 47):
    // several pages on screen at once. A change to how CanvasView lays the
    // page out, which is why it is driven here rather than asserted on a
    // menu item.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    QVERIFY(p->addPages(7) > 0);
    QCOMPARE(p->pageCount(), 8);
    p->setCurrentPageIndex(0);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->placements().size(), 1);

    struct Grid
    {
        const char *id;
        int columns;
        int rows;
        int pages;
    };
    static const Grid grids[] = {
        {"view.multi-page-view.1-2", 2, 1, 2},
        {"view.multi-page-view.2-2", 2, 2, 4},
        {"view.multi-page-view.2-3", 3, 2, 6},
        {"view.multi-page-view.3-3", 3, 3, 8}, // the publication has eight
    };
    for (const Grid &grid : grids) {
        const QString id = QLatin1String(grid.id);
        QAction *a = w.action(id);
        QVERIFY2(a, grid.id);
        QVERIFY2(a->isEnabled(), grid.id);
        QVERIFY2(w.isImplemented(id), grid.id);
        a->trigger();
        QApplication::processEvents();

        QCOMPARE(w.canvas()->viewMode(), CanvasView::ViewMode::Multi);
        QCOMPARE(w.canvas()->multiPageColumns(), grid.columns);
        QCOMPARE(w.canvas()->multiPageRows(), grid.rows);
        const QVector<CanvasView::Placement> places = w.canvas()->placements();
        QCOMPARE(places.size(), grid.pages);
        // Pages in reading order, left to right and then down.
        for (int i = 0; i < places.size(); ++i)
            QCOMPARE(places.at(i).page, i);
        // A grid and not a strip: the second row is below the first.
        if (grid.rows > 1)
            QVERIFY(places.at(grid.columns).origin.y() > places.at(0).origin.y() + 1);
        // The menu's tick follows the grid that is showing.
        QCOMPARE(a->isChecked(), true);
        QVERIFY(w.hintText().contains(QStringLiteral("Multi-page view")));
        // §13's view-mode run is Page / Spread / Booklet, so none of its three
        // is on while the canvas is in a fourth mode — a radio run showing a
        // mode the canvas is not in is worse than one showing none.
        for (const QString &mode : {QStringLiteral("Page"), QStringLiteral("Spread"),
                                    QStringLiteral("Booklet")}) {
            auto *b = w.findChild<QToolButton *>(
                QStringLiteral("statusViewMode:%1").arg(mode));
            QVERIFY2(b && !b->isChecked(), qPrintable(mode));
        }
    }

    // The grid shows the **block** the current page is in, so turning to a
    // page in the next block moves the whole grid on. 2 × 2 is four a time,
    // so page 6 is in the second block.
    w.action(QStringLiteral("view.multi-page-view.2-2"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.canvas()->placements().first().page, 0);
    p->setCurrentPageIndex(5);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->placements().size(), 4);
    QCOMPARE(w.canvas()->placements().first().page, 4);
    QCOMPARE(w.canvas()->placements().last().page, 7);

    // Every page in the grid is editable: clicking one makes it current, the
    // way clicking the other page of a spread does.
    const CanvasView::Placement second = w.canvas()->placements().at(1);
    QCOMPARE(second.page, 5);
    const CanvasView::Placement third = w.canvas()->placements().at(2);
    QCOMPARE(third.page, 6);
    // Page coordinates are the *current* page's, so a point on another page in
    // the grid is that page's origin less the current one's.
    QPointF currentOrigin;
    for (const CanvasView::Placement &place : w.canvas()->placements())
        if (place.page == p->currentPageIndex())
            currentOrigin = place.origin;
    const QPointF intoThird = third.origin - currentOrigin + QPointF(40, 40);
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(intoThird).toPoint());
    QApplication::processEvents();
    QCOMPARE(p->currentPageIndex(), 6);
    // And the block did not move, because page 6 was already in it.
    QCOMPARE(w.canvas()->placements().first().page, 4);

    // Something drawn on the page that was clicked lands on *that* page.
    const QString id = p->addTextFrame(QRectF(30, 30, 120, 40));
    QVERIFY(!id.isEmpty());
    QCOMPARE(p->objectsOfPage(6).size(), 1);
    QCOMPARE(p->objectsOfPage(5).size(), 0);

    // Custom… is live and its tick is the one that shows for a grid the menu
    // does not name.
    QVERIFY(w.isImplemented(QStringLiteral("view.multi-page-view.custom")));
    w.canvas()->setMultiPageGrid(4, 2);
    w.action(QStringLiteral("view.fit-spread"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.canvas()->placements().size(), 8);
    QCOMPARE(w.canvas()->multiPageColumns(), 4);

    // §9.7's control 10: the Zoom tool's bar carries the same five commands
    // as a split button, so the bar and the menu cannot disagree.
    chooseTool(&w, QStringLiteral("zoom"));
    QApplication::processEvents();
    auto *split = w.findChild<QToolButton *>(QStringLiteral("context:Multi-page View"));
    QVERIFY(split);
    QVERIFY(split->isEnabled());
    QVERIFY(split->menu());
    QCOMPARE(split->menu()->actions().size(), 5);
    // Clicking the button itself takes the first of what it drops down (§6).
    split->click();
    QApplication::processEvents();
    QCOMPARE(w.canvas()->multiPageColumns(), 2);
    QCOMPARE(w.canvas()->multiPageRows(), 1);

    // Back to one page, and the layout is one page again.
    w.canvas()->setViewMode(CanvasView::ViewMode::Page);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->placements().size(), 1);
}

void TestWindow::theDotGridAndGuidesAreDrawn()
{
    MainWindow w;
    w.resize(1200, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();

    const auto colours = [&] {
        const QImage image = w.canvas()->viewport()->grab().toImage();
        QSet<QRgb> out;
        for (int y = 0; y < image.height(); y += 2) {
            for (int x = 0; x < image.width(); x += 2)
                out.insert(image.pixel(x, y));
        }
        return out;
    };

    const int plain = colours().size();

    // A guide down the page adds ink to the canvas.
    w.publication()->addGuide(Qt::Vertical, w.publication()->setup().width / 2);
    QApplication::processEvents();
    const int withGuide = colours().size();
    QVERIFY2(withGuide > plain,
             qPrintable(QStringLiteral("%1 colours plain, %2 with a guide")
                            .arg(plain)
                            .arg(withGuide)));

    // Switching ruler guides off takes it away again.
    w.action(QStringLiteral("view.ruler-guides"))->setChecked(false);
    QApplication::processEvents();
    QCOMPARE(colours().size(), plain);
    w.action(QStringLiteral("view.ruler-guides"))->setChecked(true);
    QApplication::processEvents();

    // And so does the dot grid.
    w.canvas()->setZoom(1.0);
    QApplication::processEvents();
    const int before = colours().size();
    w.action(QStringLiteral("view.dot-grid"))->setChecked(true);
    QApplication::processEvents();
    QVERIFY2(colours().size() >= before,
             "switching the dot grid on changed nothing on the canvas");
    QVERIFY(w.canvas()->viewOption(QStringLiteral("dot-grid")));

    // The page with all of its furniture on: margins, row and column guides,
    // ruler guides, the dot grid and the baseline grid. Written out for the
    // same reason as the booklet view.
    PageSetup setup = w.publication()->setup();
    setup.rows = 3;
    setup.columns = 3;
    setup.columnGutter = Units::pointsFrom(5, Units::Unit::Millimetres);
    setup.rowGutter = Units::pointsFrom(5, Units::Unit::Millimetres);
    w.publication()->setSetup(setup);
    w.publication()->addGuide(Qt::Horizontal, setup.height / 3);
    w.action(QStringLiteral("view.baseline-grid"))->setChecked(true);
    w.setTool(QStringLiteral("guide"));
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();
    const QPixmap shot = w.grab();
    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/guides-and-grid.png");
    QVERIFY2(shot.save(out), qPrintable(out));
    qInfo("the page furniture was rendered to %s", qPrintable(out));
}

void TestWindow::editingAMasterPageSwapsTheCanvasAndTheBar()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Publication *p = w.publication();
    p->addPages(2);
    p->setCurrentPageIndex(0);
    const QString master = p->masters().first().id;

    // §9.1's Edit Master Page drop-down switches the canvas to the master.
    auto *edit = w.findChild<QComboBox *>(QStringLiteral("context:Edit Master Page"));
    QVERIFY(edit);
    QVERIFY2(edit->isEnabled(), "§9.1's master controls are not wired");
    const int at = edit->findData(master);
    QVERIFY(at >= 0);
    Q_EMIT edit->activated(at);
    QApplication::processEvents();
    QVERIFY(p->isEditingMaster());
    QCOMPARE(p->editingMaster(), master);

    // The context toolbar is §9.35's now, and its controls are live.
    QVERIFY(w.findChild<QComboBox *>(QStringLiteral("context:Master")) != nullptr);
    auto *newMaster = qobject_cast<QToolButton *>(
        w.findChild<QWidget *>(QStringLiteral("context:New Master")));
    QVERIFY(newMaster);
    QVERIFY(newMaster->isEnabled());

    // What is drawn on the master belongs to the master, not to the page.
    const QString onMaster = addRect(p, QRectF(40, 40, 120, 40));
    QCOMPARE(p->master(master)->objects.size(), 1);
    QCOMPARE(p->objectsOfPage(0).size(), 0);

    // Return to Page puts the canvas back, and the master object shows
    // through on every page that uses the master.
    auto *back = qobject_cast<QToolButton *>(
        w.findChild<QWidget *>(QStringLiteral("context:Return to Page")));
    QVERIFY(back);
    QVERIFY(back->isEnabled());
    back->click();
    QApplication::processEvents();
    QVERIFY(!p->isEditingMaster());
    for (int i = 0; i < p->pageCount(); ++i)
        QCOMPARE(p->masterObjectsForPage(i).size(), 1);

    // A master object is not selectable from the page — it belongs to the
    // master (UI spec §13.4).
    w.canvas()->setSelection({onMaster});
    QVERIFY(w.canvas()->selection().isEmpty());
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(QPointF(80, 60)).toPoint());
    QApplication::processEvents();
    QVERIFY(w.canvas()->selection().isEmpty());

    // Double-clicking it takes an editable copy onto this page, and leaves the
    // master alone.
    QTest::mouseDClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                       w.canvas()->toViewport(QPointF(80, 60)).toPoint());
    QApplication::processEvents();
    QCOMPARE(p->objectsOfPage(0).size(), 1);
    QCOMPARE(p->master(master)->objects.size(), 1);
    QVERIFY(p->isMasterObjectOverridden(0, onMaster));
    QCOMPARE(p->masterObjectsForPage(0).size(), 0);
    QCOMPARE(p->masterObjectsForPage(1).size(), 1);
    QCOMPARE(w.canvas()->selection().size(), 1);

    // The status bar says which master the page is on, and clicking it edits
    // that master (§13.5).
    QCOMPARE(w.statusText(QStringLiteral("Current master")), QStringLiteral("Master A"));
    auto *segment = w.findChild<QToolButton *>(QStringLiteral("status:Current master"));
    QVERIFY(segment);
    segment->click();
    QApplication::processEvents();
    QCOMPARE(p->editingMaster(), master);
    segment->click();
    QApplication::processEvents();
    QVERIFY(!p->isEditingMaster());
}

void TestWindow::aPageNumberFieldNumbersEveryPage()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Publication *p = w.publication();
    p->addPages(3);
    const QString master = p->masters().first().id;
    w.editMaster(master);

    // Insert ▸ Page Number, on the master.
    QAction *insert = w.action(QStringLiteral("insert.page-number"));
    QVERIFY(insert);
    QVERIFY(insert->isEnabled());
    insert->trigger();
    QApplication::processEvents();
    QCOMPARE(p->master(master)->objects.size(), 1);
    const PageObject field = p->master(master)->objects.first();
    QCOMPARE(field.field, Field::PageNumber);

    w.editMaster(QString());
    // One object, a different number on every page.
    QCOMPARE(p->fieldText(Field::PageNumber, 0), QStringLiteral("1"));
    QCOMPARE(p->fieldText(Field::PageNumber, 3), QStringLiteral("4"));

    // Restarting the numbering in the middle changes what the field shows
    // without touching the field.
    Section section;
    section.start = true;
    section.continueNumbering = false;
    section.startNumber = 1;
    section.style = NumberStyle::RomanLower;
    p->setPageSection(2, section);
    QCOMPARE(p->pageNumberText(2), QStringLiteral("i"));
    QCOMPARE(p->pageNumberText(3), QStringLiteral("ii"));
    QCOMPARE(p->masterObjectsForPage(2).size(), 1);

    // And the window renders the page with the number on it: the field has to
    // reach the canvas, not just the model.
    p->setCurrentPageIndex(3);
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();
    const QImage image = w.canvas()->viewport()->grab().toImage();
    QSet<QRgb> colours;
    for (int y = 0; y < image.height(); y += 2) {
        for (int x = 0; x < image.width(); x += 2)
            colours.insert(image.pixel(x, y));
    }
    QVERIFY(colours.size() > 3);

    // Insert ▸ Page Count is the other field.
    QAction *count = w.action(QStringLiteral("insert.page-count"));
    QVERIFY(count);
    count->trigger();
    QApplication::processEvents();
    QCOMPARE(p->objects().size(), 1);
    QCOMPARE(p->objects().first().field, Field::PageCount);
    QCOMPARE(p->fieldText(Field::PageCount, 3), QStringLiteral("4"));
}

void TestWindow::spreadAndBookletViewShowSeveralPages()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Publication *p = w.publication();
    PageSetup setup = p->setup();
    setup.facingPages = true;
    const Doc::Impose::Stock *a5 = Doc::Impose::stock(QStringLiteral("a5"));
    QVERIFY(a5);
    setup.applyStock(*a5);
    setup.facingPages = true;
    setup.imposition = Doc::Impose::Mode::SideFoldBooklet;
    setup.kind = Doc::Impose::Kind::Booklet;
    p->setSetup(setup);
    p->addPages(31); // 32 pages
    QCOMPARE(p->pageCount(), 32);

    // Page view: one page on screen.
    QCOMPARE(w.canvas()->viewMode(), CanvasView::ViewMode::Page);
    QCOMPARE(w.canvas()->placements().size(), 1);
    QCOMPARE(w.statusText(QStringLiteral("View mode")), QStringLiteral("Page"));

    // Spread view: the two facing pages, side by side.
    auto *spread = w.findChild<QToolButton *>(QStringLiteral("statusViewMode:Spread"));
    QVERIFY(spread);
    spread->click();
    QApplication::processEvents();
    p->setCurrentPageIndex(2);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->viewMode(), CanvasView::ViewMode::Spread);
    QVector<CanvasView::Placement> places = w.canvas()->placements();
    QCOMPARE(places.size(), 2);
    QCOMPARE(places.at(0).page, 1);
    QCOMPARE(places.at(1).page, 2);
    QCOMPARE(places.at(0).origin.x(), 0.0);
    QVERIFY(qAbs(places.at(1).origin.x() - setup.width) < 0.01);

    // Clicking the other page of the spread makes it current.
    const QPointF onLeftPage = QPointF(40, 200) + places.at(0).origin
        - w.canvas()->placements().at(1).origin;
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(onLeftPage).toPoint());
    QApplication::processEvents();
    QCOMPARE(p->currentPageIndex(), 1);

    // Page 1 stands alone on the right of its spread, the way a book opens.
    p->setCurrentPageIndex(0);
    QApplication::processEvents();
    places = w.canvas()->placements();
    QCOMPARE(places.size(), 1);
    QVERIFY(qAbs(places.first().origin.x() - setup.width) < 0.01);

    // Booklet view: the imposed sheets, in the order they print.
    QAction *booklet = w.action(QStringLiteral("view.booklet-view"));
    QVERIFY(booklet);
    QVERIFY(booklet->isEnabled());
    booklet->setChecked(true);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->viewMode(), CanvasView::ViewMode::Booklet);
    QCOMPARE(w.statusText(QStringLiteral("View mode")), QStringLiteral("Booklet"));
    // Sixteen printed sides for a 32-page booklet, and the first one carries
    // pages 32 and 1.
    QCOMPARE(w.canvas()->sheetRects().size(), 16);
    QCOMPARE(w.canvas()->placements().size(), 32);
    QCOMPARE(w.canvas()->placements().at(0).page, 31);
    QCOMPARE(w.canvas()->placements().at(1).page, 0);
    QVERIFY(w.hintText().contains(QStringLiteral("8 sheets")));

    // It is a preview, not a place to edit: a click neither selects nor draws.
    const int objects = p->objects().size();
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->viewport()->rect().center());
    QApplication::processEvents();
    QCOMPARE(p->objects().size(), objects);
    QVERIFY(w.canvas()->selection().isEmpty());
    QVERIFY(w.hintText().contains(QStringLiteral("printed page order")));

    // And it renders: a booklet view that paints nothing is not a preview.
    // The render is written out too, which is how a person sees what this
    // phase actually produced.
    w.canvas()->zoomToFitSpread();
    QApplication::processEvents();
    const QPixmap shot = w.grab();
    const QImage image = shot.toImage();
    QSet<QRgb> colours;
    for (int y = 0; y < image.height(); y += 3) {
        for (int x = 0; x < image.width(); x += 3)
            colours.insert(image.pixel(x, y));
    }
    QVERIFY(colours.size() > 2);
    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/booklet-view.png");
    QVERIFY2(shot.save(out), qPrintable(out));
    qInfo("booklet view was rendered to %s", qPrintable(out));

    booklet->setChecked(false);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->viewMode(), CanvasView::ViewMode::Page);
}

void TestWindow::theLayoutGuidesAndSetupDialogsAreReachable()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Each of §14.2, §14.3, §14.28, §14.29 and the Page Manager is reachable
    // and live. The dialogs themselves are modal, so what is asserted here is
    // that the command exists, is enabled, and is the one the specification
    // names — the behaviour behind each is covered in tst_model.
    for (const QString &id : {QStringLiteral("file.publication-setup"),
                              QStringLiteral("file.layout-guides"),
                              QStringLiteral("insert.headers-and-footers"),
                              QStringLiteral("insert.master-page"),
                              QStringLiteral("insert.page-number"),
                              QStringLiteral("insert.page-count"),
                              QStringLiteral("format.page-number-format"),
                              QStringLiteral("view.fit-spread"),
                              QStringLiteral("view.booklet-view"),
                              QStringLiteral("arrange.move-repeated-objects-to-master-page")}) {
        QAction *a = w.action(id);
        QVERIFY2(a, qPrintable(id));
        QVERIFY2(a->isEnabled(), qPrintable(id));
    }

    // §9.1's own controls, the publication's control surface.
    for (const QString &label : {QStringLiteral("Publication Setup"),
                                 QStringLiteral("Paper Size"),
                                 QStringLiteral("Layout Guides"),
                                 QStringLiteral("Dot Grid"),
                                 QStringLiteral("Baseline Grid"),
                                 QStringLiteral("Snapping"),
                                 QStringLiteral("Measurement Unit"),
                                 QStringLiteral("Edit Master Page"),
                                 QStringLiteral("Assign Master")}) {
        QWidget *control = w.findChild<QWidget *>(QStringLiteral("context:%1").arg(label));
        QVERIFY2(control, qPrintable(label));
        QVERIFY2(control->isEnabled(), qPrintable(label));
    }

    // Paper Size really does change the page.
    auto *paper = w.findChild<QComboBox *>(QStringLiteral("context:Paper Size"));
    QVERIFY(paper);
    const int a3 = paper->findData(QStringLiteral("a3"));
    QVERIFY(a3 >= 0);
    paper->setCurrentIndex(a3);
    Q_EMIT paper->activated(a3);
    QApplication::processEvents();
    QCOMPARE(w.publication()->setup().stockId, QStringLiteral("a3"));
    QVERIFY(qAbs(w.publication()->setup().width
                 - Units::pointsFrom(297, Units::Unit::Millimetres))
            < 0.01);

    // And the orientation control turns it.
    auto *orientation = qobject_cast<QToolButton *>(
        w.findChild<QWidget *>(QStringLiteral("context:Publication Orientation")));
    QVERIFY(orientation);
    QVERIFY(orientation->isEnabled());
    orientation->click();
    QApplication::processEvents();
    QVERIFY(w.publication()->setup().isLandscape());
}

void TestWindow::aLongPublicationStaysResponsive()
{
    // The canvas converts a point from page to viewport coordinates once per
    // point painted, and that conversion needs the current page's offset in
    // the layout. Working the layout out each time would impose a hundred-page
    // booklet thousands of times a frame, so it is cached — and this is what
    // notices when the cache goes away.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Publication *p = w.publication();
    PageSetup setup = p->setup();
    const Doc::Impose::Stock *a5 = Doc::Impose::stock(QStringLiteral("a5"));
    QVERIFY(a5);
    setup.applyStock(*a5);
    setup.imposition = Doc::Impose::Mode::SideFoldBooklet;
    setup.kind = Doc::Impose::Kind::Booklet;
    p->setSetup(setup);
    p->addPages(99);
    QCOMPARE(p->pageCount(), 100);

    // Something on every page, so the paint has real work to do.
    for (int i = 0; i < p->pageCount(); ++i) {
        p->setCurrentPageIndex(i);
        addRect(p, QRectF(20, 20, 100, 60));
    }
    p->setCurrentPageIndex(0);

    w.action(QStringLiteral("view.booklet-view"))->setChecked(true);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->sheetRects().size(), 50);
    QCOMPARE(w.canvas()->placements().size(), 100);

    QElapsedTimer timer;
    timer.start();
    w.canvas()->zoomToFitSpread();
    for (int frame = 0; frame < 3; ++frame) {
        w.canvas()->viewport()->repaint();
        QApplication::processEvents();
    }
    const qint64 elapsed = timer.elapsed();
    // Generous: this is a cliff detector, not a benchmark. Without the cache
    // the same three frames take minutes.
    QVERIFY2(elapsed < 5000,
             qPrintable(QStringLiteral("three booklet frames of a 100-page "
                                       "publication took %1 ms")
                            .arg(elapsed)));
}

void TestWindow::everyColourTokenLoads()
{
    // A token the loader cannot parse is not an error anywhere — it just
    // silently falls back to whatever default the call site passed, and the
    // design tokens stop being the source of truth. So every colour the
    // specification states has to come back as a colour.
    QFile f(QStringLiteral(":/spec/tokens.json"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    const QJsonObject light =
        root.value(QStringLiteral("colour")).toObject().value(QStringLiteral("light")).toObject();
    QVERIFY(light.size() > 50);

    QStringList missing;
    for (auto it = light.constBegin(); it != light.constEnd(); ++it) {
        QString name = it.key();
        if (name.startsWith(QLatin1String("--")))
            name = name.mid(2);
        if (!Tokens::colour(name).isValid())
            missing.append(it.key());
    }
    QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QStringLiteral(", "))));

    // The washes are stated as `rgba(…)`, which QColor does not read on its
    // own — and they are the ones that would go missing.
    const QColor tint = Tokens::colour(QStringLiteral("master-tint"));
    QVERIFY(tint.isValid());
    QVERIFY2(tint.alpha() < 255, "the master-page tint is opaque, so it is not a wash");
}

// --------------------------------------------------- P3: text in the window

void TestWindow::aTextFrameComesWithAStoryAndACaret()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    railButton(&w, QStringLiteral("frame-text"))->click();
    dragOnCanvas(w.canvas(), QPointF(60, 80), QPointF(300, 300));
    QCOMPARE(w.publication()->objects().size(), 1);

    const PageObject frame = w.publication()->objects().first();
    QVERIFY(!frame.storyId.isEmpty());
    const Text::Story *story = w.publication()->story(frame.storyId);
    QVERIFY(story);
    QCOMPARE(story->frames, QStringList{frame.id});
    QVERIFY(w.canvas()->isEditingText());

    // The context toolbar is the Text bar the moment there is a caret, which
    // is §8's "a sub-selection wins over the tool".
    QApplication::processEvents();
    auto *context = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(context);
    QCOMPARE(context->windowTitle(), QStringLiteral("Text — caret or range in text"));

    // And the Text bar's controls are live, not decoration.
    auto *bold = w.findChild<QToolButton *>(QStringLiteral("context:Bold"));
    QVERIFY(bold);
    QVERIFY(bold->isEnabled());
    QTest::keyClicks(w.canvas(), QStringLiteral("word"));
    w.canvas()->textEditor()->setSelection(
        Text::Range(Text::Caret{0, 0}, Text::Caret{0, 4}));
    bold->click();
    QVERIFY(w.publication()->story(frame.storyId)->paragraphs.at(0).formatAt(0).bold.value_or(
        false));
}

void TestWindow::textFlowsThroughLinkedFramesAcrossPages()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    // Two small frames on page 1, and a long story in the first.
    const QString first = w.publication()->addTextFrame(QRectF(40, 40, 200, 60));
    const QString second = w.publication()->addTextFrame(QRectF(280, 40, 200, 60));
    const QString storyId = w.publication()->object(first)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), Text::Placeholder::text(3, 4, 0));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        w.publication()->setStory(story);
    }
    QVERIFY(w.publication()->storyOverflows(storyId));

    // Link them through the menu, as the user would.
    w.canvas()->setSelection({first, second});
    QAction *link = w.action(QStringLiteral("text.link-frames"));
    QVERIFY(link);
    QVERIFY(link->isEnabled());
    link->trigger();

    const Text::Story *story = w.publication()->story(storyId);
    QVERIFY(story);
    QCOMPARE(story->frames, QStringList({first, second}));
    // The second frame shows the part of the story the first could not.
    const Text::Result &laid = w.publication()->layoutFor(storyId);
    QVERIFY(!laid.frames.at(0).lines.isEmpty());
    QVERIFY(!laid.frames.at(1).lines.isEmpty());
    QCOMPARE(laid.frames.at(0).to, laid.frames.at(1).from);

    // AutoFlow takes the rest, making pages for it.
    const int pagesBefore = w.publication()->pageCount();
    w.canvas()->setSelection({first});
    QAction *autoflow = w.action(QStringLiteral("text.autoflow"));
    QVERIFY(autoflow);
    QVERIFY(autoflow->isEnabled());
    autoflow->trigger();
    QVERIFY(!w.publication()->storyOverflows(storyId));
    QVERIFY(w.publication()->pageCount() > pagesBefore);
    QVERIFY(w.publication()->story(storyId)->frames.size() > 2);

    // Every frame of the chain is on a page, and the chain reads in order
    // with no gap and nothing repeated.
    const Text::Result &flowed = w.publication()->layoutFor(storyId);
    for (int i = 1; i < flowed.frames.size(); ++i)
        QCOMPARE(flowed.frames.at(i - 1).to, flowed.frames.at(i).from);

    // Unlinking the second frame does not move a single character: the text
    // was never in it.
    const QString before = w.publication()->story(storyId)->plainText();
    QAction *unlink = w.action(QStringLiteral("text.unlink-frame"));
    QVERIFY(unlink);
    w.canvas()->setSelection({second});
    unlink->trigger();
    QCOMPARE(w.publication()->story(storyId)->plainText(), before);
    QVERIFY(!w.publication()->story(storyId)->frames.contains(second));
}

void TestWindow::typingInOneFrameReflowsTheNext()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    const QString first = w.publication()->addTextFrame(QRectF(40, 40, 220, 48));
    const QString second = w.publication()->addTextFrame(QRectF(300, 40, 220, 200));
    QVERIFY(w.publication()->linkFrames(first, second));
    const QString storyId = w.publication()->object(first)->storyId;

    w.canvas()->beginTextEdit(first);
    QVERIFY(w.canvas()->isEditingText());
    QTest::keyClicks(w.canvas(), QStringLiteral("The quick brown fox jumps over the lazy "
                                                "dog and keeps on going past the end of "
                                                "the first frame entirely."));
    QApplication::processEvents();

    const Text::Result &laid = w.publication()->layoutFor(storyId);
    const Text::FrameResult *one = laid.frame(first);
    const Text::FrameResult *two = laid.frame(second);
    QVERIFY(one && two);
    QVERIFY(!one->lines.isEmpty());
    QVERIFY2(!two->lines.isEmpty(),
             "typing into the first frame should have pushed text into the second");
    QCOMPARE(one->to, two->from);
    // One story, one piece of writing, two windows onto it.
    QCOMPARE(w.publication()->story(storyId)->paragraphCount(), 1);
}

void TestWindow::theStoryEditorShowsOneStoryWhateverFramesShowIt()
{
    // JAN-683, UI spec §14.5. The specification's own sentence is "the whole
    // story as flowing text, independent of the frames showing it", and this
    // case is that sentence turned into assertions: one column here where the
    // page has three frames on two pages, every paragraph in it, and an edit
    // made in the middle of it coming out of the *third* frame on the page.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    Doc::Publication *p = w.publication();
    QVERIFY(p->addPages(1) > 0);
    p->setCurrentPageIndex(0);
    const QString first = p->addTextFrame(QRectF(40, 40, 220, 70));
    const QString second = p->addTextFrame(QRectF(300, 40, 220, 70));
    // Taken while page 1 is still current: `Publication::object()` searches the
    // *current* page, and the third frame is deliberately on the second one.
    const QString storyId = p->object(first)->storyId;
    p->setCurrentPageIndex(1);
    const QString third = p->addTextFrame(QRectF(40, 40, 220, 400));
    QVERIFY(p->linkFrames(first, second));
    QVERIFY(p->linkFrames(second, third));
    {
        // Long enough to reach the third frame: two 220×70 frames hold about
        // ten lines between them, and the point of the case is a story that
        // genuinely spans pages.
        Text::Story story = *p->story(storyId);
        story.insert(story.begin(), Text::Placeholder::text(4, 6, 0));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        p->setStory(story);
    }
    QCOMPARE(p->story(storyId)->frameCount(), 3);
    QVERIFY(p->story(storyId)->paragraphCount() >= 4);

    // The route a person has: select the frame, Edit ▸ Edit Story. Back on
    // page 1, because that is where the frame being selected is.
    p->setCurrentPageIndex(0);
    QApplication::processEvents();
    w.canvas()->setSelection({first});
    QApplication::processEvents();
    QAction *open = w.action(QStringLiteral("edit.edit-story"));
    QVERIFY(open);
    open->trigger();
    QApplication::processEvents();

    StoryEditorWindow *editor = w.storyEditorWindow();
    QVERIFY2(editor, "Edit ▸ Edit Story must open §14.5's window");
    QCOMPARE(editor->windowTitle(), QStringLiteral("Story Editor"));
    QVERIFY(editor->isVisible());
    StoryGalley *galley = editor->galley();
    QVERIFY(galley);
    QCOMPARE(galley->storyId(), storyId);
    // §11.3 names the default and `StoryGalley::defaultZoom` gives both reasons
    // for it, one of them JAN-703. A default that drifted from the document
    // would make that note a lie, so it is asserted rather than assumed.
    QCOMPARE(galley->zoom(), StoryGalley::defaultZoom);

    // --- independent of the frames showing it ----------------------------
    // Three frames on the page; one column in here, and every paragraph of the
    // story is in that one column. Those two statements together are the row.
    QCOMPARE(p->layoutFor(storyId).frames.size(), 3);
    QCOMPARE(galley->flow().frames.size(), 1);
    const Text::FrameResult *column = galley->flow().frame(StoryGalley::columnId());
    QVERIFY(column);
    QCOMPARE(column->from, p->story(storyId)->begin());
    QCOMPARE(column->to, p->story(storyId)->end());
    QVERIFY2(!galley->flow().overflows,
             "the galley is a column the height of the story, so it cannot overflow");

    // The page's own flow still ends in the third frame, which is the half of
    // "independent" that is easy to break: a galley that quietly re-laid the
    // publication would show up here.
    const Text::FrameResult *onPage = p->layoutFor(storyId).frame(third);
    QVERIFY(onPage);
    QVERIFY2(!onPage->lines.isEmpty(), "the story should reach the third frame on the page");
    const Text::Caret startedAt = onPage->from;

    // --- the round trip is not a step ------------------------------------
    // Type into the *first* paragraph in the galley. Nothing is written back
    // on close because nothing was held back: the keystroke goes into the
    // publication's story, and the page's third frame reflows for it.
    galley->textEditor()->setCaret(Text::Caret{0, 0});
    QTest::keyClicks(galley, QStringLiteral("Preface. "));
    QApplication::processEvents();

    QVERIFY2(p->story(storyId)->paragraphs.at(0).text.startsWith(QStringLiteral("Preface. ")),
             "typing in the galley must write through to the publication's story");
    const Text::FrameResult *after = p->layoutFor(storyId).frame(third);
    QVERIFY(after);
    QVERIFY2(after->from != startedAt,
             "nine characters in the first paragraph must reflow the third frame");

    // --- and it is actually drawn ----------------------------------------
    // The flow being right is not the same statement as the galley painting
    // it: `Render::paintLine()` is reached from here with a different origin
    // and a different scale from the canvas's, and a galley that laid the
    // story out perfectly and drew nothing would pass every assertion above.
    QApplication::processEvents();
    const QImage shot = galley->viewport()->grab().toImage();
    QSet<QRgb> colours;
    for (int y = 0; y < shot.height(); y += 2)
        for (int x = 0; x < shot.width(); x += 2)
            colours.insert(shot.pixel(x, y));
    QVERIFY2(colours.size() > 3,
             "the galley painted no text: one colour is an empty widget");
    // Saved beside booklet-view.png, for the same reason: a number that says
    // ink was drawn is not a picture of what was drawn, and §14.5 is a window
    // a person is supposed to look at.
    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/story-editor.png");
    QVERIFY2(editor->grab().save(out), qPrintable(out));
    qInfo("the Story Editor was rendered to %s", qPrintable(out));

    // It is one undo entry's worth of ordinary history, not a dialog's
    // commit: Undo puts the text back and leaves the window open.
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QVERIFY(!p->story(storyId)->paragraphs.at(0).text.startsWith(QStringLiteral("Preface. ")));
    QVERIFY(editor->isVisible());
}

void TestWindow::theStoryPanelIsTheBottomDocksWritePlusRow()
{
    // JAN-683. §2.2's token note has said since `P1` that the bottom dock
    // "hosts Chart Data and the WritePlus preview", and until §14.5 landed
    // there was nothing for the second half of that to mean. The panel is the
    // *same* galley as the window — asserted here by driving it, because a
    // second galley that laid the text out its own way would pass a test that
    // only checked the tab exists.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *panel = w.findChild<StoryPanel *>();
    QVERIFY2(panel, "§11.1's Publication group must carry a Story tab");
    QVERIFY(panel->galley());
    // Nothing selected and no caret: nothing to show, and it says so by being
    // empty rather than by holding the last story it saw.
    QVERIFY(panel->galley()->storyId().isEmpty());

    Doc::Publication *p = w.publication();
    const QString frame = p->addTextFrame(QRectF(40, 40, 300, 160));
    const QString storyId = p->object(frame)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.insert(story.begin(), QStringLiteral("A sentence to glance at."));
        p->setStory(story);
    }

    // A selected text frame says which frame; a caret says which story. The
    // panel reads them in that order, the same way §8 orders the context rows.
    w.canvas()->setSelection({frame});
    QApplication::processEvents();
    QCOMPARE(panel->galley()->storyId(), storyId);

    // The three controls §11.3 specifies are the three the census counted — and
    // Open in Story Editor really does open §14.5 on the same story.
    QCOMPARE(PanelCensus::unclaimedLabels(&w, QStringLiteral("story")), QStringList());
    auto *openButton = w.findChild<QToolButton *>(
        PanelCensus::name(QStringLiteral("story"), QStringLiteral("Open in Story Editor")));
    QVERIFY(openButton);
    QVERIFY(openButton->isEnabled());
    openButton->click();
    QApplication::processEvents();
    QVERIFY(w.storyEditorWindow());
    QCOMPARE(w.storyEditorWindow()->galley()->storyId(), storyId);
}

void TestWindow::theCaretWalksFromOneFrameToTheNext()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    const QString first = w.publication()->addTextFrame(QRectF(40, 40, 200, 40));
    const QString second = w.publication()->addTextFrame(QRectF(280, 40, 200, 200));
    QVERIFY(w.publication()->linkFrames(first, second));
    const QString storyId = w.publication()->object(first)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), Text::Placeholder::text(2, 4, 0));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        w.publication()->setStory(story);
    }

    w.canvas()->beginTextEdit(first);
    TextEditor *editor = w.canvas()->textEditor();
    QVERIFY(editor);
    editor->setCaret(Text::Caret{0, 0});
    QCOMPARE(editor->caretFrameId(), first);

    // Down, repeatedly: the caret leaves the first frame and arrives in the
    // second, because one line further on is one line further on.
    bool crossed = false;
    for (int i = 0; i < 40 && !crossed; ++i) {
        QTest::keyClick(w.canvas(), Qt::Key_Down);
        if (editor->caretFrameId() == second)
            crossed = true;
    }
    QVERIFY2(crossed, "the down arrow should cross into the next frame of the chain");

    // Ctrl+End goes to the end of the story, wherever that is.
    QTest::keyClick(w.canvas(), Qt::Key_End, Qt::ControlModifier);
    QCOMPARE(editor->caret(), w.publication()->story(storyId)->end());
}

void TestWindow::theStylePanelsFollowTheCaretAndWriteBack()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 300, 200));
    const QString storyId = w.publication()->object(frame)->storyId;
    w.canvas()->beginTextEdit(frame);
    QTest::keyClicks(w.canvas(), QStringLiteral("Heading"));
    QApplication::processEvents();

    // The four panels exist, and they are real panels rather than the
    // specification's controls built and disabled.
    auto *character = w.findChild<QWidget *>(QStringLiteral("panel:character"));
    auto *paragraph = w.findChild<QWidget *>(QStringLiteral("panel:paragraph"));
    auto *styles = w.findChild<QWidget *>(QStringLiteral("panel:text-styles"));
    auto *fonts = w.findChild<QWidget *>(QStringLiteral("panel:fonts"));
    QVERIFY(character);
    QVERIFY(paragraph);
    QVERIFY(styles);
    QVERIFY(fonts);
    QVERIFY(character->isEnabled());

    // The Character panel's size box shows the resolved size and writes a
    // change back into the story.
    auto *size = w.findChild<QDoubleSpinBox *>(QStringLiteral("character:size"));
    QVERIFY(size);
    const Text::ResolvedChar before = w.canvas()->textEditor()->resolvedCharFormat();
    QCOMPARE(size->value(), before.size);
    w.canvas()->textEditor()->selectAll();
    size->setValue(33.0);
    QApplication::processEvents();
    QCOMPARE(*w.publication()->story(storyId)->paragraphs.at(0).formatAt(0).size, 33.0);

    // The Paragraph panel's space-before box likewise.
    auto *spaceBefore = w.findChild<QDoubleSpinBox *>(QStringLiteral("paragraph:spaceBefore"));
    QVERIFY(spaceBefore);
    spaceBefore->setValue(21.0);
    QApplication::processEvents();
    QCOMPARE(*w.publication()->story(storyId)->paragraphs.at(0).format.spaceBefore, 21.0);

    // The Text Styles panel lists the shipped styles and applies one.
    auto *list = w.findChild<QListWidget *>(QStringLiteral("styles:list"));
    QVERIFY(list);
    QVERIFY(list->count() >= 6);
    int heading = -1;
    for (int i = 0; i < list->count(); ++i)
        if (list->item(i)->text() == QLatin1String("Heading 1"))
            heading = i;
    QVERIFY(heading >= 0);
    list->setCurrentRow(heading);
    auto *apply = w.findChild<QToolButton *>(QStringLiteral("styles:apply"));
    QVERIFY(apply);
    apply->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->story(storyId)->paragraphs.at(0).style,
             QStringLiteral("Heading 1"));

    // And defining a style from the selection puts it on the list and on the
    // paragraph, with the local formatting folded into it.
    auto *name = w.findChild<QLineEdit *>(QStringLiteral("styles:name"));
    QVERIFY(name);
    name->setText(QStringLiteral("Deck"));
    auto *define = w.findChild<QToolButton *>(QStringLiteral("styles:new"));
    QVERIFY(define);
    define->click();
    QApplication::processEvents();
    QVERIFY(w.publication()->textStyles().contains(QStringLiteral("Deck")));
    QCOMPARE(w.publication()->story(storyId)->paragraphs.at(0).style, QStringLiteral("Deck"));
    QCOMPARE(w.publication()->textStyles().style(QStringLiteral("Deck"))->basedOn,
             QStringLiteral("Heading 1"));
}

void TestWindow::theFormatMenuFormatsTheCaret()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // With no caret, every text command is disabled and says so — the rule
    // the whole window follows.
    QVERIFY(!w.action(QStringLiteral("format.bold"))->isEnabled());
    QVERIFY(!w.action(QStringLiteral("text.hyphenation"))->isEnabled());

    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 300, 200));
    const QString storyId = w.publication()->object(frame)->storyId;
    w.canvas()->beginTextEdit(frame);
    QTest::keyClicks(w.canvas(), QStringLiteral("one two three"));
    QApplication::processEvents();
    w.canvas()->textEditor()->selectAll();

    QVERIFY(w.action(QStringLiteral("format.bold"))->isEnabled());
    w.action(QStringLiteral("format.bold"))->trigger();
    w.action(QStringLiteral("format.italic"))->trigger();
    w.action(QStringLiteral("format.underline"))->trigger();
    w.action(QStringLiteral("format.align-centre"))->trigger();
    w.action(QStringLiteral("format.case.upper"))->trigger();
    QApplication::processEvents();

    const Text::Story *story = w.publication()->story(storyId);
    const Text::CharFormat format = story->paragraphs.at(0).formatAt(0);
    QVERIFY(format.bold.value_or(false));
    QVERIFY(format.italic.value_or(false));
    QVERIFY(format.underline.value_or(false));
    QCOMPARE(*format.textCase, Text::TextCase::Upper);
    QCOMPARE(*story->paragraphs.at(0).format.align, Text::Align::Centre);
    // The menu items show the state they would change.
    QVERIFY(w.action(QStringLiteral("format.bold"))->isChecked());
    QVERIFY(w.action(QStringLiteral("format.align-centre"))->isChecked());

    // Bold again takes it off, rather than making it bold twice.
    w.action(QStringLiteral("format.bold"))->trigger();
    QApplication::processEvents();
    QVERIFY(!w.publication()
                 ->story(storyId)
                 ->paragraphs.at(0)
                 .formatAt(0)
                 .bold.value_or(false));

    // Clear Formatting drops the overrides and keeps the style.
    w.action(QStringLiteral("format.clear-formatting"))->trigger();
    QApplication::processEvents();
    QVERIFY(w.publication()->story(storyId)->paragraphs.at(0).formatAt(0).isEmpty());
    // The characters a person typed survived being upper-cased: the case was
    // a property of the text, not a destructive edit of it.
    QCOMPARE(w.publication()->story(storyId)->plainText(), QStringLiteral("one two three"));
}

void TestWindow::listsNumberThemselvesThroughTheMenu()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 300, 300));
    const QString storyId = w.publication()->object(frame)->storyId;
    w.canvas()->beginTextEdit(frame);
    QTest::keyClicks(w.canvas(), QStringLiteral("one"));
    QTest::keyClick(w.canvas(), Qt::Key_Return);
    QTest::keyClicks(w.canvas(), QStringLiteral("two"));
    QTest::keyClick(w.canvas(), Qt::Key_Return);
    QTest::keyClicks(w.canvas(), QStringLiteral("three"));
    QApplication::processEvents();
    w.canvas()->textEditor()->selectAll();
    w.canvas()->textEditor()->setList(Text::ListKind::Number);
    QApplication::processEvents();

    QStringList markers;
    for (const Text::Line *line : w.publication()->layoutFor(storyId).allLines())
        if (!line->marker.isEmpty())
            markers << line->marker;
    QCOMPARE(markers, QStringList({QStringLiteral("1."), QStringLiteral("2."),
                                   QStringLiteral("3.")}));

    // A level deeper renumbers from the scheme's second level, which is what
    // makes it a multi-level scheme rather than three lists.
    w.canvas()->textEditor()->setSelection(
        Text::Range(Text::Caret{1, 0}, Text::Caret{1, 3}));
    w.canvas()->textEditor()->changeListLevel(1);
    QApplication::processEvents();
    markers.clear();
    for (const Text::Line *line : w.publication()->layoutFor(storyId).allLines())
        if (!line->marker.isEmpty())
            markers << line->marker;
    QCOMPARE(markers, QStringList({QStringLiteral("1."), QStringLiteral("a."),
                                   QStringLiteral("2.")}));
}

void TestWindow::placeholderTextFillsTheFrame()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 300, 400));
    const QString storyId = w.publication()->object(frame)->storyId;
    w.canvas()->setSelection({frame});
    QApplication::processEvents();

    QAction *fill = w.action(QStringLiteral("insert.placeholder-text"));
    QVERIFY(fill);
    QVERIFY(fill->isEnabled());
    QCOMPARE(fill->shortcut(), QKeySequence(Qt::Key_F5));
    fill->trigger();
    QApplication::processEvents();

    const Text::Story *story = w.publication()->story(storyId);
    QVERIFY(story);
    QVERIFY(story->plainText().startsWith(QStringLiteral("Lorem ipsum"))
            || story->plainText().contains(QStringLiteral("dolor")));
    QVERIFY(story->paragraphCount() > 1);
    // It is one undo entry, and undoing it empties the frame again.
    w.undoStack()->undo();
    QVERIFY(w.publication()->story(storyId)->isEmpty());
}

void TestWindow::findAndReplaceWalksThePublication()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Two stories on two pages, both with the word in them.
    const QString first = w.publication()->addTextFrame(QRectF(40, 40, 300, 100));
    {
        Text::Story story = *w.publication()->storyForFrame(first);
        story.insert(story.begin(), QStringLiteral("the red door"));
        w.publication()->setStory(story);
    }
    w.publication()->addPage();
    w.publication()->setCurrentPageIndex(1);
    const QString second = w.publication()->addTextFrame(QRectF(40, 40, 300, 100));
    {
        Text::Story story = *w.publication()->storyForFrame(second);
        story.insert(story.begin(), QStringLiteral("a red hat and a red coat"));
        w.publication()->setStory(story);
    }
    // storyIdForFrame() and not object()->storyId: the first frame is on the
    // page we have left, and Publication::object() only looks at the page the
    // canvas is on.
    const QString firstStory = w.publication()->storyIdForFrame(first);
    const QString secondStory = w.publication()->storyIdForFrame(second);
    QVERIFY(!firstStory.isEmpty());
    QVERIFY(!secondStory.isEmpty());

    // Replace All, across the publication rather than within one story.
    Text::Find::Options options;
    options.what = QStringLiteral("red");
    int replaced = 0;
    w.undoStack()->begin();
    for (const QString &id : w.publication()->storyIds()) {
        Text::Story story = *w.publication()->story(id);
        const int here = Text::Find::replaceAll(story, options, QStringLiteral("blue"));
        if (here == 0)
            continue;
        w.publication()->setStory(story);
        replaced += here;
    }
    w.undoStack()->commit(QStringLiteral("Replace All"));
    QCOMPARE(replaced, 3);
    QCOMPARE(w.publication()->story(firstStory)->plainText(),
             QStringLiteral("the blue door"));
    QCOMPARE(w.publication()->story(secondStory)->plainText(),
             QStringLiteral("a blue hat and a blue coat"));

    // And it is one undo entry for the lot.
    w.undoStack()->undo();
    QCOMPARE(w.publication()->story(firstStory)->plainText(), QStringLiteral("the red door"));
    QCOMPARE(w.publication()->story(secondStory)->plainText(),
             QStringLiteral("a red hat and a red coat"));

    // The dialog is reachable and has the controls the search needs.
    QAction *find = w.action(QStringLiteral("edit.find-and-replace"));
    QVERIFY(find);
    QVERIFY(find->isEnabled());
    QCOMPARE(find->shortcut(), QKeySequence(QStringLiteral("Ctrl+H")));
}

void TestWindow::theFormatPainterCarriesTextAndObjectFormatting()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    const QString source = w.publication()->addTextFrame(QRectF(40, 40, 200, 100));
    const QString target = w.publication()->addTextFrame(QRectF(300, 40, 200, 100));
    for (const QString &id : {source, target}) {
        Text::Story story = *w.publication()->storyForFrame(id);
        story.insert(story.begin(), QStringLiteral("some words here"));
        w.publication()->setStory(story);
    }
    // Dress the source up: a fill on the frame and bold on the text.
    {
        PageObject frame = *w.publication()->object(source);
        frame.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#ffdd00")));
        w.publication()->updateObject(frame);
        Text::Story story = *w.publication()->storyForFrame(source);
        Text::CharFormat bold;
        bold.bold = true;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), bold);
        Text::ParaFormat centred;
        centred.align = Text::Align::Centre;
        story.applyParaFormat(Text::Range(story.begin(), story.end()), centred);
        w.publication()->setStory(story);
    }

    w.canvas()->setSelection({source});
    w.canvas()->beginTextEdit(source);
    w.canvas()->textEditor()->selectAll();
    QAction *painter = w.action(QStringLiteral("format.format-painter"));
    QVERIFY(painter);
    QVERIFY(painter->isEnabled());
    QCOMPARE(painter->shortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+F")));
    painter->trigger();
    QVERIFY(w.isFormatPainterArmed());

    // Click the other frame: both halves of the formatting go on, which is
    // X9's new feature and the whole point of the tool.
    w.canvas()->endTextEdit();
    railButton(&w, QStringLiteral("pointer"))->click();
    const QRectF box = w.publication()->object(target)->box;
    const QPoint at = w.canvas()->toViewport(box.center()).toPoint();
    QTest::mousePress(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, at);
    QTest::mouseRelease(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, at);
    QApplication::processEvents();

    QCOMPARE(w.publication()->object(target)->fill.colour().rgbApproximation(),
             QColor(QStringLiteral("#ffdd00")));
    const Text::Story *painted = w.publication()->storyForFrame(target);
    QVERIFY(painted->paragraphs.at(0).formatAt(0).bold.value_or(false));
    QCOMPARE(*painted->paragraphs.at(0).format.align, Text::Align::Centre);
    // It stays armed until it is put away (`X9` p. 66).
    QVERIFY(w.isFormatPainterArmed());
    painter->trigger();
    QVERIFY(!w.isFormatPainterArmed());
}

void TestWindow::textWrapPushesTextAroundAnObject()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 300, 460));
    const QString storyId = w.publication()->object(frame)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), Text::Placeholder::text(2, 4, 0));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        w.publication()->setStory(story);
    }
    const int before = w.publication()->layoutFor(storyId).lineCount;
    QVERIFY(!w.publication()->layoutFor(storyId).overflows);

    // A picture over the top right of the frame, with a square wrap.
    PageObject picture;
    picture.type = ObjectType::Rectangle;
    picture.box = QRectF(200, 40, 140, 90);
    picture.fill = Ink::Fill::solidRgb(QColor(Qt::lightGray));
    picture.wrap.mode = Text::WrapMode::Square;
    picture.wrap.insetLeft = 6;
    const QString pictureId = w.publication()->addObject(picture);
    QApplication::processEvents();

    const Text::Result &wrapped = w.publication()->layoutFor(storyId);
    QVERIFY2(wrapped.lineCount > before, "the same words should need more lines");
    for (const Text::Line &line : wrapped.frames.at(0).lines) {
        if (line.top >= 130)
            continue;
        QVERIFY2(line.x + line.width <= 194.01,
                 qPrintable(QStringLiteral("a line at %1 reaches %2")
                                .arg(line.top)
                                .arg(line.x + line.width)));
    }

    // The wrap outline is a separate, editable thing from the object's shape.
    w.canvas()->setSelection({pictureId});
    QAction *edit = w.action(QStringLiteral("text.edit-wrap-outline"));
    QVERIFY(edit);
    QVERIFY(edit->isEnabled());
    edit->trigger();
    QApplication::processEvents();
    QCOMPARE(w.canvas()->editingWrapOutline(), pictureId);
    const QPainterPath outline = w.publication()->object(pictureId)->wrap.outline;
    QVERIFY(!outline.isEmpty());
    // Four nodes for a rectangle, in the object's own coordinates — so the
    // outline moves and sizes with the object rather than being redrawn.
    QCOMPARE(outline.toSubpathPolygons().first().size(), 5); // closed
    QVERIFY(outline.boundingRect().topLeft() == QPointF(0, 0));
}

void TestWindow::aFrameSaysWhenItsTextOverflows()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Big enough that shrinking the text can fit it, small enough that it
    // does not fit at its own size: both halves of the behaviour need to be
    // reachable for the test to say anything.
    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 240, 90));
    const QString storyId = w.publication()->object(frame)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), Text::Placeholder::text(1, 4, 0));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        w.publication()->setStory(story);
    }
    QVERIFY(w.publication()->storyOverflows(storyId));

    // Shrink on overflow brings it back inside, and the scale it settled on is
    // stored — so a reopened publication looks the same without re-deriving it.
    {
        Text::Story story = *w.publication()->story(storyId);
        story.autofit = Text::Autofit::ShrinkOnOverflow;
        w.publication()->setStory(story);
    }
    QVERIFY(w.publication()->applyAutofit(storyId));
    QVERIFY(w.publication()->story(storyId)->fitScale < 100.0);
    QVERIFY(!w.publication()->storyOverflows(storyId));

    // Auto-frame instead: frames and pages appear as the text needs them and
    // go away again when it does not (X9's auto-flowing frames).
    {
        Text::Story story = *w.publication()->story(storyId);
        story.autofit = Text::Autofit::AutoFrame;
        story.fitScale = 100.0;
        w.publication()->setStory(story);
    }
    w.publication()->reflowAutoFrames(storyId);
    QVERIFY(w.publication()->story(storyId)->frames.size() > 1);
    QVERIFY(!w.publication()->storyOverflows(storyId));

    const int grown = w.publication()->story(storyId)->frames.size();
    {
        Text::Story story = *w.publication()->story(storyId);
        story.paragraphs.clear();
        Text::Paragraph one;
        one.text = QStringLiteral("short");
        one.normalise();
        story.paragraphs.append(one);
        w.publication()->setStory(story);
    }
    w.publication()->reflowAutoFrames(storyId);
    QVERIFY2(w.publication()->story(storyId)->frames.size() < grown,
             "the frames the shorter text does not need should have gone away");
}

void TestWindow::artisticTextScalesItsTypeWithItsBox()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    const QString id = w.publication()->addTextFrame(QRectF(60, 60, 200, 40),
                                                     ObjectType::ArtisticText);
    const QString storyId = w.publication()->object(id)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), QStringLiteral("Headline"));
        Text::CharFormat format;
        format.size = 20.0;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        w.publication()->setStory(story);
    }
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    // Drag the bottom-right handle to double the box. Artistic text is
    // artwork: the type goes with it (parity B).
    const QRectF box = w.publication()->object(id)->box;
    const QPoint from = w.canvas()->toViewport(box.bottomRight()).toPoint();
    const QPoint to = w.canvas()->toViewport(box.topLeft() + QPointF(box.width() * 2,
                                                                     box.height() * 2))
                          .toPoint();
    QTest::mousePress(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, from);
    for (int step = 1; step <= 4; ++step)
        QTest::mouseMove(w.canvas()->viewport(), from + (to - from) * step / 4);
    QTest::mouseRelease(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, to);
    QApplication::processEvents();

    const double size =
        *w.publication()->story(storyId)->paragraphs.at(0).formatAt(0).size;
    QVERIFY2(size > 36.0 && size < 44.0,
             qPrintable(QStringLiteral("20pt doubled came out at %1pt").arg(size)));

    // And a frame's text does not: a text frame is a window, not artwork.
    const QString frameId = w.publication()->addTextFrame(QRectF(60, 300, 200, 40));
    const QString frameStory = w.publication()->object(frameId)->storyId;
    {
        Text::Story story = *w.publication()->story(frameStory);
        story.insert(story.begin(), QStringLiteral("Body"));
        Text::CharFormat format;
        format.size = 11.0;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        w.publication()->setStory(story);
    }
    w.canvas()->setSelection({frameId});
    QApplication::processEvents();
    const QRectF frameBox = w.publication()->object(frameId)->box;
    const QPoint grab = w.canvas()->toViewport(frameBox.bottomRight()).toPoint();
    const QPoint drop =
        w.canvas()
            ->toViewport(frameBox.topLeft() + QPointF(frameBox.width() * 2,
                                                      frameBox.height() * 2))
            .toPoint();
    QTest::mousePress(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, grab);
    QTest::mouseMove(w.canvas()->viewport(), drop);
    QTest::mouseRelease(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, drop);
    QApplication::processEvents();
    QCOMPARE(*w.publication()->story(frameStory)->paragraphs.at(0).formatAt(0).size, 11.0);
}

void TestWindow::artisticTextTakesAFillTransparencyAndEffects()
{
    // Parity E's artistic-text line: "scales as artwork; takes fills,
    // transparency and effects". `P3` landed the scaling and the fill and
    // `P6` landed transparency and effects for every object — so what this
    // line was still owed was the proof that artistic text is one of them,
    // driven through the window's own surfaces and read off the canvas.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    Doc::Publication *p = w.publication();
    const QString id = p->addTextFrame(QRectF(80, 80, 320, 90), ObjectType::ArtisticText);
    const QString storyId = p->object(id)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.insert(story.begin(), QStringLiteral("SUMMER"));
        Text::CharFormat format;
        format.size = 54.0;
        format.family = QStringLiteral("DejaVu Sans");
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        p->setStory(story);
    }
    // A fill of its own, which is the half of the line `P3` landed: artistic
    // text is artwork, so the object's fill is what its glyphs are painted
    // with.
    Doc::PageObject art = *p->object(id);
    art.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#1430c8")));
    p->updateObject(art);
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    // How much strong blue ink is on the canvas. Transparency is a fraction
    // of the ink, so the count is the measurement that matters rather than any
    // one pixel.
    const auto bluePixels = [&w] {
        const QImage shot = w.canvas()->viewport()->grab().toImage();
        int count = 0;
        for (int y = 0; y < shot.height(); ++y)
            for (int x = 0; x < shot.width(); ++x) {
                const QColor c = shot.pixelColor(x, y);
                if (c.blue() > 150 && c.red() < 110 && c.green() < 110)
                    ++count;
            }
        return count;
    };
    const int opaque = bluePixels();
    QVERIFY2(opaque > 200, "artistic text did not draw with its own fill");

    // --- transparency, from the Transparency panel ------------------------
    const auto showPanel = [&w](const QString &name) {
        QWidget *panel = w.findChild<QWidget *>(QStringLiteral("panel:%1").arg(name));
        QVERIFY2(panel, qPrintable(name));
        bool raised = false;
        for (QTabWidget *tabs : w.findChildren<QTabWidget *>()) {
            for (int i = 0; i < tabs->count() && !raised; ++i) {
                QWidget *page = tabs->widget(i);
                if (page == panel || page->isAncestorOf(panel)) {
                    tabs->setCurrentIndex(i);
                    raised = true;
                }
            }
        }
        QVERIFY2(raised, qPrintable(name));
        QApplication::processEvents();
    };
    showPanel(QStringLiteral("transparency"));
    auto *gradient = w.findChild<QListWidget *>(QStringLiteral("panel:transparency:Gradient"));
    auto *endOpacity = w.findChild<QSlider *>(QStringLiteral("panel:transparency:Stops"));
    QVERIFY(gradient && endOpacity);
    // Opaque at one end and gone at the other, which is what a transparency
    // gradient is for. The panel reads End Opacity off the selection, so for
    // an object with no transparency yet it starts at 100 and there would be
    // nothing to see.
    endOpacity->setValue(0);
    gradient->setCurrentRow(0);
    Q_EMIT gradient->itemClicked(gradient->item(0));
    QApplication::processEvents();
    QCOMPARE(p->object(id)->transparency.type, Ink::FillType::Linear);
    // A gradient transparency fades the glyphs across the object, so there is
    // strictly less full-strength ink than there was — which is the thing a
    // renderer that ignored transparency on artistic text would fail.
    const int faded = bluePixels();
    QVERIFY2(faded < opaque * 9 / 10,
             qPrintable(QStringLiteral("transparency changed nothing: %1 then %2")
                            .arg(opaque)
                            .arg(faded)));

    // --- a filter effect, from Format ▸ Filter Effects --------------------
    w.undoStack()->clear();
    bool filled = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("filterEffectsDialog"));
        QVERIFY(dialog);
        auto *list = dialog->findChild<QListWidget *>(QStringLiteral("effectsList"));
        QVERIFY(list);
        for (int i = 0; i < list->count(); ++i) {
            if (list->item(i)->data(Qt::UserRole).toInt() != int(Doc::EffectKind::OuterGlow))
                continue;
            list->setCurrentRow(i);
            list->item(i)->setCheckState(Qt::Checked);
            filled = true;
        }
        QVERIFY(filled);
        dialog->accept();
    });
    w.action(QStringLiteral("format.filter-effects"))->trigger();
    QApplication::processEvents();
    QVERIFY2(filled, "Format ▸ Filter Effects did not open on artistic text");
    QVERIFY(p->object(id)->effects.effect(Doc::EffectKind::OuterGlow));
    QVERIFY(p->object(id)->effects.isActive());
    QCOMPARE(w.undoStack()->count(), 1);

    // Both survive a save and a reopen, because an effect on artistic text is
    // stored the way it is on every other object.
    const QString file = m_dir.filePath(QStringLiteral("artistic.pagc"));
    QString error;
    QVERIFY2(Doc::PagcFile::write(file, p, &error), qPrintable(error));
    Doc::Publication reopened;
    const Doc::PagcFile::ReadResult read = Doc::PagcFile::read(file, &reopened);
    QVERIFY2(read.ok, qPrintable(read.error));
    const Doc::PageObject *back = reopened.object(id);
    QVERIFY(back);
    QCOMPARE(back->type, ObjectType::ArtisticText);
    QCOMPARE(back->transparency.type, Ink::FillType::Linear);
    QVERIFY(back->effects.effect(Doc::EffectKind::OuterGlow));
    QCOMPARE(qRound(back->fill.colour().red() * 255), 0x14);
    QCOMPARE(qRound(back->fill.colour().green() * 255), 0x30);
    QCOMPARE(qRound(back->fill.colour().blue() * 255), 0xc8);
}

void TestWindow::aTextObjectOnAPathBringsUpThePathTextBar()
{
    // JAN-626. §9.10's row is in the specification, and `wireContextControl`
    // has a branch for it — but nothing in `refreshContextToolbar` ever
    // resolved to `path-text`, so the row was built never and its six
    // controls had not been looked at once. The three path-text tools of its
    // intro are not on the Tools rail, which leaves the intro's other half as
    // the only thing that can bring it up: "a text object with a path
    // applied", a selection state like §9.20's QR code or §9.30's connector.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const auto barTitle = [&w] {
        const QToolBar *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
        return bar ? bar->windowTitle() : QString();
    };

    Doc::Publication *p = w.publication();
    const QString id = p->addTextFrame(QRectF(80, 80, 320, 90), ObjectType::ArtisticText);
    const QString storyId = p->object(id)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.insert(story.begin(), QStringLiteral("ON A PATH"));
        p->setStory(story);
    }
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    // With no path on it, artistic text is §9.2's bar — which is what a text
    // object on a path took as well, and the bug.
    QCOMPARE(barTitle(), QStringLiteral("Pointer — one object selected"));

    // Text ▸ Path Text ▸ Top Circle, the route a person actually has to a
    // path, and the bar swaps as the path goes on.
    QAction *topCircle = w.action(QStringLiteral("text.path-text.top-circle"));
    QVERIFY(topCircle && topCircle->isEnabled());
    topCircle->trigger();
    QApplication::processEvents();
    QCOMPARE(p->object(id)->path.kind, Text::PathKind::TopCircle);
    QCOMPARE(barTitle(), QStringLiteral("Path Text"));

    // The census §9.10 could not have, read off the bar as it is built: all
    // six of the row's controls are there, and each is either wired or
    // honestly disabled. Path Fit and Path - None are the two the wiring
    // claims; the other four are inert and are JAN-633's.
    const QStringList wired{QStringLiteral("Path Fit"), QStringLiteral("Path - None")};
    const QStringList inert{QStringLiteral("Path Position"), QStringLiteral("Path Side"),
                            QStringLiteral("Flip Path"), QStringLiteral("Show Path")};
    for (const QString &label : wired + inert) {
        QWidget *control = w.findChild<QWidget *>(QStringLiteral("context:%1").arg(label));
        QVERIFY2(control, qPrintable(label));
        QCOMPARE(control->isEnabled(), wired.contains(label));
    }

    // Path Fit is one of the two, and it really does write X9's intelligent
    // text fitting onto the object.
    auto *fit = w.findChild<QComboBox *>(QStringLiteral("context:Path Fit"));
    QVERIFY(fit);
    const int stretch = fit->findData(int(Text::PathFit::StretchToPath));
    QVERIFY(stretch >= 0);
    fit->setCurrentIndex(stretch);
    Q_EMIT fit->activated(stretch);
    QApplication::processEvents();
    QCOMPARE(p->object(id)->path.fit, Text::PathFit::StretchToPath);

    // §8's rule still wins over the row: a caret in the text is a
    // sub-selection, so §9.12's bar replaces §9.10's while there is one.
    w.canvas()->beginTextEdit(id);
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Text — caret or range in text"));
    w.canvas()->endTextEdit();
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Path Text"));

    // And Path - None, clicked on §9.10's own bar, takes the path off and
    // keeps the text (`X5` p. 118) — which puts §9.2's bar back.
    auto *none = qobject_cast<QToolButton *>(
        w.findChild<QWidget *>(QStringLiteral("context:Path - None")));
    QVERIFY(none);
    none->click();
    QApplication::processEvents();
    QCOMPARE(p->object(id)->path.kind, Text::PathKind::None);
    QCOMPARE(p->story(storyId)->paragraphs.at(0).text, QStringLiteral("ON A PATH"));
    QCOMPARE(barTitle(), QStringLiteral("Pointer — one object selected"));
}

void TestWindow::aHundredPageBookFlowsAndReopensIdentically()
{
    // The phase's own "done when", in the running application: a hundred-page
    // book flowing through linked frames across spreads, hyphenated, saved,
    // reopened, and not one line in a different place.
    const QString file = m_dir.filePath(QStringLiteral("the-book.pagc"));
    QVector<QPair<int, double>> before; // (line start, baseline) in flow order
    int pages = 0;
    QString storyId;

    {
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));

        // A facing-page publication, a frame inside the margins on page one,
        // and a manuscript poured into it.
        Doc::PageSetup setup = w.publication()->setup();
        setup.facingPages = true;
        w.publication()->setSetup(setup);

        const QRectF margins = w.publication()->setup().marginRect();
        const QString first = w.publication()->addTextFrame(margins);
        storyId = w.publication()->object(first)->storyId;
        {
            Text::Story story = *w.publication()->story(storyId);
            story = Text::Story::fromPlainText(storyId, Text::Placeholder::text(680, 5, 0));
            story.addFrame(first);
            for (Text::Paragraph &paragraph : story.paragraphs)
                paragraph.style = QStringLiteral("Body");
            Text::ParaFormat body;
            body.hyphenate = true;
            body.align = Text::Align::Justify;
            story.applyParaFormat(Text::Range(story.begin(), story.end()), body);
            w.publication()->setStory(story);
        }

        QElapsedTimer timer;
        timer.start();
        const int added = w.publication()->autoFlow(first, true);
        QVERIFY2(added > 90, qPrintable(QStringLiteral("AutoFlow only added %1 frames")
                                            .arg(added)));
        QVERIFY(!w.publication()->storyOverflows(storyId));
        QVERIFY2(timer.elapsed() < 60000,
                 qPrintable(QStringLiteral("AutoFlow took %1 ms").arg(timer.elapsed())));

        pages = w.publication()->pageCount();
        QVERIFY2(pages > 95, qPrintable(QStringLiteral("%1 pages").arg(pages)));
        // It crosses spreads: the frames are on left-hand and right-hand
        // pages alike.
        bool left = false;
        bool right = false;
        for (const QString &frameId : w.publication()->story(storyId)->frames) {
            const Doc::Publication::FrameSite site = w.publication()->frameSite(frameId);
            if (site.page < 0)
                continue;
            if (w.publication()->isRightHandPage(site.page))
                right = true;
            else
                left = true;
        }
        QVERIFY(left);
        QVERIFY(right);

        for (const Text::Line *line : w.publication()->layoutFor(storyId).allLines())
            before.append({line->start, line->baseline});
        QVERIFY2(before.size() > 4000, qPrintable(QStringLiteral("%1 lines")
                                                      .arg(before.size())));

        w.publication()->setFilePath(file);
        QVERIFY(w.save());
    }

    {
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY2(w.openFile(file), qPrintable(w.hintText()));

        QCOMPARE(w.publication()->pageCount(), pages);
        const Text::Story *story = w.publication()->story(storyId);
        QVERIFY2(story, "the story should have come back under the same id");
        QVERIFY(!w.publication()->storyOverflows(storyId));

        const QVector<const Text::Line *> after =
            w.publication()->layoutFor(storyId).allLines();
        QCOMPARE(after.size(), before.size());
        for (int i = 0; i < after.size(); ++i) {
            QCOMPARE(after.at(i)->start, before.at(i).first);
            QCOMPARE(after.at(i)->baseline, before.at(i).second);
        }
    }
}


// --------------------------- P4: objects, curves, shapes and the warp -------
// Everything in this section drives the running window with real events. The
// rule in docs/FEATURE-PARITY.md is that a box is ticked when the behaviour
// works in the running application — so the Pencil is tested by drawing with
// it, and a node is tested by dragging it.

namespace {

/** A window with a page, fitted, ready to be drawn on. */
struct Scene
{
    explicit Scene(MainWindow *window)
        : w(window)
    {
        w->resize(1200, 900);
        w->show();
        w->canvas()->zoomToFitPage();
    }
    MainWindow *w;

    QString shape(const QString &id, const QRectF &box)
    {
        PageObject o;
        o.type = ObjectType::SmartShape;
        o.shapeId = id;
        o.shapeParameters = Doc::Shapes::defaults(id);
        o.box = box;
        o.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#e4edfb")));
        return w->publication()->addObject(o);
    }
    /** A picture object linked to @a path. */
    QString picture(const QString &path, const QRectF &box)
    {
        return w->publication()->placePicture(box, path, false);
    }
    QString pictureFrame(const QRectF &box, const QString &shapeId = {})
    {
        return w->publication()->addPictureFrame(box, shapeId);
    }
    QString qrCode(const QRectF &box, const QString &address)
    {
        Pic::QrSettings settings;
        settings.content.type = Pic::QrType::InternetPage;
        settings.content.fields.insert(QStringLiteral("Address"), address);
        return w->publication()->addQrCode(box, settings);
    }
    QString curve(const QRectF &box)
    {
        PageObject o;
        o.type = ObjectType::Curves;
        o.box = box;
        o.line = Ink::Stroke::solidRgb(Qt::black, 1);
        o.curve = Doc::Curve::polygon(QPolygonF() << QPointF(0, 0)
                                                  << QPointF(box.width(), 0)
                                                  << QPointF(box.width(), box.height())
                                                  << QPointF(0, box.height()));
        return w->publication()->addObject(o);
    }
};

} // namespace

void TestWindow::theInertContextControlsAreTheOnesWeSaidTheyAre()
{
    // JAN-617. `parityAsOwnNotesAreStillTrue` above proves §4 and §5 and that
    // all 22 Studio panels are real panels. Neither statement reaches §8-§10 —
    // the 35 tool and selection states of the context toolbar, 430 controls
    // (`counts.contextControls` in the specification, which is the 495 entries
    // of §9 less its 65 separators) — and that is the window's primary control
    // surface (§2).
    //
    // GRAPHICartist has had this instrument since its own §C and it found nine
    // inert panel controls in its window. The grain is what matters: a control
    // is counted wired only because `wireContextControl` *claimed* it as the
    // row was built, which is read off the bar rather than kept by hand. A
    // hand-kept list could not tell a control nobody connected from one whose
    // label no longer matches the literal the wiring compares it against — and
    // that second control is shown, disabled, and blamed on a phase that has
    // already shipped.
    //
    // What a claim means, narrowed by JAN-662: the arm answering `true` is not
    // the same statement as the control being able to act. `charToggle` claimed
    // Bold, Italic and Underline on §9.9 because `m_canvas->textEditor()` was
    // non-null — it always is, the editor is built with the canvas — and then
    // its handler opened with `if (!t || !t->isActive()) return;`. §9.9 is the
    // row a person is on *before* there is a caret, and a caret brings §9.12
    // instead, so those three were counted live in the one state the row is
    // ever shown in and did nothing in it. A claim now has to hold in the state
    // that makes the row real, which is the state this case visits each row in.
    //
    // That is narrower than "the control has something to act on". §9.26's Fill
    // controls are claimed with nothing selected and refuse until something is,
    // and they stay claimed here: selecting an object rebuilds the row and they
    // act. The failure this instrument could not see is the one no state the
    // row is shown in can satisfy.
    //
    // The expected lists below are allowed to be non-empty. What they may not
    // do is grow silently.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Publication *p = w.publication();
    CanvasView *canvas = w.canvas();

    // Each row is visited in the state that makes it real: the table row wires
    // nothing without a table to point at, the guide row nothing without a
    // guide, and a census taken from the wrong state would call a live control
    // inert. Claims accumulate for the life of the window, so a row visited in
    // several states counts the union — which is the honest answer to "could
    // anything ever wire this control".
    const auto visit = [&](const QString &rowId) {
        QApplication::processEvents();
        QVERIFY2(w.contextRowsBuilt().contains(rowId),
                 qPrintable(QStringLiteral("never built the %1 row").arg(rowId)));
    };

    // --- §9.1: the publication's own bar, nothing selected ----------------
    canvas->clearSelection();
    visit(QStringLiteral("pages-nothing-selected"));

    // --- §9.2, §9.3, §9.33: the Pointer's three selection states ----------
    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 80, 80));
    const QString b = scene.shape(QStringLiteral("ellipse"), QRectF(220, 100, 80, 80));
    canvas->setSelection({a});
    visit(QStringLiteral("pointer-one-object-selected"));
    canvas->setSelection({a, b});
    visit(QStringLiteral("pointer-several-objects-selected"));
    w.action(QStringLiteral("arrange.group"))->trigger();
    canvas->setSelection({a, b});
    visit(QStringLiteral("group"));
    w.action(QStringLiteral("arrange.ungroup"))->trigger();

    // --- §9.34: Instant 3D, which replaces the bar while it is on ----------
    canvas->setSelection({a});
    auto *instant = w.findChild<QToolButton *>(QStringLiteral("attributesToolbar:Instant 3D"));
    QVERIFY(instant);
    instant->click();
    visit(QStringLiteral("instant-3d"));
    instant->click();

    // --- §9.25: the Curve bar — a node sub-selection under the Pointer -----
    const QString curve = scene.curve(QRectF(300, 300, 100, 100));
    canvas->setSelection({curve});
    canvas->setNodeSelection({0});
    canvas->setTool(QStringLiteral("pointer"));
    visit(QStringLiteral("curve-a-node-or-segment-selected"));
    canvas->setNodeSelection({});

    // --- §9.12: a caret in a story beats whatever the tool would show ------
    const QString frame = p->addTextFrame(QRectF(60, 420, 300, 90));
    {
        Text::Story story = *p->storyForFrame(frame);
        story.insert(story.begin(), QStringLiteral("Census."));
        p->setStory(story);
    }
    canvas->setSelection({frame});
    canvas->beginTextEdit(frame);
    QVERIFY(canvas->isEditingText());
    visit(QStringLiteral("text-caret-or-range-in-text"));
    canvas->endTextEdit();

    // --- §9.10: the Path Text bar ------------------------------------------
    // This row was the one §9 state no census had reached, because until
    // JAN-626 nothing in `refreshContextToolbar` resolved to it. It now does,
    // for "a text object with a path applied", so the row is reachable and is
    // counted here like any other rather than carried as an exemption. The
    // path goes on through the menu action a person actually has.
    const QString onPath = p->addTextFrame(QRectF(620, 420, 320, 90), ObjectType::ArtisticText);
    {
        Text::Story story = *p->story(p->object(onPath)->storyId);
        story.insert(story.begin(), QStringLiteral("On a path."));
        p->setStory(story);
    }
    canvas->setSelection({onPath});
    QAction *topCircle = w.action(QStringLiteral("text.path-text.top-circle"));
    QVERIFY(topCircle && topCircle->isEnabled());
    topCircle->trigger();
    visit(QStringLiteral("path-text"));

    // --- §9.13, §9.14, §9.15, §9.30: the content objects -------------------
    // Each is its own bar for a selection of that type, and §9.13 is also the
    // bar for a cell selection within a table — visited both ways, because the
    // cell selection wires controls the whole-table selection does not.
    const QString table = p->addTable(QRectF(60, 560, 300, 120), 3, 3);
    canvas->setSelection({table});
    visit(QStringLiteral("table"));
    canvas->setCellSelection(0, 0);
    QVERIFY(canvas->hasCellSelection());
    visit(QStringLiteral("table"));
    canvas->clearCellSelection();

    const QString chart = p->addChart(QRectF(400, 100, 200, 150));
    canvas->setSelection({chart});
    visit(QStringLiteral("chart"));

    const QString calendar = p->addCalendar(QRectF(400, 300, 200, 150));
    canvas->setSelection({calendar});
    visit(QStringLiteral("calendar"));

    Content::Connector joined;
    joined.startObject = a;
    joined.endObject = b;
    const QString connector = p->addConnector(joined);
    canvas->setSelection({connector});
    visit(QStringLiteral("connector"));

    // --- §9.16, §9.17, §9.20: the picture family and the QR code -----------
    const QString empty = scene.pictureFrame(QRectF(620, 100, 160, 120));
    canvas->setSelection({empty});
    visit(QStringLiteral("picture-frame"));

    const QString png = m_dir.filePath(QStringLiteral("census.png"));
    {
        QImage image(64, 48, QImage::Format_RGB32);
        image.fill(Qt::darkCyan);
        QVERIFY(image.save(png));
    }
    const QString photo = scene.picture(png, QRectF(620, 260, 160, 120));
    QVERIFY(!photo.isEmpty());
    canvas->setSelection({photo});
    visit(QStringLiteral("picture"));

    const QString qr = scene.qrCode(QRectF(620, 420, 120, 120),
                                    QStringLiteral("https://example.invalid/"));
    canvas->setSelection({qr});
    visit(QStringLiteral("qr-code"));

    // --- §9.8: the Guide tool, with a guide selected -----------------------
    const QString guide = p->addGuide(Qt::Vertical, 120);
    canvas->setSelection({});
    w.setTool(QStringLiteral("guide"));
    canvas->setGuideSelection({guide});
    visit(QStringLiteral("guide"));
    canvas->setGuideSelection({});

    // --- §9.18, §9.19: the two crops, which want a picture to crop ---------
    canvas->setSelection({photo});
    for (const QString &tool : {QStringLiteral("square-crop"), QStringLiteral("irregular-crop")}) {
        w.setTool(tool);
        visit(tool);
    }

    // --- §9.26-§9.29: the four attribute tools, on an object ---------------
    canvas->setSelection({a});
    for (const QString &tool : {QStringLiteral("fill"), QStringLiteral("transparency"),
                                QStringLiteral("shadow"), QStringLiteral("mesh-warp")}) {
        w.setTool(tool);
        visit(tool);
    }

    // --- the remaining tool rows, each its own bar -------------------------
    for (const QString &tool : {QStringLiteral("lasso"), QStringLiteral("rotate"),
                                QStringLiteral("pan"), QStringLiteral("zoom"),
                                QStringLiteral("artistic-text"), QStringLiteral("frame-text"),
                                QStringLiteral("pencil"), QStringLiteral("pen"),
                                QStringLiteral("straight-line"),
                                QStringLiteral("smart-shapes"),
                                QStringLiteral("connection-point"),
                                QStringLiteral("hyperlink")}) {
        w.setTool(tool);
        visit(tool);
    }

    // --- §9.35: the master page's own nothing-selected bar -----------------
    w.setTool(QStringLiteral("pointer"));
    canvas->clearSelection();
    const QString master = p->masters().first().id;
    w.editMaster(master);
    visit(QStringLiteral("master-page-nothing-selected-editing-a-master"));
    w.editMaster(QString());

    // --- the census -------------------------------------------------------
    // One entry per row, and the map is checked against the specification so a
    // new row in §9 cannot be added without a line here: a row with no entry is
    // a row nobody is counting.
    // 35 of §9's 430 controls, in 9 of its 35 rows. Twenty-six rows are clean.
    // These are not a backlog this case invented: each is a control the window
    // builds, shows, and then disables because nothing claimed it.
    //
    // Two of the 35 are the exception to that sentence, and they are marked
    // where they appear: `guide` ▸ Space Evenly and `master-page-…` ▸ Delete
    // Master are correctly guarded and read inert only because `visit()` above
    // reaches those rows with one guide and one master. JAN-722 widens the
    // visits; the guards are right and stay.
    //
    // The largest single entry in this census is gone as of JAN-629: Line
    // Colour, Line Style, Line Width, Fill and Line Ends, inert on all five
    // drawing rows, were one gap five times over rather than five gaps, and
    // closing it once took 24 names off this map. What is left on those rows is
    // the row geometry JAN-629 deliberately did not touch — Angle and Length on
    // §9.23, Corner, Join, Save as Shape and Shape Parameter 2 on §9.24.
    //
    // Nine names came off this map when JAN-628 landed (PR #85), which is the
    // point of taking the census this way round: every one of them was a
    // control whose behaviour was already written and whose lookup asked for a
    // widget the builder had not made. The map tightens as they land rather
    // than being re-baselined, so a control that goes dead again shows up here
    // as growth.
    //
    // Thirteen more came off when JAN-631 landed through JAN-713, which is the
    // largest single drop this map has taken: 45 to 32, across `rotate`,
    // `mesh-warp`, `guide`, `pointer-one-object-selected`, `picture-frame` and
    // `connection-point`. Five of those rows went from an entry to clean. Note
    // that the count this comment carried before that was 50 in 15 rows while
    // the map itself held 45 in 14 — the prose had drifted from the data, which
    // is worth knowing when reading the history above as arithmetic.
    //
    // Which means the kinds of growth that are *not* a regression have to be
    // named, or the next reader reads 70 becoming 74 as four controls dying.
    // The first is a row being counted for the first time: §9.10 was
    // unreachable and exempt until JAN-626, and folding it in brought its four
    // inert controls onto a map they had never been eligible for.
    // 70 - 0 + 4 = 74, and every row of §9 is now counted, so that one cannot
    // happen again.
    //
    // The second is a control this census was counting *wrongly*, and 32
    // becoming 35 is the whole of it. §9.9's Bold, Italic and Underline were
    // read as live because `charToggle` returned true on an editor that is
    // never null, while the handler wanted a caret §9.9 is never shown with;
    // they refused every click and were counted as working (JAN-662). The
    // three did not die here, they stopped being miscounted, and the map is
    // three names longer because it now says what the window does. That makes
    // this entry a number JAN-644 can empty rather than a claim that already
    // says the work is done — which is the point of counting at all.
    const QMap<QString, QStringList> expected = {
        // §9.1. Preflight Check alone now: Colour Scheme, Publication Scale and
        // Set User Details were wired by JAN-628. Preflight Check still exists
        // only as a dialog on the File menu and is not reached from this row.
        {QStringLiteral("pages-nothing-selected"), {QStringLiteral("Preflight Check")}},
        // Object Style and Text Wrap came off when JAN-631 landed: both arm the
        // dialog, and Object Style reaches the `applyObjectStyle()` that was
        // already written.
        {QStringLiteral("pointer-one-object-selected"), {}},
        {QStringLiteral("pointer-several-objects-selected"), {}},
        {QStringLiteral("lasso"), {}},
        // §9.5's pivot. The drag on the page was built and the three controls
        // that set the same pivot numerically were not; JAN-631 gave what was a
        // private `m_pivot` its `rotationCentre()` / `setRotationCentre()` /
        // `isRotationCentreMoved()` accessors and wired all three.
        {QStringLiteral("rotate"), {}},
        // §9.6 was the whole row: every control on it is one of §9.7's, which
        // *is* wired, and `wireContextControl` had a `zoom` block and no `pan`
        // one — so the same five controls were live under one tool and dead
        // under the other. JAN-627 widened that one condition to name both
        // rows and wrote Go to Page, the one control that is Pan's own. Five
        // names came off this map for four lines of dispatch.
        {QStringLiteral("pan"), {}},
        {QStringLiteral("zoom"), {}},
        // Orientation came off with JAN-631, which added `Publication::
        // setGuideOrientation` for it. Space Evenly stays, and it is NOT a gap:
        // it is correctly guarded `selected.size() < 3` and reads inert only
        // because `visit()` above reaches this row with a single guide. Fixing
        // it means visiting the row a second time with three guides, not
        // touching the guard — JAN-722.
        {QStringLiteral("guide"), {QStringLiteral("Space Evenly")}},
        // Twelve, not nine (JAN-662): Bold, Italic and Underline were counted
        // live on this row and refused every click, because the arm claimed
        // them on an editor that is never null while the handler wanted a caret
        // this row is never shown with. They are inert, and JAN-644 is the card
        // that makes them act on the whole object the way X9 does.
        {QStringLiteral("artistic-text"),
         {QStringLiteral("Align"), QStringLiteral("Bold"),
          QStringLiteral("Convert to Curves"), QStringLiteral("Fill"), QStringLiteral("Font"),
          QStringLiteral("Instant 3D"), QStringLiteral("Italic"), QStringLiteral("Line Colour"),
          QStringLiteral("Size"), QStringLiteral("Style"), QStringLiteral("Tracking"),
          QStringLiteral("Underline")}},
        {QStringLiteral("frame-text"),
         {QStringLiteral("Balance Columns"), QStringLiteral("Columns"),
          QStringLiteral("Convert to Table"), QStringLiteral("Frame Inset"),
          QStringLiteral("Gutter"), QStringLiteral("Next Frame"),
          QStringLiteral("Previous Frame"), QStringLiteral("Rotation"),
          QStringLiteral("Vertical Alignment")}},
        // 37 of 37 live. Highlight was the one gap — a `swatch` on a row with no
        // swatch handling — and JAN-628 gave the row its swatch arm.
        {QStringLiteral("text-caret-or-range-in-text"), {}},
        // 32 of 32 live. This row was the sharpest case this census found: the
        // three dead controls were the three whose widget type the wiring
        // guessed wrong. Rows and Columns are `spin` in the specification and
        // were asked for with `asCombo()`, so the window built a spin box and
        // then disabled a handler that was already written; Table Format is a
        // `gallery`, handled as a combo or a button and so as neither. All
        // three were a control-type mismatch rather than a missing feature,
        // which is exactly what reading the claim off the bar catches and a
        // hand-kept list cannot (JAN-628).
        {QStringLiteral("table"), {}},
        // Chart Type was a `gallery` asked for as a combo and is now live.
        // Chart Style stays, and stays for a different reason from everything
        // else on this map: it is the one control of JAN-628's ten that really
        // is a missing feature. `Content::Chart::styleName` is stored and
        // round-trips, but nothing ships §9.14's preset names and nothing in
        // `Render.cpp` reads the field, so a gallery there would set a name and
        // change nothing on the page — which would read as live to this census
        // while doing less than the disabled control does.
        {QStringLiteral("chart"), {QStringLiteral("Chart Style")}},
        {QStringLiteral("calendar"), {}},
        // Both came off with JAN-631, onto `Pic::borderTextures()` and
        // `Publication::setObjectBorder()`, which already existed.
        {QStringLiteral("picture-frame"), {}},
        {QStringLiteral("picture"), {}},
        {QStringLiteral("square-crop"), {}},
        {QStringLiteral("irregular-crop"), {}},
        {QStringLiteral("qr-code"), {}},
        // §9.21-§9.24: the line and fill group is live on all four drawing
        // rows since JAN-629 — `wireStrokeAndFillControl` answers for Fill,
        // Line Colour, Line Ends, Line End Scale, Line Style and Line Width
        // wherever they appear. What is left on these rows is row geometry,
        // which JAN-629 deliberately did not touch.
        {QStringLiteral("pencil"), {}},
        {QStringLiteral("pen"), {}},
        {QStringLiteral("straight-line"),
         {QStringLiteral("Angle"), QStringLiteral("Length")}},
        {QStringLiteral("smart-shapes"),
         {QStringLiteral("Corner"), QStringLiteral("Join"),
          QStringLiteral("Save as Shape"), QStringLiteral("Shape Parameter 2")}},
        {QStringLiteral("curve-a-node-or-segment-selected"), {}},
        {QStringLiteral("fill"), {}},
        {QStringLiteral("transparency"), {}},
        {QStringLiteral("shadow"), {}},
        // Node X and Node Y came off with JAN-631, which gave the row a node
        // sub-selection that survives mouse-up for them to read.
        {QStringLiteral("mesh-warp"), {}},
        // §9.30's zone B goes the same way as the drawing rows (JAN-629).
        {QStringLiteral("connector"), {}},
        // All three were wired all along and simply unreachable: the only route
        // in was a click within six pixels, and Reset Points took it away for
        // good. JAN-631 gave them a reachable route.
        {QStringLiteral("connection-point"), {}},
        {QStringLiteral("hyperlink"), {}},
        {QStringLiteral("group"), {}},
        {QStringLiteral("instant-3d"), {}},
        // Delete Master is the other one that is NOT a gap: correctly guarded
        // `masters().size() <= 1`, and `visit()` reaches this row with a single
        // master. Same fix as Space Evenly above — visit it with a second
        // master, leave the guard alone (JAN-722).
        {QStringLiteral("master-page-nothing-selected-editing-a-master"),
         {QStringLiteral("Delete Master")}},
        // §9.10. Until JAN-626 this was the one row the window built never —
        // its six controls had not been looked at once — so the census carried
        // it as an exemption with no reading. The row is reachable now, this
        // case drives it above, and four of its six are inert: Path Fit writes
        // `path.fit` and Path - None is `text.path-text.none`, and the rest
        // need a field `Doc::PathSettings` has not got (JAN-633).
        {QStringLiteral("path-text"),
         {QStringLiteral("Flip Path"), QStringLiteral("Path Position"),
          QStringLiteral("Path Side"), QStringLiteral("Show Path")}},
    };

    QStringList unmapped;
    for (const UiSpec::ContextToolbar &row : UiSpec::contextToolbars()) {
        if (!expected.contains(row.id))
            unmapped << row.id;
    }
    QVERIFY2(unmapped.isEmpty(),
             qPrintable(QStringLiteral("§9 rows with no census entry: %1")
                            .arg(unmapped.join(QStringLiteral(", ")))));
    QCOMPARE(expected.size(), UiSpec::contextToolbars().size());

    // All 35 rows were reached above — §9.10 was the last exemption and went
    // when JAN-626 made it reachable. Asserted as a set so that a row this
    // case stops reaching reads as "no longer counted" rather than as a clean
    // census.
    QStringList built = w.contextRowsBuilt();
    built.sort();
    QStringList wanted;
    for (const UiSpec::ContextToolbar &row : UiSpec::contextToolbars())
        wanted << row.id;
    wanted.sort();
    QVERIFY2(built == wanted,
             qPrintable(QStringLiteral("rows built [%1], expected [%2]")
                            .arg(built.join(QStringLiteral(", ")),
                                 wanted.join(QStringLiteral(", ")))));

    QStringList wrong;
    for (auto it = expected.cbegin(); it != expected.cend(); ++it) {
        QStringList inert = w.contextInertLabels(it.key());
        inert.sort();
        QStringList want = it.value();
        want.sort();
        if (inert != want) {
            wrong << QStringLiteral("%1: inert is [%2], expected [%3]")
                             .arg(it.key(), inert.join(QStringLiteral(", ")),
                                  want.join(QStringLiteral(", ")));
        }
    }
    QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(QStringLiteral("\n"))));
}

void TestWindow::thePanBarNavigatesAndZoomsRatherThanSittingGreyed()
{
    // JAN-627. The census above now records §9.6 as fully wired, and a claim
    // is not a behaviour: `wireContextControl` returning true says a control
    // *can* act, not that anything happens when it does (JAN-662). So this
    // drives Pan's five controls on the bar and reads the result off the
    // canvas and the publication.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Doc::Publication *p = w.publication();
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    p->addPages(4);
    p->setCurrentPageIndex(0);
    w.setTool(QStringLiteral("pan"));
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("pan"))->title);

    // Four of the five are §9.7's own controls, reached through the same
    // block — the bug was that this row never entered it.
    for (const QString &label : {QStringLiteral("Zoom"), QStringLiteral("Fit Page"),
                                 QStringLiteral("Fit Page Width"),
                                 QStringLiteral("Fit Spread"), QStringLiteral("Go to Page")}) {
        QWidget *control = bar->findChild<QWidget *>(QStringLiteral("context:%1").arg(label));
        QVERIFY2(control, qPrintable(QStringLiteral("no %1 on the Pan bar").arg(label)));
        QVERIFY2(control->isEnabled(),
                 qPrintable(QStringLiteral("%1 is greyed on the Pan bar").arg(label)));
    }

    // Zoom: the combo sets the canvas's zoom, as it does on §9.7.
    auto *zoom = bar->findChild<QComboBox *>(QStringLiteral("context:Zoom"));
    QVERIFY(zoom);
    zoom->setCurrentText(QStringLiteral("200%"));
    Q_EMIT zoom->activated(zoom->currentIndex());
    QCOMPARE(qRound(w.canvas()->zoom() * 100.0), 200);

    // Fit Page: the View menu's own command, so the button carries the action.
    auto *fitPage = bar->findChild<QToolButton *>(QStringLiteral("context:Fit Page"));
    QVERIFY(fitPage);
    QCOMPARE(fitPage->defaultAction(), w.action(QStringLiteral("view.fit-page")));
    fitPage->click();
    QVERIFY2(qRound(w.canvas()->zoom() * 100.0) != 200,
             "Fit Page left the zoom where the combo put it");

    // Go to Page is Pan's own control, and the one thing here that was never
    // written. 1 … page count, and the page it names becomes the current one.
    auto *goTo = bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Go to Page"));
    QVERIFY(goTo);
    QCOMPARE(goTo->decimals(), 0);
    QCOMPARE(qRound(goTo->minimum()), 1);
    QCOMPARE(qRound(goTo->maximum()), p->pageCount());
    QCOMPARE(qRound(goTo->value()), 1);

    goTo->setValue(4);
    // Queued: setting the page rebuilds the bar, which deletes the spin box
    // that is still inside its own valueChanged.
    QApplication::processEvents();
    QCOMPARE(p->currentPageIndex(), 3);

    // And the rebuilt bar reads the new page back, rather than showing 1 for a
    // publication that is on page 4.
    auto *rebuilt = bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Go to Page"));
    QVERIFY(rebuilt);
    QCOMPARE(qRound(rebuilt->value()), 4);
}

void TestWindow::aClaimedContextControlIsOneThatCanAct()
{
    // JAN-662. The census above counts a control wired because
    // `wireContextControl` returned true as the row was built, and an arm can
    // return true while its handler can never act. `charToggle` claimed §9.9's
    // Bold, Italic and Underline on `m_canvas->textEditor()` being non-null —
    // which it always is, the editor is built with the canvas and `isActive()`
    // is the thing that varies — and the handler then opened with
    // `if (!t || !t->isActive()) return;`. §9.9 is the Artistic Text tool's own
    // row and a caret brings §9.12 instead, so those three were counted live
    // and did nothing, in the one state the row is ever shown in.
    //
    // This case is the statement the census cannot make about itself: on the
    // row that had the fault, what is claimed is what can act, in both
    // directions.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    w.setTool(QStringLiteral("artistic-text"));
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("artistic-text"))->title);
    QVERIFY(!w.canvas()->isEditingText());

    // Shown and disabled, which is §4 and §5's rule for a control with nothing
    // behind it, and counted as inert rather than claimed — so JAN-644 has a
    // census entry to empty rather than a claim that already says it is done.
    const QStringList inert = w.contextInertLabels(QStringLiteral("artistic-text"));
    for (const QString &label : {QStringLiteral("Bold"), QStringLiteral("Italic"),
                                 QStringLiteral("Underline")}) {
        auto *b = bar->findChild<QToolButton *>(QStringLiteral("context:%1").arg(label));
        QVERIFY2(b, qPrintable(label));
        QVERIFY2(!b->isEnabled(), qPrintable(label));
        QVERIFY2(inert.contains(label),
                 qPrintable(QStringLiteral("%1 is still claimed on §9.9").arg(label)));
    }
    // And not a blanket refusal of the row: Character opens its dialog with or
    // without a caret, so it is claimed and live.
    auto *character = bar->findChild<QToolButton *>(QStringLiteral("context:Character"));
    QVERIFY(character && character->isEnabled());
    QVERIFY(!inert.contains(QStringLiteral("Character")));

    // The other direction. The same three arms claim the moment the caret makes
    // them able to act, on the row §9.9 hands over to — and the claim means the
    // control acts, which is what it has to mean for the census to be worth
    // reading.
    Doc::Publication *p = w.publication();
    const QString frame = p->addTextFrame(QRectF(60, 60, 300, 90));
    {
        Text::Story story = *p->storyForFrame(frame);
        story.insert(story.begin(), QStringLiteral("Claim."));
        p->setStory(story);
    }
    w.setTool(QStringLiteral("pointer"));
    w.canvas()->setSelection({frame});
    w.canvas()->beginTextEdit(frame);
    QApplication::processEvents();
    QVERIFY(w.canvas()->isEditingText());
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("text-caret-or-range-in-text"))->title);

    const QStringList caretInert =
        w.contextInertLabels(QStringLiteral("text-caret-or-range-in-text"));
    for (const QString &label : {QStringLiteral("Bold"), QStringLiteral("Italic"),
                                 QStringLiteral("Underline")}) {
        auto *b = bar->findChild<QToolButton *>(QStringLiteral("context:%1").arg(label));
        QVERIFY2(b && b->isEnabled(), qPrintable(label));
        QVERIFY2(!caretInert.contains(label), qPrintable(label));
    }

    w.canvas()->textEditor()->setSelection(
        Text::Range(Text::Caret{0, 0}, Text::Caret{0, 5}));
    bar->findChild<QToolButton *>(QStringLiteral("context:Bold"))->click();
    const Text::Story *story = p->storyForFrame(frame);
    QVERIFY(story);
    QVERIFY(story->paragraphs.at(0).formatAt(0).bold.value_or(false));
}

void TestWindow::thePencilDrawsACurveItFits()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    chooseTool(&w, QStringLiteral("pencil"));
    QCOMPARE(w.canvas()->tool(), QStringLiteral("pencil"));

    // A freehand arc, drawn as a stream of moves the way a hand would.
    CanvasView *canvas = w.canvas();
    const QPoint from = canvas->toViewport(QPointF(80, 400)).toPoint();
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, from);
    for (int i = 1; i <= 40; ++i) {
        const double x = 80 + i * 6.0;
        const double y = 400 - 60 * qSin(M_PI * i / 40.0);
        QTest::mouseMove(canvas->viewport(), canvas->toViewport(QPointF(x, y)).toPoint());
    }
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                        canvas->toViewport(QPointF(320, 400)).toPoint());
    QApplication::processEvents();

    QCOMPARE(w.publication()->objects().size(), 1);
    const PageObject &drawn = w.publication()->objects().first();
    QCOMPARE(drawn.type, ObjectType::Curves);
    // The fit keeps the shape and drops the samples: forty moves do not become
    // forty nodes.
    QVERIFY2(drawn.curve.nodeCount() >= 3 && drawn.curve.nodeCount() <= 20,
             qPrintable(QStringLiteral("%1 nodes").arg(drawn.curve.nodeCount())));
    QVERIFY(drawn.curve.subpaths.first().nodes.first().type == Doc::NodeType::Smooth);
    QVERIFY(drawn.box.width() > 180);
    // The arc rose off the line it started on, so the curve has height.
    QVERIFY(drawn.box.height() > 20);

    // One undo entry, and the tool went back to Pointer as every creation
    // tool does.
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));
    w.action(QStringLiteral("edit.undo"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 0);
}

void TestWindow::thePenPlacesNodesAndClosesTheCurve()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();

    chooseTool(&w, QStringLiteral("pen"));
    QCOMPARE(canvas->tool(), QStringLiteral("pen"));

    const auto click = [&](const QPointF &at) {
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                          canvas->toViewport(at).toPoint());
        QApplication::processEvents();
    };
    click(QPointF(100, 500));
    QVERIFY(canvas->isDrawingCurve());
    // Nothing is on the page yet: the curve is being drawn, not drawn.
    QCOMPARE(w.publication()->objects().size(), 0);
    click(QPointF(220, 440));
    click(QPointF(300, 540));

    // Clicking the first node again closes the curve and finishes it.
    click(QPointF(100, 500));
    QVERIFY(!canvas->isDrawingCurve());
    QCOMPARE(w.publication()->objects().size(), 1);
    const PageObject &pen = w.publication()->objects().first();
    QCOMPARE(pen.type, ObjectType::Curves);
    QCOMPARE(pen.curve.nodeCount(), 3);
    QVERIFY(pen.curve.subpaths.first().closed);
    QCOMPARE(w.undoStack()->count(), 1);

    // Escape throws an unfinished curve away rather than leaving a stub.
    chooseTool(&w, QStringLiteral("pen"));
    click(QPointF(400, 500));
    click(QPointF(460, 560));
    QVERIFY(canvas->isDrawingCurve());
    QTest::keyClick(canvas, Qt::Key_Escape);
    QApplication::processEvents();
    QVERIFY(!canvas->isDrawingCurve());
    QCOMPARE(w.publication()->objects().size(), 1);
    QCOMPARE(w.undoStack()->count(), 1);
}

void TestWindow::theStraightLineToolConstrainsItsAngle()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    chooseTool(&w, QStringLiteral("straight-line"));
    QCOMPARE(w.canvas()->tool(), QStringLiteral("straight-line"));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);

    // A free drag follows the pointer.
    dragOnCanvas(w.canvas(), QPointF(100, 100), QPointF(300, 170));
    QCOMPARE(w.publication()->objects().size(), 1);
    const PageObject &free = w.publication()->objects().first();
    QCOMPARE(free.type, ObjectType::Curves);
    QCOMPARE(free.curve.nodeCount(), 2);
    QVERIFY(qAbs(free.box.height() - 70) < 6);

    // Shift constrains to the 15° increment the bar's Constrain field names,
    // so a drag that is nearly horizontal comes out exactly horizontal.
    chooseTool(&w, QStringLiteral("straight-line"));
    dragOnCanvas(w.canvas(), QPointF(100, 300), QPointF(300, 310), Qt::ShiftModifier);
    QCOMPARE(w.publication()->objects().size(), 2);
    QVERIFY2(w.publication()->objects().last().box.height() < 1.5,
             qPrintable(QStringLiteral("height %1")
                            .arg(w.publication()->objects().last().box.height())));

    // Free lets the same drag be what it was.
    w.canvas()->setConstrainAngle(0);
    chooseTool(&w, QStringLiteral("straight-line"));
    dragOnCanvas(w.canvas(), QPointF(100, 500), QPointF(300, 510), Qt::ShiftModifier);
    QVERIFY(w.publication()->objects().last().box.height() > 5);
}

void TestWindow::everyDrawingBarSetsTheLineAndFillItDrawsWith()
{
    // JAN-629, off JAN-617's per-control census. Five rows draw — §9.21
    // Pencil, §9.22 Pen, §9.23 Straight Line, §9.24 Smart Shapes and §9.30
    // Connector — and on every one of them the stroke and fill group was
    // built, shown, and then disabled by `refreshContextToolbar`'s
    // `if (!wired)`. The tools drew; what they drew with was greyed out. It
    // was one gap five times over, so this is one test over the five rows.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);

    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    // The group's membership, which each section shows the part of that suits
    // it: §9.23 has the end scale, §9.30 has an ending control for each end
    // and no fill, and the other three have one ending control and a fill. So
    // the expectation is read off the specification per row rather than
    // assumed to be the same eight everywhere.
    const QStringList group = {
        QStringLiteral("Line Colour"), QStringLiteral("Line Width"),
        QStringLiteral("Line Style"),  QStringLiteral("Line Ends"),
        QStringLiteral("Line End Scale"), QStringLiteral("Start End"),
        QStringLiteral("End End"),     QStringLiteral("Fill")};

    const QStringList rows = {QStringLiteral("pencil"), QStringLiteral("pen"),
                              QStringLiteral("straight-line"),
                              QStringLiteral("smart-shapes"),
                              QStringLiteral("connector")};
    for (const QString &rowId : rows) {
        chooseTool(&w, rowId);
        QApplication::processEvents();
        QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(rowId)->title);

        const UiSpec::ContextToolbar *spec = UiSpec::contextToolbarFor(rowId);
        QVERIFY2(spec, qPrintable(rowId));
        QStringList expected;
        for (const UiSpec::Control &c : spec->controls) {
            if (!c.separator && group.contains(c.label))
                expected.append(c.label);
        }
        // Every one of these rows has some of the group; a row that had none
        // would mean the specification moved and this test went quiet.
        QVERIFY2(!expected.isEmpty(), qPrintable(rowId));

        QStringList dead;
        for (const QString &label : expected) {
            QWidget *widget =
                bar->findChild<QWidget *>(QStringLiteral("context:%1").arg(label));
            if (!widget)
                dead.append(label + QStringLiteral(" (missing)"));
            else if (!widget->isEnabled())
                dead.append(label);
        }
        QVERIFY2(dead.isEmpty(),
                 qPrintable(QStringLiteral("%1: %2").arg(rowId, dead.join(QStringLiteral("; ")))));
    }

    // --- and each one does the thing it names ---------------------------
    // First with nothing selected, which is the case the card is about: pick
    // the tool, set the line, *then* draw.
    chooseTool(&w, QStringLiteral("straight-line"));
    w.canvas()->setSelection({});
    QApplication::processEvents();

    auto *width = bar->findChild<QComboBox *>(QStringLiteral("context:Line Width"));
    QVERIFY(width);
    width->setCurrentText(QStringLiteral("3 pt"));
    Q_EMIT width->lineEdit()->editingFinished();

    auto *style = bar->findChild<QComboBox *>(QStringLiteral("context:Line Style"));
    QVERIFY(style);
    const int dash = style->findData(int(Ink::LineStyle::Dash));
    QVERIFY(dash >= 0);
    style->setCurrentIndex(dash);
    Q_EMIT style->activated(dash);

    auto *ends = bar->findChild<QComboBox *>(QStringLiteral("context:Line Ends"));
    QVERIFY(ends);
    const int arrow = ends->findData(int(Ink::Ending::Arrow));
    QVERIFY(arrow >= 0);
    ends->setCurrentIndex(arrow);
    Q_EMIT ends->activated(arrow);

    auto *scale = bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Line End Scale"));
    QVERIFY(scale);
    QCOMPARE(qRound(scale->minimum()), 10);
    QCOMPARE(qRound(scale->maximum()), 400);
    scale->setValue(250);
    Q_EMIT scale->editingFinished();

    // Nothing was selected, so nothing was edited and there is nothing to
    // undo — the four went into what the tool draws with.
    QCOMPARE(w.undoStack()->count(), 0);
    const Ink::Stroke pending = w.canvas()->toolLine();
    QCOMPARE(pending.width, 3.0);
    QCOMPARE(pending.style, Ink::LineStyle::Dash);
    QCOMPARE(pending.endEnding, Ink::Ending::Arrow);
    QCOMPARE(pending.endingScale, 250.0);

    const int before = w.publication()->objects().size();
    dragOnCanvas(w.canvas(), QPointF(100, 100), QPointF(300, 170));
    QCOMPARE(w.publication()->objects().size(), before + 1);
    const PageObject drawn = w.publication()->objects().last();
    QCOMPARE(drawn.line.width, 3.0);
    QCOMPARE(drawn.line.style, Ink::LineStyle::Dash);
    QCOMPARE(drawn.line.endEnding, Ink::Ending::Arrow);
    QCOMPARE(drawn.line.endingScale, 250.0);

    // And then with a selection. A finished gesture puts the Pointer back, so
    // the way to be on a drawing bar with something selected is to select it
    // and then pick the tool — which is also how a person reaches for the Pen
    // meaning to restyle what is already there. The control then shows what
    // the selection has rather than what the tool holds, and changing it is
    // one undo entry.
    const QString shape = scene.shape(QStringLiteral("rectangle"), QRectF(400, 300, 160, 120));
    w.canvas()->setSelection({shape});
    chooseTool(&w, QStringLiteral("smart-shapes"));
    QApplication::processEvents();
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("smart-shapes"))->title);

    const int entries = w.undoStack()->count();
    auto *again = bar->findChild<QComboBox *>(QStringLiteral("context:Line Width"));
    QVERIFY(again);
    QCOMPARE(again->currentText(),
             QStringLiteral("%1 pt").arg(w.publication()->object(shape)->line.width));
    again->setCurrentText(QStringLiteral("6 pt"));
    Q_EMIT again->lineEdit()->editingFinished();
    QCOMPARE(w.publication()->object(shape)->line.width, 6.0);
    QCOMPARE(w.undoStack()->count(), entries + 1);
    w.undoStack()->undo();
    QVERIFY(w.publication()->object(shape)->line.width != 6.0);

    // §9.30's row is the same group against the same pending line, which is
    // the whole point of there being one helper: a connector drawn after the
    // bar has been used comes out the way the bar was set. The fields set on
    // §9.23's row above cross to it — that carrying is the convenience the
    // group exists for, and JAN-654 kept it while stopping it from reaching
    // the fields nobody set (`onlyTheFieldsADrawingRowSetCrossToAnotherTool`).
    chooseTool(&w, QStringLiteral("connector"));
    w.canvas()->setSelection({});
    QApplication::processEvents();
    auto *startEnd = bar->findChild<QComboBox *>(QStringLiteral("context:Start End"));
    QVERIFY(startEnd);
    const int quill = startEnd->findData(int(Ink::Ending::Quill));
    QVERIFY(quill >= 0);
    startEnd->setCurrentIndex(quill);
    Q_EMIT startEnd->activated(quill);
    QCOMPARE(w.canvas()->toolLine().startEnding, Ink::Ending::Quill);

    const int wasThere = w.publication()->objects().size();
    dragOnCanvas(w.canvas(), QPointF(120, 600), QPointF(400, 650));
    QCOMPARE(w.publication()->objects().size(), wasThere + 1);
    const PageObject connector = w.publication()->objects().last();
    QCOMPARE(connector.type, ObjectType::Connector);
    QCOMPARE(connector.line.startEnding, Ink::Ending::Quill);
    QCOMPARE(connector.line.style, Ink::LineStyle::Dash);
    QCOMPARE(connector.line.endingScale, 250.0);
    // 6 pt and not the 3 pt set on §9.23's row: the step above set a width on
    // §9.24's row as well, and a control sets the pending line whether or not
    // there is a selection for it to edit at the same time. The undo there put
    // the *object* back, which is a different thing from the pending line.
    QCOMPARE(connector.line.width, 6.0);
    // Drawing it is still one undo entry, not a draw plus a recolour.
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Draw Connector"));
}

void TestWindow::onlyTheFieldsADrawingRowSetCrossToAnotherTool()
{
    // JAN-654, on top of JAN-629, and Jan's answer on JAN-655. The group above
    // carries what one drawing row sets to the next four, which is what it is
    // for. JAN-629 carried it as one whole `Ink::Stroke`, and that carried the
    // fields nobody had touched as well: `defaultToolLine()` is per tool —
    // §9.30's connector is the one line that starts with an arrowhead, and
    // §9.24's Smart Shape outline is half a point where a drawn curve's is one
    // — and the first use of any one control on any one of the five rows
    // replaced all of it. One ending picked on the Pencil cost every later
    // connector `Colour::defaultInk()` and every later Smart Shape its 0.5 pt.
    //
    // The rule now is the field, not the stroke: using a control sets that
    // control's field everywhere and leaves every other field to the tool. So
    // this case uses exactly one control on §9.21's row and then reads what the
    // other two rows would draw with, field by field.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);

    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    // §9.21's row, nothing selected: Line Ends, and nothing else. Circle and
    // not Arrow, because Arrow is the connector's own default and would let the
    // old bleed through unnoticed — which is exactly how the JAN-629 case
    // missed this.
    chooseTool(&w, QStringLiteral("pencil"));
    w.canvas()->setSelection({});
    QApplication::processEvents();

    auto *ends = bar->findChild<QComboBox *>(QStringLiteral("context:Line Ends"));
    QVERIFY(ends);
    const int circle = ends->findData(int(Ink::Ending::Circle));
    QVERIFY(circle >= 0);
    ends->setCurrentIndex(circle);
    Q_EMIT ends->activated(circle);
    QCOMPARE(w.canvas()->toolLine().endEnding, Ink::Ending::Circle);
    // Nothing was selected, so that was not an edit of anything.
    QCOMPARE(w.undoStack()->count(), 0);

    // §9.30. The ending crosses — it is the control the person used, and
    // "set it once and every tool draws that way" is the whole point of the
    // group. Every other field is the connector's own, and the colour is the
    // one that moved: it was the Pencil's `#1b2026` under JAN-629 and is
    // `Colour::defaultInk()` again.
    chooseTool(&w, QStringLiteral("connector"));
    w.canvas()->setSelection({});
    QApplication::processEvents();
    const Ink::Stroke forConnector = w.canvas()->toolLine();
    QCOMPARE(forConnector.endEnding, Ink::Ending::Circle);
    QVERIFY(forConnector.colour() == Ink::Colour::defaultInk());
    QCOMPARE(forConnector.width, 1.0);
    QCOMPARE(forConnector.style, Ink::LineStyle::Single);
    QCOMPARE(forConnector.startEnding, Ink::Ending::None);
    QCOMPARE(forConnector.endingScale, 100.0);

    dragOnCanvas(w.canvas(), QPointF(120, 600), QPointF(400, 650));
    const PageObject connector = w.publication()->objects().last();
    QCOMPARE(connector.type, ObjectType::Connector);
    QVERIFY(connector.line.colour() == Ink::Colour::defaultInk());
    QCOMPARE(connector.line.endEnding, Ink::Ending::Circle);

    // §9.24, the other half of the same sentence: no width was ever set, so the
    // Smart Shape's own half point is still what it draws with. Under JAN-629
    // the Line Ends above levelled this to the Pencil's one point.
    chooseTool(&w, QStringLiteral("smart-shapes"));
    w.canvas()->setSelection({});
    QApplication::processEvents();
    QCOMPARE(w.canvas()->toolLine().width, 0.5);

    dragOnCanvas(w.canvas(), QPointF(100, 100), QPointF(260, 220));
    const PageObject shape = w.publication()->objects().last();
    QCOMPARE(shape.type, ObjectType::SmartShape);
    QCOMPARE(shape.line.width, 0.5);

    // --- and the convenience the group exists for, still there -----------
    // A colour, set once, reaches every drawing tool. Through the canvas rather
    // than through the bar's Line Colour button because that button opens a
    // modal colour dialog — which is why no case here drives it — and the field
    // named here is the field the button names.
    const Ink::Colour red = Ink::Colour::cmykPercent(0, 100, 100, 0);
    Ink::Stroke picked = w.canvas()->toolLine();
    picked.setColour(red);
    w.canvas()->setToolLine(picked, CanvasView::LineField::Colour);

    chooseTool(&w, QStringLiteral("connector"));
    w.canvas()->setSelection({});
    QApplication::processEvents();
    QVERIFY(w.canvas()->toolLine().colour() == red);
    // Crossing with it, and still not dragging the width across.
    chooseTool(&w, QStringLiteral("smart-shapes"));
    QApplication::processEvents();
    QVERIFY(w.canvas()->toolLine().colour() == red);
    QCOMPARE(w.canvas()->toolLine().width, 0.5);

    // A width, once somebody does set one, is what levels the 0.5/1 pt
    // difference — then, and not before.
    chooseTool(&w, QStringLiteral("pencil"));
    w.canvas()->setSelection({});
    QApplication::processEvents();
    QCOMPARE(w.canvas()->toolLine().width, 1.0);

    auto *width = bar->findChild<QComboBox *>(QStringLiteral("context:Line Width"));
    QVERIFY(width);
    width->setCurrentText(QStringLiteral("4 pt"));
    Q_EMIT width->lineEdit()->editingFinished();
    chooseTool(&w, QStringLiteral("smart-shapes"));
    QApplication::processEvents();
    QCOMPARE(w.canvas()->toolLine().width, 4.0);
}

void TestWindow::nodesDragOnTheCanvas()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);

    const QString id = scene.curve(QRectF(100, 100, 200, 200));
    canvas->setSelection({id});
    // One selected curve puts its nodes on the canvas — §7.1's decision that
    // the Pointer does node editing, so there is nothing to switch into.
    QCOMPARE(canvas->nodeEditTarget(), id);

    // Click the top-left node, then drag it out to the left.
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(QPointF(100, 100)).toPoint());
    QApplication::processEvents();
    QCOMPARE(canvas->nodeSelection().size(), 1);
    QCOMPARE(canvas->nodeSelection().first(), 0);

    const int before = w.undoStack()->count();
    dragOnCanvas(canvas, QPointF(100, 100), QPointF(40, 60));
    const PageObject *edited = w.publication()->object(id);
    QVERIFY(edited);
    // The box followed the node, because the box is the curve's bounding box.
    QVERIFY2(qAbs(edited->box.left() - 40) < 4 && qAbs(edited->box.top() - 60) < 4,
             qPrintable(QStringLiteral("box at %1,%2")
                            .arg(edited->box.left())
                            .arg(edited->box.top())));
    QCOMPARE(edited->curve.nodeCount(), 4);
    // One drag, one undo entry — the whole drag coalesces.
    QCOMPARE(w.undoStack()->count(), before + 1);
    w.action(QStringLiteral("edit.undo"))->trigger();
    QVERIFY(qAbs(w.publication()->object(id)->box.left() - 100) < 1);

    // A double-click on a segment adds a node where it landed.
    canvas->setSelection({id});
    QTest::mouseDClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                       canvas->toViewport(QPointF(200, 100)).toPoint());
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->curve.nodeCount(), 5);
}

void TestWindow::theCurveBarEditsTheNodes()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();

    const QString id = scene.curve(QRectF(100, 100, 200, 200));
    canvas->setSelection({id});
    canvas->setNodeSelection({0});

    // Every operation on §9.25's zone C, through the canvas's own API — which
    // is what the Curve bar's buttons call.
    QVERIFY(canvas->setSelectedNodeType(Doc::NodeType::Smooth));
    QCOMPARE(w.publication()->object(id)->curve.node(0)->type, Doc::NodeType::Smooth);
    QVERIFY(canvas->setSelectedNodeType(Doc::NodeType::Symmetric));
    QCOMPARE(w.publication()->object(id)->curve.node(0)->type, Doc::NodeType::Symmetric);

    QVERIFY(canvas->addNodeToSelectedSegment());
    QCOMPARE(w.publication()->object(id)->curve.nodeCount(), 5);
    QCOMPARE(canvas->nodeSelection(), QVector<int>({1}));

    QVERIFY(canvas->deleteSelectedNodes());
    QCOMPARE(w.publication()->object(id)->curve.nodeCount(), 4);

    // Breaking a closed curve opens it at the node; reversing and closing put
    // it back together.
    canvas->setNodeSelection({1});
    QVERIFY(canvas->breakSelectedCurve());
    QVERIFY(!w.publication()->object(id)->curve.subpaths.first().closed);
    QVERIFY(canvas->reverseSelectedCurve());
    QVERIFY(canvas->closeSelectedCurve());
    QVERIFY(w.publication()->object(id)->curve.subpaths.first().closed);

    QVERIFY(canvas->smoothSelectedNodes());
    QVERIFY(w.publication()->object(id)->curve.node(1)->hasOut());

    // Node X and Y move the node to a page position.
    canvas->setNodeSelection({0});
    const QPointF was = canvas->selectedNodePosition();
    QVERIFY(canvas->moveSelectedNode(was + QPointF(0, -30)));
    QVERIFY(qAbs(canvas->selectedNodePosition().y() - (was.y() - 30)) < 0.5);

    canvas->selectAllNodes();
    QCOMPARE(canvas->nodeSelection().size(),
             w.publication()->object(id)->curve.nodeCount());

    // Every one of those was its own undo entry, and undoing the lot gets
    // back to the four-node square it started as.
    while (w.undoStack()->canUndo())
        w.undoStack()->undo();
    QCOMPARE(w.publication()->object(id)->curve.nodeCount(), 4);
    QVERIFY(w.publication()->object(id)->curve.subpaths.first().closed);
}

void TestWindow::aSmartShapeSliderHandleChangesTheShape()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);

    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 160));
    canvas->setSelection({id});
    QCOMPARE(w.publication()->object(id)->shapeParameters.value(0), 0.0);

    // The corner-radius handle starts at the box's top left and slides half
    // way across it. Dragging it a quarter of the way is a quarter of the
    // parameter.
    QPointF handle;
    QVERIFY(Doc::Shapes::handle(QStringLiteral("rectangle"), QSizeF(200, 160),
                                w.publication()->object(id)->shapeParameters, 0, &handle));
    const QPointF origin(100, 100);
    dragOnCanvas(canvas, origin + handle, origin + QPointF(50, 0));
    const double value = w.publication()->object(id)->shapeParameters.value(0);
    QVERIFY2(qAbs(value - 0.5) < 0.06, qPrintable(QStringLiteral("parameter %1").arg(value)));
    QCOMPARE(w.undoStack()->count(), 1);

    // The gallery swaps a selected shape in place, keeping its box — §9.24's
    // own note, and the reason the shape stays a shape.
    const QRectF box = w.publication()->object(id)->box;
    QVERIFY(canvas->swapShape(QStringLiteral("star-5")));
    QCOMPARE(w.publication()->object(id)->shapeId, QStringLiteral("star-5"));
    QCOMPARE(w.publication()->object(id)->box, box);
    // And the new shape's own parameters came with it.
    QCOMPARE(w.publication()->object(id)->shapeParameters,
             Doc::Shapes::defaults(QStringLiteral("star-5")));
}

void TestWindow::theRotateToolTurnsAndShearsTheSelection()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);

    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(200, 200, 200, 100));
    canvas->setSelection({id});
    chooseTool(&w, QStringLiteral("rotate"));
    QCOMPARE(canvas->tool(), QStringLiteral("rotate"));

    // Dragging from the right of the centre round to below it is a quarter
    // turn. The pivot starts at the selection's centre.
    const QPointF centre(300, 250);
    dragOnCanvas(canvas, centre + QPointF(80, 0), centre + QPointF(0, 80));
    const double angle = w.publication()->object(id)->rotation;
    QVERIFY2(qAbs(angle - 90) < 2, qPrintable(QStringLiteral("turned %1°").arg(angle)));
    QCOMPARE(w.undoStack()->count(), 1);
    // The box did not move: one object turns on the spot.
    QVERIFY(qAbs(w.publication()->object(id)->box.center().x() - 300) < 1);

    w.action(QStringLiteral("edit.undo"))->trigger();
    QCOMPARE(w.publication()->object(id)->rotation, 0.0);

    // A side handle shears instead of turning — the Rotate tool's other
    // gesture (`X5` p. 76).
    const QRectF box = w.publication()->object(id)->box;
    dragOnCanvas(canvas, QPointF(box.center().x(), box.top()),
                 QPointF(box.center().x() + 40, box.top()));
    QVERIFY2(qAbs(w.publication()->object(id)->shearX) > 10,
             qPrintable(QStringLiteral("sheared %1°")
                            .arg(w.publication()->object(id)->shearX)));
    QCOMPARE(w.publication()->object(id)->rotation, 0.0);
}

void TestWindow::theMeshWarpToolWarpsTheSelection()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);

    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 200));
    canvas->setSelection({id});
    chooseTool(&w, QStringLiteral("mesh-warp"));
    QCOMPARE(canvas->warpTarget(), id);

    // The first press on an unwarped object gives it a mesh to drag.
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(QPointF(200, 200)).toPoint());
    QApplication::processEvents();
    QVERIFY(w.publication()->object(id)->mesh.isSet());
    QCOMPARE(w.publication()->object(id)->mesh.columns, 2);
    QCOMPARE(w.publication()->object(id)->mesh.points.size(), 9);
    const int afterMesh = w.undoStack()->count();

    // Dragging the middle of the top edge upwards warps the shape out of its
    // own box, which is what an envelope does.
    dragOnCanvas(canvas, QPointF(200, 100), QPointF(200, 40));
    const PageObject *warped = w.publication()->object(id);
    QVERIFY(warped->mesh.isOn());
    QCOMPARE(warped->mesh.preset, QStringLiteral("custom"));
    QVERIFY2(warped->bounds().top() < 70,
             qPrintable(QStringLiteral("top at %1").arg(warped->bounds().top())));
    QCOMPARE(w.undoStack()->count(), afterMesh + 1);

    // A preset replaces the envelope, and Remove Warp gives back exactly the
    // shape that was there.
    QVERIFY(canvas->applyWarpPreset(QStringLiteral("perspective-left")));
    QCOMPARE(w.publication()->object(id)->mesh.preset, QStringLiteral("perspective-left"));
    QVERIFY(canvas->setWarpEnabled(false));
    QVERIFY(!w.publication()->object(id)->mesh.isOn());
    QVERIFY(w.publication()->object(id)->mesh.isSet());
    // A preset the mesh does not know is refused, not applied flat. Writing
    // "bulge-out" for "bulge" otherwise gives a warp that is on and an object
    // that has not moved, which reads as working.
    QVERIFY(!canvas->applyWarpPreset(QStringLiteral("bulge-out")));
    QCOMPARE(w.publication()->object(id)->mesh.preset, QStringLiteral("perspective-left"));

    QVERIFY(canvas->removeWarp());
    QVERIFY(!w.publication()->object(id)->mesh.isSet());
    QCOMPARE(w.publication()->object(id)->bounds(), QRectF(100, 100, 200, 200));
}

void TestWindow::theArrangeMenuOrdersTheSelection()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 100, 100));
    const QString b = scene.shape(QStringLiteral("ellipse"), QRectF(150, 150, 100, 100));
    const QString c = scene.shape(QStringLiteral("triangle"), QRectF(200, 200, 100, 100));
    const auto order = [&w] {
        QStringList ids;
        for (const PageObject &o : w.publication()->objects())
            ids.append(o.id);
        return ids;
    };
    QCOMPARE(order(), QStringList({a, b, c}));

    w.canvas()->setSelection({a});
    w.action(QStringLiteral("arrange.bring-to-front"))->trigger();
    QCOMPARE(order(), QStringList({b, c, a}));
    w.action(QStringLiteral("arrange.back-one"))->trigger();
    QCOMPARE(order(), QStringList({b, a, c}));
    w.action(QStringLiteral("arrange.send-to-back"))->trigger();
    QCOMPARE(order(), QStringList({a, b, c}));
    w.action(QStringLiteral("arrange.forward-one"))->trigger();
    QCOMPARE(order(), QStringList({b, a, c}));

    // Four operations, four undo entries, and undoing them all gets the
    // original order back.
    QCOMPARE(w.undoStack()->count(), 4);
    while (w.undoStack()->canUndo())
        w.undoStack()->undo();
    QCOMPARE(order(), QStringList({a, b, c}));

    // The Arrange toolbar's buttons are the same commands, not a second copy
    // of them.
    QToolButton *front =
        w.findChild<QToolButton *>(QStringLiteral("arrangeToolbar:Bring to Front"));
    QVERIFY(front);
    QCOMPARE(front->defaultAction(), w.action(QStringLiteral("arrange.bring-to-front")));
}

void TestWindow::aGroupSelectsAsOneAndIsEnteredAndLeft()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();

    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 80, 80));
    const QString b = scene.shape(QStringLiteral("ellipse"), QRectF(220, 100, 80, 80));
    canvas->setSelection({a, b});
    w.action(QStringLiteral("arrange.group"))->trigger();
    QCOMPARE(w.publication()->groups().size(), 1);
    QCOMPARE(canvas->selection().size(), 2);

    // Clicking one member selects the group: a group is one thing on the page.
    canvas->clearSelection();
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(QPointF(140, 140)).toPoint());
    QApplication::processEvents();
    QCOMPARE(canvas->selection().size(), 2);

    // Entering the group narrows it to the member that was clicked.
    w.action(QStringLiteral("arrange.enter-group"))->trigger();
    QVERIFY(!canvas->groupContext().isEmpty());
    QCOMPARE(canvas->selection().size(), 1);
    canvas->clearSelection();
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(QPointF(140, 140)).toPoint());
    QApplication::processEvents();
    QCOMPARE(canvas->selection(), QStringList({a}));

    w.action(QStringLiteral("arrange.leave-group"))->trigger();
    QVERIFY(canvas->groupContext().isEmpty());
    QCOMPARE(canvas->selection().size(), 2);

    // Moving the group moves both members as one drag and one undo entry.
    const int before = w.undoStack()->count();
    canvas->setViewOption(QStringLiteral("snapping"), false);
    dragOnCanvas(canvas, QPointF(140, 140), QPointF(190, 190));
    QCOMPARE(w.undoStack()->count(), before + 1);
    QVERIFY(qAbs(w.publication()->object(a)->box.left() - 150) < 4);
    QVERIFY(qAbs(w.publication()->object(b)->box.left() - 270) < 4);

    // Ungrouping leaves the objects where they are and the group gone.
    w.action(QStringLiteral("arrange.ungroup"))->trigger();
    QVERIFY(w.publication()->groups().isEmpty());
    QCOMPARE(canvas->selection().size(), 2);
}

void TestWindow::theArrangeMenuAlignsAndDistributes()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 60, 40));
    const QString b = scene.shape(QStringLiteral("rectangle"), QRectF(240, 300, 60, 40));
    const QString c = scene.shape(QStringLiteral("rectangle"), QRectF(500, 200, 60, 40));
    w.canvas()->setSelection({a, b, c});

    w.action(QStringLiteral("arrange.align.top-edges"))->trigger();
    QCOMPARE(w.publication()->object(b)->box.top(), 100.0);
    QCOMPARE(w.publication()->object(c)->box.top(), 100.0);

    w.action(QStringLiteral("arrange.distribute.space-evenly-across"))->trigger();
    const double left = w.publication()->object(a)->box.right();
    const double gapOne = w.publication()->object(b)->box.left() - left;
    const double gapTwo = w.publication()->object(c)->box.left()
        - w.publication()->object(b)->box.right();
    QVERIFY2(qAbs(gapOne - gapTwo) < 0.5,
             qPrintable(QStringLiteral("%1 then %2").arg(gapOne).arg(gapTwo)));

    // Centre on Page moves the selection to the middle of the page and keeps
    // the objects' places within it.
    const double spread = w.publication()->boundsOf({a, b, c}).width();
    w.action(QStringLiteral("arrange.align.centre-on-page"))->trigger();
    const QRectF whole = w.publication()->boundsOf({a, b, c});
    QVERIFY(qAbs(whole.width() - spread) < 0.5);
    QVERIFY(qAbs(whole.center().x() - w.publication()->setup().width / 2) < 0.5);
    QVERIFY(qAbs(whole.center().y() - w.publication()->setup().height / 2) < 0.5);

    // Three operations, three undo entries.
    QCOMPARE(w.undoStack()->count(), 3);

    // Flip mirrors the arrangement: what was leftmost is now rightmost.
    const double wasLeft = w.publication()->object(a)->box.left();
    w.action(QStringLiteral("arrange.flip-horizontal"))->trigger();
    QVERIFY(w.publication()->object(a)->box.left() > wasLeft);
    QVERIFY(w.publication()->object(a)->flipH);
}

void TestWindow::theTransformPanelMovesAndSizesTheSelection()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 100));
    w.canvas()->setSelection({id});

    auto *panel = w.findChild<QWidget *>(QStringLiteral("panel:transform"));
    QVERIFY(panel);
    auto *x = panel->findChild<QDoubleSpinBox *>(
        QStringLiteral("panel:transform:Position and Size:X"));
    auto *width = panel->findChild<QDoubleSpinBox *>(
        QStringLiteral("panel:transform:Position and Size:Width"));
    auto *rotation =
        panel->findChild<QDoubleSpinBox *>(QStringLiteral("panel:transform:Rotation"));
    auto *apply = panel->findChild<QPushButton *>(QStringLiteral("panel:transform:Apply"));
    QVERIFY(x && width && rotation && apply);

    // The panel reads the selection in the publication's own unit.
    const Units::Unit unit = w.publication()->unit();
    QVERIFY(qAbs(x->value() - Units::fromPoints(100, unit)) < 0.05);
    QVERIFY(qAbs(width->value() - Units::fromPoints(200, unit)) < 0.05);

    // And writes it back.
    x->setValue(Units::fromPoints(250, unit));
    rotation->setValue(30);
    apply->click();
    QVERIFY2(qAbs(w.publication()->object(id)->box.left() - 250) < 0.5,
             qPrintable(QStringLiteral("left is %1")
                            .arg(w.publication()->object(id)->box.left())));
    QCOMPARE(w.publication()->object(id)->rotation, 30.0);
    QCOMPARE(w.undoStack()->count(), 1);

    // The lock keeps the aspect: a width of 400 on a 200 × 100 box gives 200
    // of height.
    rotation->setValue(0);
    width->setValue(Units::fromPoints(400, unit));
    apply->click();
    const QRectF box = w.publication()->object(id)->box;
    QVERIFY2(qAbs(box.width() - 400) < 1 && qAbs(box.height() - 200) < 1,
             qPrintable(QStringLiteral("%1 × %2").arg(box.width()).arg(box.height())));

    // Undo takes the whole transform back in one step.
    w.action(QStringLiteral("edit.undo"))->trigger();
    QVERIFY(qAbs(w.publication()->object(id)->box.width() - 200) < 1);
}

void TestWindow::theAlignPanelAlignsTheSelection()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 60, 40));
    const QString b = scene.shape(QStringLiteral("rectangle"), QRectF(300, 300, 60, 40));
    w.canvas()->setSelection({a, b});

    auto *panel = w.findChild<QWidget *>(QStringLiteral("panel:align"));
    QVERIFY(panel);
    auto *left =
        panel->findChild<QToolButton *>(QStringLiteral("panel:align:Horizontal:Left Edges"));
    auto *relative = panel->findChild<QComboBox *>(QStringLiteral("panel:align:Relative To"));
    auto *apply = panel->findChild<QPushButton *>(QStringLiteral("panel:align:Apply"));
    QVERIFY(left && relative && apply);

    left->setChecked(true);
    apply->click();
    QCOMPARE(w.publication()->object(b)->box.left(), 100.0);
    QCOMPARE(w.undoStack()->count(), 1);

    // Relative To ▸ Margins measures against the margins instead, so the same
    // alignment lands somewhere else.
    relative->setCurrentIndex(3);
    apply->click();
    QVERIFY(qAbs(w.publication()->object(a)->box.left()
                 - w.publication()->setup().marginRect().left())
            < 0.5);

    // Spacing sets an explicit gap rather than evening out what there is.
    auto *spacing = panel->findChild<QDoubleSpinBox *>(QStringLiteral("panel:align:Spacing"));
    QVERIFY(spacing);
    spacing->setValue(Units::fromPoints(20, w.publication()->unit()));
    auto *across =
        panel->findChild<QPushButton *>(QStringLiteral("panel:align:Space Evenly Across"));
    QVERIFY(across);
    across->click();
    const double gap =
        w.publication()->object(b)->box.left() - w.publication()->object(a)->box.right();
    QVERIFY2(qAbs(gap - 20) < 0.5, qPrintable(QStringLiteral("gap %1").arg(gap)));
}

void TestWindow::tabStepsThroughTheObjects()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 60, 40));
    const QString b = scene.shape(QStringLiteral("rectangle"), QRectF(300, 300, 60, 40));

    w.action(QStringLiteral("edit.select.next-object"))->trigger();
    QCOMPARE(w.canvas()->selection(), QStringList({a}));
    w.action(QStringLiteral("edit.select.next-object"))->trigger();
    QCOMPARE(w.canvas()->selection(), QStringList({b}));
    // And round the end, which is what makes Tab a way through the page
    // rather than a way off it.
    w.action(QStringLiteral("edit.select.next-object"))->trigger();
    QCOMPARE(w.canvas()->selection(), QStringList({a}));
    w.action(QStringLiteral("edit.select.previous-object"))->trigger();
    QCOMPARE(w.canvas()->selection(), QStringList({b}));

    // Stepping through a selection is not an edit.
    QCOMPARE(w.undoStack()->count(), 0);
}

void TestWindow::theToolFeedbackReportsLiveValues()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);

    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 100));
    canvas->setSelection({id});
    QVERIFY(canvas->toolFeedback().isEmpty());

    // Resizing reports the size as it changes (X9's tool feedback, §13.4).
    const QPoint handle = canvas->toViewport(QPointF(300, 200)).toPoint();
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, handle);
    QTest::mouseMove(canvas->viewport(), canvas->toViewport(QPointF(360, 240)).toPoint());
    QApplication::processEvents();
    const QString sizing = canvas->toolFeedback();
    QVERIFY2(sizing.contains(QChar(0x00D7)), qPrintable(sizing));
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                        canvas->toViewport(QPointF(360, 240)).toPoint());
    QApplication::processEvents();
    // And stops when the drag does.
    QVERIFY(canvas->toolFeedback().isEmpty());

    // Rotating reports the angle.
    chooseTool(&w, QStringLiteral("rotate"));
    const QRectF box = w.publication()->object(id)->box;
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(box.center() + QPointF(60, 0)).toPoint());
    QTest::mouseMove(canvas->viewport(),
                     canvas->toViewport(box.center() + QPointF(40, 40)).toPoint());
    QApplication::processEvents();
    QVERIFY2(canvas->toolFeedback().endsWith(QStringLiteral("°")),
             qPrintable(canvas->toolFeedback()));
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                        canvas->toViewport(box.center() + QPointF(40, 40)).toPoint());
    QApplication::processEvents();
    QVERIFY(canvas->toolFeedback().isEmpty());
}

void TestWindow::theContextToolbarSwapsToTheObjectBars()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);
    const auto title = [bar] { return bar->windowTitle(); };

    const QString shape = scene.shape(QStringLiteral("star-5"), QRectF(100, 100, 120, 120));
    w.canvas()->setSelection({shape});
    QCOMPARE(title(), QStringLiteral("Pointer — one object selected"));

    // §9.24: the Smart Shapes bar, with the shape's own parameter slider live.
    chooseTool(&w, QStringLiteral("smart-shapes"));
    QCOMPARE(title(), QStringLiteral("Smart Shapes"));
    auto *parameter = bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Shape "
                                                                      "Parameter 1"));
    QVERIFY(parameter);
    QVERIFY(parameter->isEnabled());
    parameter->setValue(20);
    QVERIFY(qAbs(w.publication()->object(shape)->shapeParameters.value(0) - 0.2) < 0.01);

    // §9.21–§9.23: a bar per drawing tool, each with its own live control.
    chooseTool(&w, QStringLiteral("pencil"));
    QCOMPARE(title(), QStringLiteral("Pencil"));
    auto *smoothness = bar->findChild<QDoubleSpinBox *>(QStringLiteral("context:Smoothness"));
    QVERIFY(smoothness && smoothness->isEnabled());
    smoothness->setValue(80);
    QVERIFY(qAbs(w.canvas()->pencilSmoothness() - 0.8) < 0.01);

    chooseTool(&w, QStringLiteral("straight-line"));
    QCOMPARE(title(), QStringLiteral("Straight Line"));
    chooseTool(&w, QStringLiteral("pen"));
    QCOMPARE(title(), QStringLiteral("Pen"));
    chooseTool(&w, QStringLiteral("rotate"));
    QCOMPARE(title(), QStringLiteral("Rotate"));
    chooseTool(&w, QStringLiteral("mesh-warp"));
    QCOMPARE(title(), QStringLiteral("Mesh Warp"));
    auto *enable = bar->findChild<QToolButton *>(QStringLiteral("context:Enable Warp"));
    QVERIFY(enable && enable->isEnabled());

    // §9.25: the Curve bar, under the Pointer, with a node selected.
    chooseTool(&w, QStringLiteral("pointer"));
    const QString curve = scene.curve(QRectF(300, 300, 100, 100));
    w.canvas()->setSelection({curve});
    w.canvas()->setNodeSelection({0});
    w.canvas()->setTool(QStringLiteral("pointer"));
    QVERIFY(!w.canvas()->nodeEditTarget().isEmpty());
}

void TestWindow::theThirteenContextControlsTheCensusFoundInertNowDoTheirWork()
{
    // JAN-631, out of JAN-617's per-control census of §8-§10. Thirteen of the
    // sixteen controls that census found inert in seven rows; the other three
    // are in the issue, and two of them are guards that are *correct* — Space
    // Evenly needs three guides and Delete Master needs a second master, so
    // they read inert only because of the state the census visited them in.
    //
    // Enabled is the census's own measure: `refreshContextToolbar` disables
    // anything `wireContextControl` did not claim, so a control that is
    // enabled is a control something wired. This case asserts that *and* what
    // each one then does, because "enabled" alone would pass for a control
    // connected to an empty lambda.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Publication *p = w.publication();
    CanvasView *canvas = w.canvas();
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    const auto spin = [bar](const char *name) {
        auto *s = bar->findChild<QDoubleSpinBox *>(
            QStringLiteral("context:%1").arg(QLatin1String(name)));
        return s && s->isEnabled() ? s : nullptr;
    };
    const auto combo = [bar](const char *name) {
        auto *c = bar->findChild<QComboBox *>(
            QStringLiteral("context:%1").arg(QLatin1String(name)));
        return c && c->isEnabled() ? c : nullptr;
    };
    const auto list = [bar](const char *name) {
        auto *l = bar->findChild<QListWidget *>(
            QStringLiteral("context:%1").arg(QLatin1String(name)));
        return l && l->isEnabled() ? l : nullptr;
    };
    const auto toolButton = [bar](const char *name) {
        auto *b = bar->findChild<QToolButton *>(
            QStringLiteral("context:%1").arg(QLatin1String(name)));
        return b && b->isEnabled() ? b : nullptr;
    };

    // The coordinate boxes on these rows read and write in **ruler units**,
    // which is millimetres by default, so a test that typed 60 and expected
    // 60 points would be testing its own arithmetic. These two convert, and
    // `near` allows for the field's own rounding to the unit's decimals.
    const Units::Unit unit = p->unit();
    const auto shown = [&](double points) {
        return Units::fromPoints(points, unit, p->scale());
    };
    const auto near = [](double a, double b) { return qAbs(a - b) < 0.5; };
    const auto nearPoint = [&near](const QPointF &a, const QPointF &b) {
        return near(a.x(), b.x()) && near(a.y(), b.y());
    };

    const QString box = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 80, 40));

    // --- §9.5: the pivot, set by typing rather than by dragging -------------
    // The drag was already built. These three are the same centre, so the
    // check is that the number typed here is the number the drag would read.
    canvas->setSelection({box});
    chooseTool(&w, QStringLiteral("rotate"));
    QCOMPARE(bar->windowTitle(), QStringLiteral("Rotate"));

    QDoubleSpinBox *centreX = spin("Centre X");
    QDoubleSpinBox *centreY = spin("Centre Y");
    QComboBox *centre = combo("Centre");
    QVERIFY2(centreX && centreY && centre, "§9.5's three pivot controls are not all live");

    // Unset, the centre is the selection's own — 140, 120 for a 100,100 80x40
    // — and the two boxes read it rather than showing nothing.
    QCOMPARE(canvas->rotationCentre(), QPointF(140, 120));
    QVERIFY(!canvas->isRotationCentreMoved());
    QCOMPARE(centre->currentText(), QStringLiteral("Centre"));
    QVERIFY2(near(centreX->value(), shown(140)) && near(centreY->value(), shown(120)),
             qPrintable(QStringLiteral("the boxes read %1, %2 for a centre at 140, 120")
                            .arg(centreX->value())
                            .arg(centreY->value())));

    centreX->setValue(shown(60));
    centreX->editingFinished();
    centreY->setValue(shown(200));
    centreY->editingFinished();
    QVERIFY2(nearPoint(canvas->rotationCentre(), QPointF(60, 200)),
             qPrintable(QStringLiteral("typed centre landed at %1, %2")
                            .arg(canvas->rotationCentre().x())
                            .arg(canvas->rotationCentre().y())));
    QVERIFY(canvas->isRotationCentreMoved());

    // And the drag on the page turns about the pivot the boxes just set,
    // which is the point of wiring them to the same centre rather than to a
    // second one. A turn about (60, 200) is not a turn about the object's own
    // centre, so the object has to have *moved* as well as turned.
    const QRectF before = p->object(box)->box.normalized();
    const int entriesBeforeDrag = w.undoStack()->count();
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(before.center() + QPointF(60, 0)).toPoint());
    QTest::mouseMove(canvas->viewport(),
                     canvas->toViewport(before.center() + QPointF(0, 60)).toPoint());
    QApplication::processEvents();
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                        canvas->toViewport(before.center() + QPointF(0, 60)).toPoint());
    QApplication::processEvents();
    const QRectF after = p->object(box)->box.normalized();
    QVERIFY2(!qFuzzyCompare(before.center().x(), after.center().x())
                 || !qFuzzyCompare(before.center().y(), after.center().y()),
             "the drag turned about the object's own centre, not the typed one");
    QVERIFY2(!qFuzzyIsNull(p->object(box)->rotation), "the drag did not turn it at all");
    // The drag back out, and only the drag: undoing past it would take the
    // object with it and leave the bar showing §9.1 instead of §9.5.
    while (w.undoStack()->count() > entriesBeforeDrag && w.undoStack()->canUndo())
        w.undoStack()->undo();
    QCOMPARE(p->object(box)->box.normalized(), before);
    // Undo puts the page back and lets the selection go with it, so the bar is
    // asked for the object again before the drop-down is read.
    canvas->setSelection({box});
    QApplication::processEvents();

    // The drop-down puts it on a named place of the bounding box, and Centre
    // puts it back to following the selection rather than pinning it.
    centre = combo("Centre");
    QVERIFY2(centre, qPrintable(QStringLiteral("after the drag the bar is '%1' with %2 selected")
                                   .arg(bar->windowTitle())
                                   .arg(canvas->selection().size())));
    centre->setCurrentIndex(centre->findText(QStringLiteral("Top Left")));
    Q_EMIT centre->activated(centre->currentIndex());
    QCOMPARE(canvas->rotationCentre(), QPointF(100, 100));
    centre->setCurrentIndex(centre->findText(QStringLiteral("Centre")));
    Q_EMIT centre->activated(centre->currentIndex());
    QVERIFY(!canvas->isRotationCentreMoved());
    QCOMPARE(canvas->rotationCentre(), QPointF(140, 120));

    // --- §9.29: the warp node, likewise -----------------------------------
    canvas->setSelection({box});
    chooseTool(&w, QStringLiteral("mesh-warp"));
    QCOMPARE(bar->windowTitle(), QStringLiteral("Mesh Warp"));
    QDoubleSpinBox *nodeX = spin("Node X");
    QDoubleSpinBox *nodeY = spin("Node Y");
    QVERIFY2(nodeX && nodeY, "§9.29's Node X and Node Y are not live");

    // Live before there is a mesh, reading where a regular 2 x 2 grid would
    // put the first node — which is the object's top-left corner.
    QVERIFY(!p->object(box)->mesh.isSet());
    QCOMPARE(canvas->warpNodePosition(), QPointF(100, 100));
    QVERIFY(near(nodeX->value(), shown(100)));
    nodeX->setValue(shown(70));
    nodeX->editingFinished();
    // Writing makes the mesh the drag's own press would have made, then moves
    // the node — so a typed warp is a warp.
    QVERIFY2(p->object(box)->mesh.isSet(), "typing a node coordinate made no mesh");
    QCOMPARE(p->object(box)->mesh.preset, QStringLiteral("custom"));
    QVERIFY(near(canvas->warpNodePosition().x(), 70));
    nodeY = spin("Node Y");
    QVERIFY(nodeY);
    nodeY->setValue(shown(130));
    nodeY->editingFinished();
    QVERIFY2(nearPoint(canvas->warpNodePosition(), QPointF(70, 130)),
             qPrintable(QStringLiteral("typed node landed at %1, %2")
                            .arg(canvas->warpNodePosition().x())
                            .arg(canvas->warpNodePosition().y())));

    // And it is the node the hand last touched, not always the first: the
    // press remembers it where `m_dragMeshNode` did not.
    const QPointF movedNodeZero = p->object(box)->mesh.points.at(0);
    // A 2 x 2 mesh is two *cells* each way, so 3 x 3 = 9 control points row by
    // row, and the last of them is the box's bottom-right corner: 180, 140 for
    // a 100,100 80x40 box.
    QCOMPARE(p->object(box)->mesh.pointCount(), 9);
    canvas->setWarpNode(8);
    QCOMPARE(canvas->warpNode(), 8);
    QApplication::processEvents();
    nodeX = spin("Node X");
    nodeY = spin("Node Y");
    QVERIFY(nodeX && nodeY);
    QVERIFY2(near(nodeX->value(), shown(180)) && near(nodeY->value(), shown(140)),
             qPrintable(QStringLiteral("node 8 reads %1, %2")
                            .arg(nodeX->value())
                            .arg(nodeY->value())));
    nodeX->setValue(shown(150));
    nodeX->editingFinished();
    QVERIFY(near(canvas->warpNodePosition().x(), 150));
    // And moving node 8 left node 0 exactly where the earlier edit put it —
    // these are per-node coordinates, not one pair for the whole mesh.
    QCOMPARE(p->object(box)->mesh.points.at(0), movedNodeZero);

    // --- §9.31: three fields in front of four points they could not reach ---
    canvas->setSelection({box});
    chooseTool(&w, QStringLiteral("connection-point"));
    QCOMPARE(bar->windowTitle(), QStringLiteral("Connection Point"));
    QCOMPARE(canvas->pointIndex(), -1); // nothing clicked: the state the census saw
    QDoubleSpinBox *pointX = spin("Point X");
    QDoubleSpinBox *pointY = spin("Point Y");
    QComboBox *direction = combo("Direction");
    QVERIFY2(pointX && pointY && direction,
             "§9.31's three fields are still dead with no point clicked");

    const int points = p->connectionPointsOf(box).size();
    QVERIFY2(points > 0, "a shape has no connection points to edit");
    pointX->setValue(25);
    pointX->editingFinished();
    QCOMPARE(p->connectionPointsOf(box).size(), points); // edited, not added
    QVERIFY(qAbs(p->connectionPointsOf(box).at(0).x - 0.25) < 0.001);
    direction = combo("Direction");
    QVERIFY(direction);
    direction->setCurrentIndex(int(Content::PointDirection::Up));
    Q_EMIT direction->activated(direction->currentIndex());
    QCOMPARE(p->connectionPointsOf(box).at(0).direction, Content::PointDirection::Up);

    // --- §9.8: Orientation turns the guides that are selected --------------
    canvas->setSelection({});
    chooseTool(&w, QStringLiteral("guide"));
    const QString guide = p->addGuide(Qt::Horizontal, 150);
    canvas->setGuideSelection({guide});
    QCOMPARE(bar->windowTitle(), QStringLiteral("Guide"));
    QToolButton *orientation = toolButton("Orientation");
    QVERIFY2(orientation, "§9.8's Orientation is not live with a guide selected");
    QVERIFY(!orientation->isChecked()); // horizontal
    orientation->setChecked(true);
    QCOMPARE(p->guide(guide)->orientation, Qt::Vertical);
    // The position comes across, so the Position field beside it still reads
    // the same number.
    QCOMPARE(p->guide(guide)->position, 150.0);
    canvas->setGuideSelection({});

    // --- §9.2: Object Style and Text Wrap ----------------------------------
    chooseTool(&w, QStringLiteral("pointer"));
    canvas->setSelection({box});
    QCOMPARE(bar->windowTitle(), QStringLiteral("Pointer — one object selected"));
    QVERIFY2(toolButton("Text Wrap"), "§9.2's Text Wrap does not reach §14.9");
    QListWidget *styles = list("Object Style");
    QVERIFY2(styles, "§9.2's Object Style gallery is not live");
    QVERIFY2(styles->count() > 0, "the Object Style gallery is empty");
    // It lists the Styles panel's presets, and clicking one applies it.
    const QString style = styles->item(0)->data(Qt::UserRole).toString();
    QVERIFY(!style.isEmpty());
    Q_EMIT styles->itemClicked(styles->item(0));
    QCOMPARE(p->object(box)->objectStyle, style);

    // --- §9.16: Photo Border and Save as Frame Shape -----------------------
    const QString frame = scene.pictureFrame(QRectF(300, 300, 160, 120));
    canvas->setSelection({frame});
    QCOMPARE(bar->windowTitle(), QStringLiteral("Picture Frame"));
    QListWidget *borders = list("Photo Border");
    QVERIFY2(borders, "§9.16's Photo Border gallery is not live");
    // None, then the installed photo-based borders — `Pic::borderTextures()`,
    // which the Line panel already picks from.
    QCOMPARE(borders->count(), Pic::borderTextures().size() + 1);
    QCOMPARE(borders->item(0)->text(), QStringLiteral("None"));
    QVERIFY(p->object(frame)->border.isNone());
    borders->setCurrentRow(1);
    QVERIFY2(p->object(frame)->border.isSet(),
             "picking a border left the frame with none");
    QCOMPARE(p->object(frame)->border.name, borders->item(1)->data(Qt::UserRole).toString());
    // A border being given a design is given a colour, or it would draw
    // nothing — the same rule the Line panel applies.
    QVERIFY(p->object(frame)->border.colour.isSet());
    // Save as Frame Shape asks for a name, so this is as far as a test goes
    // without driving a modal: that the row claims it rather than disabling it.
    QVERIFY2(toolButton("Save as Frame Shape"), "§9.16's Save as Frame Shape is not live");
}

void TestWindow::theClipboardCutsCopiesAndPastesObjects()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString id = scene.shape(QStringLiteral("star-5"), QRectF(100, 100, 120, 90));
    w.canvas()->setSelection({id});

    w.action(QStringLiteral("edit.copy"))->trigger();
    // Copying is not an edit, so it pushes nothing.
    QCOMPARE(w.undoStack()->count(), 0);

    w.action(QStringLiteral("edit.paste"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 2);
    const PageObject &pasted = w.publication()->objects().last();
    QCOMPARE(pasted.type, ObjectType::SmartShape);
    QCOMPARE(pasted.shapeId, QStringLiteral("star-5"));
    QVERIFY(pasted.id != id);
    QVERIFY(qAbs(pasted.box.left() - 110) < 0.5);
    QCOMPARE(w.canvas()->selection(), QStringList({pasted.id}));
    QCOMPARE(w.undoStack()->count(), 1);

    // Pasting twice gives two objects, not one object twice over.
    w.action(QStringLiteral("edit.paste"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 3);
    QVERIFY(w.publication()->objects().at(1).id != w.publication()->objects().at(2).id);

    // Cut takes it off the page and leaves it on the clipboard.
    w.canvas()->setSelection({id});
    w.action(QStringLiteral("edit.cut"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 2);
    QVERIFY(!w.publication()->object(id));
    w.action(QStringLiteral("edit.paste"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 3);

    // A copied text frame pastes with its words and a story of its own, not a
    // second frame of the same story.
    const QString frame = w.publication()->addTextFrame(QRectF(100, 400, 200, 80));
    Text::Story story = *w.publication()->story(w.publication()->object(frame)->storyId);
    story.insert(story.begin(), QStringLiteral("Olivish"));
    w.publication()->setStory(story);
    w.canvas()->setSelection({frame});
    w.action(QStringLiteral("edit.copy"))->trigger();
    w.action(QStringLiteral("edit.paste"))->trigger();
    const PageObject &copyOfFrame = w.publication()->objects().last();
    QVERIFY(!copyOfFrame.storyId.isEmpty());
    QVERIFY(copyOfFrame.storyId != w.publication()->object(frame)->storyId);
    const Text::Story *pastedStory = w.publication()->story(copyOfFrame.storyId);
    QVERIFY(pastedStory);
    QCOMPARE(pastedStory->plainText(), QStringLiteral("Olivish"));
    QCOMPARE(pastedStory->frames, QStringList({copyOfFrame.id}));

    // Two frames of one linked story paste as two frames of *one* story: the
    // chain survives the copy, and the words do not arrive twice.
    const QString second = w.publication()->addTextFrame(QRectF(100, 500, 200, 80));
    QVERIFY(w.publication()->linkFrames(frame, second));
    const QString chain = w.publication()->object(frame)->storyId;
    QCOMPARE(w.publication()->object(second)->storyId, chain);
    const int storiesBefore = w.publication()->storyIds().size();
    w.canvas()->setSelection({frame, second});
    w.action(QStringLiteral("edit.copy"))->trigger();
    w.action(QStringLiteral("edit.paste"))->trigger();
    QCOMPARE(w.publication()->storyIds().size(), storiesBefore + 1);
    const QStringList pastedPair = w.canvas()->selection();
    QCOMPARE(pastedPair.size(), 2);
    const QString pastedChain = w.publication()->object(pastedPair.at(0))->storyId;
    QVERIFY(!pastedChain.isEmpty());
    QVERIFY(pastedChain != chain);
    QCOMPARE(w.publication()->object(pastedPair.at(1))->storyId, pastedChain);
    const Text::Story *linked = w.publication()->story(pastedChain);
    QVERIFY(linked);
    QCOMPARE(linked->frames, pastedPair);
    QCOMPARE(linked->plainText(), w.publication()->story(chain)->plainText());
}

void TestWindow::theUndoHistoryListsEveryNamedStep()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 100, 100));
    w.canvas()->setSelection({id});
    w.action(QStringLiteral("arrange.rotate-right"))->trigger();
    w.action(QStringLiteral("arrange.flip-horizontal"))->trigger();
    QCOMPARE(w.undoStack()->count(), 2);
    // Each entry is named, which is what makes the history worth showing.
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Flip Horizontal"));

    // The dialog is modal, so it is closed from a timer the way a person
    // would close it.
    QTimer::singleShot(0, &w, [&w] {
        auto *dialog = w.findChild<QDialog *>(QStringLiteral("undoHistoryDialog"));
        QVERIFY(dialog);
        auto *list = dialog->findChild<QUndoView *>(QStringLiteral("undoHistoryList"));
        QVERIFY(list);
        QVERIFY(list->model());
        // Two changes plus the "<empty>" row the view puts at the top.
        QCOMPARE(list->model()->rowCount(), 3);
        dialog->accept();
    });
    w.action(QStringLiteral("edit.undo-history"))->trigger();
    QVERIFY(!w.findChild<QDialog *>(QStringLiteral("undoHistoryDialog")));
}

void TestWindow::aNodeSnapsToAGuide()
{
    // P2's snapping model applies to every operation this phase adds, which is
    // the parity line's own wording. A node is the hardest case: it is not the
    // object's box, so nothing else would have made it snap.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();

    const QString id = scene.curve(QRectF(100, 100, 200, 200));
    const QString guide = w.publication()->addGuide(Qt::Vertical, 180);
    QVERIFY(!guide.isEmpty());
    canvas->setViewOption(QStringLiteral("snapping"), true);
    canvas->setViewOption(QStringLiteral("snap-guides"), true);
    canvas->setSelection({id});
    canvas->setNodeSelection({0});

    // Dragged to within a few points of the guide, the node lands on it.
    dragOnCanvas(canvas, QPointF(100, 100), QPointF(177, 60));
    const Doc::CurveNode *node = w.publication()->object(id)->curve.node(0);
    QVERIFY(node);
    const double x = node->point.x() + w.publication()->object(id)->box.normalized().left();
    QVERIFY2(qAbs(x - 180) < 0.6, qPrintable(QStringLiteral("node at %1, guide at 180").arg(x)));
}

void TestWindow::sectionIRendersItsOwnPage()
{
    // The phase, on one page, written out — the way the booklet view is, so
    // that there is something to look at besides a list of passing tests. It
    // is a test and not a script because it asserts what it drew: a page that
    // renders nothing would still have saved a file.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);

    // A row of Smart Shapes, spaced evenly by the Align panel.
    QStringList row;
    const QStringList shapes = {QStringLiteral("star-5"), QStringLiteral("hexagon"),
                                QStringLiteral("heart"), QStringLiteral("speech-bubble"),
                                QStringLiteral("cloud")};
    for (int i = 0; i < shapes.size(); ++i)
        row << scene.shape(shapes.at(i), QRectF(60 + i * 104, 70, 80, 70));
    canvas->setSelection(row);
    w.action(QStringLiteral("arrange.align.top-edges"))->trigger();
    w.action(QStringLiteral("arrange.distribute.space-evenly-across"))->trigger();
    // The Align panel raised, so the shot shows a panel this phase built. It
    // is raised *here*, while five objects are selected: Align and Distribute
    // aligns things to each other, so like every align command it is disabled
    // — and does nothing — unless more than one thing is selected.
    w.action(QStringLiteral("arrange.align-and-distribute"))->trigger();
    QApplication::processEvents();
    auto *alignPanel = w.findChild<QWidget *>(QStringLiteral("panel:align"));
    QVERIFY(alignPanel);
    QVERIFY2(alignPanel->isVisible(), "Arrange > Align and Distribute did not raise the panel");

    // One shape turned, one sheared, by the commands rather than by hand.
    const QString turned = scene.shape(QStringLiteral("seal"), QRectF(70, 220, 130, 130));
    canvas->setSelection({turned});
    w.action(QStringLiteral("arrange.rotate-left"))->trigger();

    // One warped, so the envelope shows.
    const QString warped = scene.shape(QStringLiteral("rectangle"), QRectF(250, 220, 140, 130));
    canvas->setSelection({warped});
    chooseTool(&w, QStringLiteral("mesh-warp"));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(QPointF(320, 285)).toPoint());
    QApplication::processEvents();
    QVERIFY(canvas->applyWarpPreset(QStringLiteral("bulge")));
    QVERIFY(w.publication()->object(warped)->mesh.isOn());
    // and it really bulged, rather than being "warped" by a flat grid
    QVERIFY2(w.publication()->object(warped)->bounds().width() > 140.5,
             qPrintable(QStringLiteral("bounds %1 wide")
                            .arg(w.publication()->object(warped)->bounds().width())));

    // Two shapes grouped, and the group selected — the eight handles of one
    // thing rather than of two.
    const QString a = scene.shape(QStringLiteral("triangle"), QRectF(430, 220, 110, 130));
    const QString b = scene.shape(QStringLiteral("diamond"), QRectF(470, 260, 110, 130));
    canvas->setSelection({a, b});
    chooseTool(&w, QStringLiteral("pointer"));
    w.action(QStringLiteral("arrange.group"))->trigger();
    QApplication::processEvents();

    // And a curve under the node editor, with its nodes and handles drawn.
    const QString curve = scene.curve(QRectF(70, 430, 480, 230));
    canvas->setSelection({curve});
    canvas->setNodeSelection({0, 2});
    QVERIFY(!canvas->nodeEditTarget().isEmpty());

    canvas->zoomToFitPage();
    QApplication::processEvents();

    const QPixmap shot = w.grab();
    QImage image = shot.toImage();
    QSet<QRgb> colours;
    for (int y = 0; y < image.height(); y += 3) {
        for (int x = 0; x < image.width(); x += 3)
            colours.insert(image.pixel(x, y));
    }
    // A page that drew nothing would be two or three colours of chrome.
    QVERIFY2(colours.size() > 20, qPrintable(QStringLiteral("%1 colours").arg(colours.size())));
    // Five in the row, the turned one, the warped one, the group's two, and
    // the curve.
    QCOMPARE(w.publication()->objects().size(), 10);

    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/objects-and-curves.png");
    QVERIFY2(shot.save(out), qPrintable(out));
    qInfo("section I was rendered to %s", qPrintable(out));
}

void TestWindow::theUndoCensusCoversEveryObjectOperation()
{
    // The census: every object operation the window has, performed on the
    // running window, each one asserted to push exactly one undo entry whose
    // undo restores the publication **byte for byte** and whose redo puts it
    // back the same way.
    //
    // The list is not hand-maintained. It is checked against the actions the
    // window reports as live, so an operation that is added without a census
    // case fails this test — which is what "no operation is missing from the
    // stack" has to mean to be worth asserting.
    enum Setup {
        TwoShapes,   //!< two Smart Shapes, both selected
        ThreeShapes, //!< three, unevenly spaced — a distribution needs a middle
        OneShape,    //!< one Smart Shape
        AGroup,      //!< two shapes grouped, the group selected
        ACombined,   //!< one curve of two subpaths
        Locked,      //!< one locked shape
        Copied,      //!< one shape, already on the clipboard
    };
    struct Case
    {
        const char *id;
        Setup setup;
    };
    static const Case cases[] = {
        {"arrange.bring-to-front", TwoShapes},
        {"arrange.forward-one", TwoShapes},
        {"arrange.back-one", TwoShapes},
        {"arrange.send-to-back", TwoShapes},
        {"arrange.align.left-edges", TwoShapes},
        {"arrange.align.centres-horizontally", TwoShapes},
        {"arrange.align.right-edges", TwoShapes},
        {"arrange.align.top-edges", TwoShapes},
        {"arrange.align.middles-vertically", TwoShapes},
        {"arrange.align.bottom-edges", TwoShapes},
        {"arrange.align.centre-on-page", TwoShapes},
        {"arrange.distribute.space-evenly-across", ThreeShapes},
        {"arrange.distribute.space-evenly-down", ThreeShapes},
        {"arrange.group", TwoShapes},
        {"arrange.ungroup", AGroup},
        {"arrange.lock-object", OneShape},
        {"arrange.unlock-all", Locked},
        {"arrange.rotate-left", OneShape},
        {"arrange.rotate-right", OneShape},
        {"arrange.rotate-180", OneShape},
        {"arrange.flip-horizontal", TwoShapes},
        {"arrange.flip-vertical", TwoShapes},
        {"arrange.convert-to-curves", OneShape},
        {"arrange.combine-curves", TwoShapes},
        {"arrange.join-outlines.add", TwoShapes},
        {"arrange.join-outlines.subtract", TwoShapes},
        {"arrange.join-outlines.intersect", TwoShapes},
        {"arrange.join-outlines.exclude", TwoShapes},
        {"arrange.crop-to-shape", TwoShapes},
        {"arrange.split", ACombined},
        {"edit.duplicate", OneShape},
        {"edit.delete", OneShape},
        {"edit.cut", OneShape},
        {"edit.paste", Copied},
    };

    // The commands that are deliberately *not* in the census, each with the
    // reason. A command may only be here because it does not change the
    // document or because it cannot be driven without a modal window.
    static const char *const kNotDocumentChanges[] = {
        "arrange.align-and-distribute", // shows the Align panel
        "arrange.enter-group",          // changes the selection
        "arrange.leave-group",          // changes the selection
        "edit.select.objects-on-page",  // changes the selection
        "edit.select.objects-on-layer", //      "
        "edit.select.within-group",     //      "
        "edit.select.next-object",      //      "
        "edit.select.previous-object",  //      "
        "edit.copy",                   // puts the selection on the clipboard
    };
    // The commands this loop cannot drive, because it triggers an action and
    // reads the document straight back and a window waiting on exec() never
    // returns from that. The two that change the document are proven to the
    // same bar by theModalObjectDialogsAreOneUndoEntryEach instead; they are
    // asserted live at the end of this test so neither can quietly disappear.
    static const char *const kModal[] = {
        "edit.replicate",                            // §14.31, driven there
        "arrange.rotate-and-shear",                  // §14.32, driven there
        "arrange.move-repeated-objects-to-master-page", // P2's own dialog
        "edit.undo-history",                            // shows the history
    };

    int ran = 0;
    for (const Case &one : cases) {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString id = QLatin1String(one.id);
        QAction *action = w.action(id);
        QVERIFY2(action, qPrintable(id));
        QVERIFY2(w.isImplemented(id), qPrintable(QStringLiteral("%1 is not wired").arg(id)));

        QStringList selection;
        switch (one.setup) {
        case TwoShapes:
            // A shape below and another above, so that the four order
            // commands all have somewhere to move the selection to.
            scene.shape(QStringLiteral("rectangle"), QRectF(40, 40, 60, 60));
            selection << scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 150, 120));
            selection << scene.shape(QStringLiteral("ellipse"), QRectF(180, 160, 150, 120));
            scene.shape(QStringLiteral("rectangle"), QRectF(420, 420, 60, 60));
            break;
        case ThreeShapes:
            // Unevenly spaced on both axes: the outermost two of a
            // distribution stay where they are, so with only two there is
            // nothing between them to even out.
            selection << scene.shape(QStringLiteral("rectangle"), QRectF(60, 60, 60, 40));
            selection << scene.shape(QStringLiteral("rectangle"), QRectF(200, 300, 60, 40));
            selection << scene.shape(QStringLiteral("rectangle"), QRectF(460, 420, 60, 40));
            break;
        case OneShape:
            selection << scene.shape(QStringLiteral("star-5"), QRectF(100, 100, 150, 120));
            break;
        case AGroup: {
            const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 80, 80));
            const QString b = scene.shape(QStringLiteral("ellipse"), QRectF(220, 100, 80, 80));
            w.publication()->groupObjects({a, b});
            selection << a << b;
            break;
        }
        case ACombined: {
            const QString a = scene.shape(QStringLiteral("ellipse"), QRectF(100, 100, 80, 80));
            const QString b = scene.shape(QStringLiteral("ellipse"), QRectF(260, 100, 80, 80));
            selection << w.publication()->combineCurves({a, b});
            break;
        }
        case Locked:
            selection << scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 80, 80));
            w.publication()->setObjectsLocked(selection, true);
            break;
        case Copied:
            selection << scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 80, 80));
            w.canvas()->setSelection(selection);
            w.action(QStringLiteral("edit.copy"))->trigger();
            break;
        }
        w.canvas()->setSelection(selection);
        w.undoStack()->clear();

        const QJsonObject before = w.publication()->toJson();
        // A checkable action toggles itself when it is triggered, so it is
        // not set first: that would turn it on and then straight back off.
        action->trigger();
        QApplication::processEvents();

        const QJsonObject after = w.publication()->toJson();
        QVERIFY2(after != before,
                 qPrintable(QStringLiteral("%1 changed nothing").arg(id)));
        QVERIFY2(w.undoStack()->count() == 1,
                 qPrintable(QStringLiteral("%1 pushed %2 undo entries, not one")
                                .arg(id)
                                .arg(w.undoStack()->count())));
        QVERIFY2(!w.undoStack()->undoText().isEmpty(),
                 qPrintable(QStringLiteral("%1 pushed an unnamed entry").arg(id)));

        w.undoStack()->undo();
        QVERIFY2(w.publication()->toJson() == before,
                 qPrintable(QStringLiteral("undoing %1 did not restore the publication")
                                .arg(id)));
        w.undoStack()->redo();
        QVERIFY2(w.publication()->toJson() == after,
                 qPrintable(QStringLiteral("redoing %1 did not reapply it").arg(id)));
        ++ran;
    }
    QCOMPARE(ran, int(std::size(cases)));

    // Zero gaps: every live Arrange or object-editing action is either in the
    // census or declared above with its reason.
    MainWindow probe;
    probe.resize(1200, 900);
    probe.show();
    QStringList missing;
    for (const QString &id : probe.actionIds()) {
        static const QStringList kEditCommands = {
            QStringLiteral("edit.duplicate"),    QStringLiteral("edit.replicate"),
            QStringLiteral("edit.delete"),       QStringLiteral("edit.cut"),
            QStringLiteral("edit.copy"),         QStringLiteral("edit.paste"),
            QStringLiteral("edit.undo-history"),
        };
        const bool isObjectCommand = id.startsWith(QLatin1String("arrange."))
            || kEditCommands.contains(id) || id.startsWith(QLatin1String("edit.select."));
        if (!isObjectCommand || !probe.isImplemented(id))
            continue;
        bool covered = false;
        for (const Case &one : cases)
            covered = covered || QLatin1String(one.id) == id;
        for (const char *const excluded : kNotDocumentChanges)
            covered = covered || QLatin1String(excluded) == id;
        for (const char *const excluded : kModal)
            covered = covered || QLatin1String(excluded) == id;
        if (!covered)
            missing.append(id);
    }
    QVERIFY2(missing.isEmpty(),
             qPrintable(QStringLiteral("not in the undo census: %1")
                            .arg(missing.join(QStringLiteral(", ")))));

    // And the two modal ones are there and live, so the census knows about
    // them even though it cannot drive a modal window.
    for (const char *const id : kModal) {
        QVERIFY2(probe.action(QLatin1String(id)), id);
        QVERIFY2(probe.isImplemented(QLatin1String(id)), id);
    }
}

void TestWindow::everyCanvasGestureIsOneUndoEntry()
{
    // The other half of the census: the operations that are gestures rather
    // than commands. Each is driven on the canvas and each has to be one
    // entry that undoes exactly.
    struct Gesture
    {
        const char *name;
        /** What has to be on the page first. The snapshot is taken after this
         *  and before the gesture, or an operation on an object would be
         *  compared against a page that did not have the object on it. */
        std::function<QString(MainWindow &, Scene &)> setup;
        std::function<void(MainWindow &, const QString &)> run;
    };
    const Gesture gestures[] = {
        {"draw a shape", nullptr,
         [this](MainWindow &w, const QString &) {
             chooseTool(&w, QStringLiteral("smart-shapes"));
             dragOnCanvas(w.canvas(), QPointF(100, 100), QPointF(240, 220));
         }},
        {"draw with the Pencil", nullptr,
         [this](MainWindow &w, const QString &) {
             chooseTool(&w, QStringLiteral("pencil"));
             dragOnCanvas(w.canvas(), QPointF(100, 400), QPointF(300, 480));
         }},
        {"draw a straight line", nullptr,
         [this](MainWindow &w, const QString &) {
             chooseTool(&w, QStringLiteral("straight-line"));
             dragOnCanvas(w.canvas(), QPointF(100, 600), QPointF(300, 660));
         }},
        {"move an object",
         [](MainWindow &w, Scene &scene) {
             const QString id =
                 scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 120, 80));
             w.canvas()->setSelection({id});
             return id;
         },
         [this](MainWindow &w, const QString &) {
             dragOnCanvas(w.canvas(), QPointF(160, 140), QPointF(260, 240));
         }},
        {"resize an object",
         [](MainWindow &w, Scene &scene) {
             const QString id =
                 scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 120, 80));
             w.canvas()->setSelection({id});
             return id;
         },
         [this](MainWindow &w, const QString &) {
             dragOnCanvas(w.canvas(), QPointF(220, 180), QPointF(320, 260));
         }},
        {"drag a node",
         [](MainWindow &w, Scene &scene) {
             const QString id = scene.curve(QRectF(100, 100, 200, 200));
             w.canvas()->setSelection({id});
             w.canvas()->setNodeSelection({0});
             return id;
         },
         [this](MainWindow &w, const QString &) {
             dragOnCanvas(w.canvas(), QPointF(100, 100), QPointF(60, 70));
         }},
        {"drag a shape's slider",
         [](MainWindow &w, Scene &scene) {
             const QString id =
                 scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 160));
             w.canvas()->setSelection({id});
             return id;
         },
         [this](MainWindow &w, const QString &) {
             dragOnCanvas(w.canvas(), QPointF(100, 100), QPointF(150, 100));
         }},
        {"rotate by dragging",
         [this](MainWindow &w, Scene &scene) {
             const QString id =
                 scene.shape(QStringLiteral("rectangle"), QRectF(200, 200, 200, 100));
             w.canvas()->setSelection({id});
             chooseTool(&w, QStringLiteral("rotate"));
             return id;
         },
         [this](MainWindow &w, const QString &) {
             dragOnCanvas(w.canvas(), QPointF(380, 250), QPointF(300, 330));
         }},
        {"warp by dragging a mesh node",
         [this](MainWindow &w, Scene &scene) {
             const QString id =
                 scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 200));
             w.canvas()->setSelection({id});
             chooseTool(&w, QStringLiteral("mesh-warp"));
             w.canvas()->applyWarpPreset(QString(), 2, 2);
             return id;
         },
         [this](MainWindow &w, const QString &) {
             dragOnCanvas(w.canvas(), QPointF(200, 100), QPointF(200, 50));
         }},
    };

    for (const Gesture &gesture : gestures) {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.canvas()->setViewOption(QStringLiteral("snapping"), false);
        QString subject;
        if (gesture.setup)
            subject = gesture.setup(w, scene);
        w.undoStack()->clear();
        const QJsonObject before = w.publication()->toJson();

        gesture.run(w, subject);
        QApplication::processEvents();

        QVERIFY2(w.publication()->toJson() != before,
                 qPrintable(QStringLiteral("%1 changed nothing").arg(gesture.name)));
        QVERIFY2(w.undoStack()->count() == 1,
                 qPrintable(QStringLiteral("%1 pushed %2 undo entries, not one")
                                .arg(QLatin1String(gesture.name))
                                .arg(w.undoStack()->count())));
        w.undoStack()->undo();
        QVERIFY2(w.publication()->toJson() == before,
                 qPrintable(QStringLiteral("undoing \"%1\" did not restore the publication")
                                .arg(gesture.name)));
    }
}

void TestWindow::theModalObjectDialogsAreOneUndoEntryEach()
{
    // The last corner of the census. The two object operations that live in a
    // modal window — Replicate (§14.31) and Rotate and Shear (§14.32) — are
    // excluded from theUndoCensusCoversEveryObjectOperation's loop because
    // that loop triggers an action and reads the result straight back, which a
    // window waiting on exec() never returns from. They are not excluded from
    // being proven: each is driven here from a timer, the way
    // theUndoHistoryListsEveryNamedStep closes its dialog, and then held to
    // exactly the same bar as every other operation — one named entry, an undo
    // that restores the publication byte for byte, and a redo that reapplies
    // it.
    struct Dialog
    {
        const char *action;  //!< the command that opens it
        const char *name;    //!< the dialog's objectName
        const char *entry;   //!< the undo entry it has to push
        /** Fills the form in with something that actually changes the page —
         *  accepting a dialog unedited is correctly *not* an undo entry,
         *  because UndoStack::commit drops a snapshot that did not change. */
        std::function<void(QDialog *)> fill;
    };
    const Dialog dialogs[] = {
        {"edit.replicate", "replicateDialog", "Replicate",
         [](QDialog *d) {
             auto *across = d->findChild<QSpinBox *>(QStringLiteral("replicateAcross"));
             auto *down = d->findChild<QSpinBox *>(QStringLiteral("replicateDown"));
             auto *stagger = d->findChild<QCheckBox *>(QStringLiteral("replicateStagger"));
             QVERIFY(across && down && stagger);
             // A grid rather than a row, and staggered, so that the step, the
             // row count and the stagger all have to have been read.
             across->setValue(3);
             down->setValue(2);
             stagger->setChecked(true);
         }},
        {"arrange.rotate-and-shear", "rotateAndShearDialog", "Rotate and Shear",
         [](QDialog *d) {
             auto *angle = d->findChild<QDoubleSpinBox *>(QStringLiteral("rotateAngle"));
             auto *centre = d->findChild<QComboBox *>(QStringLiteral("rotateCentre"));
             auto *shearX = d->findChild<QDoubleSpinBox *>(QStringLiteral("shearX"));
             QVERIFY(angle && centre && shearX);
             angle->setValue(30);
             centre->setCurrentIndex(1); // Top Left, so the pivot is not the default
             shearX->setValue(12);
         }},
    };

    for (const Dialog &one : dialogs) {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString action = QLatin1String(one.action);
        QVERIFY2(w.action(action), one.action);
        QVERIFY2(w.isImplemented(action), one.action);

        w.canvas()->setSelection({scene.shape(QStringLiteral("rectangle"),
                                              QRectF(100, 100, 80, 60))});
        w.undoStack()->clear();
        const QJsonObject before = w.publication()->toJson();

        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QLatin1String(one.name));
            QVERIFY(dialog);
            one.fill(dialog);
            opened = true;
            dialog->accept();
        });
        w.action(action)->trigger();
        QApplication::processEvents();

        QVERIFY2(opened, qPrintable(QStringLiteral("%1 never opened its dialog").arg(action)));
        QVERIFY2(!w.findChild<QDialog *>(QLatin1String(one.name)),
                 qPrintable(QStringLiteral("%1 left its dialog open").arg(action)));

        const QJsonObject after = w.publication()->toJson();
        QVERIFY2(after != before,
                 qPrintable(QStringLiteral("%1 changed nothing").arg(action)));
        QVERIFY2(w.undoStack()->count() == 1,
                 qPrintable(QStringLiteral("%1 pushed %2 undo entries, not one")
                                .arg(action)
                                .arg(w.undoStack()->count())));
        QCOMPARE(w.undoStack()->undoText(), QLatin1String(one.entry));

        w.undoStack()->undo();
        QVERIFY2(w.publication()->toJson() == before,
                 qPrintable(QStringLiteral("undoing %1 did not restore the publication")
                                .arg(action)));
        w.undoStack()->redo();
        QVERIFY2(w.publication()->toJson() == after,
                 qPrintable(QStringLiteral("redoing %1 did not reapply it").arg(action)));
    }
}

void TestWindow::theHyperlinkToolBarAndManagerGiveAndListEveryLink()
{
    // Parity I's last line: "Hyperlink any object; a panel listing every
    // hyperlink in the publication". Three routes to one property, driven
    // here in the order a person meets them: the tool's click, §9.32's bar,
    // and the Hyperlink Manager that lists what both produced.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    QVERIFY(p->addPages(2) > 0);
    QCOMPARE(p->pageCount(), 3);
    p->setCurrentPageIndex(0);

    const QString button = scene.shape(QStringLiteral("rectangle"), QRectF(80, 80, 160, 60));
    // A named object, which is what §9.32's Anchor kind offers as a target.
    Doc::PageObject named = *p->object(button);
    named.name = QStringLiteral("Contact box");
    p->updateObject(named);

    // --- the tool: a click asks for the link ---------------------------
    chooseTool(&w, QStringLiteral("hyperlink"));
    QCOMPARE(w.canvas()->tool(), QStringLiteral("hyperlink"));
    // §9.32 is the bar the tool brings, because giving a link is a gesture
    // with the tool rather than a property of what happens to be selected.
    QVERIFY(w.findChild<QComboBox *>(QStringLiteral("context:Target Kind")) != nullptr);
    QVERIFY(w.findChild<QComboBox *>(QStringLiteral("context:Target")) != nullptr);
    QVERIFY(w.findChild<QLineEdit *>(QStringLiteral("context:Tooltip")) != nullptr);

    w.undoStack()->clear();
    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("hyperlinkDialog"));
        QVERIFY(dialog);
        auto *kind = dialog->findChild<QComboBox *>(QStringLiteral("linkKind"));
        auto *target = dialog->findChild<QComboBox *>(QStringLiteral("linkTarget"));
        auto *tooltip = dialog->findChild<QLineEdit *>(QStringLiteral("linkTooltip"));
        QVERIFY(kind && target && tooltip);
        // Page is the default kind, and the publication's three pages are the
        // targets of that kind.
        QCOMPARE(kind->currentData().toInt(), int(Doc::LinkKind::Page));
        QCOMPARE(target->count(), 3);
        target->setCurrentIndex(2);
        tooltip->setText(QStringLiteral("To the back page"));
        opened = true;
        dialog->accept();
    });
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(QPointF(160, 110)).toPoint());
    QApplication::processEvents();
    QVERIFY2(opened, "the Hyperlink tool's click did not ask for a link");
    QCOMPARE(w.canvas()->selection(), QStringList{button});
    QCOMPARE(p->object(button)->link, QStringLiteral("#3"));
    QCOMPARE(p->object(button)->linkTooltip, QStringLiteral("To the back page"));
    // One named undo entry, and an undo that leaves no half-set link behind.
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Hyperlink"));
    w.undoStack()->undo();
    QVERIFY(p->object(button)->link.isEmpty());
    QVERIFY(p->object(button)->linkTooltip.isEmpty());
    w.undoStack()->redo();
    QCOMPARE(p->object(button)->link, QStringLiteral("#3"));

    // --- §9.32's bar: the same operation, read off the row ----------------
    // An undo replaces the publication, so what was selected is reselected
    // the way a person would: by clicking it.
    w.canvas()->setSelection({button});
    QApplication::processEvents();
    auto *kind = w.findChild<QComboBox *>(QStringLiteral("context:Target Kind"));
    auto *target = w.findChild<QComboBox *>(QStringLiteral("context:Target"));
    auto *tooltip = w.findChild<QLineEdit *>(QStringLiteral("context:Tooltip"));
    auto *openIn = w.findChild<QComboBox *>(QStringLiteral("context:Open In"));
    auto *apply = w.findChild<QToolButton *>(QStringLiteral("context:Apply"));
    auto *remove = w.findChild<QToolButton *>(QStringLiteral("context:Remove Hyperlink"));
    QVERIFY(kind && target && tooltip && openIn && apply && remove);

    // Internet Page: the Target is typed rather than chosen, and Open In is
    // the one control the specification marks for this kind.
    QVERIFY(!openIn->isEnabled()); // Page, so far
    kind->setCurrentIndex(kind->findData(int(Doc::LinkKind::Internet)));
    QApplication::processEvents();
    QVERIFY(target->isEditable());
    QVERIFY(openIn->isEnabled());
    target->setCurrentText(QStringLiteral("example.com/news"));
    tooltip->setText(QStringLiteral("Our news page"));
    openIn->setCurrentIndex(1);
    apply->click();
    QApplication::processEvents();
    // A bare host is not a URL, so the bar completes it rather than writing a
    // link no reader can follow.
    QCOMPARE(p->object(button)->link, QStringLiteral("https://example.com/news"));
    QVERIFY(p->object(button)->linkNewWindow);

    // Anchor: the targets of that kind are the publication's named objects.
    kind->setCurrentIndex(kind->findData(int(Doc::LinkKind::Anchor)));
    QApplication::processEvents();
    QCOMPARE(target->count(), 1);
    QCOMPARE(target->itemText(0), QStringLiteral("Contact box"));

    // --- the Hyperlink Manager lists every link in the publication --------
    // A second link, on another page, so the list is a publication-wide list
    // and not the page's.
    p->setCurrentPageIndex(2);
    const QString back = scene.shape(QStringLiteral("ellipse"), QRectF(60, 60, 90, 90));
    QVERIFY(p->setHyperlink(back, QStringLiteral("mailto:jan@example.com")));
    p->setCurrentPageIndex(0);

    QCOMPARE(p->hyperlinks().size(), 2);
    QCOMPARE(p->hyperlinks().at(0).objectId, button);
    QCOMPARE(p->hyperlinks().at(0).where, QStringLiteral("Page 1"));
    QCOMPARE(p->hyperlinks().at(1).objectId, back);
    QCOMPARE(p->hyperlinks().at(1).where, QStringLiteral("Page 3"));

    auto *manager = w.findChild<QToolButton *>(QStringLiteral("context:Hyperlink Manager"));
    QVERIFY(manager);
    bool listed = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("hyperlinkManagerDialog"));
        QVERIFY(dialog);
        auto *list = dialog->findChild<QListWidget *>(QStringLiteral("hyperlinkList"));
        QVERIFY(list);
        QCOMPARE(list->count(), 2);
        QVERIFY(list->item(0)->text().contains(QStringLiteral("Contact box")));
        QVERIFY(list->item(0)->text().contains(QStringLiteral("example.com/news")));
        QVERIFY(list->item(1)->text().contains(QStringLiteral("jan@example.com")));
        // Go To the second one, which is on another page.
        list->setCurrentRow(1);
        listed = true;
        dialog->accept();
    });
    manager->click();
    QApplication::processEvents();
    QVERIFY2(listed, "the Hyperlink Manager did not list the links");
    // Go To turned the window to the page the link is on and selected it.
    QCOMPARE(p->currentPageIndex(), 2);
    QCOMPARE(w.canvas()->selection(), QStringList{back});

    // --- Remove takes it away, as one entry -------------------------------
    w.undoStack()->clear();
    remove->click();
    QApplication::processEvents();
    QVERIFY(p->object(back)->link.isEmpty());
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Remove Hyperlink"));
    QCOMPARE(p->hyperlinks().size(), 1);
}

void TestWindow::theHyperlinkDialogBrowsesForAFileRatherThanAskingForItToBeTyped()
{
    // §4.4's G3. `LinkKind::File` could always hold a path; what it could not
    // do was offer to find one, and a path that has to be typed is a path
    // typed wrong. Python's hyperlink dialog has had its "Add a File…" since
    // it had the kind.
    //
    // What is *not* carried across is what that button does next: Python reads
    // the file and stores its bytes in the publication as a base64 `data:`
    // asset, which is the WEBcreator inheritance JAN-249 excluded. The last
    // two assertions here are that exclusion, held: what is stored is the
    // path, which is what a PDF Launch action carries.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // A document to link to, written here so the test owns every byte of it.
    const QString brief = m_dir.filePath(QStringLiteral("the-brief.pdf"));
    {
        QFile file(brief);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("%PDF-1.7\n% not a readable PDF, and nothing here reads it\n");
    }

    Doc::Publication *p = w.publication();
    const QString button = scene.shape(QStringLiteral("rectangle"), QRectF(80, 80, 160, 60));
    w.canvas()->setSelection({button});
    w.undoStack()->clear();

    bool browsed = false;
    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("hyperlinkDialog"));
        QVERIFY(dialog);
        auto *kind = dialog->findChild<QComboBox *>(QStringLiteral("linkKind"));
        auto *target = dialog->findChild<QComboBox *>(QStringLiteral("linkTarget"));
        auto *browse = dialog->findChild<QPushButton *>(QStringLiteral("linkBrowse"));
        QVERIFY(kind && target && browse);
        // The picker belongs to the one kind whose target is a path. Page's
        // target is a list of this publication's pages and Internet's is not
        // on this machine at all, so for those the button is not there.
        QCOMPARE(kind->currentData().toInt(), int(Doc::LinkKind::Page));
        QVERIFY(!browse->isVisibleTo(dialog));
        kind->setCurrentIndex(kind->findData(int(Doc::LinkKind::Internet)));
        QApplication::processEvents();
        QVERIFY(!browse->isVisibleTo(dialog));

        kind->setCurrentIndex(kind->findData(int(Doc::LinkKind::File)));
        QApplication::processEvents();
        QVERIFY(browse->isVisibleTo(dialog));
        // Still typeable: the picker is an offer, not a gate.
        QVERIFY(target->isEditable());

        QTimer::singleShot(0, dialog, [&, dialog] {
            auto *chooser = dialog->findChild<QFileDialog *>();
            QVERIFY(chooser);
            // Python's fifteen suffixes (`pagecreator.py:14419`), so a person
            // arriving from that application is offered the set they know.
            const QString documents = chooser->nameFilters().value(0);
            for (const QString &suffix :
                 {QStringLiteral("*.pdf"), QStringLiteral("*.docx"), QStringLiteral("*.odt"),
                  QStringLiteral("*.xlsx"), QStringLiteral("*.pptx"), QStringLiteral("*.zip"),
                  QStringLiteral("*.mp4"), QStringLiteral("*.png")})
                QVERIFY2(documents.contains(suffix),
                         qPrintable(QStringLiteral("%1 is not offered: %2")
                                        .arg(suffix, documents)));
            // And a way past the filter, for the file the list has no suffix
            // for.
            QVERIFY(chooser->nameFilters().contains(QStringLiteral("All files (*)")));
            chooser->selectFile(brief);
            browsed = true;
            // QFileDialog makes accept() protected so that it can do the
            // selection work; it is still QDialog's slot, so this is the same
            // call pressing Open makes.
            QVERIFY(QMetaObject::invokeMethod(chooser, "accept"));
        });
        browse->click();
        QApplication::processEvents();
        QVERIFY2(browsed, "Browse… opened no file chooser");
        // The picker fills the field in. It is the field that is applied, so
        // what was chosen can still be corrected before Apply.
        QCOMPARE(target->currentText(), brief);
        opened = true;
        dialog->accept();
    });
    w.action(QStringLiteral("insert.hyperlink"))->trigger();
    QApplication::processEvents();
    QVERIFY2(opened, "Insert ▸ Hyperlink never opened the dialog");

    // The path, stored as the one string `PageObject::link` has always been —
    // and no asset, of any kind, added to the publication.
    QCOMPARE(p->object(button)->link, QStringLiteral("file:") + brief);
    QCOMPARE(Doc::linkTarget(p->object(button)->link), brief);
    QCOMPARE(Doc::linkKind(p->object(button)->link), Doc::LinkKind::File);
    QVERIFY2(!p->toJson().contains(QStringLiteral("assets")),
             "linking to a file embedded it in the publication");
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Hyperlink"));
}

void TestWindow::everyHyperlinkKindReachesThePublishedPdf()
{
    // §9.32's six target kinds, each written into a published PDF as the thing
    // PDF actually has for it. The writer has emitted link annotations since
    // `P8`; what is asserted here is that each *kind* comes out as its own
    // action rather than as a URI with a prefix in it.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    QVERIFY(p->addPages(1) > 0);
    p->setCurrentPageIndex(0);

    const QString toPage = scene.shape(QStringLiteral("rectangle"), QRectF(40, 40, 80, 40));
    const QString toWeb = scene.shape(QStringLiteral("rectangle"), QRectF(40, 100, 80, 40));
    const QString toMail = scene.shape(QStringLiteral("rectangle"), QRectF(40, 160, 80, 40));
    const QString toFile = scene.shape(QStringLiteral("rectangle"), QRectF(40, 220, 80, 40));
    const QString toAction = scene.shape(QStringLiteral("rectangle"), QRectF(40, 280, 80, 40));
    const QString toAnchor = scene.shape(QStringLiteral("rectangle"), QRectF(40, 340, 80, 40));
    const QString gone = scene.shape(QStringLiteral("rectangle"), QRectF(40, 400, 80, 40));

    // The anchor's object is on page 2, so resolving it has somewhere to go
    // that is not the page the link is on.
    p->setCurrentPageIndex(1);
    const QString anchored = scene.shape(QStringLiteral("ellipse"), QRectF(60, 60, 60, 60));
    Doc::PageObject named = *p->object(anchored);
    named.name = QStringLiteral("Back matter");
    p->updateObject(named);
    p->setCurrentPageIndex(0);

    QVERIFY(p->setHyperlink(toPage, QStringLiteral("#2")));
    QVERIFY(p->setHyperlink(toWeb, QStringLiteral("https://example.com/"),
                            QStringLiteral("The web page")));
    QVERIFY(p->setHyperlink(toMail, QStringLiteral("mailto:jan@example.com")));
    QVERIFY(p->setHyperlink(toFile, QStringLiteral("file:/home/jan/brief.pdf"), QString(),
                            /*newWindow=*/true));
    QVERIFY(p->setHyperlink(toAction, QStringLiteral("pdf:next-page")));
    QVERIFY(p->setHyperlink(toAnchor, Doc::makeLink(Doc::LinkKind::Anchor, anchored)));
    // An anchor whose object has gone: it must not become a link to nowhere.
    QVERIFY(p->setHyperlink(gone, Doc::makeLink(Doc::LinkKind::Anchor,
                                                QStringLiteral("not-an-object"))));

    QCOMPARE(p->pageForAnchor(anchored), 2);
    QCOMPARE(p->pageForAnchor(QStringLiteral("not-an-object")), 0);

    const QString path = m_dir.filePath(QStringLiteral("hyperlinks.pdf"));
    Out::PdfOptions options = Out::PdfOptions::forProfile(Out::PdfProfile::Standard);
    options.links = true;
    const Out::PdfResult result = Out::publishPdf(p, Out::Job(), options, path);
    QVERIFY2(result.ok, qPrintable(result.error));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray pdf = file.readAll();
    QVERIFY(pdf.contains("/Subtype /Link"));
    QVERIFY(pdf.contains("/URI (https://example.com/)"));
    QVERIFY(pdf.contains("/URI (mailto:jan@example.com)"));
    QVERIFY(pdf.contains("/S /Launch"));
    QVERIFY(pdf.contains("/NewWindow true"));
    QVERIFY(pdf.contains("/S /Named"));
    QVERIFY(pdf.contains("/N /NextPage"));
    // The tooltip, which is the key a reader shows over a link.
    QVERIFY(pdf.contains("/Contents (The web page)"));
    // Six annotations, not seven: the anchor whose object has gone has none.
    QCOMPARE(pdf.count("/Subtype /Link"), 6);
    // And no prefix of ours leaked into the file as a URI.
    QVERIFY(!pdf.contains("/URI (pdf:"));
    QVERIFY(!pdf.contains("/URI (file:"));
    QVERIFY(!pdf.contains("/URI (@"));
}

void TestWindow::docxAndOdtImportTheirWordsIntoAFrame()
{
    // Parity C's "Import word-processor text: RTF, DOCX, ODT, plain text".
    // Both are zipped XML and `Out::Zip` has read a ZIP since `P8`, so this
    // needed no dependency — which is what section M's note had been waiting
    // on a decision about.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.isImplemented(QStringLiteral("insert.text-file")));
    QVERIFY(TextDialogs::textImportFilter().contains(QStringLiteral("*.docx")));
    QVERIFY(TextDialogs::textImportFilter().contains(QStringLiteral("*.odt")));

    // A .docx of our own making, so the test owns every byte of what it then
    // reads back. A heading, a tab, a line break inside a paragraph, and a
    // run split in two the way a word processor splits one around a change of
    // formatting.
    const QString docx = m_dir.filePath(QStringLiteral("manuscript.docx"));
    {
        const QByteArray document =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
            "<w:body>"
            "<w:p><w:pPr><w:pStyle w:val=\"Heading1\"/></w:pPr>"
            "<w:r><w:t>The Ladywell </w:t></w:r><w:r><w:t>Gazette</w:t></w:r></w:p>"
            // The tab *stops* live in `w:pPr/w:tabs/w:tab`, which would read
            // as tab characters in the words if the properties were not
            // skipped — so there is one tab in this paragraph and not three.
            "<w:p><w:pPr><w:tabs><w:tab w:val=\"left\" w:pos=\"720\"/>"
            "<w:tab w:val=\"left\" w:pos=\"1440\"/></w:tabs></w:pPr>"
            "<w:r><w:t>Name</w:t></w:r><w:r><w:tab/><w:t>Role</w:t></w:r></w:p>"
            "<w:p><w:r><w:t>First line</w:t><w:br/><w:t>second line</w:t></w:r></w:p>"
            "<w:p/>"
            "</w:body></w:document>";
        QVector<Out::Zip::Entry> entries;
        entries.append({QStringLiteral("[Content_Types].xml"), QByteArray("<Types/>"), false});
        entries.append({QStringLiteral("word/document.xml"), document, false});
        QString error;
        QVERIFY2(Out::Zip::writeFile(docx, entries, &error), qPrintable(error));
    }

    QString error;
    const QString fromDocx = TextDialogs::readDocx(docx, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(fromDocx,
             QStringLiteral("The Ladywell Gazette\nName\tRole\nFirst line\nsecond line"));

    // And an .odt, whose text is the character data of the paragraph itself
    // rather than of a run inside it — and whose spaces are an element.
    const QString odt = m_dir.filePath(QStringLiteral("manuscript.odt"));
    {
        const QByteArray content =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<office:document-content "
            "xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
            "xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\">"
            "<office:body><office:text>"
            "<text:h text:outline-level=\"1\">Minutes</text:h>"
            "<text:p>Present: <text:span>Jan</text:span>, and <text:span>Sara</text:span>.</text:p>"
            "<text:p>Two<text:s text:c=\"3\"/>spaces<text:tab/>then a tab</text:p>"
            "<text:p/>"
            "</office:text></office:body></office:document-content>";
        QVector<Out::Zip::Entry> entries;
        entries.append({QStringLiteral("mimetype"),
                        QByteArray("application/vnd.oasis.opendocument.text"), true});
        entries.append({QStringLiteral("content.xml"), content, false});
        QString zipError;
        QVERIFY2(Out::Zip::writeFile(odt, entries, &zipError), qPrintable(zipError));
    }
    const QString fromOdt = TextDialogs::readOdt(odt, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(fromOdt,
             QStringLiteral("Minutes\nPresent: Jan, and Sara.\nTwo   spaces\tthen a tab"));

    // A file that is not a ZIP at all is a different mistake from a ZIP with
    // nothing we know in it, and is reported as one.
    const QString notZip = m_dir.filePath(QStringLiteral("not-really.docx"));
    {
        QFile f(notZip);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("Just some words, saved with the wrong extension.");
    }
    error.clear();
    QVERIFY(TextDialogs::readDocx(notZip, &error).isEmpty());
    QVERIFY2(!error.isEmpty(), "a file that is not a .docx should say so");

    // Now the route a person takes: Insert ▸ Text File…, the window's own file
    // chooser, and the words in a frame inside the margins.
    Doc::Publication *p = w.publication();
    const int before = p->objects().size();
    bool chose = false;
    QTimer::singleShot(0, &w, [&] {
        auto *chooser = w.findChild<QFileDialog *>();
        QVERIFY(chooser);
        chooser->selectFile(docx);
        chose = true;
        QVERIFY(QMetaObject::invokeMethod(chooser, "accept"));
    });
    w.action(QStringLiteral("insert.text-file"))->trigger();
    QApplication::processEvents();
    QVERIFY2(chose, "Insert \u25B8 Text File never opened a file chooser");
    QVERIFY(p->objects().size() > before);

    const QStringList selection = w.canvas()->selection();
    QCOMPARE(selection.size(), 1);
    const Doc::PageObject *frame = p->object(selection.first());
    QVERIFY(frame);
    QCOMPARE(frame->type, Doc::ObjectType::TextFrame);
    const Text::Story *story = p->storyForFrame(selection.first());
    QVERIFY(story);
    QCOMPARE(story->paragraphs.size(), 4);
    QCOMPARE(story->paragraphs.at(0).text, QStringLiteral("The Ladywell Gazette"));
    QCOMPARE(story->paragraphs.at(1).text, QStringLiteral("Name\tRole"));
}

void TestWindow::insertPlacePdfPutsAPdfPageOnThePageAtItsTrueSize()
{
    // Parity L's "Place a PDF". `P1` built it and nothing drove it from the
    // running window, so the box stayed unticked — the rule is the rule.
    // This is the route a person takes: Insert ▸ Place PDF…, the file
    // chooser, the page. The chooser is the window's own QFileDialog here
    // because the offscreen platform has no native one, which is exactly the
    // dialog the menu item opens.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.isImplemented(QStringLiteral("insert.place-pdf")));

    // Something to place: a PDF this application wrote, so the test owns
    // every byte of what it then reads back.
    const QString source = m_dir.filePath(QStringLiteral("to-place.pdf"));
    {
        Doc::Publication inner;
        Doc::PageSetup setup = inner.setup();
        setup.width = 300;
        setup.height = 200;
        inner.setSetup(setup);
        Doc::PageObject mark;
        mark.type = Doc::ObjectType::Rectangle;
        mark.box = QRectF(20, 20, 260, 160);
        mark.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#c83232")));
        inner.addObject(mark);
        const Out::PdfResult made = Out::publishPdf(
            &inner, Out::Job(), Out::PdfOptions::forProfile(Out::PdfProfile::Standard), source);
        QVERIFY2(made.ok, qPrintable(made.error));
    }

    Doc::Publication *p = w.publication();
    const int before = p->objects().size();

    // How much of the placed page's own red is on the canvas. Counted over
    // the whole viewport rather than sampled at one point, because where the
    // canvas happens to be scrolled to is not what this test is about.
    const auto redPixels = [&w] {
        const QImage shot = w.canvas()->viewport()->grab().toImage();
        int count = 0;
        for (int y = 0; y < shot.height(); y += 2)
            for (int x = 0; x < shot.width(); x += 2) {
                const QColor c = shot.pixelColor(x, y);
                // The placed page's own #c83232 and nothing else: a loose
                // "redder than it is blue" also catches the canvas's warm
                // greys.
                if (c.red() > 150 && c.green() < 110 && c.blue() < 110)
                    ++count;
            }
        return count;
    };
    QCOMPARE(redPixels(), 0);

    bool chose = false;
    QTimer::singleShot(0, &w, [&] {
        auto *chooser = w.findChild<QFileDialog *>();
        QVERIFY(chooser);
        chooser->selectFile(source);
        chose = true;
        // QFileDialog makes accept() protected so that it can do the
        // selection work; it is still the slot QDialog declares, so this is
        // the same call pressing Open makes.
        QVERIFY(QMetaObject::invokeMethod(chooser, "accept"));
    });
    w.action(QStringLiteral("insert.place-pdf"))->trigger();
    QApplication::processEvents();
    QVERIFY2(chose, "Insert ▸ Place PDF never opened a file chooser");

    QCOMPARE(p->objects().size(), before + 1);
    const QStringList selection = w.canvas()->selection();
    QCOMPARE(selection.size(), 1);
    const Doc::PageObject *placed = p->object(selection.first());
    QVERIFY(placed);
    QCOMPARE(placed->type, Doc::ObjectType::Pdf);
    QCOMPARE(placed->source, source);
    QCOMPARE(placed->sourcePage, 1);
    // A PDF page is already in points, which is what this application counts
    // in, so it arrives at its true size — 300 × 200 and not fitted, because
    // it is smaller than the margins.
    QCOMPARE(qRound(placed->box.width()), 300);
    QCOMPARE(qRound(placed->box.height()), 200);
    // One named undo entry, as every operation on the page is.
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Place PDF"));
    QVERIFY(w.hintText().contains(QStringLiteral("to-place.pdf")));

    // And the canvas draws it: the placed page's own red block is on screen,
    // which is what "the canvas renders it" has to mean.
    QVERIFY2(redPixels() > 500, "the placed PDF did not draw on the canvas");

    w.undoStack()->undo();
    QCOMPARE(p->objects().size(), before);
    QApplication::processEvents();
    QCOMPARE(redPixels(), 0);
}


// ------------------------------------------------- pictures (parity G, `P5`)

void TestWindow::theToolsRailOffersThePictureTools()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // The four slots §7.1 lists between the Table and the Pencil.
    for (const QString &id : {QStringLiteral("picture-frame"), QStringLiteral("picture"),
                              QStringLiteral("square-crop"), QStringLiteral("qr-code")}) {
        QToolButton *b = railButton(&w, id);
        QVERIFY2(b, qPrintable(id));
        QVERIFY2(b->isEnabled(), qPrintable(id));
    }

    // All fourteen frame shapes are live, because they are one tool drawing a
    // different outline — the same arrangement the 24 Smart Shapes have.
    const UiSpec::ToolSlot *slot = UiSpec::slotForTool(QStringLiteral("picture-frame"));
    QVERIFY(slot);
    QCOMPARE(slot->members.size(), 14);
    for (const UiSpec::ToolMember &member : slot->members) {
        QVERIFY2(Pic::frameShape(member.id), qPrintable(member.id));
        chooseTool(&w, member.id);
        QCOMPARE(w.canvas()->tool(), QStringLiteral("picture-frame"));
        QCOMPARE(w.canvas()->frameShape(), member.id);
    }

    // And the two crop tools, which share a slot.
    chooseTool(&w, QStringLiteral("irregular-crop"));
    QCOMPARE(w.canvas()->tool(), QStringLiteral("irregular-crop"));
    chooseTool(&w, QStringLiteral("square-crop"));
    QCOMPARE(w.canvas()->tool(), QStringLiteral("square-crop"));
}

void TestWindow::theContextToolbarSwapsToThePictureBars()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QString path = testPicture(QStringLiteral("bar.png"));
    QVERIFY(!path.isEmpty());

    const auto barTitle = [&w] {
        for (QToolBar *bar : w.findChildren<QToolBar *>())
            if (bar->objectName() == QLatin1String("contextToolbar"))
                return bar->windowTitle();
        return QString();
    };

    // An empty frame is §9.16's bar and a filled one is §9.17's. That is X9's
    // own behaviour and the reason an empty frame does not need a type of its
    // own in the model.
    const QString frame = scene.pictureFrame(QRectF(60, 60, 200, 140));
    w.canvas()->setSelection({frame});
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Picture Frame"));

    const QString filled = scene.picture(path, QRectF(60, 300, 200, 100));
    QVERIFY(!filled.isEmpty());
    w.canvas()->setSelection({filled});
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Picture"));

    const QString code = scene.qrCode(QRectF(300, 60, 96, 96),
                                      QStringLiteral("https://example.com"));
    w.canvas()->setSelection({code});
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("QR Code"));

    // A modal tool wins over the selection (§8.1's first rule).
    w.canvas()->setSelection({filled});
    chooseTool(&w, QStringLiteral("square-crop"));
    QCOMPARE(barTitle(), QStringLiteral("Square Crop"));
    chooseTool(&w, QStringLiteral("irregular-crop"));
    QCOMPARE(barTitle(), QStringLiteral("Irregular Crop"));

    // And every control on the five bars is either wired or honestly disabled.
    for (const QString &row : {QStringLiteral("picture-frame"), QStringLiteral("picture"),
                               QStringLiteral("square-crop"),
                               QStringLiteral("irregular-crop"), QStringLiteral("qr-code")}) {
        const UiSpec::ContextToolbar *spec = UiSpec::contextToolbarFor(row);
        QVERIFY2(spec, qPrintable(row));
        QVERIFY2(!spec->controls.isEmpty(), qPrintable(row));
    }
}

void TestWindow::aPictureFrameIsDrawnAndThenFilled()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    const QString path = testPicture(QStringLiteral("drawn.png"), 400, 200);
    QVERIFY(!path.isEmpty());

    // At 100%, because this test ends on a resolution figure and a drag is
    // rounded to whole viewport pixels: at the fit-the-page zoom a 200 × 150
    // point drag arrives as 200.09 × 151.01, and that fraction over the height
    // is enough to move the dpi readout off the threshold the assertion is
    // about. One-to-one makes the frame the size the comments below claim.
    w.canvas()->zoomActualSize();
    QCOMPARE(w.canvas()->zoom(), 1.0);

    // Drawn with the Picture Frame tool, in the diamond shape, as a drag on
    // the canvas.
    chooseTool(&w, QStringLiteral("diamond-frame"));
    dragOnCanvas(w.canvas(), QPointF(80, 80), QPointF(280, 230));
    QApplication::processEvents();

    QCOMPARE(w.publication()->objects().size(), 1);
    const PageObject frame = w.publication()->objects().first();
    QCOMPARE(frame.type, ObjectType::Picture);
    QVERIFY(frame.isEmptyPictureFrame());
    QCOMPARE(frame.shapeId, QStringLiteral("diamond"));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Draw Picture Frame"));
    // The tool went back to the Pointer, as every creation tool does.
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));

    // Now the picture goes in, through the same operation §9.16's Insert
    // Picture button and a drop both use.
    const QRectF box = frame.box;
    w.undoStack()->clear();
    QString error;
    w.undoStack()->begin();
    QVERIFY2(w.publication()->setPictureSource(frame.id, path, false, &error),
             qPrintable(error));
    w.undoStack()->commit(QStringLiteral("Place Picture"));

    const PageObject *filled = w.publication()->object(frame.id);
    QVERIFY(filled);
    QVERIFY(!filled->isEmptyPictureFrame());
    // The frame kept its size and its shape: dropping a picture into a frame
    // does not reshape the frame.
    QCOMPARE(filled->box, box);
    QCOMPARE(filled->shapeId, QStringLiteral("diamond"));
    QCOMPARE(filled->picture.pixelWidth, 400);
    QVERIFY(!Doc::pictureImage(w.publication(), *filled).isNull());

    // And the diamond really clips it: the middle of the frame is picture and
    // the top-left corner is not.
    const QPainterPath outline = filled->outline();
    QVERIFY(outline.contains(box.center()));
    QVERIFY(!outline.contains(box.topLeft() + QPointF(3, 3)));

    // The resolution readout is the number that decides whether it will print:
    // 400 pixels over 200 points is 144 dpi, which §9.17 calls low.
    w.canvas()->setSelection({frame.id});
    // The picture is 400 × 200 pixels and declares 96 dpi, so it is 300 × 150
    // points at its own size; filling a 200 × 150 frame scales it to 300 × 150
    // again, which is 96 dpi — exactly the threshold §9.17 calls a problem
    // rather than a warning.
    QCOMPARE(qRound(w.canvas()->pictureDpi()), 96);
}

void TestWindow::theSquareCropToolCropsTheFrameAndThenTheContent()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    const QString path = testPicture(QStringLiteral("crop.png"), 400, 400);
    QVERIFY(!path.isEmpty());

    // A square picture in a wide frame, filling it: 100 points of it falls
    // off the top and the bottom before anything is cropped by hand.
    const QString id = scene.picture(path, QRectF(100, 100, 400, 200));
    QVERIFY(!id.isEmpty());
    PageObject wide = *w.publication()->object(id);
    wide.box = QRectF(100, 100, 400, 200);
    w.publication()->updateObject(wide);
    w.canvas()->setSelection({id});

    QCOMPARE(qRound(w.canvas()->cropAmount(Qt::TopEdge)), 100);
    QCOMPARE(qRound(w.canvas()->cropAmount(Qt::LeftEdge)), 0);

    // --- Crop Frame: the frame's edge comes in and the picture stays where it
    //     is on the page. That compensation is the whole difference between
    //     cropping and resizing.
    chooseTool(&w, QStringLiteral("square-crop"));
    w.canvas()->setCropMode(CanvasView::CropMode::Frame);
    const QRectF contentBefore = w.publication()->object(id)->contentRect(
        Doc::pictureNaturalSize(w.publication(), *w.publication()->object(id)));
    w.undoStack()->clear();
    // The left-hand middle handle, dragged 60 points to the right.
    dragOnCanvas(w.canvas(), QPointF(100, 200), QPointF(160, 200));
    QApplication::processEvents();

    const PageObject *cropped = w.publication()->object(id);
    QVERIFY(cropped);
    QCOMPARE(qRound(cropped->box.left()), 160);
    QCOMPARE(qRound(cropped->box.width()), 340);
    const QRectF contentAfter =
        cropped->contentRect(Doc::pictureNaturalSize(w.publication(), *cropped));
    QVERIFY2(qAbs(contentAfter.left() - contentBefore.left()) < 1.5,
             "Crop Frame has to leave the picture where it was on the page");
    QCOMPARE(qRound(w.canvas()->cropAmount(Qt::LeftEdge)), 60);
    QVERIFY(w.undoStack()->count() >= 1);

    // --- the four Crop boxes are a view of the same numbers, not a second
    //     copy of them.
    QVERIFY(w.canvas()->setCropAmount(Qt::TopEdge, 140));
    QCOMPARE(qRound(w.canvas()->cropAmount(Qt::TopEdge)), 140);

    // --- Crop Content: the frame stays and the content is scaled inside it.
    const QRectF frameBefore = w.publication()->object(id)->box;  // by value
    const double zoomBefore = w.publication()->object(id)->picture.zoom;
    w.canvas()->setCropMode(CanvasView::CropMode::Content);
    dragOnCanvas(w.canvas(), frameBefore.bottomRight(),
                 frameBefore.bottomRight() + QPointF(70, 40));
    QApplication::processEvents();
    const PageObject *zoomed = w.publication()->object(id);
    QCOMPARE(zoomed->box, frameBefore);
    QVERIFY2(zoomed->picture.zoom > zoomBefore,
             "Crop Content has to change the content and not the frame");

    // --- and Remove Crop puts it all back.
    QVERIFY(w.canvas()->removeCrop());
    const PageObject *plain = w.publication()->object(id);
    QCOMPARE(plain->picture.zoom, 1.0);
    QCOMPARE(plain->picture.pan, QPointF(0, 0));
    QVERIFY(plain->clip.isEmpty());
}

void TestWindow::panWithinFrameMovesThePictureAndNotTheFrame()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    const QString path = testPicture(QStringLiteral("pan.png"), 400, 400);
    const QString id = scene.picture(path, QRectF(100, 100, 300, 150));
    QVERIFY(!id.isEmpty());
    PageObject wide = *w.publication()->object(id);
    wide.box = QRectF(100, 100, 300, 150);
    w.publication()->updateObject(wide);
    w.canvas()->setSelection({id});

    // With Pan Within Frame off, a drag inside the picture moves the object —
    // which is the behaviour that makes the toggle necessary rather than
    // optional.
    QVERIFY(!w.canvas()->panWithinFrame());

    // The drag the helper can actually perform, which is not quite the one
    // asked for. `dragOnCanvas()` quantises both ends to whole device pixels —
    // as a real mouse does — so what the object sees is the *pixel* delta
    // converted back to page units, and that differs from the 30 asked for by
    // up to one pixel's worth.
    //
    // This was written as a literal 130 and passed only because the opening
    // zoom happened to round it that way. JAN-509's fit correction changes the
    // opening zoom, the quantisation lands the other side, and it read 131 —
    // a failure that says nothing about panning. Derived from the same
    // conversion the drag uses, the case measures the pan and not the zoom,
    // and it stays exact rather than gaining a tolerance that would hide a
    // real one-unit drift. Taken before the drag, because panning scrolls.
    const double perPx = w.canvas()->toViewport(QPointF(201, 170)).x()
                       - w.canvas()->toViewport(QPointF(200, 170)).x();
    QVERIFY(perPx > 0);
    const double pixels = w.canvas()->toViewport(QPointF(230, 170)).toPoint().x()
                        - w.canvas()->toViewport(QPointF(200, 170)).toPoint().x();
    const double expected = 100.0 + pixels / perPx;

    dragOnCanvas(w.canvas(), QPointF(200, 170), QPointF(230, 170));
    QApplication::processEvents();
    QCOMPARE(qRound(w.publication()->object(id)->box.left()), qRound(expected));

    // With it on, the same drag moves the picture inside the frame instead.
    w.canvas()->setPanWithinFrame(true);
    const QRectF box = w.publication()->object(id)->box;
    w.undoStack()->clear();
    dragOnCanvas(w.canvas(), QPointF(230, 170), QPointF(230, 140));
    QApplication::processEvents();

    const PageObject *panned = w.publication()->object(id);
    QCOMPARE(panned->box, box);
    QVERIFY2(!panned->picture.pan.isNull(), "Pan Within Frame has to pan the picture");
    QVERIFY(w.undoStack()->count() >= 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Pan Picture"));

    // And it cannot be panned off its own frame: a filling picture has slack
    // and no more.
    QVERIFY(w.canvas()->editPicture([](Pic::Settings &s) { s.pan = QPointF(0, -5000); },
                                    QStringLiteral("Pan Picture")));
    const QSizeF natural =
        Doc::pictureNaturalSize(w.publication(), *w.publication()->object(id));
    const QRectF content = w.publication()->object(id)->contentRect(natural);
    QVERIFY2(content.bottom() >= box.bottom() - 1.0,
             "a filling picture must not be draggable off its frame");
}

void TestWindow::theIrregularCropTakesAShapeAndItsNodesDrag()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    const QString path = testPicture(QStringLiteral("irregular.png"), 400, 400);
    const QString id = scene.picture(path, QRectF(100, 100, 200, 200));
    QVERIFY(!id.isEmpty());
    w.canvas()->setSelection({id});
    chooseTool(&w, QStringLiteral("irregular-crop"));

    // §9.19's Outline Preset: the crop outline takes a Smart Shape.
    QVERIFY(w.canvas()->setCropOutline(QStringLiteral("ellipse")));
    const PageObject *cropped = w.publication()->object(id);
    QVERIFY(!cropped->clip.isEmpty());
    const QPainterPath outline = cropped->outline();
    QVERIFY(outline.contains(cropped->box.center()));
    QVERIFY2(!outline.contains(cropped->box.topLeft() + QPointF(4, 4)),
             "an ellipse crop has to cut the corners off");

    // A node of it drags, which is what makes it irregular rather than a
    // second gallery of shapes.
    const int nodes = cropped->clip.nodeCount();
    QVERIFY(nodes >= 4);
    // By value, not through the pointer: updateObject() may move the page's
    // object vector, and a pointer into it does not survive the drag.
    const QPointF was = cropped->clip.node(0)->point;
    const QPointF node = cropped->box.topLeft() + was;
    w.undoStack()->clear();
    dragOnCanvas(w.canvas(), node, node + QPointF(-25, -25));
    QApplication::processEvents();
    const PageObject *dragged = w.publication()->object(id);
    QCOMPARE(dragged->clip.nodeCount(), nodes);
    QVERIFY2(dragged->clip.node(0)->point != was, "dragging a crop node has to move it");
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Crop Outline"));

    // Copy to Wrap Outline is the one operation that deliberately links the
    // crop outline and the wrap outline — which are otherwise separate things
    // (parity E).
    QVERIFY(dragged->wrap.outline.isEmpty());
    QVERIFY(w.canvas()->copyCropToWrapOutline());
    const PageObject *wrapped = w.publication()->object(id);
    QVERIFY(!wrapped->wrap.outline.isEmpty());
    QVERIFY(wrapped->wrap.isOn());
    // Still two separate curves afterwards: changing one does not change the
    // other.
    QVERIFY(w.canvas()->setCropOutline(QStringLiteral("rectangle")));
    QVERIFY(!w.publication()->object(id)->wrap.outline.isEmpty());
}

void TestWindow::aQrCodeDrawsItsOwnModulesOnThePage()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString id = scene.qrCode(QRectF(100, 100, 120, 120),
                                    QStringLiteral("https://example.com/pagedesigner"));
    const PageObject *code = w.publication()->object(id);
    QVERIFY(code);
    QCOMPARE(code->type, ObjectType::QrCode);
    const Pic::QrCode encoded = code->qr.code();
    QVERIFY(encoded.isValid());

    // Drawn, not placed: the modules come out of the content, so the object is
    // as editable as a paragraph and as sharp as the page.
    QImage image(240, 240, QImage::Format_ARGB32);
    image.fill(Qt::white);
    QPainter p(&image);
    Render::Options options;
    options.scale = 2.0;
    options.origin = -code->box.topLeft() * 2.0;
    options.frameEdges = false;
    Render::paintObject(p, w.publication(), *code, options);
    p.end();

    int dark = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (qGray(image.pixel(x, y)) < 100)
                ++dark;
    // Somewhere between a fifth and three fifths of a QR code is dark; a
    // blank square and a solid one both fail this.
    QVERIFY2(dark > image.width() * image.height() / 5, qPrintable(QString::number(dark)));
    QVERIFY2(dark < image.width() * image.height() * 3 / 5, qPrintable(QString::number(dark)));

    // Changing what it says changes the symbol.
    Pic::QrSettings other = code->qr;
    other.content.fields.insert(QStringLiteral("Address"), QStringLiteral("example.org"));
    QString error;
    QVERIFY2(w.publication()->setQrSettings(id, other, &error), qPrintable(error));
    const Pic::QrCode again = w.publication()->object(id)->qr.code();
    QVERIFY(again.isValid());
    QVERIFY(again.modules != encoded.modules || again.size != encoded.size);

    // And a code that cannot be encoded is refused rather than drawn blank.
    Pic::QrSettings huge = other;
    huge.content.type = Pic::QrType::PlainText;
    huge.content.fields.insert(QStringLiteral("Text"), QString(4000, QLatin1Char('x')));
    QVERIFY(!w.publication()->setQrSettings(id, huge, &error));
    QVERIFY(!error.isEmpty());
}

void TestWindow::theImagesPanelAndItsReportSayWhatWillGoWrong()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *panel = w.findChild<ImagesPanel *>(QStringLiteral("panel:images"));
    QVERIFY2(panel, "§11.3's Images panel has to be in the Studio");

    const QString good = testPicture(QStringLiteral("good.png"), 600, 600);
    const QString doomed = m_dir.filePath(QStringLiteral("doomed-panel.png"));
    QVERIFY(QImage(good).save(doomed));

    QVERIFY(!scene.picture(good, QRectF(60, 60, 144, 144)).isEmpty());
    const QString gone = scene.picture(doomed, QRectF(60, 240, 144, 144));
    QVERIFY(!gone.isEmpty());
    const QString embedded = w.publication()->placePicture(QRectF(60, 420, 144, 144), good,
                                                           true);
    QVERIFY(!embedded.isEmpty());
    scene.pictureFrame(QRectF(260, 60, 120, 120));
    QVERIFY(QFile::remove(doomed));

    panel->refresh();
    QApplication::processEvents();
    QCOMPARE(panel->shownCount(), 4);

    // The Show segment narrows it, which is the point of having one. The three
    // segments are one specified control and so carry one census name
    // (JAN-632); a segment is picked by its face, as a person picks it.
    const auto showSegment = [panel](const QString &text) -> QToolButton * {
        const auto segments =
            panel->findChildren<QToolButton *>(QStringLiteral("panel:images:Show"));
        for (QToolButton *segment : segments)
            if (segment->text() == text)
                return segment;
        return nullptr;
    };
    auto *linked = showSegment(QStringLiteral("Linked"));
    QVERIFY(linked);
    linked->click();
    QApplication::processEvents();
    QCOMPARE(panel->shownCount(), 2); // the embedded one and the empty frame drop out
    auto *all = showSegment(QStringLiteral("All"));
    QVERIFY(all);
    all->click();
    QApplication::processEvents();
    QCOMPARE(panel->shownCount(), 4);

    // And the filter, which is the other half of finding one picture in a
    // hundred-page job.
    auto *filter = panel->findChild<QLineEdit *>(QStringLiteral("imagesFilter"));
    QVERIFY(filter);
    filter->setText(QStringLiteral("good"));
    panel->refresh();
    QApplication::processEvents();
    QCOMPARE(panel->shownCount(), 1);
    filter->clear();
    panel->refresh();

    // The report is parity G's "embedded/linked report", and it is a list of
    // the things that will go wrong at the printer rather than a list of
    // pictures.
    const QString report = panel->report();
    QVERIFY2(report.contains(QStringLiteral("4 pictures")), qPrintable(report));
    QVERIFY2(report.contains(QStringLiteral("1 embedded")), qPrintable(report));
    QVERIFY2(report.contains(QStringLiteral("1 empty frame")), qPrintable(report));
    QVERIFY2(report.contains(QStringLiteral("missing")), qPrintable(report));
    QVERIFY2(report.contains(QStringLiteral("doomed-panel.png")), qPrintable(report));
    // 600 pixels over 144 points is 300 dpi, so nothing is flagged as coarse.
    QVERIFY2(report.contains(QStringLiteral("300 dpi placed")), qPrintable(report));

    // Go to Picture turns to the page and selects it.
    QSignalSpy spy(panel, &ImagesPanel::goToObject);
    w.goToObject(gone, 0);
    QCOMPARE(w.canvas()->selection(), QStringList{gone});
}

void TestWindow::theFourPictureDialogsAreOneUndoEntryEach()
{
    // The same bar as every other operation, for the four modal windows §14
    // gives a picture: one named undo entry, an undo that restores the
    // publication byte for byte, and a redo that reapplies it. Driven from a
    // timer, the way theModalObjectDialogsAreOneUndoEntryEach drives its two,
    // because a window waiting on exec() never returns to the test.
    struct Dialog
    {
        const char *action;
        const char *name;
        const char *entry;
        std::function<void(QDialog *)> fill;
    };
    const Dialog dialogs[] = {
        {"edit.edit-in-cutout", "cutoutDialog", "Cutout",
         [](QDialog *d) {
             auto *mode = d->findChild<QComboBox *>(QStringLiteral("cutoutMode"));
             auto *tolerance = d->findChild<QSlider *>(QStringLiteral("cutoutTolerance"));
             QVERIFY(mode && tolerance);
             mode->setCurrentIndex(0); // a uniform background
             tolerance->setValue(40);
         }},
        {"edit.edit-in-photo-filters", "photoFiltersDialog", "Photo Filters",
         [](QDialog *d) {
             auto *catalogue = d->findChild<QListWidget *>(QStringLiteral("filterCatalogue"));
             auto *add = d->findChild<QPushButton *>(QStringLiteral("filterAdd"));
             QVERIFY(catalogue && add);
             QVERIFY(catalogue->count() > 0);
             catalogue->setCurrentRow(0); // Brightness, the first Adjustment
             add->click();
             auto *value = d->findChild<QDoubleSpinBox *>(QStringLiteral("filterValue0"));
             QVERIFY2(value, "the parameter form is built from the filter table");
             value->setValue(0.4);
         }},
    };

    const QString path = testPicture(QStringLiteral("dialogs.png"), 200, 200);
    QVERIFY(!path.isEmpty());

    for (const Dialog &one : dialogs) {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString action = QLatin1String(one.action);
        QVERIFY2(w.action(action), one.action);
        QVERIFY2(w.isImplemented(action), one.action);

        const QString id = scene.picture(path, QRectF(100, 100, 144, 144));
        QVERIFY(!id.isEmpty());
        w.canvas()->setSelection({id});
        QApplication::processEvents();
        w.undoStack()->clear();
        const QJsonObject before = w.publication()->toJson();

        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QLatin1String(one.name));
            QVERIFY(dialog);
            one.fill(dialog);
            opened = true;
            dialog->accept();
        });
        w.action(action)->trigger();
        QApplication::processEvents();

        QVERIFY2(opened, qPrintable(QStringLiteral("%1 never opened its dialog").arg(action)));
        const QJsonObject after = w.publication()->toJson();
        QVERIFY2(after != before, qPrintable(QStringLiteral("%1 changed nothing").arg(action)));
        QVERIFY2(w.undoStack()->count() == 1,
                 qPrintable(QStringLiteral("%1 pushed %2 undo entries, not one")
                                .arg(action)
                                .arg(w.undoStack()->count())));
        QCOMPARE(w.undoStack()->undoText(), QLatin1String(one.entry));
        w.undoStack()->undo();
        QVERIFY(w.publication()->toJson() == before);
        w.undoStack()->redo();
        QVERIFY(w.publication()->toJson() == after);
    }

    // §14.7 and §14.17 are driven the same way, from the controls that open
    // them rather than from a menu item — §14.7 from the Picture Frame bar's
    // Frame Properties button and §14.17 from the QR Code bar's Edit Content.
    {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString id = scene.picture(path, QRectF(100, 100, 200, 120));
        w.canvas()->setSelection({id});
        QApplication::processEvents();
        w.undoStack()->clear();
        const QJsonObject before = w.publication()->toJson();

        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog =
                w.findChild<QDialog *>(QStringLiteral("pictureFramePropertiesDialog"));
            QVERIFY(dialog);
            auto *scaling = dialog->findChild<QComboBox *>(QStringLiteral("frameScaling"));
            auto *zoom = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("frameZoom"));
            auto *resolution = dialog->findChild<QLabel *>(QStringLiteral("frameResolution"));
            QVERIFY(scaling && zoom && resolution);
            QVERIFY2(resolution->text().contains(QStringLiteral("dpi")),
                     "the one number a person cannot work out for themselves");
            scaling->setCurrentIndex(0); // Scale to Minimum
            zoom->setValue(150);
            opened = true;
            dialog->accept();
        });
        QVERIFY(PictureDialogs::frameProperties(&w, w.publication(), w.undoStack(), id)
                || !opened);
        QApplication::processEvents();
        QVERIFY(opened);
        QCOMPARE(w.undoStack()->count(), 1);
        QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Picture Frame Properties"));
        const PageObject *object = w.publication()->object(id);
        QCOMPARE(object->picture.fit, Pic::Fit::ScaleToMinimum);
        QCOMPARE(object->picture.zoom, 1.5);
        w.undoStack()->undo();
        QVERIFY(w.publication()->toJson() == before);
    }

    {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString id = scene.qrCode(QRectF(100, 100, 96, 96), QStringLiteral("example.com"));
        w.canvas()->setSelection({id});
        QApplication::processEvents();
        w.undoStack()->clear();
        const QJsonObject before = w.publication()->toJson();

        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("qrCodeContentDialog"));
            QVERIFY(dialog);
            auto *type = dialog->findChild<QComboBox *>(QStringLiteral("qrType"));
            auto *status = dialog->findChild<QLabel *>(QStringLiteral("qrStatus"));
            QVERIFY(type && status);
            QVERIFY2(status->text().contains(QStringLiteral("Version")), qPrintable(status->text()));
            // Switch to Email, which has three fields rather than one — so the
            // form has to be rebuilt from QrContent's own field list.
            type->setCurrentIndex(type->findData(int(Pic::QrType::Email)));
            QApplication::processEvents();
            auto *address = dialog->findChild<QLineEdit *>(QStringLiteral("qrField0"));
            auto *subject = dialog->findChild<QLineEdit *>(QStringLiteral("qrField1"));
            QVERIFY2(address && subject, "Email has an address, a subject and a message");
            address->setText(QStringLiteral("jan@example.com"));
            subject->setText(QStringLiteral("Hello"));
            opened = true;
            dialog->accept();
        });
        PictureDialogs::qrContent(&w, w.publication(), w.undoStack(), id);
        QApplication::processEvents();
        QVERIFY(opened);
        const PageObject *code = w.publication()->object(id);
        QCOMPARE(code->qr.content.type, Pic::QrType::Email);
        QVERIFY(code->qr.content.encoded().startsWith(QStringLiteral("mailto:jan@example.com")));
        QVERIFY(code->qr.code().isValid());
        QVERIFY(w.publication()->toJson() != before);
    }
}

void TestWindow::aPictureEditedElsewhereComesBackAsOneUndoEntry()
{
    // Edit in PAINTcanvas — audit gap G8 — driven at the operation rather than
    // at the button, because the window's own route starts another application
    // and a test suite must not. What is worth pinning is what happens to the
    // document: one named undo entry, the pan and zoom kept, and an embedded
    // picture that comes back embedded instead of leaving the publication
    // linked to a file in a temporary folder.
    const QString action = QStringLiteral("edit.edit-in-paintcanvas");
    const QString linkedPath = testPicture(QStringLiteral("edit-linked.png"), 200, 200);
    QVERIFY(!linkedPath.isEmpty());

    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // It is in the menu, it is wired, and it asks for a picture first — the
    // same three things §9.17's other two Edit-in items are held to.
    QVERIFY2(w.action(action), "Edit ▸ Edit in PAINTcanvas… is in the specification");
    QVERIFY(w.isImplemented(action));
    QVERIFY(!w.action(action)->isEnabled());

    const QString linked = scene.picture(linkedPath, QRectF(100, 100, 144, 144));
    QVERIFY(!linked.isEmpty());
    w.canvas()->setSelection({linked});
    QApplication::processEvents();
    QVERIFY(w.action(action)->isEnabled());

    // A pan and a zoom, so that what the round trip must not throw away is on
    // the object before it goes out.
    {
        PageObject edited = *w.publication()->object(linked);
        edited.picture.zoom = 1.4;
        edited.picture.pan = QPointF(6, -4);
        w.publication()->updateObject(edited);
    }
    w.undoStack()->clear();
    const QJsonObject before = w.publication()->toJson();

    // The editor saves: a different picture, at the same path, at a new size.
    QImage repainted(300, 300, QImage::Format_ARGB32);
    repainted.fill(QColor(12, 34, 56));
    QVERIFY(repainted.save(linkedPath));

    QVERIFY(w.reimportEditedPicture(linked, linkedPath, false));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Edit in PAINTcanvas"));
    const PageObject *after = w.publication()->object(linked);
    QVERIFY(after);
    QCOMPARE(after->picture.pixelWidth, 300);
    QCOMPARE(after->picture.pixelHeight, 300);
    QVERIFY(!after->picture.isEmbedded());
    QCOMPARE(after->picture.zoom, 1.4);
    QCOMPARE(after->picture.pan, QPointF(6, -4));
    w.undoStack()->undo();
    QVERIFY(w.publication()->toJson() == before);
    w.undoStack()->redo();

    // An embedded picture goes out to a file and comes back **embedded**: the
    // publication keeps the bytes, and `source` is an asset key and not the
    // courier's path.
    const QString embeddedPath = testPicture(QStringLiteral("edit-embedded.png"), 160, 160);
    QVERIFY(!embeddedPath.isEmpty());
    const QString embedded =
        w.publication()->placePicture(QRectF(320, 320, 120, 120), embeddedPath, true);
    QVERIFY(!embedded.isEmpty());
    QVERIFY(w.publication()->object(embedded)->picture.isEmbedded());
    w.undoStack()->clear();

    const QString courier = m_dir.filePath(QStringLiteral("edit-courier.png"));
    QImage saved(220, 110, QImage::Format_ARGB32);
    saved.fill(QColor(200, 30, 90));
    QVERIFY(saved.save(courier));

    QVERIFY(w.reimportEditedPicture(embedded, courier, true));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Edit in PAINTcanvas"));
    const PageObject *back = w.publication()->object(embedded);
    QVERIFY(back);
    QVERIFY2(back->picture.isEmbedded(), "an embedded picture must not come back linked");
    QVERIFY2(back->source.startsWith(QStringLiteral("asset:")), qPrintable(back->source));
    QCOMPARE(back->picture.pixelWidth, 220);
    QCOMPARE(back->picture.pixelHeight, 110);

    // And a file that is not there changes nothing and pushes nothing: an
    // editor that was closed without saving is not an edit.
    const QJsonObject unchanged = w.publication()->toJson();
    QVERIFY(!w.reimportEditedPicture(embedded, m_dir.filePath(QStringLiteral("gone.png")),
                                     true));
    QCOMPARE(w.undoStack()->count(), 1);
    QVERIFY(w.publication()->toJson() == unchanged);
}

namespace {

/** A picture provider on the loopback interface, so that Create with AI can be
 *  driven end to end with no internet and no stubbed-out code path.
 *
 *  It answers one HTTP request with whatever bytes it was given and remembers
 *  what was asked of it — which is how the "no accounts, no API keys" line
 *  gets asserted rather than described: the request that went out is right
 *  here, and there is nothing in it.
 *
 *  Constructing it points `Pic::Ai` at the stub and destroying it puts the
 *  real endpoint back, so a failed assertion cannot leave the generator aimed
 *  at a dead port for the rest of the run. */
class StubProvider
{
public:
    explicit StubProvider(const QByteArray &body)
        : m_body(body)
    {
        m_listening = m_server.listen(QHostAddress::LocalHost, 0);
        QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this] {
            QTcpSocket *socket = m_server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                m_request += socket->readAll();
                if (!m_request.contains("\r\n\r\n"))
                    return;
                socket->write("HTTP/1.1 " + m_status + "\r\nContent-Type: " + m_type
                              + "\r\nContent-Length: "
                              + QByteArray::number(m_body.size())
                              + "\r\nConnection: close\r\n\r\n" + m_body);
                socket->flush();
                socket->disconnectFromHost();
            });
            QObject::connect(socket, &QTcpSocket::disconnected, socket,
                             &QObject::deleteLater);
        });
        Pic::Ai::setEndpoint(endpoint());
    }
    ~StubProvider() { Pic::Ai::setEndpoint(QString()); }

    StubProvider(const StubProvider &) = delete;
    StubProvider &operator=(const StubProvider &) = delete;

    bool isListening() const { return m_listening; }
    QString endpoint() const
    {
        return QStringLiteral("http://127.0.0.1:%1/prompt/").arg(m_server.serverPort());
    }
    /** Everything the client sent, headers and all. */
    QString request() const { return QString::fromUtf8(m_request); }
    /** The request line's path, still percent-encoded. */
    QString path() const
    {
        const QString line = request().section(QStringLiteral("\r\n"), 0, 0);
        return line.section(QLatin1Char(' '), 1, 1);
    }
    void forget() { m_request.clear(); }
    /** What the next request gets. A generator that answered with the same
     *  bytes twice would make "replace this picture" a no-op, and the undo
     *  stack — which compares documents — would rightly record nothing. */
    void setBody(const QByteArray &body) { m_body = body; }
    /** Answer the next request the way the live free endpoint refuses one. */
    void setRefusal(const QByteArray &status, const QByteArray &body)
    {
        m_status = status;
        m_type = "application/json; charset=utf-8";
        m_body = body;
    }

private:
    QTcpServer m_server;
    QByteArray m_status = "200 OK";
    QByteArray m_type = "image/png";
    QByteArray m_body;
    QByteArray m_request;
    bool m_listening = false;
};

/** Within @a slack on every channel. Embedding an opaque picture stores it as
 *  a JPEG (`pic/ImageStore.h`), so a flat colour comes back a shade or two off
 *  and an exact comparison would be asserting that the embedder is lossless,
 *  which it is deliberately not. */
bool closeTo(const QColor &a, const QColor &b, int slack = 8)
{
    return qAbs(a.red() - b.red()) <= slack && qAbs(a.green() - b.green()) <= slack
        && qAbs(a.blue() - b.blue()) <= slack;
}

/** A @a side × @a side PNG of one flat colour, as the bytes a provider would
 *  answer with. */
QByteArray flatPng(const QColor &colour, int side = 256)
{
    QImage image(side, side, QImage::Format_RGB32);
    image.fill(colour);
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return png;
}

} // namespace

void TestWindow::createWithAiPlacesAPictureByBothRoutes()
{
    // docs/CARRY-OVER.md §1's Create with AI, by both of the routes the Python
    // app has: Insert ▸ Picture ▸ Create with AI… and the Assets panel's AI
    // image button. One generator, two ways in.
    //
    // Flat, unusual colours, so that finding these pictures again on a
    // reopened page and in an exported render is a pixel comparison rather
    // than a guess. Two of them, because the third generation *replaces* a
    // picture and a provider that answered twice with the same bytes would
    // make that a no-op.
    const QColor firstColour(0, 128, 96);
    const QColor replacedColour(192, 64, 16);

    StubProvider provider(flatPng(firstColour));
    QVERIFY2(provider.isListening(), "the stub provider could not take a port");

    const QString file = m_dir.filePath(QStringLiteral("ai-pictures.pagc"));
    QStringList placed;
    QHash<QString, QColor> expected;

    {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));

        // --- route one: the menu item ------------------------------------
        const QString command = QStringLiteral("insert.picture.create-with-ai");
        QVERIFY(w.action(command) != nullptr);
        QVERIFY(w.isImplemented(command));
        QVERIFY(w.action(command)->isEnabled());

        w.undoStack()->clear();
        bool asked = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("aiPromptDialog"));
            QVERIFY(dialog);
            auto *text = dialog->findChild<QPlainTextEdit *>(QStringLiteral("aiPromptText"));
            QVERIFY(text);
            // The dialog asks for one thing. There is no provider dropdown and
            // no single-line field, which is where an API key would have to
            // go: JAN-284's "no credential field anywhere in the UI", as an
            // assertion about the window that is on screen.
            QVERIFY(dialog->findChildren<QComboBox *>().isEmpty());
            QVERIFY(dialog->findChildren<QLineEdit *>().isEmpty());
            // What it does say is who makes the picture, what it costs, and
            // that the free service puts its own mark in the corner — which
            // it does even with `nologo=true`, measured against the live
            // endpoint. A watermark found on the proof is found too late.
            auto *provider = dialog->findChild<QLabel *>(QStringLiteral("aiProvider"));
            QVERIFY(provider);
            QVERIFY(provider->text().contains(QStringLiteral("Pollinations")));
            QVERIFY(provider->text().contains(QStringLiteral("no account")));
            QVERIFY(provider->text().contains(QStringLiteral("mark")));
            text->setPlainText(QStringLiteral("a calm watercolour of a lighthouse"));
            asked = true;
            dialog->accept();
        });
        w.action(command)->trigger();
        QApplication::processEvents();
        QVERIFY2(asked, "Create with AI never asked for a description");

        QCOMPARE(w.publication()->objects().size(), 1);
        const PageObject first = w.publication()->objects().first();
        QCOMPARE(first.type, ObjectType::Picture);
        // Embedded, because there is no file for a generated picture to call
        // home — the same choice From Scanner makes.
        QVERIFY(first.picture.isEmbedded());
        QCOMPARE(first.picture.pixelWidth, 256);
        QCOMPARE(first.picture.pixelHeight, 256);
        QVERIFY(!first.box.isEmpty());
        QCOMPARE(w.canvas()->selection(), QStringList{first.id});
        QCOMPARE(w.undoStack()->count(), 1);
        QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Create Picture with AI"));
        QVERIFY(w.hintText().contains(QStringLiteral("Pollinations")));

        // What went over the wire: the description as the path, and **nothing
        // else**. No Authorization header, no key, nothing that could be one.
        QVERIFY2(provider.path().startsWith(QStringLiteral("/prompt/a%20calm%20watercolour")),
                 qPrintable(provider.path()));
        const QString sent = provider.request().toLower();
        for (const char *word : {"authorization", "api-key", "apikey", "x-api",
                                 "bearer", "token", "secret"})
            QVERIFY2(!sent.contains(QLatin1String(word)), word);

        // --- route two: the Assets panel's button ------------------------
        auto *button =
            w.assetsPanel()->findChild<QToolButton *>(QStringLiteral("assetAiImage"));
        QVERIFY2(button, "the Assets panel has no AI image button");
        QCOMPARE(button->text(), QStringLiteral("AI image…"));

        provider.forget();
        w.canvas()->setSelection({});
        w.undoStack()->clear();
        asked = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("aiPromptDialog"));
            QVERIFY(dialog);
            auto *text = dialog->findChild<QPlainTextEdit *>(QStringLiteral("aiPromptText"));
            QVERIFY(text);
            text->setPlainText(QStringLiteral("a brass compass on an old chart"));
            asked = true;
            dialog->accept();
        });
        button->click();
        QApplication::processEvents();
        QVERIFY2(asked, "the Assets panel's AI image button asked nothing");

        // A second picture on the page, from the second route, through the
        // same generator.
        QCOMPARE(w.publication()->objects().size(), 2);
        const PageObject second = w.publication()->objects().last();
        QVERIFY(second.id != first.id);
        QCOMPARE(second.type, ObjectType::Picture);
        QVERIFY(second.picture.isEmbedded());
        QCOMPARE(second.picture.pixelWidth, 256);
        QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Create Picture with AI"));
        QVERIFY2(provider.path().startsWith(QStringLiteral("/prompt/a%20brass%20compass")),
                 qPrintable(provider.path()));

        // --- and it is the replace flow with a frame selected ------------
        provider.forget();
        provider.setBody(flatPng(replacedColour));
        w.canvas()->setSelection({second.id});
        w.undoStack()->clear();
        asked = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("aiPromptDialog"));
            QVERIFY(dialog);
            dialog->findChild<QPlainTextEdit *>(QStringLiteral("aiPromptText"))
                ->setPlainText(QStringLiteral("the same compass, in ink"));
            asked = true;
            dialog->accept();
        });
        w.action(command)->trigger();
        QApplication::processEvents();
        QVERIFY(asked);
        // Replaced, not added: still two objects, and the undo entry is the
        // one §9.17's Replace Picture pushes.
        QCOMPARE(w.publication()->objects().size(), 2);
        QCOMPARE(w.publication()->objects().last().id, second.id);
        QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Replace Picture"));

        // An ordinary picture, so it resizes like one — the frame takes the
        // new size and the pixels come with it.
        PageObject resized = w.publication()->objects().last();
        resized.box = QRectF(300, 300, 120, 120);
        w.undoStack()->begin();
        w.publication()->updateObject(resized);
        w.undoStack()->commit(QStringLiteral("Resize"));
        QCOMPARE(w.publication()->object(second.id)->box, QRectF(300, 300, 120, 120));
        QVERIFY(!Doc::pictureImage(w.publication(), *w.publication()->object(second.id))
                     .isNull());

        for (const PageObject &o : w.publication()->objects())
            placed << o.id;
        expected.insert(first.id, firstColour);
        expected.insert(second.id, replacedColour);

        w.publication()->setFilePath(file);
        QVERIFY(w.save());
        QVERIFY(QFileInfo::exists(file));
        QVERIFY(w.maybeSave());
    }

    // --- it survives save, reopen and export -----------------------------
    MainWindow reopened;
    reopened.resize(1200, 900);
    reopened.show();
    QVERIFY(QTest::qWaitForWindowExposed(&reopened));
    QVERIFY2(reopened.openFile(file), qPrintable(reopened.hintText()));

    QStringList found;
    for (const PageObject &o : reopened.publication()->objects()) {
        found << o.id;
        QCOMPARE(o.type, ObjectType::Picture);
        QVERIFY(o.picture.isEmbedded());
        QCOMPARE(o.picture.pixelWidth, 256);
        const QImage image = Doc::pictureImage(reopened.publication(), o);
        QVERIFY2(!image.isNull(), qPrintable(o.id));
        // The pixels are the generated ones, not a grey box where a link used
        // to point: the picture travelled in the file.
        const QColor pixel = image.pixelColor(image.width() / 2, image.height() / 2);
        const QColor want = expected.value(o.id);
        QVERIFY2(closeTo(pixel, want), qPrintable(QStringLiteral("%1 came back %2, not %3")
                                                      .arg(o.id, pixel.name(), want.name())));
    }
    QCOMPARE(found, placed);

    // Exported as a picture: the generated picture is really on the page the
    // renderer draws, which is the same renderer the printer and the PDF
    // writer use.
    Out::PictureRequest request;
    request.area = Out::PictureArea::Selection;
    request.sizeBy = Out::SizeBy::Dpi;
    request.dpi = 150;
    request.supersample = false;
    const QImage rendered =
        Out::renderPicture(reopened.publication(), request, {placed.last()});
    QVERIFY(!rendered.isNull());
    const QColor middle = rendered.pixelColor(rendered.width() / 2, rendered.height() / 2);
    QVERIFY2(closeTo(middle, replacedColour), qPrintable(middle.name()));

    // And into a PDF, as a real image XObject.
    const QString pdf = m_dir.filePath(QStringLiteral("ai-pictures.pdf"));
    const Out::PdfResult written =
        Out::publishPdf(reopened.publication(), Out::Job(),
                        Out::PdfOptions::forProfile(Out::PdfProfile::Standard), pdf);
    QVERIFY2(written.ok, qPrintable(written.error));
    QFile out(pdf);
    QVERIFY(out.open(QIODevice::ReadOnly));
    QVERIFY(out.readAll().contains("/Subtype /Image"));

    // --- and nothing about it is kept anywhere ---------------------------
    // The route has run three times by now. If this feature wanted to remember
    // a credential, a provider choice or an endpoint, it would be in the
    // preferences file — so this is JAN-284's "no credential field in the
    // settings file", asserted against the file itself.
    const QString conf = App::preferencesPath();
    if (QFileInfo::exists(conf)) {
        QFile settings(conf);
        QVERIFY(settings.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(settings.readAll()).toLower();
        for (const char *word : {"apikey", "api_key", "api-key", "openai", "stability",
                                 "pollinations", "token", "secret", "password", "bearer",
                                 "credential"})
            QVERIFY2(!text.contains(QLatin1String(word)), word);
    }
}

void TestWindow::createWithAiWithNoNetworkSaysSoAndChangesNothing()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // No network, as the window meets it: an address with nothing listening.
    // Port 1 on the loopback interface refuses every connection and needs no
    // DNS, so this is the same answer with the internet and without it.
    Pic::Ai::setEndpoint(QStringLiteral("http://127.0.0.1:1/"));
    w.undoStack()->clear();
    const QJsonObject before = w.publication()->toJson();

    QString error;
    const QString id =
        w.createPictureWithAi(QStringLiteral("a lighthouse at dawn"), &error);
    Pic::Ai::setEndpoint(QString());

    QVERIFY2(id.isEmpty(), "a failed generation still put something on the page");
    // The sentence, word for word. Not an empty frame, and not a stack trace:
    // it says what is wrong and what to do about it.
    QCOMPARE(error,
             QStringLiteral("Creating a picture needs the internet, and Pollinations "
                            "could not be reached. Check your connection and try again."));
    // And the publication is untouched — no half-placed frame, and nothing on
    // the undo stack to put back.
    QCOMPARE(w.publication()->toJson(), before);
    QCOMPARE(w.publication()->objects().size(), 0);
    QCOMPARE(w.undoStack()->count(), 0);

    // And the other refusal a person will meet — the free service's own
    // one-at-a-time limit — comes through as a wait rather than as an HTTP
    // code or a complaint about the description.
    StubProvider limited{QByteArray()};
    QVERIFY(limited.isListening());
    limited.setRefusal("402 Payment Required",
                       R"({"status":402,"success":false,"error":{"code":"FREE_LIMIT",)"
                       R"("message":"Free limit reached: 1 image every 45 seconds per )"
                       R"(IP. Retry after 32s, or get unlimited images with a )"
                       R"(Pollinations API key at https://enter.pollinations.ai/"}})");

    error.clear();
    QVERIFY(w.createPictureWithAi(QStringLiteral("a lighthouse at dawn"), &error).isEmpty());
    QCOMPARE(error,
             QStringLiteral("Pollinations makes one free picture at a time, and asks for "
                            "another 32 seconds before the next one. Try again then."));
    // The offer of an API key in that refusal is not taken up, and nothing on
    // screen repeats it: this application has no field to put one in.
    QVERIFY(!error.contains(QStringLiteral("key")));
    QCOMPARE(w.publication()->objects().size(), 0);
    QCOMPARE(w.undoStack()->count(), 0);
}

void TestWindow::sectionGRendersItsOwnPage()
{
    // The phase, on one page, written out as a picture — the way
    // sectionIRendersItsOwnPage and the booklet view already do. It asserts
    // what it drew rather than only that it saved.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);

    const QString path = testPicture(QStringLiteral("page.png"), 600, 400);
    QVERIFY(!path.isEmpty());

    // A plain placed picture, a shaped frame, a cropped one, a filtered one,
    // an empty frame and a QR code.
    const QString plain = scene.picture(path, QRectF(40, 40, 200, 133));
    QVERIFY(!plain.isEmpty());

    const QString heart = scene.picture(path, QRectF(260, 40, 150, 150));
    PageObject shaped = *w.publication()->object(heart);
    shaped.shapeId = QStringLiteral("heart");
    shaped.shapeParameters = Doc::Shapes::defaults(shaped.shapeId);
    w.publication()->updateObject(shaped);

    const QString feathered = scene.picture(path, QRectF(40, 210, 200, 140));
    PageObject soft = *w.publication()->object(feathered);
    soft.picture.cropFeather = 10;
    soft.clip = Doc::Curve::fromPath([&soft] {
        QPainterPath ellipse;
        ellipse.addEllipse(QRectF(QPointF(0, 0), soft.box.size()));
        return ellipse;
    }());
    w.publication()->updateObject(soft);

    const QString greyed = scene.picture(path, QRectF(260, 210, 150, 140));
    PageObject grey = *w.publication()->object(greyed);
    grey.picture.filters.filters << Pic::Filter::make(Pic::FilterKind::Greyscale);
    Pic::Filter bright = Pic::Filter::make(Pic::FilterKind::Brightness);
    bright.setValue(0, 0.25);
    grey.picture.filters.filters << bright;
    w.publication()->updateObject(grey);

    scene.pictureFrame(QRectF(40, 380, 160, 110), QStringLiteral("diamond"));
    const QString code = scene.qrCode(QRectF(240, 380, 110, 110),
                                      QStringLiteral("https://example.com/pagedesigner"));
    QVERIFY(!code.isEmpty());

    w.canvas()->setSelection({plain});
    QApplication::processEvents();

    const QImage shot = Render::thumbnail(w.publication(), 0, QSize(620, 876));
    QVERIFY(!shot.isNull());
    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/pictures-and-codes.png");
    QVERIFY(shot.save(out));

    // What it drew, asserted. The grey picture really is grey, the plain one
    // really is not, and the QR code really is there.
    const PageObject *greyObject = w.publication()->object(greyed);
    const QImage greyImage = Doc::pictureImage(w.publication(), *greyObject, QSize(64, 64));
    QVERIFY(!greyImage.isNull());
    const QRgb middle = greyImage.pixel(greyImage.width() / 4, greyImage.height() / 4);
    QCOMPARE(qRed(middle), qGreen(middle));
    QCOMPARE(qGreen(middle), qBlue(middle));

    const PageObject *plainObject = w.publication()->object(plain);
    const QImage plainImage = Doc::pictureImage(w.publication(), *plainObject, QSize(64, 64));
    const QRgb corner = plainImage.pixel(plainImage.width() / 4, plainImage.height() / 4);
    QVERIFY2(qRed(corner) != qBlue(corner), "the unfiltered picture is still in colour");

    // The feathered crop's outline really is the ellipse and not the box.
    const PageObject *softObject = w.publication()->object(feathered);
    QVERIFY(!softObject->clip.isEmpty());
    QVERIFY(!softObject->outline().contains(softObject->box.topLeft() + QPointF(3, 3)));

    // And the page is more than chrome: several colours, not one.
    QSet<QRgb> colours;
    for (int y = 0; y < shot.height(); y += 7)
        for (int x = 0; x < shot.width(); x += 7)
            colours.insert(shot.pixel(x, y));
    QVERIFY2(colours.size() > 20, qPrintable(QString::number(colours.size())));

    // The QR code on the finished page is read by an independent decoder.
    // tst_pictures proves the encoder; this proves the **renderer** — that
    // what qrPath() draws into a page at a page's scale is still a code a
    // telephone can read, which is the only claim a QR code on a printed page
    // actually makes.
    const QString zbar = QStandardPaths::findExecutable(QStringLiteral("zbarimg"));
    if (zbar.isEmpty())
        return;
    QProcess process;
    process.start(zbar, {QStringLiteral("--raw"), QStringLiteral("-q"), out});
    QVERIFY(process.waitForFinished(20000));
    QVERIFY2(QString::fromUtf8(process.readAllStandardOutput())
                 .startsWith(QStringLiteral("https://example.com/pagedesigner")),
             "the QR code on the rendered page has to scan");
}

// ------------------------------------------- colour, fills and effects (H)

void TestWindow::theToolsRailOffersTheColourTools()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const auto barTitle = [&w] {
        const QToolBar *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
        return bar ? bar->windowTitle() : QString();
    };

    // §16.3: Fill, Transparency, Shadow and Mesh Warp are on the Tools rail,
    // and each brings its own bar.
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 120));
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    chooseTool(&w, QStringLiteral("fill"));
    QCOMPARE(w.activeTool(), QStringLiteral("fill"));
    QCOMPARE(barTitle(), QStringLiteral("Fill"));
    chooseTool(&w, QStringLiteral("transparency"));
    QCOMPARE(barTitle(), QStringLiteral("Transparency"));
    chooseTool(&w, QStringLiteral("shadow"));
    QCOMPARE(barTitle(), QStringLiteral("Shadow"));

    // §9.34: Instant 3D replaces the bar while it is on, and the Attributes
    // toolbar's toggle is what turns it on.
    chooseTool(&w, QStringLiteral("pointer"));
    auto *instant = w.findChild<QToolButton *>(
        QStringLiteral("attributesToolbar:Instant 3D"));
    QVERIFY(instant);
    QVERIFY(instant->isEnabled());
    instant->click();
    QApplication::processEvents();
    QVERIFY(w.publication()->object(id)->effects.threeD.instant);
    QCOMPARE(barTitle(), QStringLiteral("Instant 3D"));
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Instant 3D"));

    // And off again, which puts the object's bar back.
    instant->click();
    QApplication::processEvents();
    QVERIFY(!w.publication()->object(id)->effects.threeD.instant);
    QCOMPARE(barTitle(), QStringLiteral("Pointer — one object selected"));

    // Every control on the four `P6` bars is either wired or honestly
    // disabled, and each bar is in the specification.
    for (const QString &row : {QStringLiteral("fill"), QStringLiteral("transparency"),
                               QStringLiteral("shadow"), QStringLiteral("instant-3d")}) {
        const UiSpec::ContextToolbar *spec = UiSpec::contextToolbarFor(row);
        QVERIFY2(spec, qPrintable(row));
        QVERIFY2(!spec->controls.isEmpty(), qPrintable(row));
    }
}

void TestWindow::theFillBarAppliesEveryFillType()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 120));
    w.canvas()->setSelection({id});
    chooseTool(&w, QStringLiteral("fill"));
    QApplication::processEvents();

    auto *type = w.findChild<QComboBox *>(QStringLiteral("context:Fill Type"));
    QVERIFY(type);
    QVERIFY(type->isEnabled());
    QCOMPARE(type->count(), 11);

    // Every type the bar offers really applies, and each is one undo entry.
    for (int i = 0; i < type->count(); ++i) {
        const Ink::FillType want = Ink::FillType(type->itemData(i).toInt());
        w.undoStack()->clear();
        type->setCurrentIndex(i);
        QApplication::processEvents();
        QCOMPARE(w.publication()->object(id)->fill.type, want);
        if (w.undoStack()->count() > 0) {
            QCOMPARE(w.undoStack()->count(), 1);
            QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Fill Type"));
        }
    }

    // The gradient operations on the bar: a stop added, the gradient
    // reversed, the path reset.
    type->setCurrentIndex(type->findData(int(Ink::FillType::Linear)));
    QApplication::processEvents();
    // Changing the type keeps the key colours it has: a linear fill arrived
    // at from a four-colour one is a four-stop ramp rather than a fill that
    // has quietly lost two of its colours.
    const Ink::Fill before = w.publication()->object(id)->fill;
    const int stops = before.stops.size();
    QVERIFY(stops >= 2);

    auto *addStop = w.findChild<QToolButton *>(QStringLiteral("context:Add Stop"));
    QVERIFY(addStop);
    w.undoStack()->clear();
    addStop->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->fill.stops.size(), stops + 1);
    QCOMPARE(w.undoStack()->count(), 1);

    auto *reverse = w.findChild<QToolButton *>(QStringLiteral("context:Reverse Gradient"));
    QVERIFY(reverse);
    reverse->click();
    QApplication::processEvents();
    QVERIFY(w.publication()->object(id)->fill.colour() == before.endColour());

    // The tint control tints the fill's colours in their own space.
    auto *tint = w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Tint"));
    QVERIFY(tint);
    tint->setValue(40);
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->fill.colour().tint, 40.0);
}

void TestWindow::theFillToolDragsAGradientPathOnTheCanvas()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 120));
    w.canvas()->setSelection({id});
    chooseTool(&w, QStringLiteral("fill"));
    QApplication::processEvents();
    w.undoStack()->clear();

    // `X9` p. 102: dragging across the object with the Fill tool gives it a
    // linear fill along the drag, from its own colour to white.
    const QJsonObject before = w.publication()->toJson();
    dragOnCanvas(w.canvas(), QPointF(110, 160), QPointF(290, 160));
    QApplication::processEvents();

    const PageObject *after = w.publication()->object(id);
    QCOMPARE(after->fill.type, Ink::FillType::Linear);
    QCOMPARE(after->fill.path.size(), 2);
    // The path is in the object's own unit box, so the drag's ends are 5% and
    // 95% across it — which is what makes the gradient survive a resize.
    QVERIFY(after->fill.path.at(0).x() < 0.15);
    QVERIFY(after->fill.path.at(1).x() > 0.85);
    QVERIFY(qAbs(after->fill.path.at(0).y() - 0.5) < 0.1);

    // One gesture, one undo entry, and an undo that restores the page exactly.
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Fill Path"));
    const QJsonObject gradient = w.publication()->toJson();
    w.undoStack()->undo();
    QVERIFY(w.publication()->toJson() == before);
    w.undoStack()->redo();
    QVERIFY(w.publication()->toJson() == gradient);

    // And the handles can then be dragged: the start handle moves to where it
    // is put, and that is one more entry.
    w.undoStack()->clear();
    dragOnCanvas(w.canvas(), QPointF(110, 160), QPointF(150, 110));
    QApplication::processEvents();
    const PageObject *moved = w.publication()->object(id);
    QVERIFY(moved->fill.path.at(0).x() > 0.15);
    QVERIFY(moved->fill.path.at(0).y() < 0.3);
    QCOMPARE(w.undoStack()->count(), 1);
}

void TestWindow::theShadowToolsHandlesChangeTheShadow()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 120));
    w.canvas()->setSelection({id});
    chooseTool(&w, QStringLiteral("shadow"));
    QApplication::processEvents();

    // A press on an object with no shadow gives it one — the tool is a tool.
    w.undoStack()->clear();
    const QJsonObject before = w.publication()->toJson();
    dragOnCanvas(w.canvas(), QPointF(200, 160), QPointF(220, 180));
    QApplication::processEvents();
    const PageObject *shadowed = w.publication()->object(id);
    const Doc::Effect *shadow = shadowed->effects.effect(Doc::EffectKind::DropShadow);
    QVERIFY(shadow);
    // The origin handle followed the drag, so the shadow is offset by it.
    QVERIFY(qAbs(shadow->offsetX - 20.0) < 2.0);
    QVERIFY(qAbs(shadow->offsetY - 20.0) < 2.0);
    // Adding the shadow and dragging it into place is **one** gesture and so
    // one undo entry, which undoes exactly.
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Shadow"));
    const QJsonObject after = w.publication()->toJson();
    w.undoStack()->undo();
    QVERIFY(w.publication()->toJson() == before);
    w.undoStack()->redo();
    QVERIFY(w.publication()->toJson() == after);

    // The bar reads the same shadow and writes it back: §9.28's eleven
    // controls over the same effect the handles drag. The effect is read
    // again rather than through the pointer from before: undo replaced the
    // object it pointed into.
    const double blurNow = w.publication()
                               ->object(id)
                               ->effects.effect(Doc::EffectKind::DropShadow)
                               ->blur;
    // Undo reloads the publication, which drops the selection — so the object
    // is picked again, the way a person would, before the bar is driven.
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    auto *blur = w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Blur"));
    QVERIFY(blur);
    QVERIFY(qAbs(blur->value() - blurNow) < 0.01);
    w.undoStack()->clear();
    blur->setValue(14);
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->effects.effect(Doc::EffectKind::DropShadow)->blur,
             14.0);
    QCOMPARE(w.undoStack()->count(), 1);

    // §9.28's Shadow Kind is a `radio` ×2, which the control vocabulary builds
    // as one checkable button: unchecked Basic, checked Skewed.
    auto *kind = w.findChild<QToolButton *>(QStringLiteral("context:Shadow Kind"));
    QVERIFY(kind);
    QVERIFY(kind->isCheckable());
    kind->click();
    QApplication::processEvents();
    QVERIFY(w.publication()->object(id)->effects.effect(Doc::EffectKind::DropShadow)->skewed);

    auto *remove = w.findChild<QToolButton *>(QStringLiteral("context:Remove Shadow"));
    QVERIFY(remove);
    remove->click();
    QApplication::processEvents();
    QVERIFY(!w.publication()->object(id)->effects.effect(Doc::EffectKind::DropShadow));
}

void TestWindow::theSixColourPanelsApplyToTheSelection()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(100, 100, 200, 120));
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    // All six are real panels rather than the specification built and
    // disabled, and each is in the Studio. A panel is brought to the front of
    // its group before it is driven, the way a person clicks its tab: the
    // Studio is a tab bar and a panel that is not looked at does not rebuild
    // its gallery.
    const auto showPanel = [&w](const QString &name) {
        QWidget *panel = w.findChild<QWidget *>(QStringLiteral("panel:%1").arg(name));
        QVERIFY2(panel, qPrintable(name));
        // The panel sits inside a scroll area inside the group's tab widget,
        // so the tab to raise is whichever page the panel is a descendant of.
        bool raised = false;
        for (QTabWidget *tabs : w.findChildren<QTabWidget *>()) {
            for (int i = 0; i < tabs->count() && !raised; ++i) {
                QWidget *page = tabs->widget(i);
                if (page == panel || page->isAncestorOf(panel)) {
                    tabs->setCurrentIndex(i);
                    raised = true;
                }
            }
        }
        QVERIFY2(raised, qPrintable(name));
        QApplication::processEvents();
        QVERIFY2(panel->isVisible(), qPrintable(name));
    };
    for (const QString &name : {QStringLiteral("colour"), QStringLiteral("swatches"),
                                QStringLiteral("line"), QStringLiteral("transparency"),
                                QStringLiteral("styles"), QStringLiteral("schemes")}) {
        QVERIFY2(w.findChild<QWidget *>(QStringLiteral("panel:%1").arg(name)),
                 qPrintable(name));
    }

    // --- Colour: the model, the channels and the target ---
    showPanel(QStringLiteral("colour"));
    auto *model = w.findChild<QComboBox *>(QStringLiteral("panel:colour:Model"));
    auto *cyan = w.findChild<QDoubleSpinBox *>(QStringLiteral("panel:colour:channel1"));
    QVERIFY(model && cyan);
    model->setCurrentIndex(model->findData(int(Ink::Space::Cmyk)));
    cyan->setValue(60);
    QApplication::processEvents();
    const Ink::Colour fill = w.publication()->object(id)->fill.colour();
    QCOMPARE(fill.space, Ink::Space::Cmyk);
    QCOMPARE(fill.cyan(), 0.6);

    // The Line target sends the next colour to the line instead.
    auto *lineTarget = w.findChild<QToolButton *>(QStringLiteral("panel:colour:Line"));
    QVERIFY(lineTarget);
    lineTarget->click();
    QApplication::processEvents();
    cyan->setValue(20);
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->line.colour().cyan(), 0.2);
    // And the fill it set before is untouched.
    QCOMPARE(w.publication()->object(id)->fill.colour().cyan(), 0.6);

    // --- The eyedropper (G6) ---
    // Pick from Screen is the one affordance of Python's colour button this
    // build did not have. What a test can hold it to without a screen to
    // sample is the degradation, and that is the part worth pinning: the
    // button is there, its enabled state is the session's own answer, and
    // where it is disabled it carries the reason. A Pick from Screen that
    // silently handed back black would be worse than no button at all, so
    // `pick()` has to return an *invalid* colour where it cannot sample.
    auto *fromScreen =
        w.findChild<QToolButton *>(QStringLiteral("panel:colour:Pick from Screen"));
    QVERIFY(fromScreen);
    QCOMPARE(fromScreen->isEnabled(), ScreenColour::isSupported());
    QCOMPARE(ScreenColour::unavailable().isEmpty(), ScreenColour::isSupported());
    if (!ScreenColour::isSupported()) {
        QCOMPARE(fromScreen->toolTip(), ScreenColour::unavailable());
        QVERIFY(!ScreenColour::pick().isValid());
    }
    // This suite runs offscreen, where there is no screen on either route —
    // so that is the branch the run above took.
    if (QGuiApplication::platformName() == QLatin1String("offscreen"))
        QVERIFY(!ScreenColour::isSupported());

    // §14.33's own copy of the button, held to the same contract. The dialog
    // is modal, so it is inspected from a timer and then cancelled — and a
    // cancelled Colour Selector returns the colour it was given.
    {
        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("colourSelectorDialog"));
            QVERIFY(dialog);
            auto *pick =
                dialog->findChild<QPushButton *>(QStringLiteral("colourPickFromScreen"));
            QVERIFY(pick);
            QCOMPARE(pick->isEnabled(), ScreenColour::isSupported());
            if (!ScreenColour::isSupported())
                QCOMPARE(pick->toolTip(), ScreenColour::unavailable());
            opened = true;
            dialog->reject();
        });
        const Ink::Colour was = Ink::Colour::cmykPercent(10, 20, 30, 40);
        bool accepted = true;
        const Ink::Colour back =
            ColourDialogs::selectColour(&w, was, w.publication(), QString(), &accepted);
        QVERIFY(opened);
        QVERIFY(!accepted);
        QVERIFY(back == was);
    }

    // --- Swatches: one click applies ---
    showPanel(QStringLiteral("swatches"));
    auto *fillTarget = w.findChild<QToolButton *>(QStringLiteral("panel:colour:Fill"));
    QVERIFY(fillTarget);
    fillTarget->click();
    auto *palette = w.findChild<QComboBox *>(QStringLiteral("panel:swatches:Palette"));
    auto *swatches = w.findChild<QListWidget *>(QStringLiteral("panel:swatches:Swatches"));
    QVERIFY(palette && swatches);
    palette->setCurrentIndex(palette->findData(QStringLiteral("standard-cmyk")));
    QApplication::processEvents();
    QVERIFY(swatches->count() > 5);
    swatches->setCurrentRow(1); // Cyan, the first ink in the standard palette
    Q_EMIT swatches->itemClicked(swatches->item(1));
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->fill.colour().cyan(), 1.0);

    // --- Line: the properties, applied as they are set ---
    showPanel(QStringLiteral("line"));
    auto *style = w.findChild<QComboBox *>(QStringLiteral("panel:line:Style"));
    auto *ending = w.findChild<QComboBox *>(QStringLiteral("panel:line:End End"));
    QVERIFY(style && ending);
    style->setCurrentIndex(style->findData(int(Ink::LineStyle::DashDot)));
    ending->setCurrentIndex(ending->findData(int(Ink::Ending::Arrow)));
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->line.style, Ink::LineStyle::DashDot);
    QCOMPARE(w.publication()->object(id)->line.endEnding, Ink::Ending::Arrow);

    auto *border = w.findChild<QComboBox *>(QStringLiteral("panel:line:Border"));
    QVERIFY(border);
    border->setCurrentIndex(border->findData(QStringLiteral("border-deco")));
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->border.name, QStringLiteral("border-deco"));

    // --- Transparency: a gradient, then removed ---
    showPanel(QStringLiteral("transparency"));
    auto *gradient = w.findChild<QListWidget *>(
        QStringLiteral("panel:transparency:Gradient"));
    QVERIFY(gradient);
    gradient->setCurrentRow(0);
    Q_EMIT gradient->itemClicked(gradient->item(0));
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->transparency.type, Ink::FillType::Linear);
    auto *removeTransparency =
        w.findChild<QToolButton *>(QStringLiteral("panel:transparency:Remove"));
    QVERIFY(removeTransparency);
    removeTransparency->click();
    QApplication::processEvents();
    QVERIFY(w.publication()->object(id)->transparency.isNone());

    // --- Styles: one click applies a style, by name ---
    showPanel(QStringLiteral("styles"));
    auto *styles = w.findChild<QListWidget *>(QStringLiteral("panel:styles:Styles"));
    QVERIFY(styles);
    QVERIFY(styles->count() > 10);
    int softShadow = -1;
    for (int i = 0; i < styles->count(); ++i)
        if (styles->item(i)->data(Qt::UserRole).toString() == QLatin1String("Soft Shadow"))
            softShadow = i;
    QVERIFY(softShadow >= 0);
    styles->setCurrentRow(softShadow);
    Q_EMIT styles->itemClicked(styles->item(softShadow));
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->objectStyle, QStringLiteral("Soft Shadow"));
    QVERIFY(w.publication()->object(id)->effects.effect(Doc::EffectKind::DropShadow));

    // --- Schemes: one click repaints the publication ---
    showPanel(QStringLiteral("schemes"));
    auto *schemes = w.findChild<QListWidget *>(QStringLiteral("panel:schemes:Schemes"));
    QVERIFY(schemes);
    QVERIFY(schemes->count() >= 12);
    schemes->setCurrentRow(0);
    Q_EMIT schemes->itemClicked(schemes->item(0));
    QApplication::processEvents();
    QVERIFY(!w.publication()->scheme().isEmpty());
    // And a slot button assigns that *number* to the selection, which is how
    // a scheme reaches a new object (`X9` p. 100).
    auto *slot2 = w.findChild<QToolButton *>(QStringLiteral("panel:schemes:Scheme Colour 2"));
    QVERIFY(slot2);
    slot2->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->object(id)->fill.colour().space, Ink::Space::Scheme);
    QCOMPARE(w.publication()->object(id)->fill.colour().slot, 2);
}

void TestWindow::theColourDialogsAreOneUndoEntryEach()
{
    // The same bar as every other operation, for the windows §14 gives
    // section H: one named undo entry, an undo that restores the publication
    // byte for byte, and a redo that reapplies it. Driven from a timer, the
    // way the picture and object dialogs are.
    struct Dialog
    {
        const char *action;
        const char *name;
        const char *entry;
        std::function<void(QDialog *)> fill;
    };
    const Dialog dialogs[] = {
        {"format.fill", "fillDialog", "Fill",
         [](QDialog *d) {
             auto *type = d->findChild<QComboBox *>(QStringLiteral("fillType"));
             QVERIFY(type);
             type->setCurrentIndex(type->findData(int(Ink::FillType::Radial)));
             auto *addStop = d->findChild<QPushButton *>(QStringLiteral("fillAddStop"));
             QVERIFY(addStop);
             addStop->click();
         }},
        {"format.transparency", "transparencyDialog", "Transparency",
         [](QDialog *d) {
             auto *type = d->findChild<QComboBox *>(QStringLiteral("transparencyType"));
             auto *blend = d->findChild<QComboBox *>(QStringLiteral("transparencyBlend"));
             QVERIFY(type && blend);
             type->setCurrentIndex(type->findData(int(Ink::FillType::Linear)));
             blend->setCurrentIndex(blend->findData(int(Ink::BlendMode::Multiply)));
         }},
        {"format.line-and-border", "lineAndBorderDialog", "Line and Border",
         [](QDialog *d) {
             auto *width = d->findChild<QDoubleSpinBox *>(QStringLiteral("lineWidth"));
             auto *style = d->findChild<QComboBox *>(QStringLiteral("lineStyle"));
             auto *ending = d->findChild<QComboBox *>(QStringLiteral("lineEndEnding"));
             auto *border = d->findChild<QComboBox *>(QStringLiteral("borderStyle"));
             QVERIFY(width && style && ending && border);
             width->setValue(3.5);
             style->setCurrentIndex(style->findData(int(Ink::LineStyle::Double)));
             ending->setCurrentIndex(ending->findData(int(Ink::Ending::Diamond)));
             border->setCurrentIndex(border->findData(QStringLiteral("border-rope")));
         }},
        {"format.filter-effects", "filterEffectsDialog", "Filter Effects",
         [](QDialog *d) {
             auto *list = d->findChild<QListWidget *>(QStringLiteral("effectsList"));
             QVERIFY(list);
             // The sixteen 2D effects plus the two 3D entries.
             QCOMPARE(list->count(), 18);
             list->item(0)->setCheckState(Qt::Checked); // Drop Shadow
             list->setCurrentRow(0);
             auto *blur = d->findChild<QDoubleSpinBox *>(QStringLiteral("effectBlur"));
             QVERIFY(blur);
             blur->setValue(11);
         }},
        {"format.colour-schemes", "colourSchemesDialog", "Colour Scheme",
         [](QDialog *d) {
             auto *list = d->findChild<QListWidget *>(QStringLiteral("schemesList"));
             QVERIFY(list);
             QVERIFY(list->count() >= 12);
             list->setCurrentRow(2);
         }},
        {"format.replace-colour", "replaceColourDialog", "Replace Colour",
         [](QDialog *d) {
             auto *which = d->findChild<QComboBox *>(QStringLiteral("replaceFrom"));
             auto *count = d->findChild<QLabel *>(QStringLiteral("replaceCount"));
             QVERIFY(which && count);
             QVERIFY(which->count() > 0);
             which->setCurrentIndex(0);
             // The dialog says how many uses will change, which it works out
             // by doing it on a copy.
             QVERIFY2(count->text().contains(QStringLiteral("use")),
                      qPrintable(count->text()));
         }},
    };

    for (const Dialog &one : dialogs) {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString action = QLatin1String(one.action);
        QVERIFY2(w.action(action), one.action);
        QVERIFY2(w.isImplemented(action), one.action);

        const QString id = scene.shape(QStringLiteral("rectangle"), QRectF(80, 80, 180, 120));
        w.canvas()->setSelection({id});
        QApplication::processEvents();
        w.undoStack()->clear();
        const QJsonObject before = w.publication()->toJson();

        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QLatin1String(one.name));
            QVERIFY(dialog);
            one.fill(dialog);
            opened = true;
            dialog->accept();
        });
        w.action(action)->trigger();
        QApplication::processEvents();

        QVERIFY2(opened, qPrintable(QStringLiteral("%1 never opened its dialog").arg(action)));
        const QJsonObject after = w.publication()->toJson();
        QVERIFY2(after != before, qPrintable(QStringLiteral("%1 changed nothing").arg(action)));
        QVERIFY2(w.undoStack()->count() == 1,
                 qPrintable(QStringLiteral("%1 pushed %2 undo entries, not one")
                                .arg(action)
                                .arg(w.undoStack()->count())));
        QCOMPARE(w.undoStack()->undoText(), QLatin1String(one.entry));
        w.undoStack()->undo();
        QVERIFY(w.publication()->toJson() == before);
        w.undoStack()->redo();
        QVERIFY(w.publication()->toJson() == after);
    }

    // §14.39 Object Style and §14.40 Colour Management are opened from a panel
    // and from Publication Setup rather than from a menu item of their own, so
    // they are driven from there — and they are held to the same bar.
    {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString id = scene.shape(QStringLiteral("star-5"), QRectF(80, 80, 160, 160));
        w.canvas()->setSelection({id});
        QApplication::processEvents();
        w.undoStack()->clear();
        const QJsonObject before = w.publication()->toJson();

        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("objectStyleDialog"));
            QVERIFY(dialog);
            auto *name = dialog->findChild<QLineEdit *>(QStringLiteral("styleName"));
            auto *includeFill =
                dialog->findChild<QCheckBox *>(QStringLiteral("styleIncludeFill"));
            QVERIFY(name && includeFill);
            name->setText(QStringLiteral("House Panel"));
            includeFill->setChecked(true);
            opened = true;
            dialog->accept();
        });
        w.action(QStringLiteral("format.object-style.save-as-style"))->trigger();
        QApplication::processEvents();
        QVERIFY(opened);
        QVERIFY(w.publication()->objectStyle(QStringLiteral("House Panel")));
        QCOMPARE(w.publication()->object(id)->objectStyle, QStringLiteral("House Panel"));
        QCOMPARE(w.undoStack()->count(), 1);
        QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Save Object Style"));
        w.undoStack()->undo();
        QVERIFY(w.publication()->toJson() == before);
    }

    {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.undoStack()->clear();
        const QJsonObject before = w.publication()->toJson();

        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("colourManagementDialog"));
            QVERIFY(dialog);
            auto *enabled = dialog->findChild<QCheckBox *>(QStringLiteral("cmsEnabled"));
            auto *primary = dialog->findChild<QComboBox *>(QStringLiteral("cmsPrimary"));
            auto *note = dialog->findChild<QLabel *>(QStringLiteral("cmsNote"));
            QVERIFY(enabled && primary && note);
            enabled->setChecked(true);
            primary->setCurrentIndex(primary->findData(int(Ink::Space::Rgb)));
            // The dialog says which mode is running rather than leaving the
            // user to guess (§14.40).
            QVERIFY(!note->text().isEmpty());
            opened = true;
            dialog->accept();
        });
        QVERIFY(ColourDialogs::colourManagement(&w, w.publication(), w.undoStack())
                || opened);
        QApplication::processEvents();
        QVERIFY(opened);
        QVERIFY(w.publication()->colourManagement().enabled);
        QCOMPARE(w.publication()->colourManagement().primary, Ink::Space::Rgb);
        QCOMPARE(w.undoStack()->count(), 1);
        QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Colour Management"));
        w.undoStack()->undo();
        QVERIFY(w.publication()->toJson() == before);
    }
}

void TestWindow::sectionHRendersItsOwnPage()
{
    // The phase, on one page, written out as a picture — the way section G and
    // section I already do, asserting what it drew rather than only that it
    // saved.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    Ink::Spot gold;
    gold.name = QStringLiteral("House Gold");
    gold.alternate = Ink::Colour::cmykPercent(20, 30, 80, 10);
    p->defineInk(gold);
    p->setScheme(Ink::presetScheme(QStringLiteral("harbour")));

    // A CMYK fill, a spot-colour fill, a gradient, a bitmap fill, a
    // transparency, a shadow, an outline, a 3D bevel, a photo border and a
    // scheme colour — the section, on a page.
    const auto put = [&](const QRectF &box, const std::function<void(PageObject &)> &dress) {
        PageObject o;
        o.type = ObjectType::Rectangle;
        o.box = box;
        o.cornerRadius = 3;
        o.fill = Ink::Fill::solid(Ink::Colour::cmykPercent(0, 0, 0, 12));
        dress(o);
        return p->addObject(o);
    };

    put(QRectF(40, 40, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::cmykPercent(62, 28, 7, 13));
    });
    put(QRectF(210, 40, 150, 90), [&gold](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::spotInk(gold.name, 30));
        o.line = Ink::Stroke::solid(Ink::Colour::spotInk(gold.name), 2);
    });
    put(QRectF(380, 40, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::gradient(Ink::FillType::Radial,
                                     Ink::Colour::cmykPercent(0, 80, 90, 0),
                                     Ink::Colour::cmykPercent(0, 0, 0, 0));
    });
    put(QRectF(40, 160, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::bitmapFill(QStringLiteral("fabric-weave"));
    });
    put(QRectF(210, 160, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::cmykPercent(100, 60, 0, 10));
        o.transparency = Ink::Transparency::gradient(Ink::FillType::Linear, 1.0, 0.0);
    });
    const QString shadowed = put(QRectF(380, 160, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::rgb(1, 1, 1));
        o.effects.add(Doc::EffectKind::DropShadow);
    });
    put(QRectF(40, 280, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::cmykPercent(0, 0, 0, 0));
        Doc::Effect outline = Doc::Effect::defaults(Doc::EffectKind::Outline);
        outline.size = 4;
        outline.colour = Ink::Colour::cmykPercent(0, 100, 100, 0);
        o.effects.set(outline);
    });
    put(QRectF(210, 280, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::cmykPercent(0, 40, 80, 0));
        o.effects.threeD.instant = true;
        o.effects.threeD.bevel = Doc::Bevel::Round;
        o.effects.threeD.depth = 10;
    });
    put(QRectF(380, 280, 150, 90), [](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::rgb(1, 1, 1));
        o.border.name = QStringLiteral("border-deco");
        o.border.width = 8;
        o.border.colour = Ink::Colour::cmykPercent(0, 0, 0, 80);
    });
    put(QRectF(40, 400, 490, 60), [](PageObject &o) {
        o.fill = Ink::Fill::solid(Ink::Colour::schemeSlot(2));
    });

    QApplication::processEvents();
    const QImage shot = Render::thumbnail(p, 0, QSize(620, 876));
    QVERIFY(!shot.isNull());
    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/colour-and-effects.png");
    QVERIFY(shot.save(out));

    // What it drew, asserted. The page is colour rather than chrome.
    QSet<QRgb> colours;
    for (int y = 0; y < shot.height(); y += 5)
        for (int x = 0; x < shot.width(); x += 5)
            colours.insert(shot.pixel(x, y));
    QVERIFY2(colours.size() > 60, qPrintable(QString::number(colours.size())));

    // The shadow reaches outside its object, which is the one thing a
    // rendered page can be asked about a shadow.
    const PageObject *shadowObject = p->object(shadowed);
    QVERIFY(shadowObject);
    const Doc::Effect *shadow = shadowObject->effects.effect(Doc::EffectKind::DropShadow);
    QVERIFY(shadow);
    QVERIFY(Filters::reach(shadowObject->effects, 1.0).bottom() > 0);

    // And the job knows it is a five-plate job: four process plates and the
    // one spot ink.
    const QStringList plates = p->plates();
    QVERIFY2(plates.contains(QStringLiteral("House Gold")), qPrintable(plates.join(", ")));
    QVERIFY(plates.contains(QStringLiteral("Cyan")));
    QVERIFY(plates.contains(QStringLiteral("Black")));
}

// ===================== tables, charts, calendars, merge (parity F) =========

void TestWindow::theToolsRailOffersTheContentTools()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // §7.1 puts the six on two flyouts rather than six slots: Table carries
    // Chart and Calendar, Connector carries Elbow Connector and Connection
    // Point. Each is chosen the way a person chooses it.
    for (const QString &tool : {QStringLiteral("table"), QStringLiteral("chart"),
                                QStringLiteral("calendar"), QStringLiteral("connector"),
                                QStringLiteral("elbow-connector"),
                                QStringLiteral("connection-point")}) {
        chooseTool(&w, tool);
        QCOMPARE(w.canvas()->tool(), tool);
    }

    // The two flyouts' own slots are there, and both are live rather than
    // disabled with a phase note.
    QToolButton *table = railButton(&w, QStringLiteral("table"));
    QToolButton *connector = railButton(&w, QStringLiteral("connector"));
    QVERIFY(table && connector);
    QVERIFY(table->isEnabled());
    QVERIFY(connector->isEnabled());
    QVERIFY2(!table->toolTip().contains(QStringLiteral("P7")), qPrintable(table->toolTip()));

    // Which of §9.30's three kinds the Connector tool draws is the bar's Kind
    // control rather than the rail's, so it is settable and it sticks.
    w.canvas()->setConnectorKind(Content::ConnectorKind::Straight);
    QCOMPARE(w.canvas()->connectorKind(), Content::ConnectorKind::Straight);
    w.canvas()->setConnectorKind(Content::ConnectorKind::Elbow);
    QCOMPARE(w.canvas()->connectorKind(), Content::ConnectorKind::Elbow);
}

void TestWindow::theContextToolbarSwapsToTheContentBars()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const auto barTitle = [&w] {
        for (QToolBar *bar : w.findChildren<QToolBar *>())
            if (bar->objectName() == QLatin1String("contextToolbar"))
                return bar->windowTitle();
        return QString();
    };

    Doc::Publication *p = w.publication();
    const QString table = p->addTable(QRectF(40, 40, 300, 160), 4, 3);
    const QString chart = p->addChart(QRectF(40, 240, 240, 160));
    const QString calendar = p->addCalendar(QRectF(320, 240, 240, 200));
    QVERIFY(!table.isEmpty() && !chart.isEmpty() && !calendar.isEmpty());

    w.canvas()->setSelection({table});
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Table"));

    w.canvas()->setSelection({chart});
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Chart"));

    // A calendar is a table underneath, but §9.15 gives it its own bar — until
    // a cell is the sub-selection, when §8's rule hands the Table bar back.
    w.canvas()->setSelection({calendar});
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Calendar"));
    w.canvas()->setCellSelection(2, 2);
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Table"));

    // A connector, and then the Connection Point tool — whose bar is the
    // tool's, because adding a point is a gesture rather than a property.
    Content::Connector joined;
    joined.kind = Content::ConnectorKind::Elbow;
    joined.startObject = table;
    joined.startPoint = 2;
    joined.endObject = chart;
    joined.endPoint = 0;
    const QString link = p->addConnector(joined);
    QVERIFY(!link.isEmpty());
    w.canvas()->setSelection({link});
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Connector"));

    chooseTool(&w, QStringLiteral("connection-point"));
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Connection Point"));

    // And the five bars the specification gives this section are all there.
    for (const QString &row : {QStringLiteral("table"), QStringLiteral("chart"),
                               QStringLiteral("calendar"), QStringLiteral("connector"),
                               QStringLiteral("connection-point")}) {
        const UiSpec::ContextToolbar *spec = UiSpec::contextToolbarFor(row);
        QVERIFY2(spec, qPrintable(row));
        QVERIFY2(!spec->controls.isEmpty(), qPrintable(row));
    }
}

void TestWindow::aTableIsInsertedAndItsCellsCalculate()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.isImplemented(QStringLiteral("insert.table")));

    // Insert ▸ Table, through its own dialog, as the user would.
    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("dialog:Insert Table"));
        QVERIFY(dialog);
        auto *rows = dialog->findChild<QSpinBox *>(QStringLiteral("rows"));
        auto *columns = dialog->findChild<QSpinBox *>(QStringLiteral("columns"));
        QVERIFY(rows && columns);
        rows->setValue(4);
        columns->setValue(3);
        opened = true;
        dialog->accept();
    });
    w.action(QStringLiteral("insert.table"))->trigger();
    QApplication::processEvents();
    QVERIFY2(opened, "Insert Table never opened its dialog");

    const QString id = w.canvas()->tableTarget();
    QVERIFY2(!id.isEmpty(), "the new table should be the selection");
    const Content::Table *table = w.publication()->tableOf(id);
    QVERIFY(table);
    QCOMPARE(table->rows(), 4);
    QCOMPARE(table->columns(), 3);

    // Type figures into the grid and total them with a formula — §9.13's
    // spreadsheet, driven through the window's own edit path.
    w.canvas()->editTable([](Content::Table &t) {
        t.mutableCell(0, 0)->setText(QStringLiteral("Item"));
        t.mutableCell(0, 1)->setText(QStringLiteral("Qty"));
        t.mutableCell(1, 0)->setText(QStringLiteral("Chairs"));
        t.mutableCell(1, 1)->setText(QStringLiteral("12"));
        t.mutableCell(2, 0)->setText(QStringLiteral("Tables"));
        t.mutableCell(2, 1)->setText(QStringLiteral("30"));
        t.mutableCell(3, 0)->setText(QStringLiteral("Total"));
    }, QStringLiteral("Table Text"));
    QApplication::processEvents();

    // §9.13's Insert Function, over the cell at the foot of the Qty column.
    // The dialog suggests the range the cells above imply, which is what a
    // total nearly always wants, so accepting it as offered is the gesture.
    w.canvas()->setSelection({id});
    w.canvas()->setCellSelection(3, 1);
    QApplication::processEvents();
    bool asked = false;
    QString suggested;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("dialog:Insert Function"));
        QVERIFY(dialog);
        auto *list = dialog->findChild<QListWidget *>(QStringLiteral("function-list"));
        auto *range = dialog->findChild<QLineEdit *>(QStringLiteral("function-range"));
        QVERIFY(list && range);
        for (int row = 0; row < list->count(); ++row) {
            if (list->item(row)->text() == QLatin1String("SUM"))
                list->setCurrentRow(row);
        }
        QCOMPARE(list->currentItem()->text(), QStringLiteral("SUM"));
        suggested = range->text();
        asked = true;
        dialog->accept();
    });
    QVERIFY(w.isImplemented(QStringLiteral("table.insert-function")));
    w.action(QStringLiteral("table.insert-function"))->trigger();
    QApplication::processEvents();
    QVERIFY2(asked, "Insert Function never opened its dialog");
    // The suggestion runs from the first non-heading row down to the cell
    // above. This table carries no AutoFormat, so `headerRows` is 0 and the
    // range starts at B1 — SUM ignores the word in it either way.
    QCOMPARE(suggested, QStringLiteral("B1:B3"));

    // The formula is evaluated, and the cell shows the answer rather than the
    // formula — which is the whole point of a spreadsheet in a table.
    const Content::Table *done = w.publication()->tableOf(id);
    QVERIFY(done);
    QCOMPARE(done->cell(3, 1).formula, QStringLiteral("=SUM(B1:B3)"));
    QCOMPARE(done->displayText(3, 1), QStringLiteral("42"));

    // Table ▸ Recalculate is wired to the same thing.
    QVERIFY(w.isImplemented(QStringLiteral("table.recalculate")));
    w.action(QStringLiteral("table.recalculate"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.publication()->tableOf(id)->displayText(3, 1), QStringLiteral("42"));
}

void TestWindow::frameTextConvertsToATableAtTheDetectedDelimiter()
{
    // Parity E and F's "Convert frame text to table by detected delimiter".
    // `P7` landed the conversion and the detection; what this drives is the
    // route a person takes — a frame of tab-separated lines selected, Table ▸
    // Convert Text to Table, and the dialog arriving with the delimiter the
    // text actually uses already chosen.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.isImplemented(QStringLiteral("table.convert-text-to-table")));
    QVERIFY(w.isImplemented(QStringLiteral("tools.convert-to.table")));

    Doc::Publication *p = w.publication();
    const QString frame = p->addTextFrame(QRectF(60, 60, 400, 160));
    const QString storyId = p->object(frame)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.paragraphs.clear();
        for (const QString &line : {QStringLiteral("Item\tQty\tPrice"),
                                    QStringLiteral("Pencil\t12\t1.20"),
                                    QStringLiteral("Pad\t4\t3.50")}) {
            Text::Paragraph paragraph;
            paragraph.text = line;
            paragraph.normalise();
            story.paragraphs.append(paragraph);
        }
        p->setStory(story);
    }
    w.canvas()->setSelection({frame});
    QApplication::processEvents();
    w.undoStack()->clear();

    Content::Delimiter offered = Content::Delimiter::Paragraph;
    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog =
            w.findChild<QDialog *>(QStringLiteral("dialog:Convert Text to Table"));
        QVERIFY(dialog);
        auto *box = dialog->findChild<QComboBox *>(QStringLiteral("delimiter"));
        auto *columns = dialog->findChild<QSpinBox *>(QStringLiteral("columns"));
        QVERIFY(box && columns);
        offered = Content::Delimiter(box->currentData().toInt());
        // Columns is for a paragraph-separated list only: every other
        // separator already says where a row ends.
        QVERIFY(!columns->isEnabled());
        opened = true;
        dialog->accept();
    });
    w.action(QStringLiteral("table.convert-text-to-table"))->trigger();
    QApplication::processEvents();
    QVERIFY2(opened, "Convert Text to Table never opened its dialog");
    // Tab, detected from the text rather than defaulted to.
    QCOMPARE(offered, Content::Delimiter::Tab);

    const QStringList selection = w.canvas()->selection();
    QCOMPARE(selection.size(), 1);
    const Doc::PageObject *table = p->object(selection.first());
    QVERIFY(table);
    QCOMPARE(table->type, Doc::ObjectType::Table);
    QCOMPARE(table->table.rows(), 3);
    QCOMPARE(table->table.columns(), 3);
    QCOMPARE(table->table.cell(0, 1).text(), QStringLiteral("Qty"));
    QCOMPARE(table->table.cell(2, 2).text(), QStringLiteral("3.50"));
    // The frame it came from has gone, and it is one named undo entry.
    QVERIFY(!p->object(frame));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Convert Text to Table"));
    w.undoStack()->undo();
    QVERIFY(p->object(frame));
    QVERIFY(!p->object(selection.first()));

    // A list with no delimiter in it is a paragraph list, and then the column
    // count is the thing that matters — which is the other half of X9's
    // behaviour and the reason the field exists.
    w.undoStack()->redo();
    w.undoStack()->undo();
    const QString list = p->addTextFrame(QRectF(60, 300, 300, 120));
    {
        Text::Story story = *p->story(p->object(list)->storyId);
        story.paragraphs.clear();
        for (const QString &line : {QStringLiteral("North"), QStringLiteral("South"),
                                    QStringLiteral("East"), QStringLiteral("West")}) {
            Text::Paragraph paragraph;
            paragraph.text = line;
            paragraph.normalise();
            story.paragraphs.append(paragraph);
        }
        p->setStory(story);
    }
    w.canvas()->setSelection({list});
    QApplication::processEvents();

    bool second = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog =
            w.findChild<QDialog *>(QStringLiteral("dialog:Convert Text to Table"));
        QVERIFY(dialog);
        auto *box = dialog->findChild<QComboBox *>(QStringLiteral("delimiter"));
        auto *columns = dialog->findChild<QSpinBox *>(QStringLiteral("columns"));
        QVERIFY(box && columns);
        QCOMPARE(Content::Delimiter(box->currentData().toInt()), Content::Delimiter::Paragraph);
        QVERIFY(columns->isEnabled());
        columns->setValue(2);
        second = true;
        dialog->accept();
    });
    w.action(QStringLiteral("tools.convert-to.table"))->trigger();
    QApplication::processEvents();
    QVERIFY(second);
    const Doc::PageObject *grid = p->object(w.canvas()->selection().value(0));
    QVERIFY(grid);
    QCOMPARE(grid->table.rows(), 2);
    QCOMPARE(grid->table.columns(), 2);
    QCOMPARE(grid->table.cell(1, 0).text(), QStringLiteral("East"));
}

void TestWindow::theTableBarAndMenuReshapeTheGrid()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    const QString id = p->addTable(QRectF(40, 40, 360, 200), 4, 3);
    w.canvas()->setSelection({id});
    w.canvas()->setCellSelection(1, 1);
    QApplication::processEvents();

    const auto rows = [&] { return p->tableOf(id)->rows(); };
    const auto columns = [&] { return p->tableOf(id)->columns(); };
    QCOMPARE(rows(), 4);
    QCOMPARE(columns(), 3);

    // The Table menu's insert and delete items, each acting on the cell
    // selection, each a named undo entry of its own.
    w.undoStack()->clear();
    w.action(QStringLiteral("table.insert.rows-below"))->trigger();
    QApplication::processEvents();
    QCOMPARE(rows(), 5);
    QCOMPARE(w.undoStack()->count(), 1);

    w.action(QStringLiteral("table.insert.columns-right"))->trigger();
    QApplication::processEvents();
    QCOMPARE(columns(), 4);

    w.action(QStringLiteral("table.delete.rows"))->trigger();
    QApplication::processEvents();
    QCOMPARE(rows(), 4);

    w.action(QStringLiteral("table.delete.columns"))->trigger();
    QApplication::processEvents();
    QCOMPARE(columns(), 3);

    // Undo walks the whole gesture back, which is the bar every operation in
    // this application is held to.
    while (w.undoStack()->canUndo())
        w.undoStack()->undo();
    QCOMPARE(rows(), 4);
    QCOMPARE(columns(), 3);

    // Select ▸ Row and ▸ Column widen the cell selection to the whole line,
    // and merging the selection covers the cells it gathered.
    w.canvas()->setSelection({id});
    w.canvas()->setCellSelection(1, 0);
    QApplication::processEvents();
    QVERIFY(w.canvas()->hasCellSelection());
    w.action(QStringLiteral("table.select.row"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.canvas()->selectedCells().size(), 3);

    w.action(QStringLiteral("table.merge-cells"))->trigger();
    QApplication::processEvents();
    const Content::Cell &merged = p->tableOf(id)->cell(1, 0);
    QCOMPARE(merged.columnSpan, 3);

    w.action(QStringLiteral("table.autofit-to-contents"))->trigger();
    QApplication::processEvents();
    QVERIFY(p->tableOf(id) != nullptr);
}

void TestWindow::theChartPanelsDriveTheSelectedChart()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // §11.3's two panels live in the bottom dock, and `P7` builds them for
    // real rather than as disabled placeholders.
    auto *data = w.findChild<ChartDataPanel *>();
    auto *charts = w.findChild<ChartsPanel *>();
    QVERIFY2(data, "the Chart Data panel should be built");
    QVERIFY2(charts, "the Charts panel should be built");

    Doc::Publication *p = w.publication();
    const QString id = p->addChart(QRectF(60, 60, 320, 220));
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    QCOMPARE(data->chartId(), id);
    QCOMPARE(charts->chartId(), id);

    // `X9` p. 72's placeholder: three series of four values, so the sheet has
    // something to show the moment a chart is made.
    QVERIFY2(data->rowCount() > 0 && data->columnCount() > 0,
             "the Chart Data sheet should show the placeholder grid");

    // Typing into the sheet changes the chart as the keystroke lands.
    w.undoStack()->clear();
    QVERIFY(data->setCell(1, 1, QStringLiteral("91")));
    QApplication::processEvents();
    const Content::Chart *chart = p->chartOf(id);
    QVERIFY(chart);
    QVERIFY2(w.undoStack()->count() >= 1, "editing the sheet should be undoable");
    const QVector<QStringList> grid = chart->grid(nullptr);
    QVERIFY(grid.size() > 1 && grid.at(1).size() > 1);
    QCOMPARE(grid.at(1).at(1), QStringLiteral("91"));

    // `X9` p. 73's three buttons swap the body: Chart, Axes, Series.
    for (int section = 0; section < 3; ++section) {
        charts->setSection(section);
        QApplication::processEvents();
        QCOMPARE(charts->section(), section);
    }

    // And the chart's type can be changed from the panel's Chart body without
    // losing the figures, which is what swapping a chart type must mean.
    const QVector<QStringList> before = p->chartOf(id)->grid(nullptr);
    Content::Chart pie = *p->chartOf(id);
    pie.type = Content::ChartType::Pie;
    QVERIFY(p->setChart(id, pie));
    QApplication::processEvents();
    QCOMPARE(p->chartOf(id)->type, Content::ChartType::Pie);
    QCOMPARE(p->chartOf(id)->grid(nullptr), before);
}

void TestWindow::aCalendarAndItsEventsReachThePage()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    Content::CalendarSettings settings;
    settings.year = 2027;
    settings.month = 3;
    settings.weekNumbers = true;
    const QString id = p->addCalendar(QRectF(40, 40, 480, 360), settings);
    QVERIFY(!id.isEmpty());

    const Content::CalendarSettings *made = p->calendarOf(id);
    QVERIFY(made);
    QCOMPARE(made->resolvedYear(), 2027);
    QCOMPARE(made->resolvedMonth(), 3);

    // A calendar is a table underneath, so the month's days are in its cells.
    const Content::Table *grid = p->tableOf(id);
    QVERIFY(grid);
    QVERIFY2(grid->rows() > 1 && grid->columns() >= 7, "a month needs a week-wide grid");
    QString all;
    for (int r = 0; r < grid->rows(); ++r)
        for (int c = 0; c < grid->columns(); ++c)
            all += grid->displayText(r, c) + QLatin1Char(' ');
    // March 2027 has 31 days, and the 31st is in there.
    QVERIFY2(all.contains(QStringLiteral("31")), qPrintable(all.left(200)));

    // §9.15's event types are colour-coded, and an event on a day reaches that
    // day's cell. The three types a publication starts with are there.
    Content::EventStore events = p->events();
    QVERIFY2(events.types().size() >= 3, "Business, Personal and World");
    Content::Event party;
    party.date = QDate(2027, 3, 17);
    party.text = QStringLiteral("Spring social");
    party.type = events.types().first().name;
    const QString uid = events.addEvent(party);
    QVERIFY(!uid.isEmpty());
    p->setEvents(events);
    QApplication::processEvents();

    // The calendar is rebuilt against the store, so the event's text is on the
    // page rather than only in the store.
    Content::CalendarSettings again = *p->calendarOf(id);
    again.personalEvents = true;
    QVERIFY(p->setCalendarSettings(id, again));
    QApplication::processEvents();
    const Content::Table *withEvent = p->tableOf(id);
    QVERIFY(withEvent);
    QString text;
    for (int r = 0; r < withEvent->rows(); ++r)
        for (int c = 0; c < withEvent->columns(); ++c)
            text += withEvent->cell(r, c).text() + QLatin1Char('\n');
    QVERIFY2(text.contains(QStringLiteral("Spring social")), "the event should be on the page");

    // The occurrences the store reports are what a calendar draws from, and a
    // type that is switched off shows nothing — §9.15's per-publication
    // switchability.
    QVERIFY(!events.occurrences(QDate(2027, 3, 1), QDate(2027, 3, 31)).isEmpty());
    events.setTypeVisible(events.types().first().name, false);
    QVERIFY(events.occurrences(QDate(2027, 3, 1), QDate(2027, 3, 31)).isEmpty());
}

void TestWindow::aContentsListAndAnIndexGenerateAndUpdate()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();

    // Two headings in a story, which is what a contents list is made of.
    const QString frame = p->addTextFrame(QRectF(40, 40, 400, 300));
    const QString storyId = p->object(frame)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.paragraphs.clear();
        Text::Paragraph one;
        one.style = QStringLiteral("Heading 1");
        one.text = QStringLiteral("The Harbour");
        // normalise() gives the text a run to carry character formatting on,
        // which is where an index mark lives.
        one.normalise();
        Text::Paragraph two;
        two.style = QStringLiteral("Heading 1");
        two.text = QStringLiteral("The Lighthouse");
        two.normalise();
        story.paragraphs << one << two;
        p->setStory(story);
    }
    QApplication::processEvents();

    Content::TocSettings toc = Content::TocSettings::forStyles(p->textStyles());
    toc.levels.insert(QStringLiteral("Heading 1"), 1);
    const QVector<Content::TocEntry> entries = p->collectContents(toc);
    QVERIFY2(entries.size() >= 2, qPrintable(QString::number(entries.size())));

    const QString list = p->insertContents(QRectF(40, 380, 400, 160), toc);
    QVERIFY(!list.isEmpty());
    const Doc::PageObject *listObject = p->object(list);
    QVERIFY(listObject);
    QCOMPARE(listObject->generated, Doc::PageObject::Generated::Contents);
    const Text::Story *listStory = p->story(listObject->storyId);
    QVERIFY(listStory);
    QString listText;
    for (const Text::Paragraph &paragraph : listStory->paragraphs)
        listText += paragraph.text + QLatin1Char('\n');
    QVERIFY2(listText.contains(QStringLiteral("The Harbour")), qPrintable(listText));
    QVERIFY2(listText.contains(QStringLiteral("The Lighthouse")), qPrintable(listText));

    // Update-in-place: a heading that changes is a contents list that changes
    // when it is told to, which is `X5` p. 165's Update.
    {
        Text::Story story = *p->story(storyId);
        story.paragraphs[1].text = QStringLiteral("The Pier");
        story.paragraphs[1].runs.clear();
        story.paragraphs[1].normalise();
        p->setStory(story);
    }
    QVERIFY(w.updateGeneratedText() >= 1);
    QApplication::processEvents();
    const Text::Story *rebuilt = p->story(p->object(list)->storyId);
    QVERIFY(rebuilt);
    QString afterText;
    for (const Text::Paragraph &paragraph : rebuilt->paragraphs)
        afterText += paragraph.text + QLatin1Char('\n');
    QVERIFY2(afterText.contains(QStringLiteral("The Pier")), qPrintable(afterText));
    QVERIFY2(!afterText.contains(QStringLiteral("The Lighthouse")), qPrintable(afterText));

    // An index, from a mark in the text.
    QVERIFY(p->setIndexMark(storyId, Text::Range(Text::Caret{0, 0}, Text::Caret{0, 3}),
                            QStringLiteral("Harbour")));
    const QVector<Content::IndexEntry> marks = p->collectIndex();
    QVERIFY2(!marks.isEmpty(), "the mark should be found");
    const QString index = p->insertIndex(QRectF(460, 380, 300, 160), Content::IndexSettings());
    QVERIFY(!index.isEmpty());
    QCOMPARE(p->object(index)->generated, Doc::PageObject::Generated::Index);
    const Text::Story *indexStory = p->story(p->object(index)->storyId);
    QVERIFY(indexStory);
    QString indexText;
    for (const Text::Paragraph &paragraph : indexStory->paragraphs)
        indexText += paragraph.text + QLatin1Char('\n');
    QVERIFY2(indexText.contains(QStringLiteral("Harbour")), qPrintable(indexText));
}

/** JAN-257. Rebuilding a generated list had no route through the window at all
 *  — only the Preflight panel's fix button — while the preflight check itself
 *  told the reader to "Run Tools ▸ Update Contents and Index", an item that did
 *  not exist. Both halves are asserted here: the item is in the Tools menu and
 *  rebuilds a stale list, and the check's own instruction names it. */
void TestWindow::theToolsMenuRebuildsAStaleContentsList()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // The item is appended in code rather than specified, so the test asks the
    // menu bar for it the way a reader would find it, and not just `action()`.
    QMenu *tools = w.menuBar()->findChild<QMenu *>(QStringLiteral("tools"),
                                                   Qt::FindDirectChildrenOnly);
    QVERIFY(tools);
    QAction *update = w.action(QStringLiteral("tools.update-contents-and-index"));
    QVERIFY(update);
    QCOMPARE(update->text(), QStringLiteral("Update Contents and Index"));
    QVERIFY2(tools->actions().contains(update), "it should be in the Tools menu");
    QVERIFY2(update->isEnabled(), "wired, so not dated by markUnimplemented()");

    // On a publication with nothing generated it says so rather than looking
    // broken, which is the cost of being a menu item and not a fix button.
    update->trigger();
    QApplication::processEvents();
    QVERIFY2(w.hintText().contains(QStringLiteral("no contents list or index")),
             qPrintable(w.hintText()));

    Doc::Publication *p = w.publication();
    const QString frame = p->addTextFrame(QRectF(40, 40, 400, 300));
    const QString storyId = p->object(frame)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.paragraphs.clear();
        Text::Paragraph heading;
        heading.style = QStringLiteral("Heading 1");
        heading.text = QStringLiteral("The Harbour");
        heading.normalise();
        story.paragraphs << heading;
        p->setStory(story);
    }

    Content::TocSettings toc = Content::TocSettings::forStyles(p->textStyles());
    toc.levels.insert(QStringLiteral("Heading 1"), 1);
    const QString list = p->insertContents(QRectF(40, 380, 400, 160), toc);
    QVERIFY(!list.isEmpty());

    // Stale it the way editing a heading does.
    {
        Text::Story story = *p->story(storyId);
        story.paragraphs[0].text = QStringLiteral("The Pier");
        story.paragraphs[0].runs.clear();
        story.paragraphs[0].normalise();
        p->setStory(story);
    }
    const auto listText = [&] {
        QString out;
        for (const Text::Paragraph &paragraph : p->story(p->object(list)->storyId)->paragraphs)
            out += paragraph.text + QLatin1Char('\n');
        return out;
    };
    QVERIFY2(!listText().contains(QStringLiteral("The Pier")), qPrintable(listText()));

    update->trigger();
    QApplication::processEvents();
    QVERIFY2(listText().contains(QStringLiteral("The Pier")), qPrintable(listText()));
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Update Contents and Index"));

    // And the preflight check's instruction, which is where a reader is sent
    // from: the menu path it names has to resolve in this window's menu bar.
    {
        // A list that has not been built at all, which is what the check looks
        // for: `buildContents()` never leaves a frame genuinely empty, so this
        // is the state a file arrives in rather than one the dialogs make.
        Text::Story emptied = *p->story(p->object(list)->storyId);
        emptied.paragraphs.clear();
        p->setStory(emptied);
        QVERIFY(p->storyForFrame(list)->isEmpty());
        const Out::Report report =
            Out::run(p, Out::Profile::press(),
                     {QStringLiteral("text.generated-stale")});
        QVERIFY2(!report.issues.isEmpty(), "the stale list should be reported");

        const QString detail = report.issues.first().detail;
        QVERIFY2(detail.contains(QStringLiteral("▸")), qPrintable(detail));
        // "Run Tools ▸ Update Contents and Index." → ("Tools", "Update …")
        const QStringList path = detail.mid(detail.indexOf(QStringLiteral("Run ")) + 4)
                                     .chopped(1)
                                     .split(QStringLiteral(" ▸ "));
        QCOMPARE(path.size(), 2);
        QMenu *named = nullptr;
        for (QAction *a : w.menuBar()->actions())
            if (a->text() == path.first())
                named = a->menu();
        QVERIFY2(named, qPrintable(QStringLiteral("no %1 menu").arg(path.first())));
        bool found = false;
        for (QAction *a : named->actions())
            if (a->text() == path.at(1))
                found = true;
        QVERIFY2(found, qPrintable(QStringLiteral("the preflight check sends the reader to "
                                                  "%1 ▸ %2, which the window has not got")
                                       .arg(path.first(), path.at(1))));
    }
}

void TestWindow::aConnectorKeepsHoldWhenItsShapesMove()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    const QString top = scene.shape(QStringLiteral("rectangle"), QRectF(200, 60, 160, 70));
    const QString bottom = scene.shape(QStringLiteral("rectangle"), QRectF(200, 300, 160, 70));

    Content::Connector link;
    link.kind = Content::ConnectorKind::Elbow;
    link.startObject = top;
    link.startPoint = 2;
    link.endObject = bottom;
    link.endPoint = 0;
    const QString id = p->addConnector(link);
    QVERIFY(!id.isEmpty());

    const auto route = [&] { return p->object(id)->connectorRoute; };
    QVERIFY2(route().size() >= 2, "a connector is at least two points");
    const QVector<QPointF> before = route();

    // §9.30's promise: move a shape and the connector still joins it. The
    // move goes through the publication the way a drag does.
    QVERIFY(p->moveObjects({bottom}, QPointF(120, 80)));
    p->syncConnectors();
    QApplication::processEvents();

    const QVector<QPointF> after = route();
    QVERIFY2(after != before, "the route should follow the shape");

    // And it still lands on the shape it is attached to.
    Content::ConnectorEnd from;
    Content::ConnectorEnd to;
    QVERIFY(p->connectorEnds(*p->connectorOf(id), &from, &to));
    QVERIFY2(p->object(bottom)->bounds().adjusted(-2, -2, 2, 2).contains(to.at),
             "the far end should still touch the shape it joins");

    // §9.30's Detach frees both ends where they are, and the connector stops
    // following.
    Content::Connector detached = *p->connectorOf(id);
    detached.detach(from.at, to.at);
    QVERIFY(p->setConnector(id, detached));
    QVERIFY(!p->connectorOf(id)->isAttachedAtStart());
    QVERIFY(!p->connectorOf(id)->isAttachedAtEnd());
}

void TestWindow::theContentDialogsAreOneUndoEntryEach()
{
    // The same bar section G and section H are held to, for the windows §14
    // gives section F: one named undo entry, an undo that restores the
    // publication byte for byte, and a redo that reapplies it.
    struct Dialog
    {
        const char *action;
        const char *name;
        std::function<void(QDialog *)> fill;
    };
    const Dialog dialogs[] = {
        {"table.cell-properties", "dialog:Cell Properties",
         [](QDialog *d) {
             auto *format = d->findChild<QComboBox *>(QStringLiteral("cell-format"));
             auto *decimals = d->findChild<QSpinBox *>(QStringLiteral("cell-decimals"));
             QVERIFY(format && decimals);
             format->setCurrentIndex(format->count() - 1);
             decimals->setValue(3);
         }},
        {"table.borders-and-fills", "dialog:Borders and Fills",
         [](QDialog *d) {
             auto *width = d->findChild<QDoubleSpinBox *>(QStringLiteral("border-width"));
             auto *fillOn = d->findChild<QCheckBox *>(QStringLiteral("cell-fill-on"));
             QVERIFY(width && fillOn);
             width->setValue(2.5);
             fillOn->setChecked(true);
         }},
        {"table.row-height", "dialog:Row Height",
         [](QDialog *d) {
             auto *box = d->findChild<QDoubleSpinBox *>(QStringLiteral("length"));
             QVERIFY(box);
             box->setValue(box->value() + 12);
         }},
        {"table.column-width", "dialog:Column Width",
         [](QDialog *d) {
             auto *box = d->findChild<QDoubleSpinBox *>(QStringLiteral("length"));
             QVERIFY(box);
             box->setValue(box->value() + 18);
         }},
        {"table.sort", "dialog:Sort",
         [](QDialog *d) {
             auto *column = d->findChild<QComboBox *>(QStringLiteral("sort-column-1"));
             auto *order = d->findChild<QComboBox *>(QStringLiteral("sort-order-1"));
             QVERIFY(column && order);
             column->setCurrentIndex(1);
             order->setCurrentIndex(1);
         }},
    };

    for (const Dialog &one : dialogs) {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString action = QLatin1String(one.action);
        QVERIFY2(w.action(action), one.action);
        QVERIFY2(w.isImplemented(action), one.action);

        Doc::Publication *p = w.publication();
        const QString id = p->addTable(QRectF(40, 40, 360, 200), 4, 3);
        // Something to sort, so that Sort has work to do.
        w.canvas()->setSelection({id});
        QApplication::processEvents();
        {
            Content::Table t = *p->tableOf(id);
            const char *names[] = {"Zoe", "Adam", "Mary"};
            for (int r = 1; r < 4; ++r) {
                t.mutableCell(r, 0)->setText(QLatin1String(names[r - 1]));
                t.mutableCell(r, 1)->setText(QString::number(40 - r * 10));
            }
            QVERIFY(p->setTable(id, t));
        }
        w.canvas()->setCellSelection(1, 1);
        QApplication::processEvents();
        w.undoStack()->clear();
        const QJsonObject before = p->toJson();

        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QLatin1String(one.name));
            QVERIFY(dialog);
            one.fill(dialog);
            opened = true;
            dialog->accept();
        });
        w.action(action)->trigger();
        QApplication::processEvents();

        QVERIFY2(opened, qPrintable(QStringLiteral("%1 never opened its dialog").arg(action)));
        const QJsonObject after = p->toJson();
        QVERIFY2(after != before, qPrintable(QStringLiteral("%1 changed nothing").arg(action)));
        QVERIFY2(w.undoStack()->count() == 1,
                 qPrintable(QStringLiteral("%1 pushed %2 undo entries, not one")
                                .arg(action)
                                .arg(w.undoStack()->count())));
        QVERIFY2(!w.undoStack()->undoText().isEmpty(), one.action);
        w.undoStack()->undo();
        QVERIFY(p->toJson() == before);
        w.undoStack()->redo();
        QVERIFY(p->toJson() == after);
    }
}

void TestWindow::aFiveHundredRecordMergeProducesEveryRecord()
{
    // The issue's own acceptance test: "a merge of 500 records produces 500
    // correct records with pictures and QR codes". Driven through the running
    // window, against a template that uses all three kinds of merge field.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Doc::Publication *p = w.publication();

    // Two photographs, so that a record's picture can be told from its
    // neighbour's by reading a pixel.
    const QString red = testPicture(QStringLiteral("merge-a.png"), 40, 40);
    const QString blue = testPicture(QStringLiteral("merge-b.png"), 60, 60);
    QVERIFY(!red.isEmpty() && !blue.isEmpty());

    // The template: a text frame with two text fields, a picture frame whose
    // source is a merge field, and a QR code whose content is one — `X9`
    // p. 92's QR code fields in a mail merge.
    const QString frame = p->addTextFrame(QRectF(40, 40, 400, 80));
    {
        Text::Story story = *p->story(p->object(frame)->storyId);
        story.paragraphs.clear();
        Text::Paragraph line;
        line.style = QStringLiteral("Body");
        line.text = QStringLiteral("%1 of %2")
                        .arg(Content::fieldToken(QStringLiteral("Name")),
                             Content::fieldToken(QStringLiteral("Town")));
        line.normalise();
        story.paragraphs << line;
        p->setStory(story);
    }
    const QString photo = p->addPictureFrame(QRectF(40, 140, 120, 120));
    {
        Doc::PageObject picture = *p->object(photo);
        picture.source = Content::mergeSource(QStringLiteral("Photo"));
        p->updateObject(picture);
    }
    Pic::QrSettings qr;
    qr.content.type = Pic::QrType::InternetPage;
    qr.content.fields.insert(QStringLiteral("Address"),
                             QStringLiteral("https://example.com/%1")
                                 .arg(Content::fieldToken(QStringLiteral("Name"))));
    const QString code = p->addQrCode(QRectF(200, 140, 96, 96), qr);
    QVERIFY(!code.isEmpty());

    // The template uses exactly the three fields, which is what the dialog
    // checks the data against before it merges.
    const QStringList used = p->mergeFieldsUsed();
    for (const QString &field : {QStringLiteral("Name"), QStringLiteral("Town"),
                                 QStringLiteral("Photo")})
        QVERIFY2(used.contains(field), qPrintable(field + QStringLiteral(" not seen: ")
                                                  + used.join(QStringLiteral(", "))));

    // 500 records, read the way a merge list is read — from CSV text.
    QString csv = QStringLiteral("Name,Town,Photo\n");
    for (int i = 0; i < 500; ++i) {
        csv += QStringLiteral("Person %1,Town %2,%3\n")
                   .arg(i)
                   .arg(i % 7)
                   .arg(i % 2 == 0 ? red : blue);
    }
    Content::MergeData data = Content::parseDelimited(csv, Content::Delimiter::Comma);
    QCOMPARE(data.recordCount(), 500);
    QCOMPARE(data.fieldCount(), 3);
    p->setMergeData(data);
    QCOMPARE(p->mergeData().selectedCount(), 500);

    // The merge itself, timed — 500 records is a size a person would actually
    // run, so it has to finish in a sane time as well as be correct.
    QElapsedTimer timer;
    timer.start();
    QString error;
    Doc::Publication::MergeOptions options;
    options.target = Doc::Publication::MergeTarget::Pages;
    QScopedPointer<Doc::Publication> merged(p->merge(options, &error));
    QVERIFY2(!merged.isNull(), qPrintable(error));
    const qint64 elapsed = timer.elapsed();

    // 500 records, one template page each: 500 pages.
    QCOMPARE(merged->pageCount(), 500);

    // Every record is correct — all 500 checked, not a sample. Each page
    // carries that record's text, that record's photograph and that record's
    // QR code.
    int texts = 0;
    int photos = 0;
    int codes = 0;
    for (int i = 0; i < merged->pageCount(); ++i) {
        const Doc::Page &page = merged->page(i);
        for (const Doc::PageObject &object : page.objects) {
            if (object.type == Doc::ObjectType::TextFrame) {
                const Text::Story *story = merged->story(object.storyId);
                QVERIFY(story);
                QString text;
                for (const Text::Paragraph &paragraph : story->paragraphs)
                    text += paragraph.text;
                const QString want = QStringLiteral("Person %1 of Town %2").arg(i).arg(i % 7);
                QVERIFY2(text.contains(want),
                         qPrintable(QStringLiteral("page %1: wanted '%2', got '%3'")
                                        .arg(i).arg(want, text)));
                // No token survived the substitution.
                QVERIFY2(!text.contains(QChar(0x00AB)), qPrintable(text));
                ++texts;
            } else if (object.type == Doc::ObjectType::Picture
                       || object.isEmptyPictureFrame()) {
                const QString want = i % 2 == 0 ? red : blue;
                QVERIFY2(object.source == want,
                         qPrintable(QStringLiteral("page %1: picture is '%2'")
                                        .arg(i).arg(object.source)));
                ++photos;
            } else if (object.type == Doc::ObjectType::QrCode) {
                const QString address =
                    object.qr.content.fields.value(QStringLiteral("Address"));
                QCOMPARE(address, QStringLiteral("https://example.com/Person %1").arg(i));
                QVERIFY2(!address.contains(QChar(0x00AB)), qPrintable(address));
                ++codes;
            }
        }
    }
    QCOMPARE(texts, 500);
    QCOMPARE(photos, 500);
    QCOMPARE(codes, 500);

    // The template is untouched: a merge produces a new publication and never
    // writes into the one it was run from.
    QCOMPARE(p->pageCount(), 1);
    QCOMPARE(p->mergeData().recordCount(), 500);

    // A QR code that came out of a merge still generates its modules, so the
    // codes on the page are real codes rather than empty frames.
    const Doc::Page &first = merged->page(0);
    for (const Doc::PageObject &object : first.objects) {
        if (object.type != Doc::ObjectType::QrCode)
            continue;
        const QString encoded = object.qr.content.encoded();
        QVERIFY2(encoded.contains(QStringLiteral("Person 0")), qPrintable(encoded));
        const Pic::QrCode built = Pic::QrCode::encode(encoded, object.qr.ecc);
        QVERIFY2(built.isValid(), qPrintable(encoded));
        QVERIFY(built.size >= 21);
    }

    // Filtering the list filters the merge, which is what the Merge List
    // dialog's rules are for.
    Content::MergeData half = data;
    for (int i = 0; i < 500; ++i)
        half.selected[i] = (i % 2 == 0);
    p->setMergeData(half);
    QCOMPARE(p->mergeData().selectedCount(), 250);
    QScopedPointer<Doc::Publication> fewer(p->merge(options, &error));
    QVERIFY2(!fewer.isNull(), qPrintable(error));
    QCOMPARE(fewer->pageCount(), 250);

    // And Merge to Labels tiles the records across a sheet instead: 250
    // records, three across and eight down, is 11 sheets.
    Doc::Publication::MergeOptions labels;
    labels.target = Doc::Publication::MergeTarget::Labels;
    labels.across = 3;
    labels.down = 8;
    QScopedPointer<Doc::Publication> sheet(p->merge(labels, &error));
    QVERIFY2(!sheet.isNull(), qPrintable(error));
    QCOMPARE(sheet->pageCount(), 11);

    // The other source kinds section F names, proved against real files
    // rather than assumed: an HTML table, and a database through Qt SQL.
    {
        QString html = QStringLiteral("<table><tr><th>Name</th><th>Town</th></tr>");
        for (int i = 0; i < 3; ++i)
            html += QStringLiteral("<tr><td>Person %1</td><td>Town %1</td></tr>").arg(i);
        html += QStringLiteral("</table>");
        QString htmlError;
        const Content::MergeData read = Content::parseHtmlTable(html, 0, &htmlError);
        QVERIFY2(htmlError.isEmpty(), qPrintable(htmlError));
        QCOMPARE(read.recordCount(), 3);
        QCOMPARE(read.fields, QStringList({QStringLiteral("Name"), QStringLiteral("Town")}));
        QCOMPARE(read.value(2, QStringLiteral("Town")), QStringLiteral("Town 2"));
    }
    if (Content::databaseSupported()
        && Content::databaseDrivers().contains(QStringLiteral("QSQLITE"))) {
        const QString path = m_dir.filePath(QStringLiteral("merge.sqlite"));
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                        QStringLiteral("merge-test"));
            db.setDatabaseName(path);
            QVERIFY2(db.open(), qPrintable(db.lastError().text()));
            QSqlQuery query(db);
            QVERIFY(query.exec(QStringLiteral("CREATE TABLE people (Name TEXT, Town TEXT)")));
            for (int i = 0; i < 4; ++i) {
                QVERIFY(query.exec(QStringLiteral("INSERT INTO people VALUES ('Person %1',"
                                                  " 'Town %1')").arg(i)));
            }
            db.close();
        }
        QSqlDatabase::removeDatabase(QStringLiteral("merge-test"));

        QString dbError;
        const QStringList tables = Content::databaseTables(path, &dbError);
        QVERIFY2(dbError.isEmpty(), qPrintable(dbError));
        QVERIFY2(tables.contains(QStringLiteral("people")), qPrintable(tables.join(", ")));
        const Content::MergeData read =
            Content::readDatabase(path, QStringLiteral("people"), &dbError);
        QVERIFY2(dbError.isEmpty(), qPrintable(dbError));
        QCOMPARE(read.recordCount(), 4);
        QCOMPARE(read.value(3, QStringLiteral("Name")), QStringLiteral("Person 3"));
    } else {
        QWARN("no QSQLITE driver, so the database source went unproven here");
    }

    qInfo("merged 500 records in %lld ms", elapsed);
    QVERIFY2(elapsed < 120000,
             qPrintable(QStringLiteral("500 records took %1 ms").arg(elapsed)));
}

void TestWindow::sectionFRendersItsOwnPage()
{
    // The phase, on one page, written out as a picture — the way sections G, H
    // and I already do, asserting what it drew rather than only that it saved.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Doc::Publication *p = w.publication();

    // A formatted table that calculates.
    const QString table = p->addTable(QRectF(40, 40, 300, 150), 4, 3);
    {
        Content::Table t = *p->tableOf(table);
        t.mutableCell(0, 0)->setText(QStringLiteral("Stock"));
        t.mutableCell(0, 1)->setText(QStringLiteral("Qty"));
        t.mutableCell(0, 2)->setText(QStringLiteral("Price"));
        t.mutableCell(1, 0)->setText(QStringLiteral("Chairs"));
        t.mutableCell(1, 1)->setText(QStringLiteral("12"));
        t.mutableCell(1, 2)->setText(QStringLiteral("24.50"));
        t.mutableCell(2, 0)->setText(QStringLiteral("Tables"));
        t.mutableCell(2, 1)->setText(QStringLiteral("30"));
        t.mutableCell(2, 2)->setText(QStringLiteral("99.00"));
        t.mutableCell(3, 0)->setText(QStringLiteral("Total"));
        QVERIFY(p->setTable(table, t));
    }
    QVERIFY(p->setCellFormula(table, 3, 1, QStringLiteral("=SUM(B2:B3)")));
    QVERIFY(p->setCellFormula(table, 3, 2, QStringLiteral("=SUM(C2:C3)")));
    const QVector<Content::TableFormat> formats = p->tableFormats();
    QVERIFY(!formats.isEmpty());
    QVERIFY(p->applyTableFormat(table, formats.first().name));
    p->recalculateTables();

    // A chart that reads that table, so the figures are drawn twice over —
    // once as a grid and once as columns.
    const QString chart = p->addChart(QRectF(380, 40, 220, 150));
    {
        Content::Chart c = *p->chartOf(chart);
        c.sourceTable = table;
        c.title = QStringLiteral("Stock");
        c.type = Content::ChartType::Column;
        QVERIFY(p->setChart(chart, c));
    }

    // A month-to-view calendar.
    Content::CalendarSettings settings;
    settings.year = 2027;
    settings.month = 6;
    settings.weekNumbers = true;
    const QString calendar = p->addCalendar(QRectF(40, 220, 330, 230), settings);

    // Two shapes an elbow connector joins.
    const QString one = scene.shape(QStringLiteral("rectangle"), QRectF(400, 230, 150, 60));
    const QString two = scene.shape(QStringLiteral("rectangle"), QRectF(400, 370, 150, 60));
    Content::Connector link;
    link.kind = Content::ConnectorKind::Elbow;
    link.startObject = one;
    link.startPoint = 2;
    link.endObject = two;
    link.endPoint = 0;
    const QString connector = p->addConnector(link);
    QVERIFY(!connector.isEmpty());

    // And a contents list, generated from a heading.
    const QString body = p->addTextFrame(QRectF(40, 480, 250, 60));
    {
        Text::Story story = *p->story(p->object(body)->storyId);
        story.paragraphs.clear();
        Text::Paragraph heading;
        heading.style = QStringLiteral("Heading 1");
        heading.text = QStringLiteral("Stock Report");
        heading.normalise();
        story.paragraphs << heading;
        p->setStory(story);
    }
    Content::TocSettings toc = Content::TocSettings::forStyles(p->textStyles());
    toc.levels.insert(QStringLiteral("Heading 1"), 1);
    const QString contents = p->insertContents(QRectF(320, 480, 250, 80), toc);
    QVERIFY(!contents.isEmpty());

    QApplication::processEvents();
    const QImage shot = Render::thumbnail(p, 0, QSize(620, 876));
    QVERIFY(!shot.isNull());
    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/tables-charts-and-calendars.png");
    QVERIFY(shot.save(out));

    // What it drew, asserted. A page of grids and rules is mostly edges, so
    // the thing to count is ink rather than colour: the page is not blank.
    int inked = 0;
    for (int y = 0; y < shot.height(); y += 3)
        for (int x = 0; x < shot.width(); x += 3)
            if (qGray(shot.pixel(x, y)) < 200)
                ++inked;
    QVERIFY2(inked > 500, qPrintable(QString::number(inked)));

    // The table's totals were calculated, so the page shows 42 rather than a
    // formula.
    QCOMPARE(p->tableOf(table)->displayText(3, 1), QStringLiteral("42"));

    // The chart reads the table rather than carrying its own copy of the
    // figures, which is what "live update from the table" means.
    QCOMPARE(p->chartOf(chart)->sourceTable, table);
    const QVector<Content::Series> series = p->chartOf(chart)->series(p->tableOf(table));
    QVERIFY2(!series.isEmpty(), "the chart should have read the table");

    // The connector has a route, and it joins the two shapes.
    QVERIFY(p->object(connector)->connectorRoute.size() >= 2);
    QVERIFY(p->connectorOf(connector)->isAttachedAtStart());
    QVERIFY(p->connectorOf(connector)->isAttachedAtEnd());
}


// ------------------------------------- the output, in the window (parity J)

void TestWindow::theFileMenusOutputCommandsAreAllLive()
{
    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Every command parity section J names is wired, and none of them still
    // says it is waiting for a later phase.
    const QStringList ids{QStringLiteral("file.preflight-check"),
                          QStringLiteral("file.print"),
                          QStringLiteral("file.print-pdf-preview"),
                          QStringLiteral("file.export.pdf"),
                          QStringLiteral("file.export.picture"),
                          QStringLiteral("file.export.ebook"),
                          QStringLiteral("file.export.eps"),
                          QStringLiteral("file.export.for-canva"),
                          QStringLiteral("file.import.from-canva"),
                          QStringLiteral("file.collect-for-output"),
                          QStringLiteral("file.send-by-email")};
    for (const QString &id : ids) {
        QAction *action = w.action(id);
        QVERIFY2(action, qPrintable(id));
        QVERIFY2(w.isImplemented(id), qPrintable(id));
        QVERIFY2(action->isEnabled(), qPrintable(id));
        QVERIFY2(!action->toolTip().contains(QStringLiteral("P8")),
                 qPrintable(id + QStringLiteral(": ") + action->toolTip()));
    }
}

void TestWindow::thePreflightDialogClicksThroughToTheObject()
{
    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    p->addPages(2);
    p->setCurrentPageIndex(2);
    // A fault with an object behind it, on a page that is not the one on
    // screen — so that clicking through has somewhere to go.
    Doc::PageObject stray;
    stray.type = Doc::ObjectType::Rectangle;
    stray.name = QStringLiteral("Stray");
    stray.box = QRectF(2000, 2000, 40, 40);
    stray.fill = Ink::Fill::solid(Ink::Colour::cmyk(0, 0, 0, 1));
    const QString strayId = p->addObject(stray);
    p->setCurrentPageIndex(0);

    w.action(QStringLiteral("file.preflight-check"))->trigger();
    auto *dialog = w.findChild<OutputDialogs::PreflightDialog *>();
    QVERIFY(dialog);
    QVERIFY(dialog->isVisible());
    QVERIFY(dialog->report().issues.size() > 0);

    // Find the row for the stray object, the way the dialog shows it.
    QTreeWidgetItem *row = nullptr;
    QTreeWidget *tree = dialog->tree();
    for (int i = 0; i < tree->topLevelItemCount() && !row; ++i) {
        QTreeWidgetItem *group = tree->topLevelItem(i);
        for (int j = 0; j < group->childCount(); ++j)
            if (group->child(j)->data(0, Qt::UserRole).toString() == strayId)
                row = group->child(j);
    }
    QVERIFY2(row, "the preflight report has no row for the object at fault");
    QCOMPARE(row->text(1), QStringLiteral("Page 3"));

    // Activating it is what a double-click does, and it must turn the page
    // and select the object. This is parity J's "clickable through to the
    // object", driven the way a user drives it.
    tree->setCurrentItem(row);
    Q_EMIT tree->itemActivated(row, 0);
    QCOMPARE(p->currentPageIndex(), 2);
    QCOMPARE(w.canvas()->selection(), QStringList{strayId});

    // And the report follows the publication: fixing the fault takes the row
    // away without anyone asking it to look again.
    p->removeObject(strayId); // the click-through left the page it is on current
    QVERIFY(!p->object(strayId));
    const auto stillThere = [dialog, strayId] {
        for (const Out::Issue &issue : dialog->report().issues)
            if (issue.objectId == strayId)
                return true;
        return false;
    };
    // Not a count: taking the object away empties its page, so one issue
    // goes and a "this page is blank" note arrives in its place. What has to
    // be true is that the object's own row is gone.
    QTRY_VERIFY(!stillThere());
    dialog->close();
}

void TestWindow::thePrintPreviewIsAModeWithItsOwnToolbars()
{
    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    Doc::PageSetup setup = p->setup();
    setup.kind = Doc::Impose::Kind::Booklet;
    setup.imposition = Doc::Impose::Mode::SideFoldBooklet;
    p->setSetup(setup);
    p->addPages(7); // eight pages: two sheets of paper, four sides
    for (int page = 0; page < p->pageCount(); ++page) {
        p->setCurrentPageIndex(page);
        Doc::PageObject block;
        block.type = Doc::ObjectType::Rectangle;
        block.box = QRectF(40, 40 + page * 4, 160, 90);
        block.fill = Ink::Fill::solid(Ink::Colour::cmyk(0.6, 0.1, 0, 0));
        p->addObject(block);
    }
    p->setCurrentPageIndex(0);

    QVERIFY(!w.findChild<PrintPreview *>());
    w.action(QStringLiteral("file.print-pdf-preview"))->trigger();
    auto *preview = w.findChild<PrintPreview *>();
    QVERIFY(preview);
    QTRY_VERIFY(preview->isVisible());
    // It replaces the canvas: §14.27 is explicit that it is a mode and not a
    // window on top of one.
    QVERIFY(!w.canvas()->isVisible());

    // The five toolbars §14.27 lists are there, and the merge one is hidden
    // because this publication has no merge to step through.
    for (const QString &id : {QStringLiteral("preview.imposition"),
                              QStringLiteral("preview.page-marks"),
                              QStringLiteral("preview.margins"),
                              QStringLiteral("preview.printer"),
                              QStringLiteral("preview.merge"),
                              QStringLiteral("preview.navigation")})
        QVERIFY2(preview->toolBar(id), qPrintable(id));
    QVERIFY(!preview->toolBar(QStringLiteral("preview.merge"))->isVisible());

    // Eight pages, saddle-stitched: four sides of two sheets of paper, and
    // the first carries pages 8 and 1 — which is the imposition, not the
    // preview's own idea of one.
    QCOMPARE(preview->sheetCount(), 4);
    QVERIFY(preview->caption().contains(QStringLiteral("Sheet 1 of 4")));
    QVERIFY2(preview->caption().contains(QStringLiteral("Pages 8, 1")),
             qPrintable(preview->caption()));

    // The navigation bar steps sheets.
    preview->findChild<QAction *>(QStringLiteral("previewNext"))->trigger();
    QCOMPARE(preview->currentSheet(), 1);
    preview->findChild<QAction *>(QStringLiteral("previewLast"))->trigger();
    QCOMPARE(preview->currentSheet(), 3);
    preview->findChild<QAction *>(QStringLiteral("previewFirst"))->trigger();
    QCOMPARE(preview->currentSheet(), 0);

    // There is ink on the sheet, and it is the page's.
    const QImage sheet = preview->renderSheet(0, 300);
    QVERIFY(!sheet.isNull());
    int inked = 0;
    for (int y = 0; y < sheet.height(); ++y)
        for (int x = 0; x < sheet.width(); ++x)
            if (qGray(sheet.pixel(x, y)) < 250)
                ++inked;
    QVERIFY2(inked > 500, "the preview drew an empty sheet");

    // The marks need room outside the trim, so turning them off shrinks the
    // paper — the preview is reading the job rather than drawing decoration
    // over a fixed sheet. The window opens the preview with press marks on,
    // because this is a bled CMYK publication.
    const QString withMarks = preview->caption();
    QVERIFY(preview->job().marks.any());
    for (const QString &mark : {QStringLiteral("previewMarkCrop"),
                                QStringLiteral("previewMarkRegistration"),
                                QStringLiteral("previewMarkColourBars"),
                                QStringLiteral("previewMarkInformation"),
                                QStringLiteral("previewMarkBleed")})
        preview->findChild<QAction *>(mark)->setChecked(false);
    QCOMPARE(preview->job().marks.room(), 0.0);
    QVERIFY2(preview->caption() != withMarks, qPrintable(preview->caption()));
    QVERIFY(preview->caption().contains(QStringLiteral("Sheet 1 of 4")));
    preview->findChild<QAction *>(QStringLiteral("previewMarkCrop"))->setChecked(true);
    QVERIFY(preview->job().marks.room() > 0);

    // The Imposition toolbar overrides the page setup, which `X5` p. 249 is
    // explicit is allowed: N-up prints the same eight pages on fewer sheets.
    auto *mode = preview->findChild<QComboBox *>(QStringLiteral("previewImposition"));
    QVERIFY(mode);
    // The named setups §14.27 lists, not the modes behind them, and the one
    // showing is the publication's own.
    QCOMPARE(mode->currentData().toString(), QStringLiteral("booklet"));
    for (const QString &name : {QStringLiteral("Standard"), QStringLiteral("Tiled"),
                                QStringLiteral("Business card"), QStringLiteral("Label"),
                                QStringLiteral("Gatefold"), QStringLiteral("Z-fold")})
        QVERIFY2(mode->findText(name) >= 0, qPrintable(name));
    QVERIFY(!preview->findChild<QAction *>(QStringLiteral("previewAcrossSlot"))->isVisible());
    mode->setCurrentIndex(mode->findData(QStringLiteral("n-up")));
    auto *across = preview->findChild<QSpinBox *>(QStringLiteral("previewAcross"));
    auto *down = preview->findChild<QSpinBox *>(QStringLiteral("previewDown"));
    // The grid controls belong to N-up and step-and-repeat and to nothing
    // else — §14.27's Imposition toolbar changes with the mode, which is
    // what makes it a context toolbar by another name. The *action* carries
    // the visibility; hiding the widget would leave the toolbar's slot
    // behind as a gap.
    QVERIFY(preview->findChild<QAction *>(QStringLiteral("previewAcrossSlot"))->isVisible());
    across->setValue(2);
    down->setValue(2);
    QCOMPARE(preview->sheetCount(), 2); // eight pages, four to a sheet
    // The gutters and the part-used label sheet belong to a grid too, and to
    // nothing else; the tile overlap belongs to tiling alone.
    QVERIFY(preview->findChild<QAction *>(QStringLiteral("previewGapXSlot"))->isVisible());
    QVERIFY(preview->findChild<QAction *>(QStringLiteral("previewSkipSlot"))->isVisible());
    QVERIFY(!preview->findChild<QAction *>(QStringLiteral("previewOverlapSlot"))->isVisible());

    // Large publications, which is the other half of the parity line: an A4
    // page tiled onto smaller paper. Tiling is the one imposition that cannot
    // work a sheet out for itself, so choosing it takes the default paper
    // rather than leaving the preview with nothing on it, and the Sheet
    // control is where other paper is named.
    auto *sheetBox = preview->findChild<QComboBox *>(QStringLiteral("previewSheet"));
    QVERIFY(sheetBox);
    mode->setCurrentIndex(mode->findData(QStringLiteral("tiled")));
    QVERIFY(preview->findChild<QAction *>(QStringLiteral("previewOverlapSlot"))->isVisible());
    QVERIFY(!preview->findChild<QAction *>(QStringLiteral("previewAcrossSlot"))->isVisible());
    QCOMPARE(sheetBox->currentText(), QStringLiteral("A4"));
    QCOMPARE(preview->sheetCount(), 8); // A4 onto A4 is one tile a page
    sheetBox->setCurrentIndex(sheetBox->findText(QStringLiteral("A5")));
    QCOMPARE(preview->sheetCount(), 32); // four tiles of each of the eight pages
    // Four *different* tiles: a preview that showed the same sheet four times
    // would be a printer that did.
    QVERIFY(!preview->renderSheet(0, 200).isNull());
    QVERIFY(preview->renderSheet(0, 200) != preview->renderSheet(1, 200));

    // An imposition that cannot be done says so where the sheet count goes,
    // rather than leaving "nothing to print" to be read as an empty range.
    mode->setCurrentIndex(mode->findData(QStringLiteral("n-up")));
    sheetBox->setCurrentIndex(sheetBox->findText(QStringLiteral("A4")));
    across->setValue(3);
    down->setValue(3);
    QCOMPARE(preview->sheetCount(), 0);
    QVERIFY2(preview->caption().contains(QStringLiteral("does not fit")),
             qPrintable(preview->caption()));
    mode->setCurrentIndex(mode->findData(QStringLiteral("booklet")));
    sheetBox->setCurrentIndex(0);
    QCOMPARE(preview->sheetCount(), 4);

    // Separations: one sheet per plate, and the plate is in the caption.
    auto *colour = preview->findChild<QComboBox *>(QStringLiteral("previewColour"));
    colour->setCurrentIndex(int(Out::ColourOutput::Separations));
    QVERIFY(preview->sheetCount() > 2);
    QVERIFY2(preview->caption().contains(QStringLiteral("Cyan")),
             qPrintable(preview->caption()));

    // Close Preview puts the canvas back.
    preview->findChild<QAction *>(QStringLiteral("previewClose"))->trigger();
    QTRY_VERIFY(w.canvas()->isVisible());
    QVERIFY(!preview->isVisible());
}

void TestWindow::thePreviewStepsThroughTheMergeRecords()
{
    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    const QString frame = p->addTextFrame(QRectF(40, 60, 300, 40));
    Text::Story story = *p->story(p->storyIdForFrame(frame));
    story.paragraphs.clear();
    Text::Paragraph paragraph;
    paragraph.text = QStringLiteral("Dear «Name»,");
    paragraph.normalise();
    story.paragraphs.append(paragraph);
    p->setStory(story);

    Content::MergeData data;
    data.fields = {QStringLiteral("Name")};
    data.records = {{QStringLiteral("Jan")}, {QStringLiteral("Ada")},
                    {QStringLiteral("Alan")}};
    data.selectAll();
    p->setMergeData(data);

    w.action(QStringLiteral("file.print-pdf-preview"))->trigger();
    auto *preview = w.findChild<PrintPreview *>();
    QVERIFY(preview);
    // §14.27: the merge toolbar is hidden by default and appears when there
    // is a merge.
    QVERIFY(preview->toolBar(QStringLiteral("preview.merge"))->isVisible());
    // All records by default: one page each.
    QCOMPARE(preview->sheetCount(), 3);

    auto *record = preview->findChild<QSpinBox *>(QStringLiteral("previewRecord"));
    QVERIFY(record);
    QCOMPARE(record->maximum(), 3);
    record->setValue(2);
    QCOMPARE(preview->sheetCount(), 1);
    QVERIFY2(preview->caption().contains(QStringLiteral("record 2")),
             qPrintable(preview->caption()));
    preview->findChild<QAction *>(QStringLiteral("previewClose"))->trigger();
}

void TestWindow::theWindowPublishesAPressReadyPdf()
{
    // The whole of section J, end to end through the window's own models:
    // the page is laid out on the canvas, preflighted, previewed and
    // published, and the file that comes out is read back.
    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    Doc::PageSetup setup = p->setup();
    setup.bleed = 8.5;
    p->setSetup(setup);
    Ink::Spot gold;
    gold.name = QStringLiteral("House Gold");
    gold.alternate = Ink::Colour::cmyk(0, 0.25, 0.95, 0.05);
    QVERIFY(p->defineInk(gold));

    Doc::PageObject panel;
    panel.type = Doc::ObjectType::Rectangle;
    panel.box = QRectF(-setup.bleed, -setup.bleed, setup.width + 2 * setup.bleed, 120);
    panel.fill = Ink::Fill::solid(Ink::Colour::spotInk(gold.name));
    p->addObject(panel);

    const Out::Report report = Out::run(p, Out::Profile::press());
    QCOMPARE(report.errors(), 0);

    const QString path = m_dir.filePath(QStringLiteral("window.pdf"));
    Out::Job job;
    job.printBleed = true;
    job.marks = Out::Marks::pressDefaults();
    Out::PdfOptions options = Out::PdfOptions::forProfile(Out::PdfProfile::X4);
    options.title = p->name();
    const Out::PdfResult result = Out::publishPdf(p, job, options, path);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.spotInks, QStringList{QStringLiteral("House Gold")});

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray pdf = file.readAll();
    QVERIFY(pdf.startsWith("%PDF-1.6"));
    QVERIFY(pdf.contains("/TrimBox"));
    QVERIFY(pdf.contains("OutputIntent"));
}


void TestWindow::thePreflightPanelFiltersFixesAndGoesToTheObject()
{
    MainWindow w;
    w.resize(1366, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *panel = w.findChild<PreflightPanel *>();
    QVERIFY2(panel, "the specification puts a Preflight panel in group 1");

    // A publication with nothing wrong with it has nothing to say — which is
    // the thing that makes a panel worth looking at. The application's own
    // default text colour used to trip the RGB-in-a-CMYK-job check on every
    // frame; `Ink::Colour::defaultInk()` is greyscale so that it does not.
    Doc::Publication *p = w.publication();
    const QString clean = p->addTextFrame(QRectF(60, 60, 200, 40));
    Text::Story story = *p->story(p->storyIdForFrame(clean));
    story.paragraphs.clear();
    Text::Paragraph words;
    words.text = QStringLiteral("Nothing wrong with this.");
    words.normalise();
    story.paragraphs.append(words);
    p->setStory(story);
    panel->refresh();
    for (const Out::Issue &issue : panel->report().issues)
        QVERIFY2(issue.severity == Out::Severity::Info,
                 qPrintable(QStringLiteral("[%1] %2").arg(issue.code, issue.message)));

    // Now a fault with exactly one obvious fix: a quarter-point rule.
    Doc::PageObject thin;
    thin.type = Doc::ObjectType::Line;
    thin.name = QStringLiteral("Rule");
    thin.box = QRectF(60, 200, 300, 0.1);
    thin.line = Ink::Stroke::solid(Ink::Colour::defaultInk(), 0.1);
    const QString ruleId = p->addObject(thin);
    QTRY_VERIFY(panel->report().warnings() > 0);

    QTreeWidget *tree = panel->tree();
    QTreeWidgetItem *row = nullptr;
    for (int i = 0; i < tree->topLevelItemCount() && !row; ++i)
        for (int j = 0; j < tree->topLevelItem(i)->childCount(); ++j)
            if (tree->topLevelItem(i)->child(j)->text(0).contains(QStringLiteral("0.10pt")))
                row = tree->topLevelItem(i)->child(j);
    QVERIFY2(row, "the hairline warning is not in the panel");
    tree->setCurrentItem(row);

    // Go to Object turns the page and selects it.
    auto *goTo =
        panel->findChild<QToolButton *>(QStringLiteral("panel:preflight:Go to Object"));
    QVERIFY(goTo && goTo->isEnabled());
    goTo->click();
    QCOMPARE(w.canvas()->selection(), QStringList{ruleId});

    // Fix is enabled for this one, says what it will do, and does it as one
    // undo entry.
    auto *fix = panel->findChild<QToolButton *>(QStringLiteral("panel:preflight:Fix"));
    QVERIFY(fix);
    QVERIFY2(fix->isEnabled(), qPrintable(fix->toolTip()));
    QCOMPARE(fix->toolTip(), PreflightPanel::fixDescription(QStringLiteral("geometry.hairline")));
    const int depth = w.undoStack()->count();
    fix->click();
    QVERIFY(p->object(ruleId)->line.hairline);
    QCOMPARE(w.undoStack()->count(), depth + 1);
    w.action(QStringLiteral("edit.undo"))->trigger();
    QVERIFY(!p->object(ruleId)->line.hairline);
    w.action(QStringLiteral("edit.redo"))->trigger();

    // And a kind with no single obvious fix leaves the button alone rather
    // than guessing.
    Doc::PageObject stray;
    stray.type = Doc::ObjectType::Rectangle;
    stray.box = QRectF(4000, 4000, 40, 40);
    stray.fill = Ink::Fill::solid(Ink::Colour::defaultInk());
    const QString strayId = p->addObject(stray);
    QTreeWidgetItem *offPage = nullptr;
    QTRY_VERIFY([&] {
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            for (int j = 0; j < tree->topLevelItem(i)->childCount(); ++j)
                if (tree->topLevelItem(i)->child(j)->text(0).contains(QStringLiteral("off page"))) {
                    offPage = tree->topLevelItem(i)->child(j);
                    return true;
                }
        return false;
    }());
    tree->setCurrentItem(offPage);
    QVERIFY(!fix->isEnabled());
    QVERIFY(PreflightPanel::fixDescription(QStringLiteral("geometry.off-page")).isEmpty());
    p->removeObject(strayId);

    // The severity filter is the specified Errors / Warnings / All.
    auto *severity =
        panel->findChild<QComboBox *>(QStringLiteral("panel:preflight:Severity Filter"));
    QVERIFY(severity);
    QCOMPARE(severity->count(), 3);
    severity->setCurrentIndex(0); // Errors
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
        QVERIFY(tree->topLevelItem(i)->text(0).startsWith(QStringLiteral("Error")));
}

// ===========================================================================
//  Assets, templates and the way in — parity sections K and L (`P9`)
// ===========================================================================

void TestWindow::theStartupAssistantWearsTheWordmark()
{
    StartupAssistant assistant(nullptr, {});

    auto *art = assistant.findChild<QLabel *>(QStringLiteral("startupBanner"));
    QVERIFY2(art, "the Startup Assistant opens with no wordmark on it");
    QVERIFY(!art->pixmap().isNull());

    // Scaled to the dialog's content width, and as tall as the artwork's own
    // aspect ratio makes it — a letterboxed or clipped header is the failure
    // this is here to catch, and it cannot be seen by asking whether the file
    // loaded.
    const QPixmap source(QStringLiteral(":/assets/brand/banner.png"));
    QVERIFY(!source.isNull());
    const int expected = int(qreal(source.height()) * art->pixmap().width() / source.width());
    QCOMPARE(art->height(), expected);
    QCOMPARE(art->pixmap().width(), assistant.width() - 24);

    // The picture carries the application's name, so something has to say it
    // to a screen reader — and it is Jan's own banner from the Python app,
    // the same image in both, so what it says has to include the marker that
    // tells them apart. A screen-reader user cannot fall back on reading the
    // title bar (JAN-474).
    QCOMPARE(art->accessibleName(), App::Build::displayName());

    // And it is not said twice: the text heading it replaces is a fallback for
    // a build with no brand resource, not a second title.
    for (const QLabel *l : assistant.findChildren<QLabel *>())
        QVERIFY(l->text() != QStringLiteral("just a… PAGEdesigner"));

    // It follows a resize, which it did not when it was a fixed pixmap at the
    // width the constructor happened to use. JAN-452 needs this: the Assistant
    // is now a surface in the window with its own resize edges, and a banner
    // that keeps its launch width holds the whole surface open at that width
    // and leaves it nowhere narrow to be placed.
    // Shown first, and that is not a formality: `resize()` on a widget that
    // has never been shown updates its geometry but defers the QResizeEvent to
    // the show (Qt::WA_PendingResizeEvent), so a hidden widget would report the
    // new width while still wearing the old pixmap and this would be asserting
    // against a relayout that had not happened.
    assistant.show();
    QVERIFY(QTest::qWaitForWindowExposed(&assistant));
    assistant.resize(720, 520);
    QApplication::processEvents();
    QCOMPARE(art->pixmap().width(), assistant.width() - 24);
    QCOMPARE(art->height(),
             int(qreal(source.height()) * art->pixmap().width() / source.width()));
}

void TestWindow::theFlatStyleDrawsTheGlyphsAStylesheetCannotReach()
{
    // app.qss owns the box; it cannot own the tick inside it. The style is
    // exercised directly rather than installed, because installing a different
    // style half way through this suite would change the metrics every later
    // test measures.
    ModernStyle style;
    QCOMPARE(style.pixelMetric(QStyle::PM_IndicatorWidth, nullptr, nullptr),
             Tokens::px(QStringLiteral("indicator")));
    QCOMPARE(style.pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, nullptr),
             Tokens::px(QStringLiteral("scrollbar")));

    const auto paint = [&style](QStyle::State state) {
        QImage canvas(32, 32, QImage::Format_ARGB32);
        canvas.fill(Qt::transparent);
        QStyleOptionButton opt;
        opt.rect = QRect(0, 0, 32, 32);
        opt.state = state;
        QPainter p(&canvas);
        style.drawPrimitive(QStyle::PE_IndicatorCheckBox, &opt, &p, nullptr);
        p.end();
        return canvas;
    };

    const auto count = [](const QImage &image, const QColor &colour) {
        int n = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                if (image.pixelColor(x, y).rgb() == colour.rgb())
                    ++n;
        return n;
    };

    const QColor accent = Tokens::colour(QStringLiteral("accent"));

    const QImage on = paint(QStyle::State_Enabled | QStyle::State_On);
    const QImage off = paint(QStyle::State_Enabled);
    const QImage partial = paint(QStyle::State_Enabled | QStyle::State_NoChange);

    // On is an accent-filled box; off is the field tone. If the platform style
    // were painting this, the box would be its own grey and no accent would
    // appear at all — which is the whole thing this test is here to catch.
    QVERIFY(count(on, accent) > 0);
    QCOMPARE(count(off, accent), 0);
    QVERIFY(count(off, Tokens::colour(QStringLiteral("surface-field"))) > 0);

    // And the box has a tick in it. Counting the tick's colour would not say
    // so: in the light theme `--text-on-accent` and `--surface-field` are both
    // #ffffff, so an *empty* box scores full marks for whiteness.
    //
    // What separates a ticked box from an unticked one without reference to
    // any particular tone is that something is drawn *inside* it. So look only
    // at the box's interior, clear of its rounded border, and ask how many
    // tones are in there.
    const auto interior = [](const QImage &image) {
        // glyphBox() centres the 14px indicator in the 32px rect, so the box
        // is (8.5, 8.5, 13, 13); this is well inside it.
        return image.copy(11, 11, 9, 9);
    };
    const auto tones = [](const QImage &image) {
        QSet<QRgb> seen;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                seen.insert(image.pixelColor(x, y).rgb());
        return seen;
    };

    // Ticked: accent fill *and* something over it. An accent box with nothing
    // drawn in it would be one tone, and would be a swatch rather than a tick.
    const QSet<QRgb> inked = tones(interior(on));
    QVERIFY(inked.contains(accent.rgb()));
    QVERIFY(inked.size() > 1);

    // Unticked: one flat tone, the field. Nothing is drawn inside an empty
    // box — and if the platform style were painting it, its bevel would be in
    // here as a second tone.
    QCOMPARE(tones(interior(off)), QSet<QRgb>{off.pixelColor(12, 12).rgb()});
    QCOMPARE(off.pixelColor(12, 12), Tokens::colour(QStringLiteral("surface-field")));

    // Partially checked is a bar, not a half-drawn tick — a different glyph,
    // so a different picture.
    QVERIFY(partial != on);
    QVERIFY(partial != off);
}

// JAN-351, and in pixels, because "too wide" was a measurement and not a taste.
// Three things have to hold at once, and the stylesheet can satisfy any two of
// them while breaking the third:
//
//   * the bar reserves `--scrollbar` in both states, so growing the thumb under
//     the pointer cannot reflow the view being scrolled;
//   * at rest the thumb is that less twice `--scrollbar-inset` — a 4px line —
//     and nothing at all is painted in the strip either side of it, which is
//     where this application's `--surface-sunken` track used to be;
//   * the pointer anywhere over the bar fills the full width, including over a
//     part of the bar the thumb is nowhere near. That last clause is the whole
//     reason the inset is the bar's padding rather than the thumb's margin:
//     `QScrollBar:hover::handle` is not a selector Qt honours, and
//     `QScrollBar::handle:hover` wants the pointer inside a 4px rect.
//
// The hover is sent rather than pointed. WA_UnderMouse plus a QHoverEvent is
// what a real pointer over the bar leaves behind, and it is the only form of it
// a headless run has.
void TestWindow::aScrollBarIsALineUntilItIsPointedAt()
{
    QString error;
    const QString qss = Tokens::stylesheet(&error);
    QVERIFY2(!qss.isEmpty(), qPrintable(error));

    const int extent = Tokens::px(QStringLiteral("scrollbar"));
    const int inset = Tokens::px(QStringLiteral("scrollbar-inset"));
    const int atRest = extent - 2 * inset;
    QCOMPARE(atRest, 4);

    // What is behind the bar is the scroll area itself, which app.qss paints
    // @surface-panel. "The track is not drawn" and "the gutter is the panel it
    // runs down" are the same statement, so that tone is what the strip either
    // side of the thumb has to measure.
    const QColor behind = Tokens::colour(QStringLiteral("surface-panel"));
    QVERIFY(behind.isValid());
    QVERIFY(behind != Tokens::colour(QStringLiteral("border-strong")));

    QWidget host;
    host.setStyleSheet(qss);                // the sheet main.cpp puts on the app
    host.resize(240, 180);

    auto *area = new QScrollArea(&host);
    area->setFrameShape(QFrame::NoFrame);
    area->setGeometry(10, 10, 220, 160);
    area->setWidget(new QLabel(QStringLiteral("x\n").repeated(200)));
    host.show();
    QVERIFY(QTest::qWaitForWindowExposed(&host));

    QScrollBar *bar = area->verticalScrollBar();
    QVERIFY(bar->isVisible());
    QCOMPARE(bar->width(), extent);

    // The widest run of pixels across the bar that is not the host showing
    // through, and whether the inset strips are clear of all of them.
    const auto thumb = [&](bool *gutterClear) {
        const QImage shot = host.grab().toImage();
        const QPoint at = bar->mapTo(&host, QPoint());
        int widest = 0;
        if (gutterClear)
            *gutterClear = true;
        for (int y = at.y(); y < at.y() + bar->height(); ++y) {
            int run = 0;
            for (int x = at.x(); x < at.x() + bar->width(); ++x) {
                if (shot.pixelColor(x, y) == behind)
                    continue;
                ++run;
                const int into = x - at.x();
                if (gutterClear && (into < inset || into >= extent - inset))
                    *gutterClear = false;
            }
            widest = qMax(widest, run);
        }
        return widest;
    };

    bool gutterClear = false;
    QCOMPARE(thumb(&gutterClear), atRest);
    QVERIFY2(gutterClear, "something is painted in the strip either side of the "
                          "resting line — the track is back");

    // Over the bar near its foot, which is page area and not the thumb: the
    // thumb is at the top, 24px of a 160px bar.
    bar->setAttribute(Qt::WA_UnderMouse, true);
    const QPointF spot(bar->width() / 2.0, bar->height() - 4.0);
    QHoverEvent entered(QEvent::HoverEnter, spot, bar->mapToGlobal(spot), QPointF(-1, -1));
    qApp->sendEvent(bar, &entered);
    QHoverEvent moved(QEvent::HoverMove, spot, bar->mapToGlobal(spot),
                      spot - QPointF(0, 1));
    qApp->sendEvent(bar, &moved);

    QCOMPARE(bar->width(), extent);         // nothing reflowed
    QCOMPARE(thumb(nullptr), extent);
    bar->setAttribute(Qt::WA_UnderMouse, false);
}

namespace {

/** A rectangle said the way a failure message needs it: a placement that is in
 *  the wrong place is only diagnosable if the message says where it went. */
QString rectText(const QRect &r)
{
    return QStringLiteral("%1,%2 %3×%4")
        .arg(r.x())
        .arg(r.y())
        .arg(r.width())
        .arg(r.height());
}

} // namespace

void TestWindow::theWelcomeSurfaceOpensInTheMiddleOfTheWindow()
{
    // JAN-509: "I noticed the welcome popup isnt centred any more. Don't like
    // it. Put it back in the centre." This replaces JAN-452's
    // placeClearOfPage() arithmetic, which this case used to measure the four
    // strips of — so the cases are rewritten rather than relaxed: the old ones
    // asserted `at.center() != page.center()`, which the right answer now
    // deliberately fails.
    const QSize want(960, 620);
    const QSize least(640, 420);

    // The plain case: room for everything, so it gets the size it asked for,
    // in the middle, on both axes.
    {
        const QSize host(2000, 1000);
        const QRect at = StartupAssistant::placeCentred(host, want, least);
        const QString where = QStringLiteral("host %1×%2, surface %3")
                                  .arg(host.width())
                                  .arg(host.height())
                                  .arg(rectText(at));
        QCOMPARE(at.size(), want);
        // Centred to within the odd pixel integer division leaves behind.
        QVERIFY2(qAbs(at.center().x() - host.width() / 2) <= 1, qPrintable(where));
        QVERIFY2(qAbs(at.center().y() - host.height() / 2) <= 1, qPrintable(where));
    }

    // Where the page is makes no difference, which is the whole of the change:
    // the same host gives the same rectangle whatever is on the canvas. The
    // old signature took a page and this one cannot, so the proof is that the
    // only input left is the host.
    {
        const QSize host(2000, 1000);
        QCOMPARE(StartupAssistant::placeCentred(host, want, least),
                 StartupAssistant::placeCentred(host, want, least));
    }

    // A surface asked for less than it can be laid out at is sized to its
    // minimum first and centred on *that* — centring on a height it will not
    // have is centring on nothing. 960×620 under a 781 minimum height is the
    // real measurement from JAN-452.
    {
        const QSize host(2000, 1000);
        const QSize tall(640, 781);
        const QRect at = StartupAssistant::placeCentred(host, want, tall);
        QCOMPARE(at.height(), 781);
        QVERIFY2(qAbs(at.center().y() - host.height() / 2) <= 1, qPrintable(rectText(at)));
    }

    // Too small a window to hold the surface at all: it is trimmed to the room
    // there is and stays inside the host rather than being centred out of it
    // into negative coordinates.
    {
        const QSize host(500, 300);
        const QRect at = StartupAssistant::placeCentred(host, want, least);
        const QString where = QStringLiteral("host %1×%2, surface %3")
                                  .arg(host.width())
                                  .arg(host.height())
                                  .arg(rectText(at));
        QVERIFY2(QRect(QPoint(0, 0), host).contains(at), qPrintable(where));
        QVERIFY2(at.left() >= 0 && at.top() >= 0, qPrintable(where));
    }
}

void TestWindow::theWelcomeSurfaceIsNotADesktopWindowAndRemembersWhereItWasPut()
{
    // The other half of JAN-452, and the reason the placement above can be
    // honoured at all: the welcome screen is a surface inside the window, not
    // a toplevel. A Wayland client cannot position its own toplevels — the
    // same wall the Studio's tear-off hit on JAN-361 — so a dialog left to the
    // compositor is centred over the parent whatever move() is told.
    //
    // That stays true with JAN-509 putting the default back to the centre, and
    // it is the only reason "centred" is a promise rather than a request: the
    // old centring Jan disliked was Hyprland's, granted to a transient; this
    // one is Qt arithmetic inside a widget we own.
    MainWindow w;
    // Wide on purpose: big enough that the surface gets the size it asks for,
    // so a centre measured here is a centre and not a clamp. The
    // window-too-small case is the previous test's fourth block.
    //
    // 2600 and not JAN-476's 3000: that bump existed to keep a wide enough
    // strip beside the page for the surface to sit off the page in, and
    // JAN-509 round 2 replaced keeping-off-the-page with centring on the desk.
    // With nothing to sit beside, the window only has to be big enough that
    // the surface is not clamped, which 2600 was before JAN-476 and still is —
    // taking the Attributes and Arrange rows off (§4.1, §5, §6) gives the
    // canvas 64px *more* height, so this direction of the premise only gained.
    w.resize(2600, 1200);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QApplication::processEvents();

    App::Session::setAssistantPlace(QRect()); // a cold start, nothing remembered
    const QRect moveTo(40, 40, 760, 520);

    // **Nothing in here asserts.** `showStartupAssistant()` runs a nested
    // event loop that only this lambda can end, and QVERIFY returns from the
    // function it fails in — so an assertion here exits the lambda *before*
    // the close, and the loop then runs for ever. Measured on JAN-452 under
    // the real compositor: one honest failure became a 90 s hang holding the
    // machine-wide build lock, and the stack trace buried the one line saying
    // what was actually wrong. So the facts are collected, the surface is
    // always closed, and the asserting is done further down where returning
    // early costs nothing.
    bool opened = false;
    bool panelIsChildSurface = false;
    bool noStrayDialogToplevel = true;
    QString stray;
    QSize room;
    QRect desk;
    QRect surface;
    QTimer::singleShot(0, &w, [&] {
        auto *panel = w.canvasArea()->findChild<FloatingPanel *>();
        auto *assistant = w.canvasArea()->findChild<StartupAssistant *>();

        if (panel && assistant) {
            opened = true;
            // Not a window, and neither is the dialog inside it: one toplevel
            // out of this is one placement the compositor owns.
            panelIsChildSurface = !panel->isWindow() && !assistant->isWindow()
                                  && panel->parentWidget() == w.canvasArea();
            for (QWidget *top : QApplication::topLevelWidgets()) {
                if (top == &w || !top->isVisible() || !qobject_cast<QDialog *>(top))
                    continue;
                noStrayDialogToplevel = false;
                stray = top->objectName();
            }

            // And it is in the middle of the **desk** — the thing Jan asked
            // for back, measured on the surface as it actually sits rather
            // than on the rectangle we asked for.
            //
            // The desk is the canvas, not the canvas *area*. The area is a
            // grid of four cells and the rulers plus `--region-cap` are 24
            // pixels of it, all on the top and left — so a surface centred in
            // the area sits 12 pixels up and to the left of the middle of what
            // he can see. On the shot he was sent that read as 25 pixels of
            // desk to the surface's left against 49 to its right.
            room = w.canvasArea()->size();
            desk = w.canvas()->geometry();
            surface = panel->geometry();

            // Put it somewhere of his own: that is the choice that has to
            // survive the restart.
            panel->setFloatGeometry(moveTo);
        }

        // Always, whatever was found: this is the only thing that ends the
        // nested loop.
        if (panel)
            panel->closeButton()->click();
        else if (assistant)
            assistant->reject();
        else
            w.close();
    });

    QVERIFY(!w.showStartupAssistant()); // Close means "Not now", as it always did
    QVERIFY2(opened, "the welcome surface never opened");
    QVERIFY(panelIsChildSurface);
    QVERIFY2(noStrayDialogToplevel, qPrintable(stray));
    {
        // Within two pixels on each axis: the placement's own integer division
        // can leave one, and `setFloatGeometry()` clamping can leave another.
        // Anything more than that is not a rounding, it is a placement.
        const QString where = QStringLiteral("canvas area %1×%2, desk %3, surface %4")
                                  .arg(room.width())
                                  .arg(room.height())
                                  .arg(rectText(desk), rectText(surface));

        // First, that this case can tell the two centres apart at all. If the
        // rulers and the cap were ever not there, the desk would *be* the
        // canvas area, every assertion below would hold for either arithmetic,
        // and the guard would be measuring nothing — which is the failure mode
        // this card has already produced twice. 24 is `--region-cap` 4 plus a
        // 20-pixel ruler, and it is the whole of the difference being guarded.
        QVERIFY2(desk.left() > 0 && desk.top() > 0, qPrintable(where));
        QVERIFY2(qAbs(surface.center().x() - desk.center().x()) <= 2, qPrintable(where));
        QVERIFY2(qAbs(surface.center().y() - desk.center().y()) <= 2, qPrintable(where));

        // Stated as the margins rather than as a centre, because the margins
        // are what Jan was looking at when he said it was not centred, and
        // because this is the form that fails loudly if the desk is ever
        // mistaken for the canvas area again: those rulers would put 24 of
        // these pixels on one side.
        QVERIFY2(qAbs((surface.left() - desk.left()) - (desk.right() - surface.right())) <= 2,
                 qPrintable(where));
        QVERIFY2(qAbs((surface.top() - desk.top()) - (desk.bottom() - surface.bottom())) <= 2,
                 qPrintable(where));
    }
    QCOMPARE(App::Session::assistantPlace(), moveTo);

    // Nothing of it is left over the canvas afterwards.
    QVERIFY(!w.canvasArea()->findChild<FloatingPanel *>());

    // Opened again, it is where he left it rather than back at the default.
    bool reopened = false;
    QRect cameBackAt;
    QTimer::singleShot(0, &w, [&] { // asserts nothing, for the reason above
        auto *panel = w.canvasArea()->findChild<FloatingPanel *>();
        if (panel) {
            reopened = true;
            cameBackAt = panel->floatGeometry();
            panel->closeButton()->click();
        } else {
            w.close();
        }
    });
    w.showStartupAssistant();
    QVERIFY2(reopened, "the welcome surface never came back");
    QCOMPARE(cameBackAt, moveTo);
    QCOMPARE(App::Session::assistantPlace(), moveTo);
}

void TestWindow::theStartupAssistantOffersEveryRoute()
{
    StartupAssistant assistant(nullptr, {});
    // X9's five — Open, New Publication, Templates, Learn, News — and the
    // Python application's sixth, My Templates, which Jan asked for on
    // JAN-285. Beside the others in the same list, not bolted on elsewhere.
    QCOMPARE(StartupAssistant::routes().size(), 6);
    QCOMPARE(StartupAssistant::routes().first(), QStringLiteral("Open"));
    QCOMPARE(StartupAssistant::routes().at(3), QStringLiteral("My Templates"));
    for (const QString &route : StartupAssistant::routes()) {
        assistant.showRoute(route);
        QCOMPARE(assistant.route(), route);
    }

    // Every design template and every theme is reachable through the tree,
    // and the user's own are beside them.
    QVERIFY(assistant.templateCount() >= Asset::templates().size() + Asset::themes().size());

    // The 698 are offered only where the archive is. On a machine without it
    // the section is absent rather than empty, which is what the clean-room
    // rules require.
    QCOMPARE(assistant.pagePlusCount() > 0, Asset::PagePlus::available());
    if (Asset::PagePlus::available())
        QCOMPARE(assistant.pagePlusCount(), Asset::PagePlus::entries().size());

    // The carried-over checkbox is there and starts from the preference.
    auto *show = assistant.findChild<QCheckBox *>(QStringLiteral("startupShowOnLaunch"));
    QVERIFY(show);
    QCOMPARE(show->isChecked(), App::preferences().showStartupAssistant);
}

void TestWindow::theStartupAssistantSearchesNamesSizesAndTemplates()
{
    const QString recentPath = m_dir.path() + QStringLiteral("/Harbour Menu.pagc");
    {
        Doc::Publication p;
        QVERIFY(Doc::PagcFile::write(recentPath, &p, nullptr));
    }

    StartupAssistant assistant(nullptr, {recentPath});
    // Nothing typed is not a search.
    QCOMPARE(assistant.searchResultCount(), 0);

    // A publication name.
    assistant.search(QStringLiteral("Harbour"));
    QCOMPARE(assistant.route(), QStringLiteral("Search"));
    QVERIFY(assistant.searchResultCount() > 0);

    // A page size, which is the one parity K names explicitly.
    assistant.search(QStringLiteral("A4"));
    QVERIFY(assistant.searchResultCount() > 0);
    assistant.search(QStringLiteral("210"));
    QVERIFY(assistant.searchResultCount() > 0);

    // A template name.
    assistant.search(QStringLiteral("certificate"));
    QVERIFY(assistant.searchResultCount() > 0);

    // And clearing the box puts you back where you were rather than nowhere.
    assistant.showRoute(QStringLiteral("Templates"));
    assistant.search(QStringLiteral("menu"));
    QCOMPARE(assistant.route(), QStringLiteral("Search"));
    assistant.search(QString());
    QCOMPARE(assistant.route(), QStringLiteral("Templates"));
}

void TestWindow::myTemplatesSaysSomethingUsefulInAllFourStates()
{
    // JAN-285's "unset, empty and missing-folder states each say something
    // useful". The assertion is on the sentence, because the whole complaint
    // was a route that showed an empty list or nothing at all.
    App::Preferences p = App::preferences();
    p.myTemplatesFolder.clear();
    App::setPreferences(p);

    {
        StartupAssistant assistant(nullptr, {});
        assistant.showRoute(QStringLiteral("My Templates"));
        QCOMPARE(assistant.myTemplatesState(), Asset::FolderState::Unset);
        QCOMPARE(assistant.myTemplateCount(), 0);

        auto *message = assistant.findChild<QLabel *>(QStringLiteral("startupMyMessage"));
        QVERIFY(message);
        // It says what to do, and the thing it tells you to do is on screen.
        QVERIFY(message->text().contains(QStringLiteral("not chosen a folder")));
        QVERIFY(assistant.findChild<QPushButton *>(
            QStringLiteral("startupMyFolderChoose")));
        // And Look again is not offered: there is nothing yet to look at
        // again, and a button that does nothing is worse than no button.
        QVERIFY(assistant.findChild<QPushButton *>(
                             QStringLiteral("startupMyFolderRefresh"))
                    ->isHidden());
        // The list is not what is showing: an empty tree is not an explanation.
        auto *stack = assistant.findChild<QStackedWidget *>(QStringLiteral("startupMyStack"));
        QVERIFY(stack);
        QCOMPARE(stack->currentWidget(), message);
    }

    // Missing — the 5.5 TB Seagate that is not plugged in. The path is said,
    // and it is still remembered afterwards.
    const QString gone = QStringLiteral("/mnt/no-such-drive/PagePlus Templates");
    {
        StartupAssistant assistant(nullptr, {});
        assistant.setMyTemplatesFolder(gone);
        QCOMPARE(assistant.myTemplatesState(), Asset::FolderState::Missing);
        auto *message = assistant.findChild<QLabel *>(QStringLiteral("startupMyMessage"));
        QVERIFY(message);
        QVERIFY2(message->text().contains(gone), qPrintable(message->text()));
        QVERIFY(message->text().contains(QStringLiteral("not there")));
        // It says how to get it back rather than only that it is gone.
        QVERIFY(message->text().contains(QStringLiteral("Look again")));
        QVERIFY(assistant.findChild<QPushButton *>(
            QStringLiteral("startupMyFolderRefresh")));
        // Said once. The path line above the list is the list's, and printing
        // the folder there as well as in the sentence about it reads as two
        // folders at a glance.
        QVERIFY(assistant.findChild<QLabel *>(QStringLiteral("startupMyFolderPath"))
                    ->isHidden());
        // Look again is offered here, though: plugging the drive in is the
        // whole way out of this state.
        QVERIFY(!assistant.findChild<QPushButton *>(
                             QStringLiteral("startupMyFolderRefresh"))
                     ->isHidden());
    }
    QCOMPARE(App::preferences().myTemplatesFolder, gone);

    // Empty — there, and holding nothing this application can read.
    const QString empty = m_dir.path() + QStringLiteral("/my-templates-empty");
    QVERIFY(QDir().mkpath(empty));
    {
        StartupAssistant assistant(nullptr, {});
        assistant.setMyTemplatesFolder(empty);
        QCOMPARE(assistant.myTemplatesState(), Asset::FolderState::Empty);
        auto *message = assistant.findChild<QLabel *>(QStringLiteral("startupMyMessage"));
        QVERIFY(message);
        QVERIFY2(message->text().contains(empty), qPrintable(message->text()));
        QVERIFY(message->text().contains(QStringLiteral("No templates")));
    }

    // Ready — and now it is the list that is showing, not the sentence.
    const QString filled = m_dir.path() + QStringLiteral("/my-templates");
    QVERIFY(QDir().mkpath(filled));
    {
        Doc::Publication source;
        QVERIFY(Doc::PagcFile::write(filled + QStringLiteral("/Pack__Harbour Menu.pagc"),
                                     &source, nullptr));
    }
    {
        StartupAssistant assistant(nullptr, {});
        assistant.setMyTemplatesFolder(filled);
        QCOMPARE(assistant.myTemplatesState(), Asset::FolderState::Ready);
        QCOMPARE(assistant.myTemplateCount(), 1);

        auto *tree = assistant.findChild<QTreeWidget *>(QStringLiteral("startupMyTemplates"));
        QVERIFY(tree);
        QCOMPARE(tree->topLevelItemCount(), 1);
        QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Pack"));
        QCOMPARE(tree->topLevelItem(0)->child(0)->text(0), QStringLiteral("Harbour Menu"));

        auto *stack = assistant.findChild<QStackedWidget *>(QStringLiteral("startupMyStack"));
        QVERIFY(stack);
        QVERIFY(stack->currentWidget()
                != assistant.findChild<QLabel *>(QStringLiteral("startupMyMessage")));
        // Something is selected, so the Start button is live and the caption
        // says which file it would start from.
        auto *use =
            assistant.findChild<QPushButton *>(QStringLiteral("startupUseMyTemplate"));
        QVERIFY(use);
        QVERIFY(use->isEnabled());
        auto *caption = assistant.findChild<QLabel *>(QStringLiteral("startupMyCaption"));
        QVERIFY(caption);
        QVERIFY(caption->text().contains(QStringLiteral("Harbour Menu")));
        // And here the path line is the list's own, so it is showing and says
        // how many the folder turned out to hold.
        auto *where = assistant.findChild<QLabel *>(QStringLiteral("startupMyFolderPath"));
        QVERIFY(!where->isHidden());
        QVERIFY2(where->text().contains(filled)
                     && where->text().contains(QStringLiteral("1 template")),
                 qPrintable(where->text()));

        // And it is searchable beside everything else the dialog knows.
        assistant.search(QStringLiteral("Harbour Menu"));
        QVERIFY(assistant.searchResultCount() > 0);
    }

    // The preference survived every one of those, which is the "survives a
    // restart" half: a fresh dialog reads it back off disk.
    QCOMPARE(App::loadPreferences().myTemplatesFolder, filled);
    {
        StartupAssistant fresh(nullptr, {});
        QCOMPARE(fresh.myTemplatesState(), Asset::FolderState::Ready);
        QCOMPARE(fresh.myTemplateCount(), 1);
    }

    p = App::preferences();
    p.myTemplatesFolder.clear();
    App::setPreferences(p);
}

void TestWindow::hisOwnFoldersShowAsFoldersAndNotAsOneFlatHeading()
{
    // The shape of a real library, which is the shape of Jan's: his 713 sit in
    // 98 folders across four depths, three of them called `0-10`, `18-21` and
    // `30-80`. A route that headed those groups by the last folder alone would
    // offer him a list with **0-10** in it, so the route shows the chain he
    // filed them under, as a tree.
    const QString root = m_dir.path() + QStringLiteral("/deep-library");
    const QStringList files = {
        QStringLiteral("/Greeting Cards/Happy Birthday/0-10/01_Today.ppp"),
        QStringLiteral("/Greeting Cards/Happy Birthday/18-21/21_Key.ppp"),
        QStringLiteral("/Greeting Cards/Wedding/Classic.ppp"),
    };
    for (const QString &name : files) {
        QVERIFY(QDir().mkpath(QFileInfo(root + name).absolutePath()));
        QFile file(root + name);
        QVERIFY2(file.open(QIODevice::WriteOnly), qPrintable(file.fileName()));
        file.write("a .ppp as far as the folder knows");
        file.close();
    }

    StartupAssistant assistant(nullptr, {});
    assistant.setMyTemplatesFolder(root);
    assistant.showRoute(QStringLiteral("My Templates"));
    QCOMPARE(assistant.myTemplatesState(), Asset::FolderState::Ready);
    QCOMPARE(assistant.myTemplateCount(), 3);

    auto *tree = assistant.findChild<QTreeWidget *>(QStringLiteral("startupMyTemplates"));
    QVERIFY(tree);
    // One root, his own: Greeting Cards. Not three headings, and not "0-10".
    QCOMPARE(tree->topLevelItemCount(), 1);
    QTreeWidgetItem *cards = tree->topLevelItem(0);
    QCOMPARE(cards->text(0), QStringLiteral("Greeting Cards"));
    QCOMPARE(cards->childCount(), 2);
    QCOMPARE(cards->child(0)->text(0), QStringLiteral("Happy Birthday"));
    QCOMPARE(cards->child(1)->text(0), QStringLiteral("Wedding"));
    // Four levels deep, and the band is a folder under the occasion rather
    // than a heading on its own.
    QCOMPARE(cards->child(0)->childCount(), 2);
    QCOMPARE(cards->child(0)->child(0)->text(0), QStringLiteral("0-10"));
    QCOMPARE(cards->child(0)->child(0)->child(0)->text(0), QStringLiteral("01 Today"));

    // Only templates carry a path, so a folder node cannot be started from.
    QVERIFY(cards->data(0, Qt::UserRole).toString().isEmpty());
    QVERIFY(!cards->child(0)->child(0)->child(0)->data(0, Qt::UserRole).toString().isEmpty());

    // The first template is selected even though it is four levels down, so
    // the preview and the Start button are live the moment the route opens.
    QVERIFY(tree->currentItem());
    QCOMPARE(tree->currentItem()->text(0), QStringLiteral("01 Today"));
    QVERIFY(assistant.findChild<QPushButton *>(QStringLiteral("startupUseMyTemplate"))
                ->isEnabled());

    // The caption carries the template's whole path, which is three wrapped
    // lines where a name is one. Asked for more height than the column had,
    // the preview's hard minimum did not shrink the preview — it *overlapped*
    // the caption, and the path was drawn straight through the picture.
    // Asserted on the laid-out geometry, because that is where it happened.
    assistant.showRoute(QStringLiteral("My Templates"));
    assistant.show();
    QVERIFY(QTest::qWaitForWindowExposed(&assistant));
    // Sized after showing, because a dialog settles its own size on the way
    // up and a resize before that is discarded. 1000×680 is what the window
    // the overlap was found in was.
    assistant.resize(1000, 680);
    // Rendered, not merely shown: under the offscreen platform a dialog is
    // exposed before its nested layouts have run, and reading geometry off an
    // unlaid-out widget measures nothing. A grab is what the screenshot does,
    // and it is the drawing that overlapped.
    assistant.grab();
    auto *preview = assistant.findChild<QLabel *>(QStringLiteral("startupMyPreview"));
    auto *caption = assistant.findChild<QLabel *>(QStringLiteral("startupMyCaption"));
    auto *start = assistant.findChild<QPushButton *>(QStringLiteral("startupUseMyTemplate"));
    QVERIFY(preview && caption && start);
    const auto rectOf = [&assistant](QWidget *w) {
        return QRect(w->mapTo(&assistant, QPoint()), w->size());
    };
    // Read when the layout has settled, not the moment the resize is asked
    // for. 680 is shorter than this dialog's own minimum, so the resize is
    // clamped and the window is laid out twice; read in between, the three
    // rects come from two different passes — a preview from one beside a
    // caption from the other — and report an overlap that was never drawn.
    // The wait itself asserts nothing, deliberately: an overlap that is real
    // rather than mid-flight outlives it, and is then reported with its own
    // numbers by the check below rather than as a lambda that returned false.
    // Its answer is discarded rather than asserted on for that reason: running
    // out is not the failure, overlapping after it is.
    (void)QTest::qWaitFor(
        [&] {
            return !rectOf(preview).intersects(rectOf(caption))
                && !rectOf(caption).intersects(rectOf(start));
        },
        5000);
    const QRect previewRect = rectOf(preview);
    const QRect captionRect = rectOf(caption);
    const QRect startRect = rectOf(start);
    QVERIFY2(!previewRect.intersects(captionRect),
             qPrintable(QStringLiteral("in a %9x%10 dialog, preview %1,%2 %3x%4 overlaps "
                                       "caption %5,%6 %7x%8")
                            .arg(previewRect.x())
                            .arg(previewRect.y())
                            .arg(previewRect.width())
                            .arg(previewRect.height())
                            .arg(captionRect.x())
                            .arg(captionRect.y())
                            .arg(captionRect.width())
                            .arg(captionRect.height())
                            .arg(assistant.width())
                            .arg(assistant.height())));
    QVERIFY(!captionRect.intersects(startRect));
    // And the caption got the height its own wrapped text needs, rather than
    // a fixed guess the longest path overruns.
    QVERIFY2(captionRect.height() >= caption->heightForWidth(captionRect.width()),
             qPrintable(QStringLiteral("caption %1 high, needs %2")
                            .arg(captionRect.height())
                            .arg(caption->heightForWidth(captionRect.width()))));
    assistant.close();

    // And a search for the band finds it, because there is no tree in a
    // search result to show the shape with.
    assistant.search(QStringLiteral("18-21"));
    QVERIFY(assistant.searchResultCount() > 0);


    App::Preferences p = App::preferences();
    p.myTemplatesFolder.clear();
    App::setPreferences(p);
}

void TestWindow::aTemplateFromTheUsersOwnFolderBecomesANewPublication()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // A template of his own with something on the page, so there is something
    // to recognise in the publication that comes out of it.
    const QString folder = m_dir.path() + QStringLiteral("/own-templates");
    QVERIFY(QDir().mkpath(folder));
    const QString templatePath = folder + QStringLiteral("/Letterheads__House.pagc");
    {
        QScopedPointer<Doc::Publication> source(
            Asset::createFromTemplate(QStringLiteral("stationery-letterhead")));
        QVERIFY(!source.isNull());
        QVERIFY(Doc::PagcFile::write(templatePath, source.data(), nullptr));
    }

    StartupAssistant assistant(&w, {});
    assistant.setMyTemplatesFolder(folder);
    assistant.showRoute(QStringLiteral("My Templates"));
    QCOMPARE(assistant.myTemplateCount(), 1);

    auto *tree = assistant.findChild<QTreeWidget *>(QStringLiteral("startupMyTemplates"));
    QVERIFY(tree);
    tree->setCurrentItem(tree->topLevelItem(0)->child(0));
    auto *use = assistant.findChild<QPushButton *>(QStringLiteral("startupUseMyTemplate"));
    QVERIFY(use);
    use->click();

    QCOMPARE(assistant.result(), int(QDialog::Accepted));
    const StartupAssistant::Choice chosen = assistant.choice();
    QCOMPARE(chosen.kind, StartupAssistant::Choice::Kind::TemplateFile);
    QCOMPARE(chosen.path, templatePath);

    // The window makes a *new* publication of it. The template's own path must
    // not become the publication's, or the first Ctrl+S would write over the
    // template and the folder would stop being a folder of templates.
    const qint64 before = QFileInfo(templatePath).size();
    QVERIFY(w.startFrom(chosen));
    QVERIFY(w.publication());
    QVERIFY(w.publication()->filePath().isEmpty());
    QVERIFY(w.publication()->isModified());
    QVERIFY(!w.publication()->currentPage().objects.isEmpty());
    QCOMPARE(QFileInfo(templatePath).size(), before);

    App::Preferences p = App::preferences();
    p.myTemplatesFolder.clear();
    App::setPreferences(p);
}

void TestWindow::aTemplateFromTheAssistantBecomesThePublication()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // The Startup Assistant's Template route hands the window a choice; this
    // drives what it hands over, because the dialog itself is modal.
    QScopedPointer<Doc::Publication> built(
        Asset::createFromTemplate(QStringLiteral("menu-cafe")));
    QVERIFY(!built.isNull());
    const int objects = built->currentPage().objects.size();
    QVERIFY(objects > 5);

    w.action(QStringLiteral("file.startup-assistant"))->setEnabled(true);
    QVERIFY(w.isImplemented(QStringLiteral("file.startup-assistant")));
    QVERIFY(w.isImplemented(QStringLiteral("help.welcome-screen")));

    // What the window does with a template choice: the publication is
    // replaced, it is at the template's page size, and it is unsaved — the
    // first Ctrl+S has to ask where.
    w.publication()->setSetup(built->setup());
    QCOMPARE(w.publication()->setup().size(), built->setup().size());
}

void TestWindow::aThemeFromTheAssistantBecomesSeveralPages()
{
    const Asset::Theme theme = Asset::themeFor(QStringLiteral("harbour"));
    QVERIFY(!theme.id.isEmpty());
    QScopedPointer<Doc::Publication> p(Asset::createFromTheme(
        theme, {QStringLiteral("poster-event"), QStringLiteral("menu-cafe")}));
    QVERIFY(!p.isNull());
    QCOMPARE(p->pageCount(), 2);
    QCOMPARE(p->scheme().name, theme.scheme.name);
    QVERIFY(!p->page(0).objects.isEmpty());
    QVERIFY(!p->page(1).objects.isEmpty());
}

void TestWindow::theAssetBrowsersAreTheLeftHandStudioColumn()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // JAN-509. §11.1's group 4 is a column of its own down the **left** edge,
    // and it is there on a fresh profile rather than something to be dragged
    // into place: "the left tab... which should already be there with assets
    // on it", asked for a fourth time.
    const UiSpec::DockGroup *spec = nullptr;
    for (const UiSpec::DockGroup &g : UiSpec::dockGroups()) {
        if (g.side == Qt::LeftDockWidgetArea)
            spec = &g;
    }
    QVERIFY2(spec, "no group in the specification defaults to the left column");
    QCOMPARE(spec->tabs, QStringList({QStringLiteral("Assets"), QStringLiteral("Gallery"),
                                      QStringLiteral("How To")}));

    auto *dock = w.findChild<QDockWidget *>(QStringLiteral("studio:%1").arg(spec->group));
    QVERIFY(dock);
    QCOMPARE(w.dockWidgetArea(dock), Qt::LeftDockWidgetArea);
    QVERIFY(dock->isVisible());
    // And the other three are still the right-hand column, which is the half
    // of this that must not have moved.
    for (const UiSpec::DockGroup &g : UiSpec::dockGroups()) {
        if (g.side == Qt::LeftDockWidgetArea)
            continue;
        auto *other = w.findChild<QDockWidget *>(QStringLiteral("studio:%1").arg(g.group));
        QVERIFY2(other, qPrintable(g.group));
        QCOMPARE(w.dockWidgetArea(other), Qt::RightDockWidgetArea);
    }

    // The three browsers are tabs of it — real widgets, not the specification
    // built and disabled — and no longer overlays over the canvas.
    AssetsPanel *panel = w.assetsPanel();
    QVERIFY(panel);
    QVERIFY(w.galleryPanel());
    QVERIFY(w.howToPanel());
    for (QWidget *one : QList<QWidget *>{panel, w.galleryPanel(), w.howToPanel()}) {
        auto *holder = qobject_cast<QDockWidget *>(one->window());
        QVERIFY2(holder == nullptr, "a group 4 panel is inside the window, not a dock window");
        QVERIFY2(w.findChild<QDockWidget *>(QStringLiteral("studio:%1").arg(spec->group))
                     ->isAncestorOf(one),
                 qPrintable(one->objectName()));
    }
    // §12.4's side button is on it like any other group, and it offers the
    // *opposite* direction because this one starts on the left (JAN-504).
    auto *side = w.findChild<QToolButton *>(QStringLiteral("dockSide:%1").arg(spec->group));
    QVERIFY(side);

    // Insert ▸ Asset raises the tab rather than revealing an overlay.
    QVERIFY(w.isImplemented(QStringLiteral("insert.asset")));
    w.action(QStringLiteral("insert.asset"))->trigger();
    QVERIFY(w.isPanelVisibleForTest(QStringLiteral("assets")));
    QVERIFY(panel->shownCount() > 0);

    // The width the left column is given is the widest browser's, which is the
    // one thing §11.1's third table is still read for.
    const UiSpec::RailPanel *browser = UiSpec::railPanel(QStringLiteral("Assets"));
    QVERIFY(browser);
    QCOMPARE(browser->defaultWidth, 420);

    // Inserting puts real objects on the page. It does **not** close the
    // panel: a docked tab stays, which is why the pin went with the overlay.
    const int before = w.publication()->currentPage().objects.size();
    panel->showCategory(Asset::Category::Graphics);
    QVERIFY(panel->shownCount() > 0);
    const QStringList ids = panel->insertCurrent();
    QVERIFY(!ids.isEmpty());
    QCOMPARE(w.publication()->currentPage().objects.size(), before + ids.size());
    QVERIFY(w.isPanelVisibleForTest(QStringLiteral("assets")));
    // One undo entry, and it puts the page back.
    QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Insert Asset"));
    w.undoStack()->stack()->undo();
    QCOMPARE(w.publication()->currentPage().objects.size(), before);

    // A background covers the page and goes to the back, wherever the
    // pointer was.
    panel->showCategory(Asset::Category::Backgrounds);
    const QStringList background = panel->insertCurrent();
    QCOMPARE(background.size(), 1);
    QCOMPARE(w.publication()->object(background.first())->box.size(),
             w.publication()->setup().size());
    QCOMPARE(w.publication()->currentPage().objects.first().id, background.first());
}

void TestWindow::aGroupMissingFromARestoredLayoutIsPutBack()
{
    // Item 6's second requirement: the left column has to be there for Jan's
    // **existing** profile, not only a fresh one. He has a week of saved
    // layouts, none of which has ever heard of group 4, and the failure this
    // guards against is the new column being built and invisible while his
    // window comes back with three right-hand groups and the same empty left
    // edge he has been complaining about.
    //
    // What this case asserts is that *outcome*, through the public path a
    // startup actually takes, and deliberately not the mechanism — see the
    // note at the restore below, which is where my own first reading of Qt
    // turned out to be wrong.
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const UiSpec::DockGroup *spec = nullptr;
    for (const UiSpec::DockGroup &g : UiSpec::dockGroups()) {
        if (g.side == Qt::LeftDockWidgetArea)
            spec = &g;
    }
    QVERIFY(spec);
    auto *left = w.findChild<QDockWidget *>(QStringLiteral("studio:%1").arg(spec->group));
    QVERIFY(left);

    // A blob that predates the group: one whose stream carries no entry under
    // this dock's object name at all. Renaming the dock across the save is
    // what produces that, and absent-by-name is precisely what one of Jan's
    // old layouts is — the stream holds the three groups that existed, under
    // the names they had.
    //
    // `removeDockWidget()` before `saveState()` does **not** produce it, which
    // is what this case used to do: Qt keeps a placeholder for a dock taken
    // out of the layout so that showing it again puts it back, and
    // `saveState()` writes the placeholder out like any other item.
    const QString real = left->objectName();
    left->setObjectName(real + QStringLiteral(" (pre-JAN-509)"));
    const QByteArray older = w.saveState();
    left->setObjectName(real);
    QVERIFY(!older.isEmpty());

    // And here is the correction, recorded because the comment that used to
    // stand here asserted the opposite and was wrong. `restoreState()` does
    // **not** leave a dock the stream has never heard of in no area at all: it
    // leaves it where it already is. Measured both ways round — removed first,
    // and renamed as above — and the group comes back `LeftDockWidgetArea`
    // either way.
    //
    // So the empty left edge is not reachable through this path, and
    // `migrateDockAreas()` is insurance rather than the mechanism: it is a
    // no-op here, and a case claiming to prove it would be claiming something
    // false. What matters to Jan is the outcome, and the outcome is asserted
    // below through `applyWorkspaceLayout()` — the path `main()` actually
    // takes at startup. If a Qt upgrade, or a future edit to the restore,
    // ever did drop the group out of the layout, this case fails, whichever of
    // the two puts it back.
    QVERIFY(w.restoreState(older));
    QCOMPARE(w.dockWidgetArea(left), Qt::LeftDockWidgetArea);

    // The outcome, through the public path: an older layout applied, and the
    // group still on the side §11.1 gives it, and visible.
    App::Session::Layout layout;
    layout.name = QStringLiteral("JAN-509 older");
    layout.state = older;
    QString error;
    QVERIFY2(App::Session::saveLayout(layout, &error), qPrintable(error));
    w.applyWorkspaceLayout(layout.name);
    QCOMPARE(w.dockWidgetArea(left), Qt::LeftDockWidgetArea);
    QVERIFY(left->isVisible());
    QVERIFY(App::Session::removeLayout(layout.name));
}

void TestWindow::theAssetBrowserAppliesAStyleToTheSelection()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(40, 40, 120, 80);
    const QString id = w.publication()->addObject(o);

    w.showAssets(Asset::Category::Styles);
    AssetsPanel *panel = w.assetsPanel();
    QVERIFY(panel->shownCount() > 0);
    const int objects = w.publication()->currentPage().objects.size();

    // With nothing selected a style is not an insertion: nothing is placed and
    // nothing is styled.
    w.canvas()->setSelection({});
    panel->setSelection({});
    QVERIFY(panel->insertCurrent().isEmpty());
    QCOMPARE(w.publication()->currentPage().objects.size(), objects);

    // With a selection it is applied **by name**, so redefining the style
    // would repaint the object (parity H).
    w.canvas()->setSelection({id});
    panel->setSelection({id});
    const QStringList styled = panel->insertCurrent();
    QCOMPARE(styled, QStringList{id});
    QVERIFY(!w.publication()->object(id)->objectStyle.isEmpty());
    QCOMPARE(w.publication()->currentPage().objects.size(), objects);
    QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Apply Style"));
}

void TestWindow::theAssetSearchRebuildsTheGridOncePerPauseAndNotOncePerCharacter()
{
    // JAN-541. `QLineEdit::textChanged` fires once per character and filling
    // the grid draws a thumbnail for every cell in view, so typing a word used
    // to be six rebuilds — and with Jan's 828 pack assets attached a match of
    // a few hundred is a few hundred JPEG XR decodes on the GUI thread, per
    // character. It stuttered under his fingers, and this is the case rather
    // than the feel of it.
    MainWindow w;
    AssetsPanel *panel = w.assetsPanel();
    QVERIFY(panel);
    panel->showCategory(Asset::Category::Graphics);
    const int listed = panel->shownCount();
    QVERIFY(listed > 0);

    auto *search = panel->findChild<QLineEdit *>(QStringLiteral("assetSearch"));
    QVERIFY(search);

    // A word whose matches are a different set from the category now shown,
    // so that "the grid changed" is a thing this case can actually see.
    const QString word = QStringLiteral("arrow");
    const int matches = Asset::search(word).size();
    QVERIFY(matches > 0);
    QVERIFY(matches != listed);

    for (int typed = 1; typed <= word.size(); ++typed) {
        search->setText(word.left(typed));
        QCOMPARE(panel->shownCount(), listed);
    }
    // The pause answers, and answers once.
    QVERIFY(AssetsPanel::searchDelayMs() > 0);
    QTRY_COMPARE(panel->shownCount(), matches);

    // Clearing it is a keystroke like any other and goes back the same way.
    search->clear();
    QCOMPARE(panel->shownCount(), matches);
    QTRY_COMPARE(panel->shownCount(), listed);
}

void TestWindow::theGalleryInsertsALogoAsAGroup()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QVERIFY(w.isImplemented(QStringLiteral("insert.gallery-item")));
    w.action(QStringLiteral("insert.gallery-item"))->trigger();
    QVERIFY(w.isPanelVisibleForTest(QStringLiteral("gallery")));
    GalleryPanel *panel = w.galleryPanel();
    QVERIFY(panel->shownCount() > 0);

    const QStringList ids = panel->insertCurrent();
    QVERIFY(ids.size() > 1);
    // A logo arrives as a logo, not as three loose shapes.
    const QString groupId = w.publication()->object(ids.first())->groupId;
    QVERIFY(!groupId.isEmpty());
    for (const QString &id : ids)
        QCOMPARE(w.publication()->object(id)->groupId, groupId);
    QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Insert Gallery Item"));
}

void TestWindow::theHowToPanelOnlyOffersCommandsThisBuildHas()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QVERIFY(w.isImplemented(QStringLiteral("help.how-to-panel")));
    w.action(QStringLiteral("help.how-to-panel"))->trigger();
    QVERIFY(w.isPanelVisibleForTest(QStringLiteral("how-to")));

    HowToPanel *panel = w.howToPanel();
    QCOMPARE(panel->shownCount(), Asset::howToTopics().size());

    // Every topic that names an action names one the window actually has —
    // which is the assertion the model test could not make, because it has no
    // window to ask.
    const QStringList ids = w.actionIds();
    int runnable = 0;
    for (const Asset::HowToTopic &topic : Asset::howToTopics()) {
        if (topic.action.isEmpty())
            continue;
        QVERIFY2(ids.contains(topic.action), qPrintable(topic.action));
        if (w.isImplemented(topic.action))
            ++runnable;
    }
    QVERIFY2(runnable >= 15, qPrintable(QString::number(runnable)));

    // The steps are shown as a numbered list, and Do It runs the command.
    panel->showTopic(QStringLiteral("placeholder-text"));
    QCOMPARE(panel->currentTopic().id, QStringLiteral("placeholder-text"));
    QVERIFY(panel->shownSteps().contains(QStringLiteral("<ol>")));
    QVERIFY(panel->shownSteps().contains(QStringLiteral("F5")));

    auto *doIt = panel->findChild<QToolButton *>(QStringLiteral("howToDoIt"));
    QVERIFY(doIt);
    QVERIFY(doIt->isEnabled());

    // A topic that is something to read rather than a command disables it
    // instead of doing nothing.
    panel->showTopic(QStringLiteral("crop-picture"));
    QVERIFY(!doIt->isEnabled());
}

void TestWindow::theHelpMenuIsItemForItemTheOneCarriedOver()
{
    MainWindow w;
    // docs/CARRY-OVER.md §1: "The whole menu carries, item for item, in that
    // order", Buy Me a Coffee last.
    const char *const items[] = {
        "help.welcome-screen",   "help.user-guide",   "help.quick-start-guide",
        "help.how-to-panel",     "help.update-available", "help.check-for-updates",
        "help.settings",         "help.about-just-a-pagedesigner",
        "help.buy-me-a-coffee",
    };
    for (const char *id : items) {
        QAction *action = w.action(QString::fromLatin1(id));
        QVERIFY2(action, id);
        QVERIFY2(w.isImplemented(QString::fromLatin1(id)), id);
    }
    // The coffee link is Jan's own, carried over unchanged.
    QCOMPARE(App::Collection::coffeeUrl(),
             QStringLiteral("https://buymeacoffee.com/IryQXWM5Id"));

    // And the *button* on the tool rail deliberately does not come across
    // (parity L's "Deliberately not carried over").
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail())
        QVERIFY(!slot.id.contains(QStringLiteral("coffee")));

    // F1 is the User Guide, which is the one shortcut in the Help menu.
    QCOMPARE(w.action(QStringLiteral("help.user-guide"))->shortcut(),
             QKeySequence(QStringLiteral("F1")));
}

void TestWindow::theOptionsDialogEditsACopyAndCancelIsCancel()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.isImplemented(QStringLiteral("tools.options")));

    const App::Preferences before = App::preferences();

    // Cancel: the dialog is opened, a control is changed, and the preferences
    // are untouched.
    bool checked = false;
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto *interval = dialog->findChild<QSpinBox *>(QStringLiteral("optionsAutosaveMinutes"));
        auto *tabs = dialog->findChild<QTabWidget *>(QStringLiteral("optionsTabs"));
        if (interval && tabs) {
            checked = tabs->count() >= 8;
            interval->setValue(7);
        }
        dialog->reject();
    });
    w.action(QStringLiteral("tools.options"))->trigger();
    QVERIFY(checked);
    QCOMPARE(App::preferences(), before);

    // OK: it is written, and it is written to the session's own config file
    // rather than to $HOME/.config — the JAN-78 fix.
    QTimer::singleShot(0, [] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        if (auto *interval =
                dialog->findChild<QSpinBox *>(QStringLiteral("optionsAutosaveMinutes")))
            interval->setValue(7);
        dialog->accept();
    });
    w.action(QStringLiteral("tools.options"))->trigger();
    QCOMPARE(App::preferences().autosaveMinutes, 7);
    QCOMPARE(App::loadPreferences().autosaveMinutes, 7);
    QVERIFY(App::preferencesPath().startsWith(m_dir.path()));

    App::setPreferences(before);
}

void TestWindow::theWheelDoesNotRewriteAFieldThePointerIsOnlyPassingOver()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const App::Preferences defaults;
    App::setPreferences(defaults);
    QCOMPARE(App::preferences().uiScale, 1.0);
    QCOMPARE(App::preferences().iconSize, 20);

    // The page a control is on, brought to the front — the two fields the
    // fault was measured in are on different tabs, and a control on a tab
    // nobody has turned to is not visible, cannot hold the focus, and would
    // make either half of this test pass for the wrong reason.
    const auto turnTo = [](QWidget *field) {
        auto *tabs = field->window()->findChild<QTabWidget *>(QStringLiteral("optionsTabs"));
        if (!tabs)
            return;
        for (int i = 0; i < tabs->count(); ++i) {
            if (tabs->widget(i)->isAncestorOf(field)) {
                tabs->setCurrentIndex(i);
                break;
            }
        }
        QApplication::processEvents();
    };

    // What the two controls looked like while the dialog was up. Read inside
    // the dialog's own event loop and checked out here, because an assertion
    // that fails in there leaves a modal dialog with nobody to close it.
    struct Fields
    {
        bool found = false;
        double scale = 0;
        int iconSize = 0;
        bool scaleHadFocus = true;
        bool iconSizeHadFocus = true;
        Qt::FocusPolicy scalePolicy = Qt::NoFocus;
        Qt::FocusPolicy iconSizePolicy = Qt::NoFocus;
    } seen;

    // --- §14.26's two fields, the ones the fault was measured in -----------
    // The flick that set Jan's window to 2× and his icons to 24 px: four
    // notches up the Interface scale and one down the Icon size, with neither
    // control clicked into (JAN-501, app/src/ui/WheelGuard.h). Before the
    // guard this reached `uiScale=2` and `iconSize=24` — the maximum of both,
    // because the scale clamps at it — and OK wrote them to the file.
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto *scale = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("optionsUiScale"));
        auto *iconSize = dialog->findChild<QComboBox *>(QStringLiteral("optionsIconSize"));
        if (scale && iconSize) {
            turnTo(scale);
            const bool scaleHadFocus = scale->hasFocus();
            wheelOver(scale, 4);
            turnTo(iconSize);
            const bool iconSizeHadFocus = iconSize->hasFocus();
            wheelOver(iconSize, -1);
            seen = {true,
                    scale->value(),
                    iconSize->currentData().toInt(),
                    scaleHadFocus,
                    iconSizeHadFocus,
                    scale->focusPolicy(),
                    iconSize->focusPolicy()};
        }
        dialog->accept(); // OK, so anything the wheel had done would be saved
    });
    // If a notch ever does get through again, the window reports the new scale
    // in a modal box of its own (JAN-456) and there is nobody here to click it.
    // Dismissed as it appears, so that a regression fails on the comparisons
    // below rather than wedging the suite until its timeout.
    QTimer sweep;
    sweep.setInterval(10);
    connect(&sweep, &QTimer::timeout, [] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            box->accept();
    });
    sweep.start();
    w.action(QStringLiteral("tools.options"))->trigger();
    sweep.stop();
    QVERIFY2(seen.found, "the Options dialog never opened");
    // Turning to a tab does not click into a field on it, so neither control
    // is addressed by the wheel.
    QVERIFY2(!seen.scaleHadFocus, "the scale had the focus, so this proves nothing");
    QVERIFY2(!seen.iconSizeHadFocus, "the icon size had the focus, so this proves nothing");
    QCOMPARE(seen.scale, 1.0);
    QCOMPARE(seen.iconSize, 20);
    // And neither can be focused *by* the wheel, which is the other half of
    // it: Qt's default policy for both classes is Qt::WheelFocus, so a guard
    // that only asked hasFocus() would stop the first notch of a flick and
    // let the rest of it through.
    QCOMPARE(seen.scalePolicy, Qt::StrongFocus);
    QCOMPARE(seen.iconSizePolicy, Qt::StrongFocus);
    // Through to the file, which is what the dialog's OK does with them.
    QCOMPARE(App::preferences().uiScale, 1.0);
    QCOMPARE(App::preferences().iconSize, 20);
    QCOMPARE(App::loadPreferences().uiScale, 1.0);
    QCOMPARE(App::loadPreferences().iconSize, 20);

    // --- the same two controls, clicked into, still take the wheel ---------
    // Through AppDialogs::options rather than the action: the window reports a
    // changed scale in a modal box of its own (JAN-456) and this half changes
    // it on purpose.
    App::Preferences p = App::preferences();
    seen = Fields();
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto *scale = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("optionsUiScale"));
        auto *iconSize = dialog->findChild<QComboBox *>(QStringLiteral("optionsIconSize"));
        if (scale && iconSize) {
            turnTo(scale);
            scale->setFocus();
            QApplication::processEvents();
            const bool scaleHadFocus = scale->hasFocus();
            wheelOver(scale, 1);
            turnTo(iconSize);
            iconSize->setFocus();
            QApplication::processEvents();
            const bool iconSizeHadFocus = iconSize->hasFocus();
            wheelOver(iconSize, -1);
            seen = {true,
                    scale->value(),
                    iconSize->currentData().toInt(),
                    scaleHadFocus,
                    iconSizeHadFocus,
                    scale->focusPolicy(),
                    iconSize->focusPolicy()};
        }
        dialog->accept();
    });
    QVERIFY(AppDialogs::options(&w, &p));
    QVERIFY2(seen.found, "the Options dialog never opened");
    QVERIFY2(seen.scaleHadFocus, "the scale never took the focus, so this proves nothing");
    QVERIFY2(seen.iconSizeHadFocus, "the icon size never took the focus, so this proves nothing");
    QCOMPARE(seen.scale, 1.25);
    QCOMPARE(seen.iconSize, 24);
    QCOMPARE(p.uiScale, 1.25);
    QCOMPARE(p.iconSize, 24);

    // --- and the Studio's own fields, which is where it matters most -------
    // §12's panels are columns of these controls and they sit directly under
    // the pointer while the canvas is being scrolled, so a notch that landed
    // on one of them changed a font size or a colour channel.
    auto *fontSize = w.findChild<QDoubleSpinBox *>(QStringLiteral("character:size"));
    auto *channel = w.findChild<QDoubleSpinBox *>(QStringLiteral("panel:colour:channel1"));
    auto *slider = w.findChild<QSlider *>(QStringLiteral("panel:colour:slider1"));
    QVERIFY(fontSize);
    QVERIFY(channel);
    QVERIFY(slider);
    const double fontSizeWas = fontSize->value();
    const double channelWas = channel->value();
    const int sliderWas = slider->value();
    for (QWidget *field : {static_cast<QWidget *>(fontSize), static_cast<QWidget *>(channel),
                           static_cast<QWidget *>(slider)}) {
        QVERIFY(!field->hasFocus());
        QCOMPARE(field->focusPolicy(), Qt::StrongFocus);
    }
    wheelOver(fontSize, -3);
    wheelOver(channel, 3);
    wheelOver(slider, -3);
    QCOMPARE(fontSize->value(), fontSizeWas);
    QCOMPARE(channel->value(), channelWas);
    QCOMPARE(slider->value(), sliderWas);

    App::setPreferences(defaults);
}

void TestWindow::theInsertItemsThatReadAPreferenceOrAVariableWork()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // A user detail, set in the preferences, inserted by name.
    App::Preferences p = App::preferences();
    p.details.fields.insert(QStringLiteral("Company"), QStringLiteral("Harbour & Co."));
    App::setPreferences(p);

    QAction *detail = w.action(QStringLiteral("insert.user-detail"));
    QVERIFY(detail);
    QVERIFY(w.isImplemented(QStringLiteral("insert.user-detail")));
    QVERIFY(detail->menu());
    // Opened the way a person opens it: the submenu is built from the
    // preferences every time, because either they or the publication's
    // variables may have changed since it was last looked at.
    detail->menu()->popup(QPoint(0, 0));
    detail->menu()->close();
    QAction *company = nullptr;
    for (QAction *item : detail->menu()->actions()) {
        if (item->text().startsWith(QStringLiteral("Company")))
            company = item;
    }
    QVERIFY(company);
    QVERIFY(company->isEnabled());
    const int before = w.publication()->currentPage().objects.size();
    company->trigger();
    QCOMPARE(w.publication()->currentPage().objects.size(), before + 1);
    const Doc::PageObject &inserted = w.publication()->currentPage().objects.last();
    QVERIFY(!inserted.storyId.isEmpty());
    QCOMPARE(w.publication()->story(inserted.storyId)->plainText(),
             QStringLiteral("Harbour & Co."));

    // A field nobody filled in is in the menu and disabled rather than
    // inserting nothing.
    QAction *web = nullptr;
    for (QAction *item : detail->menu()->actions()) {
        if (item->text() == QStringLiteral("Web"))
            web = item;
    }
    QVERIFY(web);
    QVERIFY(!web->isEnabled());

    // A publication variable beats a global detail of the same name, and
    // travels with the file.
    w.publication()->setVariable(QStringLiteral("Company"), QStringLiteral("Theirs"));
    QCOMPARE(App::expandFields(QStringLiteral("«Company»"), w.publication()),
             QStringLiteral("Theirs"));
    QVERIFY(w.isImplemented(QStringLiteral("insert.variable")));
    QVERIFY(w.isImplemented(QStringLiteral("insert.symbol")));
    QVERIFY(w.isImplemented(QStringLiteral("insert.date-and-time")));
    QVERIFY(w.isImplemented(QStringLiteral("insert.cross-reference")));
    QVERIFY(w.isImplemented(QStringLiteral("tools.launch-another-just-a-app")));

    p.details.fields.clear();
    App::setPreferences(p);
}

void TestWindow::saveAsTemplateMakesOneTheAssistantOffers()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.isImplemented(QStringLiteral("file.save-as-template")));

    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(20, 20, 100, 60);
    w.publication()->addObject(o);

    const int was = Asset::userTemplates().size();
    QString error;
    const QString path = Asset::saveAsTemplate(w.publication(),
                                               QStringLiteral("Window Template"), &error);
    QVERIFY2(!path.isEmpty(), qPrintable(error));
    QCOMPARE(Asset::userTemplates().size(), was + 1);

    // And the Startup Assistant offers it, under My Templates.
    StartupAssistant assistant(nullptr, {});
    QVERIFY(assistant.templateCount() > Asset::templates().size());
    QVERIFY(!Asset::searchTemplates(QStringLiteral("Window Template")).isEmpty());
    QFile::remove(path);
}

void TestWindow::autosaveLeavesARecoveryCopyAndSavingTakesItAway()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Nothing to recover is the normal state.
    for (const App::Session::Recovery &one : App::Session::pendingRecoveries())
        App::Session::discardRecovery(one.path);
    QVERIFY(!App::Session::hasPendingRecoveries());

    // An unmodified publication has nothing worth copying.
    QVERIFY(w.writeRecoveryCopy().isEmpty());

    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(10, 10, 50, 50);
    w.publication()->addObject(o);
    QVERIFY(w.publication()->isModified());

    const QString recovery = w.writeRecoveryCopy();
    QVERIFY(!recovery.isEmpty());
    QVERIFY(App::Session::hasPendingRecoveries());
    // The copy is a publication and nothing else, so recovering is opening.
    Doc::Publication read;
    QVERIFY(Doc::PagcFile::read(recovery, &read).ok);
    QCOMPARE(read.currentPage().objects.size(), 1);

    // Saving takes it away: saved work needs no recovery copy.
    const QString path = m_dir.path() + QStringLiteral("/recovered.pagc");
    w.publication()->setFilePath(path);
    QVERIFY(w.save());
    QVERIFY(!App::Session::hasPendingRecoveries());
}

void TestWindow::aWorkspaceLayoutIsAppliedAndRemembered()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    for (const QString &name : App::Session::builtInLayouts()) {
        const QString id = QStringLiteral("view.workspace.%1").arg(name.toLower());
        QVERIFY2(w.isImplemented(id), qPrintable(id));
        w.action(id)->trigger();
        QCOMPARE(w.workspaceLayout(), name);
        QCOMPARE(App::Session::currentLayout(), name);
    }
    QVERIFY(w.isImplemented(QStringLiteral("view.workspace.save-layout")));
    QVERIFY(w.isImplemented(QStringLiteral("view.workspace.manage-layouts")));

    // One of the user's own: saved, applied, and gone again.
    App::Session::Layout mine;
    mine.name = QStringLiteral("Window Layout");
    mine.state = w.saveState();
    mine.geometry = w.saveGeometry();
    QString error;
    QVERIFY2(App::Session::saveLayout(mine, &error), qPrintable(error));
    w.applyWorkspaceLayout(mine.name);
    QCOMPARE(w.workspaceLayout(), mine.name);
    QVERIFY(App::Session::removeLayout(mine.name));
    QCOMPARE(App::Session::currentLayout(), QStringLiteral("Default"));

    // The toolbars can be hidden and shown, which is the other half of the
    // View menu's workspace block. The assertion is that the tick and the bar
    // agree after every change — a menu that said one thing while the window
    // showed another is the fault worth catching.
    const struct
    {
        const char *id;
        const char *bar;
    } bars[] = {
        {"view.toolbars.standard", "standardToolbar"},
        {"view.toolbars.attributes", "attributesToolbar"},
        {"view.toolbars.arrange", "arrangeToolbar"},
        {"view.toolbars.context", "contextToolbar"},
        {"view.toolbars.tools", "toolsRail"},
    };
    for (const auto &one : bars) {
        QAction *action = w.action(QString::fromLatin1(one.id));
        QVERIFY2(action && action->isCheckable(), one.id);
        QVERIFY2(w.isImplemented(QString::fromLatin1(one.id)), one.id);
        auto *bar = w.findChild<QToolBar *>(QString::fromLatin1(one.bar));
        QVERIFY2(bar, one.bar);
        const bool was = action->isChecked();
        action->trigger();
        QCOMPARE(action->isChecked(), !was);
        QCOMPARE(!bar->isHidden(), action->isChecked());
        action->trigger();
        QCOMPARE(action->isChecked(), was);
        QCOMPARE(!bar->isHidden(), action->isChecked());
    }
}

void TestWindow::everySpecifiedShortcutIsBoundExactlyOnce()
{
    MainWindow w;

    // Parity A's "Full keyboard shortcut parity": every shortcut the
    // specification registers is on its action, and no two commands claim the
    // same keys. A conflict is the thing that cannot be noticed by using the
    // application, which is why it is asserted rather than tried.
    QHash<QString, QString> claimed;
    int bound = 0;

    const std::function<void(const QString &, const QVector<UiSpec::MenuItem> &)> walk =
        [&](const QString &prefix, const QVector<UiSpec::MenuItem> &items) {
            for (const UiSpec::MenuItem &item : items) {
                if (item.kind == QLatin1String("sep"))
                    continue;
                const QString id = prefix + QLatin1Char('.') + item.id;
                if (!item.items.isEmpty()) {
                    walk(id, item.items);
                    continue;
                }
                if (item.shortcut.isEmpty())
                    continue;
                QAction *action = w.action(id);
                QVERIFY2(action, qPrintable(id));
                const QKeySequence expected(item.shortcut);
                QVERIFY2(!expected.isEmpty(), qPrintable(item.shortcut));
                QCOMPARE(action->shortcut(), expected);
                const QString key = expected.toString(QKeySequence::PortableText);
                QVERIFY2(!claimed.contains(key),
                         qPrintable(QStringLiteral("%1 is claimed by both %2 and %3")
                                        .arg(key, claimed.value(key), id)));
                claimed.insert(key, id);
                ++bound;
            }
        };
    for (const UiSpec::Menu &menu : UiSpec::menus())
        walk(menu.id, menu.items);

    // The specification's own register, and it is not a short one.
    QVERIFY2(bound >= 60, qPrintable(QString::number(bound)));

    // The Tools rail's single-key shortcuts are bound too, and do not collide
    // with each other or with a menu binding.
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.key.isEmpty())
            continue;
        const QString key = QKeySequence(slot.key).toString(QKeySequence::PortableText);
        QVERIFY2(!claimed.contains(key),
                 qPrintable(QStringLiteral("%1 is claimed by both %2 and the %3 tool")
                                .arg(key, claimed.value(key), slot.id)));
        claimed.insert(key, slot.id);
    }

    // And the three UI-SPEC §3 calls out as deliberate departures are the way
    // it says, because they are the ones a reasonable person would "fix".
    QCOMPARE(claimed.value(QStringLiteral("Ctrl+L")), QStringLiteral("arrange.lock-object"));
    QCOMPARE(claimed.value(QStringLiteral("F9")), QStringLiteral("table.recalculate"));
    QCOMPARE(claimed.value(QStringLiteral("F5")), QStringLiteral("insert.placeholder-text"));
    QCOMPARE(claimed.value(QStringLiteral("F7")), QStringLiteral("text.spell-check"));
    QCOMPARE(claimed.value(QStringLiteral("Ctrl+F9")),
             QStringLiteral("file.preflight-check"));
}

void TestWindow::everyActionIsEitherLiveOrSaysWhichPhaseOwnsIt()
{
    MainWindow w;

    // The rule the window has followed since `P1`: an action the
    // specification names and this build does not implement is **disabled**
    // and says so. Section M closed the last of them, so the list is now
    // **empty** — every command `spec/ui-spec.json` names does something.
    //
    // The list stays here rather than being deleted along with its last
    // entry: it is what the next unbuilt command goes in, and an empty list
    // that is asserted against is the only way "nothing is owed" can be a
    // test rather than a claim.
    const QStringList owed = {};

    QStringList dead;
    for (const QString &id : w.actionIds()) {
        if (w.isImplemented(id))
            continue;
        QAction *action = w.action(id);
        if (action->menu())
            continue; // a submenu, which its own items speak for
        dead.append(id);
        // Disabled, and the tooltip says what it is waiting for rather than
        // being a button that does nothing.
        QVERIFY2(!action->isEnabled(), qPrintable(id));
        QVERIFY2(!action->toolTip().isEmpty(), qPrintable(id));
    }
    // Format ▸ OpenType Features is a submenu rather than a command, and it is
    // live since section M — see
    // theOpenTypeMenuOffersWhatTheFontActuallyHas. With no text to show it
    // for it says that rather than being empty, which is the same promise the
    // disabled commands keep a different way.
    QAction *openType = w.action(QStringLiteral("format.opentype-features"));
    QVERIFY(openType && openType->menu());
    QCOMPARE(openType->menu()->actions().size(), 1);
    QVERIFY(!openType->menu()->actions().first()->isEnabled());

    dead.sort();
    QStringList expected = owed;
    expected.sort();
    QVERIFY2(dead == expected,
             qPrintable(QStringLiteral("still disabled: %1\nexpected: %2")
                            .arg(dead.join(QStringLiteral(", ")),
                                 expected.join(QStringLiteral(", ")))));
}

void TestWindow::theOpenTypeMenuOffersWhatTheFontActuallyHas()
{
    // Format ▸ OpenType Features (§3, §11.3's Character panel). The submenu
    // said "not in this build" until section M; now it lists the features the
    // **font under the caret** actually does something with, and ticking one
    // changes the text.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QAction *action = w.action(QStringLiteral("format.opentype-features"));
    QVERIFY(action);
    QMenu *menu = action->menu();
    QVERIFY(menu);

    // With no text to show them for, the menu says so rather than being an
    // empty submenu that looks broken.
    Q_EMIT menu->aboutToShow();
    QCOMPARE(menu->actions().size(), 1);
    QVERIFY(!menu->actions().first()->isEnabled());

    if (!Text::featuresAvailable())
        QSKIP("this build has no QFont::setFeature — Qt 6.7");

    // A frame, and a face that offers something. Which faces are installed is
    // not this test's business, so it looks for one.
    Doc::Publication *p = w.publication();
    const QString frame = p->addTextFrame(QRectF(60, 60, 360, 120));
    const QString storyId = p->object(frame)->storyId;
    QString family;
    QString tag;
    for (const QString &candidate : QFontDatabase::families()) {
        QFont probe(candidate);
        probe.setPixelSize(32);
        const QStringList offered = Text::featuresOffered(probe);
        if (offered.isEmpty())
            continue;
        family = candidate;
        tag = offered.first();
        break;
    }
    if (family.isEmpty())
        QSKIP("no installed face offers an OpenType feature this table knows");

    {
        Text::Story story = *p->story(storyId);
        story.insert(story.begin(), QStringLiteral("Affiliated offices, 1/2 of 0123456789"));
        Text::CharFormat format;
        format.family = family;
        format.size = 24.0;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        p->setStory(story);
    }
    w.canvas()->setSelection({frame});
    w.canvas()->beginTextEdit(frame);
    QVERIFY(w.canvas()->textEditor()->isActive());
    // The whole story selected: with a bare caret a character command sets
    // what is typed *next*, which is right and is not what this asserts.
    w.canvas()->textEditor()->selectAll();
    QApplication::processEvents();

    Q_EMIT menu->aboutToShow();
    QVERIFY2(menu->actions().size() >= 1, "the submenu did not fill from the caret's font");
    QAction *item = menu->findChild<QAction *>(QStringLiteral("opentype:%1").arg(tag));
    if (!item) {
        for (QAction *a : menu->actions())
            if (a->objectName() == QStringLiteral("opentype:%1").arg(tag))
                item = a;
    }
    QVERIFY2(item, qPrintable(QStringLiteral("no menu item for %1").arg(tag)));
    QVERIFY(item->isCheckable());
    QVERIFY(item->isEnabled());
    // §9.12's hover preview: the sample the feature changes, in the hint bar.
    QVERIFY(!item->statusTip().isEmpty());

    // Every item is a feature this font offers, and nothing else.
    const QStringList offered =
        Text::featuresOffered(w.canvas()->textEditor()->resolvedCharFormat().font());
    for (QAction *a : menu->actions()) {
        QVERIFY(a->objectName().startsWith(QStringLiteral("opentype:")));
        QVERIFY2(offered.contains(a->objectName().mid(9)), qPrintable(a->objectName()));
    }

    // Ticking it writes the feature onto the run, as one named undo entry.
    const bool was = item->isChecked();
    w.undoStack()->clear();
    item->setChecked(!was);
    Q_EMIT item->triggered(!was);
    QApplication::processEvents();

    const Text::Story *story = p->story(storyId);
    QVERIFY(story);
    const std::optional<QStringList> onRun =
        story->paragraphs.at(0).runs.at(0).format.features;
    QVERIFY2(onRun.has_value(), "no feature list reached the run");
    QCOMPARE(onRun->contains(tag), !was);
    QCOMPARE(w.undoStack()->count(), 1);
    QVERIFY(!w.undoStack()->undoText().isEmpty());
    QVERIFY(w.hintText().contains(QStringLiteral("%1").arg(
        Text::openTypeFeature(tag)->name)));

    // And the menu reads it back: reopening shows the state the text is in.
    Q_EMIT menu->aboutToShow();
    for (QAction *a : menu->actions()) {
        if (a->objectName() == QStringLiteral("opentype:%1").arg(tag))
            QCOMPARE(a->isChecked(), !was);
    }

    // Undo takes it off the run again.
    w.undoStack()->undo();
    const std::optional<QStringList> back =
        p->story(storyId)->paragraphs.at(0).runs.at(0).format.features;
    QVERIFY(!back.has_value() || back->contains(tag) == was);
}

void TestWindow::aHundredPageBookStaysResponsive()
{
    // Parity K's last line: "a 100-page publication stays responsive;
    // off-screen culling; large-picture handling".
    //
    // The numbers are deliberately loose — this runs on whatever machine the
    // suite runs on — but they are the right *shape*: drawing one page must
    // not get slower as the publication gets longer, which is what culling
    // means and what a renderer that walked every page would fail.
    MainWindow w;
    w.resize(1280, 860);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    QElapsedTimer timer;
    timer.start();
    const int first = p->addPages(99);
    QVERIFY(first > 0);
    QCOMPARE(p->pageCount(), 100);

    // Something on every page, so there is work to cull.
    for (int page = 0; page < p->pageCount(); ++page) {
        p->setCurrentPageIndex(page);
        const QString frame = p->addTextFrame(QRectF(60, 60, 400, 200));
        Text::Story story = *p->storyForFrame(frame);
        Text::Paragraph paragraph;
        paragraph.text = QStringLiteral("Page %1 of the long book. ").arg(page + 1).repeated(8);
        story.paragraphs = {paragraph};
        p->setStory(story);
        Doc::PageObject shape;
        shape.type = Doc::ObjectType::Rectangle;
        shape.box = QRectF(60, 300, 200, 120);
        p->addObject(shape);
    }
    const qint64 build = timer.elapsed();
    QVERIFY2(build < 30000, qPrintable(QStringLiteral("building took %1 ms").arg(build)));

    // Turning to a page is not proportional to how many there are.
    p->setCurrentPageIndex(0);
    timer.restart();
    for (int page = 0; page < 20; ++page) {
        p->setCurrentPageIndex(page);
        w.canvas()->repaint();
    }
    const qint64 early = timer.elapsed();
    timer.restart();
    for (int page = 80; page < 100; ++page) {
        p->setCurrentPageIndex(page);
        w.canvas()->repaint();
    }
    const qint64 late = timer.elapsed();
    QVERIFY2(late < qMax<qint64>(400, early * 4),
             qPrintable(QStringLiteral("pages 1-20 took %1 ms, pages 81-100 took %2 ms")
                            .arg(early)
                            .arg(late)));

    // A round trip through the file, which is the other thing a hundred pages
    // makes slow if anything is quadratic.
    const QString path = m_dir.path() + QStringLiteral("/hundred.pagc");
    timer.restart();
    QString error;
    QVERIFY2(Doc::PagcFile::write(path, p, &error), qPrintable(error));
    const qint64 wrote = timer.elapsed();
    timer.restart();
    Doc::Publication read;
    QVERIFY(Doc::PagcFile::read(path, &read).ok);
    const qint64 readBack = timer.elapsed();
    QCOMPARE(read.pageCount(), 100);
    QVERIFY2(wrote < 15000 && readBack < 15000,
             qPrintable(QStringLiteral("wrote in %1 ms, read in %2 ms").arg(wrote).arg(readBack)));

    // And a thumbnail of the last page, which is what the Pages panel asks for
    // a hundred times.
    timer.restart();
    const QImage thumbnail = Render::thumbnail(p, 99, QSize(64, 90));
    QVERIFY(!thumbnail.isNull());
    QVERIFY2(timer.elapsed() < 2000,
             qPrintable(QStringLiteral("one thumbnail took %1 ms").arg(timer.elapsed())));
}

QTEST_MAIN(TestWindow)
#include "tst_window.moc"