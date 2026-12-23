#pragma once

#include "Hints.h"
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
#include "ui/ToolFlyout.h"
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

#include "WindowSuite.h"

using namespace Doc;

/** What every one of `tst_window`'s row groups is built on.
 *
 *  Everything in those groups drives the real window with real events -- the
 *  rule in docs/FEATURE-PARITY.md is that a box is ticked when the behaviour
 *  works in the running application, driven by a test, and not when the code
 *  exists. This class is the part of that which is the same for every row: the
 *  specification is loaded, the wheel guard is installed, and QSettings is
 *  pointed somewhere that is not Jan's own configuration.
 *
 *  It declares `initTestCase` and `init` and no test cases of its own, so it is
 *  never registered and never run on its own. The cases live in the row group
 *  that owns them -- see WindowSuite.h.
 */
class WindowTest : public QObject
{
    Q_OBJECT

protected:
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

private Q_SLOTS:
    void initTestCase();
    void init();
};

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
    /** An artistic-text object with @a words in it -- the state §9.9's bar is
     *  about. An empty one is not: a story with no characters has nothing for a
     *  whole-object format to apply to. */
    QString artisticText(const QRectF &box, const QString &words)
    {
        Publication *p = w->publication();
        const QString id = p->addTextFrame(box, ObjectType::ArtisticText);
        const Doc::PageObject *object = p->object(id);
        if (!object || object->storyId.isEmpty())
            return {};
        Text::Story story = *p->story(object->storyId);
        story.insert(story.begin(), words);
        p->setStory(story);
        return id;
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

/** Register @a Class as the row group @a name.
 *
 *  @a order is the position the group runs in -- said rather than taken from
 *  static initialisation order, which is unspecified across translation units.
 *  It is the file's position times a hundred plus the row's times ten, so that
 *  a row can be put between two others without renumbering anything.
 *
 *  @a cases is how many test cases @a Class declares. The suite counts what moc
 *  built and refuses to run if the two disagree: see WindowSuite::Group.
 */
#define PAGEDESIGNER_WINDOW_ROW_GROUP(Class, name, order, cases)                             \
    static const WindowSuite::Group s_##Class##Registration(                                 \
        name, order, cases, &Class::staticMetaObject, []() -> QObject * { return new Class; })
