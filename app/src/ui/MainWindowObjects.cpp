#include "MainWindow.h"

#include "../Hints.h"
#include "../IconLoader.h"
#include "../Tokens.h"
#include "../doc/Hyperlink.h"
#include "../doc/ObjectStyle.h"
#include "../doc/UndoStack.h"
#include "../pic/Sample.h"
#include "CanvasView.h"
#include "Dialogs.h"
#include "ObjectPanels.h"
#include "PictureDialogs.h"
#include "PanelCensus.h"
#include "TextDialogs.h"
#include "TextEditor.h"
#include "../text/FontCatalogue.h"

#include <QAction>
#include <QCheckBox>
#include <QColorDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QHash>
#include <QTemporaryFile>
#include <QGuiApplication>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeData>
#include <QUndoView>
#include <QVBoxLayout>
#include <QListWidgetItem>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QSignalBlocker>
#include <QToolBar>
#include <QToolButton>

#include <functional>

// Section I's half of the window: the Arrange menu, the Arrange toolbar, the
// Edit menu's object commands, and the context toolbars for the object, the
// Rotate tool, the drawing tools, the curve, the Smart Shapes, the warp and a
// group.
//
// This is MainWindow's third file, after MainWindow.cpp and the text wiring
// inside it. Every command here is one undo entry and goes through the
// publication's own operations or the canvas's, which is what the undo census
// in app/tests/window/objects-undo.cpp relies on.
using Doc::PageObject;
using Doc::Publication;

namespace {

/** The eight edges and centres, by the label §9.3 and the Arrange menu give
 *  them. */
struct AlignRow
{
    const char *label;
    Publication::AlignEdge edge;
};

/** The Arrange ▸ Align menu's six ids, in the same order as the rows below,
 *  so that the menu item and the context-toolbar button are one command. */
const char *const kAlignIds[] = {
    "arrange.align.left-edges",         "arrange.align.centres-horizontally",
    "arrange.align.right-edges",        "arrange.align.top-edges",
    "arrange.align.middles-vertically", "arrange.align.bottom-edges",
};

const AlignRow kAlignRows[] = {
    {"Align Left Edges", Publication::AlignEdge::Left},
    {"Align Centres Horizontally", Publication::AlignEdge::HorizontalCentre},
    {"Align Right Edges", Publication::AlignEdge::Right},
    {"Align Top Edges", Publication::AlignEdge::Top},
    {"Align Middles Vertically", Publication::AlignEdge::VerticalCentre},
    {"Align Bottom Edges", Publication::AlignEdge::Bottom},
};

} // namespace

QStringList MainWindow::objectTargets() const
{
    return m_canvas ? m_canvas->selection() : QStringList();
}

bool MainWindow::isWholeGroupSelected() const
{
    if (!m_publication || !m_canvas)
        return false;
    QStringList ids = m_canvas->selection();
    if (ids.isEmpty())
        return false;
    const QString group = m_publication->outermostGroup(ids.first());
    if (group.isEmpty() || group == m_canvas->groupContext())
        return false;
    QStringList members = m_publication->objectsInGroup(group);
    ids.sort();
    members.sort();
    return ids == members;
}

// ------------------------------------------------------------- the commands ---

void MainWindow::connectObjectActions()
{
    const auto wire = [this](const QString &id, auto &&handler) {
        QAction *a = m_actions.value(id);
        if (!a) {
            qWarning("the specification names no action \"%s\"", qPrintable(id));
            return;
        }
        noteWired(id);
        connect(a, &QAction::triggered, this, handler);
        m_implemented.insert(id);
    };

    /** One operation on the selection, as one undo entry. The body says
     *  whether anything happened; nothing happening pushes nothing, so an
     *  Arrange command that could not apply does not leave an empty step in
     *  the undo history. */
    const auto operation = [this](const QString &name, const std::function<bool()> &body) {
        if (!m_publication || !m_undo || objectTargets().isEmpty())
            return;
        m_undo->begin();
        if (body()) {
            m_undo->commit(name);
            m_undo->breakMerge();
        } else {
            m_undo->abandon();
        }
        refreshContextToolbar();
    };

    // --- order ---
    const auto order = [this, operation](const QString &name, Publication::Order which) {
        operation(name, [this, which] {
            return m_publication->reorderObjects(objectTargets(), which);
        });
    };
    wire(QStringLiteral("arrange.bring-to-front"), [order] {
        order(QStringLiteral("Bring to Front"), Publication::Order::Front);
    });
    wire(QStringLiteral("arrange.forward-one"), [order] {
        order(QStringLiteral("Forward One"), Publication::Order::Forward);
    });
    wire(QStringLiteral("arrange.back-one"), [order] {
        order(QStringLiteral("Back One"), Publication::Order::Backward);
    });
    wire(QStringLiteral("arrange.send-to-back"), [order] {
        order(QStringLiteral("Send to Back"), Publication::Order::Back);
    });

    // --- align and distribute, through the Align panel so that the menu and
    //     the panel cannot disagree about what "relative to" means ---
    wire(QStringLiteral("arrange.align-and-distribute"), [this] {
        showPanel(m_panels.value(QStringLiteral("align")));
    });
    for (int i = 0; i < 6; ++i) {
        const Publication::AlignEdge edge = kAlignRows[i].edge;
        wire(QLatin1String(kAlignIds[i]), [this, edge] {
            if (m_alignPanel)
                m_alignPanel->alignTo(edge);
        });
    }
    wire(QStringLiteral("arrange.align.centre-on-page"), [this] {
        if (m_alignPanel)
            m_alignPanel->centreOnPage();
    });
    wire(QStringLiteral("arrange.distribute.space-evenly-across"), [this] {
        if (m_alignPanel)
            m_alignPanel->spaceEvenly(Qt::Horizontal);
    });
    wire(QStringLiteral("arrange.distribute.space-evenly-down"), [this] {
        if (m_alignPanel)
            m_alignPanel->spaceEvenly(Qt::Vertical);
    });

    // Tidy Up (JAN-1084): a group at the level being edited moves as one
    // thing, so a row of grouped captions-and-pictures tidies as a row.
    wire(QStringLiteral("arrange.tidy-up"), [this, operation] {
        const QString context = m_canvas->groupContext();
        QVector<QStringList> units;
        QHash<QString, int> unitOf;
        for (const QString &id : objectTargets()) {
            const QString group = context.isEmpty() ? m_publication->outermostGroup(id)
                                                    : m_publication->groupWithin(id, context);
            if (group.isEmpty()) {
                units.append(QStringList{id});
                continue;
            }
            if (!unitOf.contains(group)) {
                unitOf.insert(group, units.size());
                units.append(QStringList());
            }
            units[unitOf.value(group)].append(id);
        }
        operation(QStringLiteral("Tidy Up"),
                  [this, units] { return m_publication->tidyObjects(units) > 0; });
    });

    // --- groups ---
    wire(QStringLiteral("arrange.group"), [this, operation] {
        const QStringList ids = objectTargets();
        QString made;
        operation(QStringLiteral("Group"), [this, ids, &made] {
            made = m_publication->groupObjects(ids);
            return !made.isEmpty();
        });
        if (!made.isEmpty())
            m_canvas->setSelection(m_publication->objectsInGroup(made));
    });
    wire(QStringLiteral("arrange.ungroup"), [this, operation] {
        const QString group = m_publication
            ? m_publication->outermostGroup(objectTargets().value(0))
            : QString();
        if (group.isEmpty())
            return;
        QStringList freed;
        operation(QStringLiteral("Ungroup"), [this, group, &freed] {
            freed = m_publication->ungroup(group);
            return !freed.isEmpty();
        });
        if (!freed.isEmpty())
            m_canvas->setSelection(freed);
    });
    wire(QStringLiteral("arrange.enter-group"), [this] { m_canvas->enterGroup(); });
    wire(QStringLiteral("arrange.leave-group"), [this] { m_canvas->leaveGroup(); });

    // --- lock ---
    QAction *lock = m_actions.value(QStringLiteral("arrange.lock-object"));
    if (lock) {
        lock->setCheckable(true);
        connect(lock, &QAction::triggered, this, [this](bool on) {
            const QStringList ids = objectTargets();
            if (ids.isEmpty() || !m_undo)
                return;
            m_undo->begin();
            m_publication->setObjectsLocked(ids, on);
            m_undo->commit(on ? QStringLiteral("Lock Object") : QStringLiteral("Unlock Object"));
            m_undo->breakMerge();
            refreshContextToolbar();
        });
        m_implemented.insert(QStringLiteral("arrange.lock-object"));
    }
    // Lock Position (JAN-1085): fixed where it sits, still editable.
    QAction *pin = m_actions.value(QStringLiteral("arrange.lock-position"));
    if (pin) {
        pin->setCheckable(true);
        connect(pin, &QAction::triggered, this, [this](bool on) {
            const QStringList ids = objectTargets();
            if (ids.isEmpty() || !m_undo)
                return;
            m_undo->begin();
            m_publication->setObjectsPositionLocked(ids, on);
            m_undo->commit(on ? QStringLiteral("Lock Position")
                              : QStringLiteral("Unlock Position"));
            m_undo->breakMerge();
            refreshContextToolbar();
        });
        m_implemented.insert(QStringLiteral("arrange.lock-position"));
    }
    // Format ▸ Alt Text… (JAN-1087): one dialog for every kind of object.
    wire(QStringLiteral("format.alt-text"), [this] {
        const QStringList ids = objectTargets();
        if (ids.isEmpty()) {
            showHint(QStringLiteral("Select a picture or graphic first, then give it alt text."));
            return;
        }
        if (PictureDialogs::altText(this, m_publication, m_undo, ids))
            showHint(QStringLiteral("Alt text saved. It goes into a tagged PDF, and Preflight "
                                    "stops asking for it."));
    });
    wire(QStringLiteral("arrange.unlock-all"), [this] {
        if (!m_publication || !m_undo)
            return;
        m_undo->begin();
        const int freed = m_publication->unlockAll();
        if (freed > 0) {
            m_undo->commit(QStringLiteral("Unlock All"));
            m_undo->breakMerge();
        } else {
            m_undo->abandon();
        }
        showHint(freed > 0 ? QStringLiteral("Unlocked %1 object%2.")
                                 .arg(freed)
                                 .arg(freed == 1 ? QString() : QStringLiteral("s"))
                           : QStringLiteral("Nothing on this page is locked."));
    });

    // --- rotate and flip ---
    // With marching ants on show they turn the pixels inside them, as a
    // paint program's do, and the picture stays where it is (JAN-1062).
    const auto turn = [this, operation](const QString &name, double degrees) {
        if (m_canvas->hasPixelSelection()) {
            m_canvas->rotatePixelSelection(degrees);
            return;
        }
        operation(name, [this, degrees] {
            return m_publication->rotateObjects(objectTargets(), degrees) > 0;
        });
    };
    wire(QStringLiteral("arrange.rotate-left"),
         [turn] { turn(QStringLiteral("Rotate Left"), -90); });
    wire(QStringLiteral("arrange.rotate-right"),
         [turn] { turn(QStringLiteral("Rotate Right"), 90); });
    wire(QStringLiteral("arrange.rotate-180"),
         [turn] { turn(QStringLiteral("Rotate 180°"), 180); });
    wire(QStringLiteral("arrange.flip-horizontal"), [this, operation] {
        if (m_canvas->hasPixelSelection()) {
            m_canvas->flipPixelSelection(Qt::Horizontal);
            return;
        }
        operation(QStringLiteral("Flip Horizontal"), [this] {
            return m_publication->flipObjects(objectTargets(), Qt::Horizontal) > 0;
        });
    });
    wire(QStringLiteral("arrange.flip-vertical"), [this, operation] {
        if (m_canvas->hasPixelSelection()) {
            m_canvas->flipPixelSelection(Qt::Vertical);
            return;
        }
        operation(QStringLiteral("Flip Vertical"), [this] {
            return m_publication->flipObjects(objectTargets(), Qt::Vertical) > 0;
        });
    });
    wire(QStringLiteral("arrange.rotate-and-shear"), [this] {
        Dialogs::rotateAndShear(this, m_publication, m_undo, objectTargets());
    });

    // --- curves ---
    wire(QStringLiteral("arrange.convert-to-curves"), [this, operation] {
        operation(QStringLiteral("Convert to Curves"), [this] {
            int done = 0;
            for (const QString &id : objectTargets())
                done += m_publication->convertToCurves(id) ? 1 : 0;
            if (done == 0)
                showHint(QStringLiteral("Only shapes and lines convert to curves — text has "
                                        "words rather than an outline."));
            return done > 0;
        });
    });
    wire(QStringLiteral("arrange.combine-curves"), [this, operation] {
        const QStringList ids = objectTargets();
        QString merged;
        operation(QStringLiteral("Combine Curves"), [this, ids, &merged] {
            merged = m_publication->combineCurves(ids);
            return !merged.isEmpty();
        });
        if (!merged.isEmpty())
            m_canvas->setSelection({merged});
    });
    static const struct
    {
        const char *id;
        const char *name;
        Doc::BooleanOp op;
    } kJoins[] = {
        {"arrange.join-outlines.add", "Add", Doc::BooleanOp::Add},
        {"arrange.join-outlines.subtract", "Subtract", Doc::BooleanOp::Subtract},
        {"arrange.join-outlines.intersect", "Intersect", Doc::BooleanOp::Intersect},
        {"arrange.join-outlines.exclude", "Exclude", Doc::BooleanOp::Exclude},
    };
    for (const auto &join : kJoins) {
        const Doc::BooleanOp op = join.op;
        const QString name = QStringLiteral("Join Outlines: %1").arg(QLatin1String(join.name));
        wire(QLatin1String(join.id), [this, operation, op, name] {
            const QStringList ids = objectTargets();
            QString result;
            bool ran = false;
            operation(name, [this, ids, op, &result, &ran] {
                if (ids.size() < 2)
                    return false;
                result = m_publication->joinOutlines(ids, op);
                ran = true;
                // Subtracting everything away leaves nothing, which is a real
                // outcome and still an undo entry.
                return true;
            });
            if (ran)
                m_canvas->setSelection(result.isEmpty() ? QStringList() : QStringList{result});
        });
    }
    wire(QStringLiteral("arrange.crop-to-shape"), [this, operation] {
        const QStringList ids = objectTargets();
        operation(QStringLiteral("Crop to Shape"), [this, ids] {
            if (ids.size() < 2) {
                showHint(QStringLiteral("Select the objects and the shape to crop them to — "
                                        "the topmost one is the shape."));
                return false;
            }
            return m_publication->cropToShape(ids) > 0;
        });
    });
    // JAN-1066: PhotoCraft's Image ▸ Crop with a selection (`crop_with`), on
    // the picture the ants are on, in the shape of the ants.
    wire(QStringLiteral("arrange.crop-to-selection"), [this] {
        if (m_canvas->cropToPixelSelection(true))
            return;
        if (m_canvas->hasPixelSelection())
            showHint(QStringLiteral("Cannot crop to this selection: the picture is locked, or "
                                    "the selection is smaller than a point."));
        else
            showHint(QStringLiteral("Select part of a picture first, with the Lasso, a Select "
                                    "tool or the Magic Wand."));
    });
    wire(QStringLiteral("arrange.split"), [this, operation] {
        const QStringList ids = objectTargets();
        QStringList pieces;
        operation(QStringLiteral("Split"), [this, ids, &pieces] {
            for (const QString &id : ids)
                pieces += m_publication->splitCurve(id);
            if (pieces.isEmpty())
                showHint(QStringLiteral("Only a curve of several outlines can be split. "
                                        "Combine Curves makes one."));
            return !pieces.isEmpty();
        });
        if (!pieces.isEmpty())
            m_canvas->setSelection(pieces);
    });

    // --- hyperlinks (parity I, §9.32, §14.41) -----------------------------
    // Insert ▸ Hyperlink… and the Hyperlink tool are the same command: the
    // tool chooses what to link by clicking it, the menu item takes what is
    // already selected, and both open one dialog.
    wire(QStringLiteral("insert.hyperlink"), [this] { editHyperlink(); });
    if (m_canvas) {
        connect(m_canvas, &CanvasView::hyperlinkRequested, this, [this] { editHyperlink(); });
        connect(m_canvas, &CanvasView::contextMenuRequested, this,
                &MainWindow::showCanvasMenu);
    }

    // --- Edit menu ---
    wire(QStringLiteral("edit.replicate"), [this] {
        Dialogs::replicate(this, m_publication, m_undo, objectTargets());
    });
    wire(QStringLiteral("edit.select.objects-on-page"), [this] { m_canvas->selectAll(); });
    wire(QStringLiteral("edit.select.objects-on-layer"), [this] {
        if (!m_publication)
            return;
        const QString layer = m_publication->currentLayer();
        QStringList ids;
        for (const PageObject &o : m_publication->objects()) {
            if (o.layerId == layer && !o.hidden)
                ids.append(o.id);
        }
        m_canvas->setSelection(ids);
    });
    wire(QStringLiteral("edit.select.within-group"), [this] { m_canvas->enterGroup(); });
    wire(QStringLiteral("edit.select.next-object"), [this] {
        m_canvas->selectNextObject(false);
    });
    wire(QStringLiteral("edit.select.previous-object"), [this] {
        m_canvas->selectNextObject(true);
    });
    // JAN-1063: PhotoCraft's Select ▸ Grow, Similar and Reselect, and its
    // Select ▸ Modify (`selection_cmds.rs`, `modify`), which asks for the
    // radius in the picture's pixels within PhotoCraft's ranges.
    const auto needsAnts = [this] {
        if (m_canvas->hasPixelSelection())
            return true;
        showHint(QStringLiteral("Select part of a picture first, with the Lasso, a Select tool "
                                "or the Magic Wand."));
        return false;
    };
    wire(QStringLiteral("edit.select.grow"), [this, needsAnts] {
        if (needsAnts())
            m_canvas->growPixelSelection(true);
    });
    wire(QStringLiteral("edit.select.similar"), [this, needsAnts] {
        if (needsAnts())
            m_canvas->growPixelSelection(false);
    });
    wire(QStringLiteral("edit.select.reselect"), [this] {
        if (!m_canvas->reselectPixels())
            showHint(m_canvas->hasPixelSelection()
                         ? QStringLiteral("Reselect brings back the last selection once nothing "
                                          "is selected.")
                         : QStringLiteral("There is no selection to bring back."));
    });
    const auto modify = [this, wire, needsAnts](const QString &id, CanvasView::SelectionModify op,
                                          const QString &title, double from, double to,
                                          int decimals) {
        wire(id, [this, needsAnts, op, title, from, to, decimals] {
            if (!needsAnts())
                return;
            bool ok = false;
            const double radius = QInputDialog::getDouble(
                this, title, QStringLiteral("Radius (pixels):"), from < 1 ? 1 : from, from, to,
                decimals, &ok);
            if (ok)
                m_canvas->modifyPixelSelection(op, radius);
        });
    };
    using Op = CanvasView::SelectionModify;
    modify(QStringLiteral("edit.modify-selection.expand"), Op::Expand,
           QStringLiteral("Expand Selection"), 1, 500, 0);
    modify(QStringLiteral("edit.modify-selection.contract"), Op::Contract,
           QStringLiteral("Contract Selection"), 1, 500, 0);
    modify(QStringLiteral("edit.modify-selection.feather"), Op::Feather,
           QStringLiteral("Feather Selection"), 0.1, 250, 1);
    modify(QStringLiteral("edit.modify-selection.border"), Op::Border,
           QStringLiteral("Border Selection"), 1, 200, 0);
    modify(QStringLiteral("edit.modify-selection.smooth"), Op::Smooth,
           QStringLiteral("Smooth Selection"), 1, 100, 0);

    // --- the clipboard, for objects ---------------------------------------
    // With a caret in a story the text's clipboard has these (see
    // connectTextActions); this is what they do when the pointer has a
    // selection instead. Both are connected to the same action and each
    // declines what is not its own, so there is one Cut and not two.
    for (const QString &id : {QStringLiteral("edit.cut"), QStringLiteral("edit.copy"),
                              QStringLiteral("edit.paste")}) {
        QAction *a = m_actions.value(id);
        if (!a)
            continue;
        const QString which = id;
        connect(a, &QAction::triggered, this, [this, which] {
            if (m_canvas && m_canvas->isEditingText())
                return;
            if (which.endsWith(QLatin1String("paste")))
                pasteObjects();
            else
                copyObjects(which.endsWith(QLatin1String("cut")));
        });
        m_implemented.insert(id);
    }

    // --- the named undo history (parity I) --------------------------------
    wire(QStringLiteral("edit.undo-history"), [this] {
        if (!m_undo)
            return;
        QDialog dialog(this);
        dialog.setObjectName(QStringLiteral("undoHistoryDialog"));
        dialog.setWindowTitle(QStringLiteral("Undo History"));
        auto *layout = new QVBoxLayout(&dialog);
        auto *explain = new QLabel(QStringLiteral("Every change to this publication, newest "
                                                  "last. Click one to go back to it."),
                                   &dialog);
        explain->setWordWrap(true);
        layout->addWidget(explain);
        // QUndoView over the real stack: the history is named because every
        // commit() carries the name Edit ▸ Undo says, so there is nothing to
        // keep in step here.
        auto *view = new QUndoView(m_undo->stack(), &dialog);
        view->setObjectName(QStringLiteral("undoHistoryList"));
        view->setEmptyLabel(QStringLiteral("Nothing to undo"));
        layout->addWidget(view);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        layout->addWidget(buttons);
        dialog.resize(360, 420);
        dialog.exec();
    });

    if (m_canvas) {
        connect(m_canvas, &CanvasView::selectionChanged, this,
                &MainWindow::refreshObjectActions);
    }
    refreshObjectActions();
}

// ---------------------------------------------------------- the clipboard ---

/** The MIME type our own objects travel in. A publication's objects are not
 *  text and not an image: they are a fragment of a publication, and a type of
 *  our own is what lets a paste put back exactly what was copied — the story
 *  behind a text frame and the group a shape was in included. */
static const char *const kObjectMime = "application/x-pagedesigner-objects";

void MainWindow::copyObjects(bool cut)
{
    if (!m_publication || !m_canvas)
        return;
    // Marching ants on a picture: the pixels inside them, not the object.
    if (m_canvas->hasPixelSelection()) {
        m_canvas->copyPixels(cut);
        return;
    }
    const QStringList ids = objectTargets();
    if (ids.isEmpty())
        return;

    QJsonArray objects;
    QJsonArray stories;
    QJsonArray groups;
    QSet<QString> groupIds;
    QSet<QString> storyIds;
    for (const PageObject &o : m_publication->objects()) {
        if (!ids.contains(o.id))
            continue;
        objects.append(o.toJson());
        // Once per story, not once per frame: two frames of one linked story
        // have to paste as two frames of one story, or the copy arrives with
        // the chain broken and the words in it twice.
        if (const Text::Story *story = m_publication->story(o.storyId)) {
            if (!storyIds.contains(story->id)) {
                storyIds.insert(story->id);
                stories.append(story->toJson());
            }
        }
        QString walk = o.groupId;
        while (const Doc::Group *g = m_publication->group(walk)) {
            if (!groupIds.contains(walk)) {
                groupIds.insert(walk);
                groups.append(g->toJson());
            }
            walk = g->parentId;
        }
    }
    if (objects.isEmpty())
        return;

    QJsonObject payload;
    payload[QStringLiteral("objects")] = objects;
    if (!stories.isEmpty())
        payload[QStringLiteral("stories")] = stories;
    if (!groups.isEmpty())
        payload[QStringLiteral("groups")] = groups;

    auto *data = new QMimeData;
    data->setData(QLatin1String(kObjectMime),
                  QJsonDocument(payload).toJson(QJsonDocument::Compact));
    QGuiApplication::clipboard()->setMimeData(data);

    if (cut)
        m_canvas->deleteSelection();
    else
        showHint(QStringLiteral("%1 object%2 copied.")
                     .arg(objects.size())
                     .arg(objects.size() == 1 ? QString() : QStringLiteral("s")));
}

void MainWindow::pasteObjects()
{
    if (!m_publication || !m_undo || !m_canvas)
        return;
    const QMimeData *data = QGuiApplication::clipboard()->mimeData();
    if (!data)
        return;
    if (!data->hasFormat(QLatin1String(kObjectMime))) {
        if (data->hasImage())
            pastePixels(data);
        return;
    }
    const QJsonObject payload =
        QJsonDocument::fromJson(data->data(QLatin1String(kObjectMime))).object();
    const QJsonArray objects = payload.value(QStringLiteral("objects")).toArray();
    if (objects.isEmpty())
        return;

    // Everything gets a fresh id: pasting twice has to give two objects, not
    // one object twice over.
    QHash<QString, QString> groupMap;
    m_undo->begin();
    for (const QJsonValue &v : payload.value(QStringLiteral("groups")).toArray()) {
        const Doc::Group g = Doc::Group::fromJson(v.toObject());
        if (!g.id.isEmpty())
            groupMap.insert(g.id, Doc::newId());
    }
    for (const QJsonValue &v : payload.value(QStringLiteral("groups")).toArray()) {
        Doc::Group g = Doc::Group::fromJson(v.toObject());
        if (g.id.isEmpty())
            continue;
        g.id = groupMap.value(g.id);
        g.parentId = groupMap.value(g.parentId);
        m_publication->addGroup(g);
    }

    QHash<QString, QString> storyMap;
    for (const QJsonValue &v : payload.value(QStringLiteral("stories")).toArray()) {
        Text::Story story = Text::Story::fromJson(v.toObject());
        if (story.id.isEmpty())
            continue;
        const QString was = story.id;
        story.id = Doc::newId();
        story.frames.clear();
        storyMap.insert(was, story.id);
        m_publication->setStory(story);
    }

    // Ten points down and across, the offset a duplicate uses: far enough to
    // see and near enough to drag into place.
    QStringList made;
    for (const QJsonValue &v : objects) {
        PageObject o = PageObject::fromJson(v.toObject());
        o.id = Doc::newId();
        o.box.translate(10, 10);
        o.groupId = groupMap.value(o.groupId);
        o.storyId = storyMap.value(o.storyId);
        const QString id = m_publication->addObject(o);
        made.append(id);
        if (const Text::Story *story = m_publication->story(o.storyId)) {
            Text::Story fresh = *story;
            fresh.frames.append(id);
            m_publication->setStory(fresh);
        }
    }
    m_undo->commit(QStringLiteral("Paste"));
    m_undo->breakMerge();
    m_canvas->setSelection(made);
}

void MainWindow::pastePixels(const QMimeData *data)
{
    // A picture on the clipboard: pixels copied from inside marching ants, or
    // a picture from another program. It arrives as a picture of its own —
    // where it was copied from when it came from here, in the margin's corner
    // when it did not (JAN-1047).
    const QImage image = data->imageData().value<QImage>();
    if (image.isNull())
        return;
    QRectF box(m_publication->setup().marginRect().topLeft(), QSizeF());
    const QJsonArray where =
        QJsonDocument::fromJson(data->data(QLatin1String(CanvasView::pixelsMime()))).array();
    if (where.size() == 4)
        box = QRectF(where.at(0).toDouble(), where.at(1).toDouble(), where.at(2).toDouble(),
                     where.at(3).toDouble());
    // Embedded, because a clipboard picture has no file to link to; the file
    // is only the way in, and goes again at once.
    QTemporaryFile file(QDir::tempPath() + QStringLiteral("/pagedesigner-paste-XXXXXX.png"));
    if (!file.open() || !image.save(&file, "PNG"))
        return;
    file.close();
    m_undo->begin();
    const QString id = m_publication->placePicture(box, file.fileName(), /*embed=*/true);
    if (id.isEmpty()) {
        m_undo->abandon();
        return;
    }
    m_undo->commit(QStringLiteral("Paste Picture"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
}

// ----------------------------------------------------------- hyperlinks ---

void MainWindow::showCanvasMenu(const QString &id, const QPoint &global)
{
    if (!m_publication || !m_canvas)
        return;
    if (!m_canvasMenu) {
        m_canvasMenu = new QMenu(this);
        m_canvasMenu->setObjectName(QStringLiteral("canvas:contextMenu"));
        Hints::showOnHover(m_canvasMenu);
    }
    // `clear()` deletes the two items made here, which the menu owns, and only
    // takes the menu bar's actions off it.
    m_canvasMenu->clear();
    const auto add = [this](const char *action) {
        if (QAction *a = m_actions.value(QLatin1String(action)))
            m_canvasMenu->addAction(a);
    };
    const auto own = [this](const QString &key, const QString &label,
                            const std::function<void()> &run) {
        auto *a = new QAction(label, m_canvasMenu);
        const QString name = QStringLiteral("canvas:contextMenu:") + key;
        a->setObjectName(name);
        a->setToolTip(Hints::forMenu(name, label));
        connect(a, &QAction::triggered, this, run);
        m_canvasMenu->addAction(a);
    };

    // JAN-1143: a right-click on highlighted text is about those letters and
    // nothing else — the clipboard, and Delete taking the letters rather than
    // the frame they are in. Cut, Copy and Paste are the Edit menu's, which
    // are the text's own clipboard while a caret is in a story.
    TextEditor *text = m_canvas->textEditor();
    if (text && text->isActive() && text->hasSelection() && !id.isEmpty()) {
        add("edit.cut");
        add("edit.copy");
        add("edit.paste");
        own(QStringLiteral("pasteUnformatted"), QStringLiteral("Paste Unformatted Text"),
            [this] {
                TextEditor *t = m_canvas->textEditor();
                if (t && t->isActive())
                    t->pasteUnformatted();
            });
        m_canvasMenu->addSeparator();
        own(QStringLiteral("deleteText"), QStringLiteral("Delete"), [this] {
            TextEditor *t = m_canvas->textEditor();
            if (t && t->isActive())
                t->deleteSelection();
        });
        m_canvasMenu->popup(global);
        return;
    }

    const PageObject *o = id.isEmpty() ? nullptr : m_publication->object(id);
    if (!o) {
        // Bare page: what can be put on it, and the whole of what is on it.
        add("edit.paste");
        add("edit.select-all");
        m_canvasMenu->addSeparator();
        add("file.layout-guides");
    } else {
        // Edit Text is the double-click, for the one textual object under the
        // pointer — and absent while its text is already being edited, where
        // the clipboard items act on the selected words instead.
        if (Doc::isTextual(o->type) && o->field == Doc::Field::None
            && !m_canvas->isEditingText()) {
            own(QStringLiteral("editText"), QStringLiteral("Edit Text"),
                [this, id] { m_canvas->beginTextEdit(id); });
            m_canvasMenu->addSeparator();
        }
        add("edit.cut");
        add("edit.copy");
        add("edit.paste");
        add("edit.delete");
        add("edit.duplicate");
        m_canvasMenu->addSeparator();
        add("arrange.bring-to-front");
        add("arrange.send-to-back");
        m_canvasMenu->addSeparator();
        add("arrange.group");
        add("arrange.ungroup");
        add("arrange.lock-object");
        add("arrange.lock-position");
        m_canvasMenu->addSeparator();
        add("format.fill");
        add("format.line-and-border");
        add("format.alt-text");
        m_canvasMenu->addSeparator();
        if (QWidget *panel = m_panels.value(QStringLiteral("transform")))
            own(QStringLiteral("transform"), QStringLiteral("Transform"),
                [this, panel] { showPanel(panel); });
        if (o->type == Doc::ObjectType::TextFrame)
            add("text.text-frame-properties");
        if (Doc::isTextual(o->type) && o->field == Doc::Field::None) {
            m_canvasMenu->addSeparator();
            own(QStringLiteral("textProperties"), QStringLiteral("Properties…"),
                [this] { openTextProperties(); });
        }
    }
    // `popup`, not `exec`: an `exec` is a nested event loop, and under the
    // offscreen platform the suite runs there is nobody to dismiss one.
    m_canvasMenu->popup(global);
}

void MainWindow::openTextProperties()
{
    if (!m_publication || !m_canvas)
        return;
    // A caret with no letters selected would format only what is typed next.
    // Properties is about the text, so it finishes the edit and takes the
    // whole object; letters selected in it are what it formats instead.
    if (m_canvas->isEditingText()) {
        TextEditor *text = m_canvas->textEditor();
        if (!text || !text->hasSelection()) {
            const QString frame = text ? text->frameId() : QString();
            m_canvas->endTextEdit();
            if (m_publication->object(frame))
                m_canvas->setSelection({frame});
        }
    }
    if (!canFormatText()) {
        showHint(QStringLiteral("Type some text first: Properties sets how the letters look."));
        return;
    }

    auto *dialog = new QDialog(this);
    dialog->setObjectName(QStringLiteral("textPropertiesDialog"));
    dialog->setWindowTitle(QStringLiteral("Text Properties"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto *form = new QFormLayout;
    const Text::ResolvedChar shown = shownTextChar();
    const Text::ResolvedPara para = shownTextPara();

    auto *font = new QComboBox(dialog);
    font->setObjectName(QStringLiteral("textProperties:font"));
    font->setEditable(true);
    font->addItems(Text::FontCatalogue::installed());
    font->setCurrentText(shown.family);
    connect(font, &QComboBox::activated, this, [this, font](int index) {
        Text::CharFormat format;
        format.family = font->itemText(index);
        applyTextCharFormat(format, QStringLiteral("Font"));
    });
    form->addRow(QStringLiteral("Font:"), font);

    auto *size = new QComboBox(dialog);
    size->setObjectName(QStringLiteral("textProperties:size"));
    size->setEditable(true);
    for (double points : {8.0, 9.0, 10.0, 11.0, 12.0, 14.0, 16.0, 18.0, 20.0, 24.0, 28.0, 36.0,
                          48.0, 60.0, 72.0, 96.0, 120.0, 144.0, 200.0, 288.0})
        size->addItem(QString::number(points, 'g', 4), points);
    size->setCurrentText(QString::number(shown.size, 'g', 4));
    const auto applySize = [this, size] {
        const double points = size->currentText().toDouble();
        if (points <= 0)
            return;
        Text::CharFormat format;
        format.size = points;
        applyTextCharFormat(format, QStringLiteral("Font Size"));
    };
    connect(size, &QComboBox::activated, this, applySize);
    connect(size->lineEdit(), &QLineEdit::editingFinished, this, applySize);
    form->addRow(QStringLiteral("Size (pt):"), size);

    // A swatch is a button painted in its colour; pressing it opens a colour
    // picker, which applies the colour when it is chosen.
    const auto paintSwatch = [](QToolButton *button, const QColor &colour) {
        QPixmap sample(28, 16);
        sample.fill(colour.isValid() ? colour : QColor(Qt::transparent));
        button->setIcon(QIcon(sample));
        button->setIconSize(sample.size());
        button->setProperty("colour", colour);
    };
    const auto swatch = [this, dialog, paintSwatch](const QString &key, const QColor &was,
                                                     const QString &title,
                                                     const std::function<void(QColor)> &apply) {
        auto *button = new QToolButton(dialog);
        button->setObjectName(QStringLiteral("textProperties:") + key);
        paintSwatch(button, was);
        connect(button, &QToolButton::clicked, this, [dialog, button, key, title, apply,
                                                      paintSwatch] {
            auto *picker = new QColorDialog(dialog);
            picker->setObjectName(QStringLiteral("textProperties:") + key + QStringLiteral("Picker"));
            picker->setWindowTitle(title);
            picker->setAttribute(Qt::WA_DeleteOnClose);
            const QColor was = button->property("colour").value<QColor>();
            picker->setCurrentColor(was.isValid() ? was : QColor(Qt::black));
            connect(picker, &QColorDialog::colorSelected, button,
                    [button, apply, paintSwatch](const QColor &chosen) {
                        if (!chosen.isValid())
                            return;
                        paintSwatch(button, chosen);
                        apply(chosen);
                    });
            picker->open();
        });
        return button;
    };

    const Ink::Context ink = m_publication->inkContext();
    form->addRow(QStringLiteral("Fill:"),
                 swatch(QStringLiteral("fill"), Ink::display(shown.colour, ink),
                        QStringLiteral("Text Fill"), [this](const QColor &chosen) {
                            Text::CharFormat format;
                            format.colour = Ink::Colour::fromQColor(chosen);
                            applyTextCharFormat(format, QStringLiteral("Text Colour"));
                        }));

    auto *outlineWidth = new QDoubleSpinBox(dialog);
    outlineWidth->setObjectName(QStringLiteral("textProperties:outlineWidth"));
    outlineWidth->setRange(0.0, 50.0);
    outlineWidth->setSingleStep(0.5);
    outlineWidth->setDecimals(2);
    outlineWidth->setSuffix(QStringLiteral(" pt"));
    outlineWidth->setSpecialValueText(QStringLiteral("None"));
    outlineWidth->setValue(shown.hasOutline() ? shown.outlineWidth : 0.0);
    QToolButton *outline = swatch(
        QStringLiteral("outline"), shown.outline.isSet() ? Ink::display(shown.outline, ink)
                                                         : QColor(),
        QStringLiteral("Text Outline"), [this, outlineWidth](const QColor &chosen) {
            // A colour with no width would be no outline at all, so choosing
            // one gives it a point if it had none.
            Text::CharFormat format;
            format.outline = Ink::Colour::fromQColor(chosen);
            if (outlineWidth->value() <= 0) {
                format.outlineWidth = 1.0;
                const QSignalBlocker quiet(outlineWidth);
                outlineWidth->setValue(1.0);
            }
            applyTextCharFormat(format, QStringLiteral("Text Outline"));
        });
    connect(outlineWidth, &QDoubleSpinBox::valueChanged, this, [this, outline, paintSwatch](double w) {
        Text::CharFormat format;
        format.outlineWidth = w;
        // And a width with no colour outlines in the ink colour.
        if (w > 0 && !shownTextChar().outline.isSet()) {
            format.outline = Ink::Colour::defaultInk();
            paintSwatch(outline, Ink::display(*format.outline, m_publication->inkContext()));
        }
        applyTextCharFormat(format, QStringLiteral("Outline Width"));
    });
    auto *outlineRow = new QHBoxLayout;
    outlineRow->addWidget(outline);
    outlineRow->addWidget(outlineWidth, 1);
    form->addRow(QStringLiteral("Outline:"), outlineRow);

    const auto toggle = [this, dialog](const QString &key, const QString &label, bool on,
                                       std::optional<bool> Text::CharFormat::*field) {
        auto *box = new QCheckBox(label, dialog);
        box->setObjectName(QStringLiteral("textProperties:") + key);
        box->setChecked(on);
        connect(box, &QCheckBox::toggled, this, [this, label, field](bool now) {
            Text::CharFormat format;
            format.*field = now;
            applyTextCharFormat(format, label);
        });
        return box;
    };
    auto *styleRow = new QHBoxLayout;
    styleRow->addWidget(toggle(QStringLiteral("bold"), QStringLiteral("Bold"), shown.bold,
                               &Text::CharFormat::bold));
    styleRow->addWidget(toggle(QStringLiteral("italic"), QStringLiteral("Italic"), shown.italic,
                               &Text::CharFormat::italic));
    styleRow->addStretch(1);
    form->addRow(QStringLiteral("Style:"), styleRow);

    auto *align = new QComboBox(dialog);
    align->setObjectName(QStringLiteral("textProperties:align"));
    align->addItem(QStringLiteral("Left"), int(Text::Align::Left));
    align->addItem(QStringLiteral("Centre"), int(Text::Align::Centre));
    align->addItem(QStringLiteral("Right"), int(Text::Align::Right));
    align->addItem(QStringLiteral("Justify"), int(Text::Align::Justify));
    align->setCurrentIndex(qMax(0, align->findData(int(para.align))));
    connect(align, &QComboBox::activated, this, [this, align](int index) {
        Text::ParaFormat format;
        format.align = Text::Align(align->itemData(index).toInt());
        applyTextParaFormat(format, QStringLiteral("Alignment"));
    });
    form->addRow(QStringLiteral("Alignment:"), align);

    auto *spacing = new QDoubleSpinBox(dialog);
    spacing->setObjectName(QStringLiteral("textProperties:lineSpacing"));
    spacing->setRange(0.5, 5.0);
    spacing->setSingleStep(0.1);
    spacing->setDecimals(2);
    spacing->setSuffix(QStringLiteral(" lines"));
    spacing->setValue(para.lineSpacingMode == Text::LineSpacing::Multiple ? para.lineSpacing
                                                                          : 1.0);
    connect(spacing, &QDoubleSpinBox::valueChanged, this, [this](double lines) {
        Text::ParaFormat format;
        format.lineSpacingMode = Text::LineSpacing::Multiple;
        format.lineSpacing = lines;
        applyTextParaFormat(format, QStringLiteral("Line Spacing"));
    });
    form->addRow(QStringLiteral("Line spacing:"), spacing);

    auto *layout = new QVBoxLayout(dialog);
    layout->addLayout(form);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    layout->addWidget(buttons);
    // `open`, not `exec`: modal over the window, so the selection it formats
    // cannot change under it, without a nested event loop.
    dialog->open();
}

void MainWindow::editHyperlink()
{
    if (!m_publication || !m_undo)
        return;
    const QStringList ids = objectTargets();
    if (ids.isEmpty()) {
        showHint(QStringLiteral("Select the object the link should be on — or click one "
                                "with the Hyperlink tool."));
        return;
    }
    if (Dialogs::hyperlink(this, m_publication, m_undo, ids)) {
        const Doc::PageObject *one = m_publication->object(ids.first());
        showHint(one && !one->link.isEmpty()
                     ? QStringLiteral("Linked to %1.").arg(Doc::linkDescription(one->link))
                     : QStringLiteral("The link is gone."));
        refreshContextToolbar();
        refreshObjectActions();
    }
}

void MainWindow::refreshHyperlinkBar()
{
    if (!m_contextBar || !m_publication)
        return;
    auto *kind = m_contextBar->findChild<QComboBox *>(QStringLiteral("context:Target Kind"));
    auto *target = m_contextBar->findChild<QComboBox *>(QStringLiteral("context:Target"));
    auto *openIn = m_contextBar->findChild<QComboBox *>(QStringLiteral("context:Open In"));
    if (!kind || !target)
        return;

    const Doc::LinkKind which = Doc::LinkKind(kind->currentData().toInt());
    const QStringList ids = objectTargets();
    const PageObject *first = ids.isEmpty() ? nullptr : m_publication->object(ids.first());
    const QString existing = first ? first->link : QString();

    const QSignalBlocker block(target);
    target->clear();
    switch (which) {
    case Doc::LinkKind::Page:
        target->setEditable(false);
        for (int page = 0; page < m_publication->pageCount(); ++page)
            target->addItem(QStringLiteral("Page %1").arg(m_publication->pageNumberText(page)),
                            QString::number(page + 1));
        break;
    case Doc::LinkKind::Anchor:
        target->setEditable(false);
        for (const Publication::ObjectSite &site : m_publication->anchorTargets())
            target->addItem(site.name, site.objectId);
        break;
    case Doc::LinkKind::PdfAction:
        target->setEditable(false);
        for (const QString &token : Doc::pdfActionTokens())
            target->addItem(Doc::pdfActionLabel(token), token);
        break;
    case Doc::LinkKind::Internet:
    case Doc::LinkKind::Email:
    case Doc::LinkKind::File:
        // Typed rather than chosen: there is no list of every address in the
        // world, which is what §9.32 means by `combo` rather than `drop`.
        target->setEditable(true);
        target->setCurrentText(Doc::linkKind(existing) == which ? Doc::linkTarget(existing)
                                                                : QString());
        break;
    case Doc::LinkKind::None:
        break;
    }
    if (!target->isEditable() && Doc::linkKind(existing) == which) {
        const int at = target->findData(Doc::linkTarget(existing));
        if (at >= 0)
            target->setCurrentIndex(at);
    }
    if (openIn)
        openIn->setEnabled(which == Doc::LinkKind::Internet || which == Doc::LinkKind::File);
}

void MainWindow::openHyperlinkManager()
{
    if (!m_publication || !m_undo)
        return;
    int page = -1;
    const QString id = Dialogs::hyperlinkManager(this, m_publication, m_undo, &page);
    refreshContextToolbar();
    refreshObjectActions();
    if (id.isEmpty())
        return;
    // A link on a master has no page of its own; Go To selects nothing rather
    // than turning to a page the object is not on.
    if (page >= 0)
        goToObject(id, page);
    else
        showHint(QStringLiteral("That link is on a master page. Edit the master to reach it."));
}

void MainWindow::refreshObjectActions()
{
    if (!m_canvas || !m_publication)
        return;
    const QStringList ids = m_canvas->selection();
    const bool any = !ids.isEmpty();
    const bool several = ids.size() > 1;
    const QString group = any ? m_publication->outermostGroup(ids.first()) : QString();

    const auto enable = [this](const QString &id, bool on) {
        if (QAction *a = m_actions.value(id))
            a->setEnabled(on);
    };
    for (const QString &id : {QStringLiteral("arrange.bring-to-front"),
                              QStringLiteral("arrange.forward-one"),
                              QStringLiteral("arrange.back-one"),
                              QStringLiteral("arrange.send-to-back"),
                              QStringLiteral("arrange.rotate-left"),
                              QStringLiteral("arrange.rotate-right"),
                              QStringLiteral("arrange.rotate-180"),
                              QStringLiteral("arrange.flip-horizontal"),
                              QStringLiteral("arrange.flip-vertical"),
                              QStringLiteral("arrange.rotate-and-shear"),
                              QStringLiteral("arrange.convert-to-curves"),
                              QStringLiteral("arrange.lock-object"),
                              QStringLiteral("arrange.lock-position"),
                              QStringLiteral("format.alt-text"),
                              QStringLiteral("arrange.split"),
                              QStringLiteral("arrange.crop-to-selection"),
                              QStringLiteral("edit.replicate"),
                              QStringLiteral("insert.hyperlink")})
        enable(id, any);

    for (const QString &id : {QStringLiteral("arrange.group"),
                              QStringLiteral("arrange.combine-curves"),
                              QStringLiteral("arrange.crop-to-shape"),
                              QStringLiteral("arrange.join-outlines.add"),
                              QStringLiteral("arrange.join-outlines.subtract"),
                              QStringLiteral("arrange.join-outlines.intersect"),
                              QStringLiteral("arrange.join-outlines.exclude"),
                              QStringLiteral("arrange.align-and-distribute"),
                              QStringLiteral("arrange.distribute.space-evenly-across"),
                              QStringLiteral("arrange.distribute.space-evenly-down"),
                              QStringLiteral("arrange.tidy-up")})
        enable(id, several);
    for (const char *const id : kAlignIds)
        enable(QLatin1String(id), several);
    enable(QStringLiteral("arrange.align.centre-on-page"), any);

    enable(QStringLiteral("arrange.ungroup"), !group.isEmpty());
    enable(QStringLiteral("arrange.enter-group"),
           any && !m_publication->groupWithin(ids.first(), m_canvas->groupContext()).isEmpty());
    enable(QStringLiteral("arrange.leave-group"), !m_canvas->groupContext().isEmpty());

    if (QAction *a = m_actions.value(QStringLiteral("arrange.lock-object"))) {
        const QSignalBlocker block(a);
        const PageObject *first = any ? m_publication->object(ids.first()) : nullptr;
        a->setChecked(first && first->locked);
    }
    if (QAction *a = m_actions.value(QStringLiteral("arrange.lock-position"))) {
        const QSignalBlocker block(a);
        const PageObject *first = any ? m_publication->object(ids.first()) : nullptr;
        a->setChecked(first && first->positionLocked);
    }
    if (m_alignPanel)
        m_alignPanel->refresh();
}

// --------------------------------------------- the object context toolbars ---

bool MainWindow::wireObjectControl(const QString &rowId, const QString &label, QWidget *widget)
{
    if (!m_publication || !m_undo || !m_canvas)
        return false;

    const auto asButton = [widget] { return qobject_cast<QToolButton *>(widget); };
    const auto asCombo = [widget] { return qobject_cast<QComboBox *>(widget); };
    const auto asSpin = [widget] { return qobject_cast<QDoubleSpinBox *>(widget); };
    const auto asList = [widget] { return qobject_cast<QListWidget *>(widget); };
    const auto asLabel = [widget] { return qobject_cast<QLabel *>(widget); };

    const auto button = [&](auto &&handler) {
        QToolButton *b = asButton();
        if (!b)
            return false;
        connect(b, &QToolButton::clicked, this, handler);
        return true;
    };
    /** A control that is the same command as a menu item takes the menu's
     *  action, so the two cannot disagree and the button follows the menu's
     *  enabled state. */
    const auto fromAction = [&](const QString &id) {
        QAction *a = m_actions.value(id);
        QToolButton *b = asButton();
        if (!a || !b || !m_implemented.contains(id))
            return false;
        b->setDefaultAction(a);
        b->setFixedSize(Tokens::px(QStringLiteral("btn"), 26),
                        Tokens::px(QStringLiteral("btn"), 26));
        return true;
    };
    /** A radio run of @a values collapsed onto one button that steps through
     *  them, the convention §9.9's Align run already follows here. */
    const auto cycle = [&](const QStringList &values, int current,
                           const std::function<void(int)> &set) {
        QToolButton *b = asButton();
        if (!b)
            return false;
        // The sentence first and the value it is on after it. This opened
        // with the label, which is the name of the control the pointer is
        // already on (JAN-726).
        b->setToolTip(Hints::tipFor(
                label, {QStringLiteral("currently %1").arg(values.value(qMax(0, current)))}));
        b->setCheckable(false);
        connect(b, &QToolButton::clicked, this, [values, current, set] {
            set((qMax(0, current) + 1) % values.size());
        });
        return true;
    };

    const QStringList ids = objectTargets();
    const PageObject *first = ids.isEmpty() ? nullptr : m_publication->object(ids.value(0));
    const Units::Unit unit = m_publication->unit();

    // --- §9.32, the Hyperlink bar -----------------------------------------
    // The bar is the dialog's four fields on one row. Apply reads the row
    // rather than the dialog, so the two routes to a link are the same
    // operation on the same model and neither is a shortcut to the other.
    if (rowId == QLatin1String("hyperlink")) {
        const auto sibling = [this](const char *label) {
            return m_contextBar ? m_contextBar->findChild<QWidget *>(
                                      QStringLiteral("context:%1").arg(QLatin1String(label)))
                                : nullptr;
        };
        if (label == QLatin1String("Target Kind")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            static const Doc::LinkKind kKinds[] = {
                Doc::LinkKind::Page,  Doc::LinkKind::Anchor, Doc::LinkKind::Internet,
                Doc::LinkKind::Email, Doc::LinkKind::File,   Doc::LinkKind::PdfAction,
            };
            for (Doc::LinkKind one : kKinds)
                c->addItem(Doc::linkKindLabel(one), int(one));
            const Doc::LinkKind current =
                first ? Doc::linkKind(first->link) : Doc::LinkKind::None;
            c->setCurrentIndex(qMax(0, c->findData(int(current == Doc::LinkKind::None
                                                            ? Doc::LinkKind::Page
                                                            : current))));
            // Changing the kind refills Target, which is the one control on
            // the bar whose contents are not fixed.
            connect(c, &QComboBox::currentIndexChanged, this,
                    [this] { refreshHyperlinkBar(); });
            return true;
        }
        if (label == QLatin1String("Target"))
            return asCombo() != nullptr; // filled by refreshHyperlinkBar()
        if (label == QLatin1String("Tooltip")) {
            auto *e = qobject_cast<QLineEdit *>(widget);
            if (!e)
                return false;
            e->setText(first ? first->linkTooltip : QString());
            return true;
        }
        if (label == QLatin1String("Open In")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            c->setEditable(false);
            c->addItem(QStringLiteral("Same Window"), false);
            c->addItem(QStringLiteral("New Window"), true);
            c->setCurrentIndex(first && first->linkNewWindow ? 1 : 0);
            return true;
        }
        if (label == QLatin1String("Apply")) {
            return button([this, sibling] {
                const QStringList targets = objectTargets();
                if (targets.isEmpty()) {
                    showHint(QStringLiteral("Click an object with the Hyperlink tool first."));
                    return;
                }
                auto *kind = qobject_cast<QComboBox *>(sibling("Target Kind"));
                auto *target = qobject_cast<QComboBox *>(sibling("Target"));
                auto *tooltip = qobject_cast<QLineEdit *>(sibling("Tooltip"));
                auto *openIn = qobject_cast<QComboBox *>(sibling("Open In"));
                if (!kind || !target)
                    return;
                const QVariant data = target->currentData();
                const QString value = data.isValid() && !target->isEditable()
                    ? data.toString()
                    : target->currentText();
                const QString link =
                    Doc::makeLink(Doc::LinkKind(kind->currentData().toInt()), value);
                if (link.isEmpty()) {
                    showHint(QStringLiteral("Give the link somewhere to go first."));
                    return;
                }
                m_undo->begin();
                int changed = 0;
                for (const QString &id : targets)
                    if (m_publication->setHyperlink(id, link,
                                                    tooltip ? tooltip->text().trimmed()
                                                            : QString(),
                                                    openIn && openIn->currentData().toBool()))
                        ++changed;
                if (changed == 0) {
                    m_undo->abandon();
                    return;
                }
                m_undo->commit(QStringLiteral("Hyperlink"));
                m_undo->breakMerge();
                showHint(QStringLiteral("Linked to %1.").arg(Doc::linkDescription(link)));
            });
        }
        if (label == QLatin1String("Remove Hyperlink")) {
            return button([this] {
                const QStringList targets = objectTargets();
                m_undo->begin();
                int changed = 0;
                for (const QString &id : targets)
                    if (m_publication->removeHyperlink(id))
                        ++changed;
                if (changed == 0) {
                    m_undo->abandon();
                    showHint(QStringLiteral("Nothing selected has a link."));
                    return;
                }
                m_undo->commit(QStringLiteral("Remove Hyperlink"));
                m_undo->breakMerge();
                refreshContextToolbar();
            });
        }
        if (label == QLatin1String("Hyperlink Manager"))
            return button([this] { openHyperlinkManager(); });
        return false;
    }

    // --- the geometry fields, shared by §9.2, §9.3 and §9.33 --------------
    const auto geometry = [&]() -> int {
        if (!first)
            return -1;
        if (label == QLatin1String("X") || label == QLatin1String("Y")
            || label == QLatin1String("Width") || label == QLatin1String("Height")) {
            QDoubleSpinBox *s = asSpin();
            if (!s)
                return -1;
            const QRectF box = m_publication->boundsOf(ids);
            s->setSuffix(QStringLiteral(" ") + Units::suffix(unit));
            s->setDecimals(Units::decimals(unit));
            const double value = label == QLatin1String("X")
                ? box.left()
                : (label == QLatin1String("Y") ? box.top()
                                               : (label == QLatin1String("Width")
                                                      ? box.width()
                                                      : box.height()));
            s->setValue(Units::fromPoints(value, unit, m_publication->scale()));
            const QString which = label;
            connect(s, &QDoubleSpinBox::editingFinished, this, [this, s, which, ids, unit] {
                const double want = Units::pointsFrom(s->value(), unit, m_publication->scale());
                const QRectF box = m_publication->boundsOf(ids);
                m_undo->begin();
                if (which == QLatin1String("X") || which == QLatin1String("Y")) {
                    const QPointF delta = which == QLatin1String("X")
                        ? QPointF(want - box.left(), 0)
                        : QPointF(0, want - box.top());
                    for (const QString &id : ids) {
                        const PageObject *o = m_publication->object(id);
                        if (!o || o->fixedInPlace())
                            continue;
                        PageObject next = *o;
                        next.box.translate(delta);
                        m_publication->updateObject(next);
                    }
                    m_undo->commit(QStringLiteral("Move Object"));
                } else {
                    const bool horizontal = which == QLatin1String("Width");
                    const double from = horizontal ? box.width() : box.height();
                    if (from <= 0) {
                        m_undo->abandon();
                        return;
                    }
                    const double factor = qMax(0.01, want / from);
                    for (const QString &id : ids) {
                        const PageObject *o = m_publication->object(id);
                        if (!o || o->fixedInPlace())
                            continue;
                        PageObject next = *o;
                        const QRectF b = next.box.normalized();
                        if (horizontal) {
                            next.box = QRectF(box.left() + (b.left() - box.left()) * factor,
                                              b.top(), b.width() * factor, b.height());
                            next.scaleGeometry(factor, 1.0);
                        } else {
                            next.box = QRectF(b.left(),
                                              box.top() + (b.top() - box.top()) * factor,
                                              b.width(), b.height() * factor);
                            next.scaleGeometry(1.0, factor);
                        }
                        m_publication->updateObject(next);
                    }
                    m_undo->commit(QStringLiteral("Resize Object"));
                }
                m_undo->breakMerge();
            });
            return 1;
        }
        if (label == QLatin1String("Lock Aspect")) {
            QToolButton *b = asButton();
            if (!b)
                return -1;
            b->setCheckable(true);
            b->setChecked(true);
            return 1;
        }
        if (label == QLatin1String("Rotation")) {
            QDoubleSpinBox *s = asSpin();
            if (!s)
                return -1;
            s->setRange(-360, 360);
            s->setSuffix(QStringLiteral("°"));
            s->setValue(first->rotation);
            connect(s, &QDoubleSpinBox::editingFinished, this, [this, s, ids] {
                const PageObject *o = m_publication->object(ids.value(0));
                if (!o)
                    return;
                m_undo->begin();
                m_publication->rotateObjects(ids, s->value() - o->rotation);
                m_undo->commit(QStringLiteral("Rotate Object"));
                m_undo->breakMerge();
            });
            return 1;
        }
        return 0;
    };

    // --- §9.2 and §9.3: the object bars ----------------------------------
    if (rowId == QLatin1String("pointer-one-object-selected")
        || rowId == QLatin1String("pointer-several-objects-selected")
        || rowId == QLatin1String("group") || rowId == QLatin1String("picture-grid")) {
        const int handled = geometry();
        if (handled != 0)
            return handled > 0;

        // §9.40's own three: the grid's spacing, and filling its cells.
        const QString gridId = first ? m_publication->outermostGroup(first->id) : QString();
        if (rowId == QLatin1String("picture-grid")
            && (label == QLatin1String("Gap") || label == QLatin1String("Margin"))) {
            QDoubleSpinBox *s = asSpin();
            const Doc::PictureGrid *grid = m_publication->pictureGrid(gridId);
            if (!s || !grid)
                return false;
            const bool isGap = label == QLatin1String("Gap");
            s->setRange(0, Units::fromPoints(500, unit, m_publication->scale()));
            s->setSuffix(QStringLiteral(" ") + Units::suffix(unit));
            s->setDecimals(Units::decimals(unit));
            s->setValue(Units::fromPoints(isGap ? grid->gap : grid->margin, unit,
                                          m_publication->scale()));
            connect(s, &QDoubleSpinBox::editingFinished, this, [this, s, gridId, isGap, unit] {
                const Doc::PictureGrid *now = m_publication->pictureGrid(gridId);
                if (!now)
                    return;
                const double want = Units::pointsFrom(s->value(), unit, m_publication->scale());
                if (qFuzzyCompare(1.0 + want, 1.0 + (isGap ? now->gap : now->margin)))
                    return;
                m_undo->begin();
                m_publication->setPictureGridSpacing(gridId, isGap ? want : now->gap,
                                                     isGap ? now->margin : want);
                m_undo->commit(isGap ? QStringLiteral("Picture Grid Gap")
                                     : QStringLiteral("Picture Grid Margin"));
                m_undo->breakMerge();
            });
            return true;
        }
        if (rowId == QLatin1String("picture-grid") && label == QLatin1String("Fill Cells"))
            return button([this, gridId] { fillPictureGrid(gridId); });

        if (QLabel *l = asLabel()) {
            if (label != QLatin1String("Objects") && label != QLatin1String("Group")
                && label != QLatin1String("Grid"))
                return false;
            if (label == QLatin1String("Grid")) {
                l->setText(QStringLiteral("Picture grid of %1")
                               .arg(m_publication->objectsInGroup(gridId).size()));
            } else if (label == QLatin1String("Group")) {
                const QString group = first ? m_publication->outermostGroup(first->id)
                                            : QString();
                l->setText(QStringLiteral("Group of %1")
                               .arg(m_publication->objectsInGroup(group).size()));
            } else {
                l->setText(QStringLiteral("%1 objects selected").arg(ids.size()));
            }
            return true;
        }
        if (label == QLatin1String("Bring to Front"))
            return fromAction(QStringLiteral("arrange.bring-to-front"));
        if (label == QLatin1String("Send to Back"))
            return fromAction(QStringLiteral("arrange.send-to-back"));
        if (label == QLatin1String("Group"))
            return fromAction(QStringLiteral("arrange.group"));
        if (label == QLatin1String("Ungroup"))
            return fromAction(QStringLiteral("arrange.ungroup"));
        if (label == QLatin1String("Enter Group"))
            return fromAction(QStringLiteral("arrange.enter-group"));
        if (label == QLatin1String("Lock Object"))
            return fromAction(QStringLiteral("arrange.lock-object"));
        if (label == QLatin1String("Combine Curves"))
            return fromAction(QStringLiteral("arrange.combine-curves"));
        if (label == QLatin1String("Crop to Shape"))
            return fromAction(QStringLiteral("arrange.crop-to-shape"));
        if (label == QLatin1String("Join Outlines"))
            return fromAction(QStringLiteral("arrange.join-outlines.add"));
        if (label == QLatin1String("Align and Distribute"))
            return fromAction(QStringLiteral("arrange.align-and-distribute"));
        if (label == QLatin1String("Space Evenly Across"))
            return fromAction(QStringLiteral("arrange.distribute.space-evenly-across"));
        if (label == QLatin1String("Space Evenly Down"))
            return fromAction(QStringLiteral("arrange.distribute.space-evenly-down"));
        // The Align panel is asked for before the claim rather than inside the
        // handler, here and in Relative To below: a claim says the control can
        // act, not that an arm answered (JAN-662).
        for (const AlignRow &row : kAlignRows) {
            if (label != QLatin1String(row.label))
                continue;
            if (!m_alignPanel)
                return false;
            const Publication::AlignEdge edge = row.edge;
            return button([this, edge] { m_alignPanel->alignTo(edge); });
        }
        if (label == QLatin1String("Relative To")) {
            if (!m_alignPanel)
                return false;
            QComboBox *c = asCombo();
            if (!c)
                return false;
            for (const QString &name :
                 {QStringLiteral("Selection"), QStringLiteral("Page"), QStringLiteral("Spread"),
                  QStringLiteral("Margins"), QStringLiteral("First Object"),
                  QStringLiteral("Last Object")})
                c->addItem(name);
            // The Align panel owns this choice; the bar's copy is a second
            // view of it rather than a second setting.
            connect(c, &QComboBox::activated, this, [this](int index) {
                if (auto *panelCombo = m_alignPanel->findChild<QComboBox *>(PanelCensus::name(
                        QStringLiteral("align"), QStringLiteral("Relative To"))))
                    panelCombo->setCurrentIndex(index);
            });
            return true;
        }
        if (label == QLatin1String("Transform")) {
            // The same rule as the align group above, spelled through the
            // panel map rather than a member pointer: the claim is what says
            // there is a panel to show.
            QWidget *panel = m_panels.value(QStringLiteral("transform"));
            if (!panel)
                return false;
            return button([this, panel] { showPanel(panel); });
        }
        if (label == QLatin1String("Text Wrap")) {
            // §14.9's dialog, which §9.12's Text bar already opens. The object
            // that text flows *round* is not itself text, so the generic
            // object run is the row a person reaches it from, and it was the
            // one route into the dialog that had not been connected.
            return button([this] {
                TextDialogs::textWrap(this, m_publication, m_undo, objectTargets());
            });
        }
        if (label == QLatin1String("Object Style")) {
            QListWidget *list = asList();
            if (!list || !first)
                return false;
            // The Styles panel's presets, which is what the specification says
            // this gallery holds — so it lists exactly what §11.3 lists: the
            // publication's own styles, and the shipped ones it has not
            // redefined. Applying is the panel's own operation.
            list->setViewMode(QListView::ListMode);
            list->setFlow(QListView::LeftToRight);
            list->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
            QVector<Doc::ObjectStyle> styles = m_publication->objectStyles();
            for (const Doc::ObjectStyle &preset : Doc::presetObjectStyles()) {
                bool known = false;
                for (const Doc::ObjectStyle &mine : styles)
                    known = known || mine.name == preset.name;
                if (!known)
                    styles.append(preset);
            }
            for (const Doc::ObjectStyle &style : styles) {
                auto *item = new QListWidgetItem(style.name, list);
                item->setToolTip(QStringLiteral("%1 — %2").arg(style.category, style.name));
                item->setData(Qt::UserRole, style.name);
            }
            // The style the selection already carries, so the gallery shows
            // what the object is rather than nothing.
            for (int i = 0; i < list->count(); ++i) {
                if (list->item(i)->data(Qt::UserRole).toString() == first->objectStyle) {
                    list->setCurrentRow(i);
                    break;
                }
            }
            // One click applies, which is the Styles panel's own rule (`X5`
            // p. 215) and the reason this is a gallery rather than a button.
            const auto apply = [this](QListWidgetItem *item) {
                if (!item)
                    return;
                const QString name = item->data(Qt::UserRole).toString();
                const QStringList targets = objectTargets();
                if (name.isEmpty() || targets.isEmpty())
                    return;
                m_undo->begin();
                // A preset is adopted into the publication the first time it
                // is used, so that it survives a save — the same step §11.3's
                // panel takes, because applyObjectStyle() only knows the
                // publication's own styles.
                if (!m_publication->objectStyle(name)) {
                    for (const Doc::ObjectStyle &style : Doc::presetObjectStyles()) {
                        if (style.name == name)
                            m_publication->setObjectStyle(style);
                    }
                }
                if (m_publication->applyObjectStyle(targets, name) > 0) {
                    m_undo->commit(QStringLiteral("Apply Object Style"));
                    m_undo->breakMerge();
                } else {
                    m_undo->abandon();
                }
            };
            connect(list, &QListWidget::itemClicked, this, apply);
            connect(list, &QListWidget::itemActivated, this, apply);
            return true;
        }
        if (label == QLatin1String("Convert To")) {
            // The split drops down Tools ▸ Convert to itself, so the bar and
            // the menu are one set of conversions — Curves, Picture, Table,
            // Text Frame and Artistic Text — and not two that could drift.
            QToolButton *b = asButton();
            QAction *submenu = m_actions.value(QStringLiteral("tools.convert-to"));
            if (!b || !submenu || !submenu->menu())
                return false;
            b->setMenu(submenu->menu());
            b->setPopupMode(QToolButton::InstantPopup);
            return true;
        }
        if (label == QLatin1String("Scale Line Widths") || label == QLatin1String("Scale Text")) {
            QToolButton *b = asButton();
            const QString group = first ? m_publication->outermostGroup(first->id) : QString();
            const Doc::Group *g = m_publication->group(group);
            if (!b || !g)
                return false;
            const bool widths = label == QLatin1String("Scale Line Widths");
            b->setCheckable(true);
            b->setChecked(widths ? g->scaleLineWidths : g->scaleText);
            connect(b, &QToolButton::toggled, this, [this, group, widths](bool on) {
                const Doc::Group *current = m_publication->group(group);
                if (!current)
                    return;
                m_undo->begin();
                m_publication->setGroupProperties(group, widths ? on : current->scaleLineWidths,
                                                  widths ? current->scaleText : on);
                m_undo->commit(QStringLiteral("Group Properties"));
                m_undo->breakMerge();
            });
            return true;
        }
        return false;
    }

    // --- §9.5: the Rotate tool -------------------------------------------
    if (rowId == QLatin1String("rotate")) {
        if (label == QLatin1String("Angle")) {
            QDoubleSpinBox *s = asSpin();
            if (!s || !first)
                return false;
            s->setRange(-360, 360);
            s->setSuffix(QStringLiteral("°"));
            s->setValue(first->rotation);
            connect(s, &QDoubleSpinBox::editingFinished, this, [this, s, ids] {
                const PageObject *o = m_publication->object(ids.value(0));
                if (!o)
                    return;
                m_undo->begin();
                m_publication->rotateObjects(ids, s->value() - o->rotation);
                m_undo->commit(QStringLiteral("Rotate Object"));
                m_undo->breakMerge();
            });
            return true;
        }
        if (label == QLatin1String("Constrain")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            c->addItem(QStringLiteral("Free"), 0.0);
            c->addItem(QStringLiteral("15°"), 15.0);
            c->addItem(QStringLiteral("45°"), 45.0);
            c->addItem(QStringLiteral("90°"), 90.0);
            c->setCurrentIndex(c->findData(m_canvas->constrainAngle()));
            connect(c, &QComboBox::activated, this, [this, c](int index) {
                m_canvas->setConstrainAngle(c->itemData(index).toDouble());
            });
            return true;
        }
        // §9.5's pivot. The drag on the page was already built — §13.4's
        // crosshair, `Drag::Pivot` — and these three are the same centre set
        // by typing. One pivot, two ways in: `CanvasView::rotationCentre()`
        // is what both the drag and the bar read and write, so a centre put
        // here is the centre the next drag turns about.
        if (label == QLatin1String("Centre")) {
            QComboBox *c = asCombo();
            const QRectF bounds = m_canvas->selectionBounds();
            if (!c || !first || bounds.isNull())
                return false;
            // The nine places on the selection's bounding box, as fractions of
            // it, and Custom for a centre that is on none of them.
            static const struct {
                const char *name;
                double x;
                double y;
            } kPlaces[] = {
                {"Centre", 0.5, 0.5},      {"Top Left", 0.0, 0.0},
                {"Top", 0.5, 0.0},         {"Top Right", 1.0, 0.0},
                {"Left", 0.0, 0.5},        {"Right", 1.0, 0.5},
                {"Bottom Left", 0.0, 1.0}, {"Bottom", 0.5, 1.0},
                {"Bottom Right", 1.0, 1.0},
            };
            const auto placeAt = [bounds](double x, double y) {
                return QPointF(bounds.left() + x * bounds.width(),
                               bounds.top() + y * bounds.height());
            };
            for (const auto &place : kPlaces) {
                c->addItem(QLatin1String(place.name),
                           QPointF(place.x, place.y));
            }
            c->addItem(QStringLiteral("Custom"), QVariant());
            // Which one it is on now. A dragged pivot is Custom unless the
            // drag happened to land on one of the nine.
            const QPointF at = m_canvas->rotationCentre();
            int current = c->count() - 1;
            for (int i = 0; i < c->count() - 1; ++i) {
                const QPointF place = c->itemData(i).toPointF();
                const QPointF named = placeAt(place.x(), place.y());
                if (QLineF(named, at).length() < 0.01) {
                    current = i;
                    break;
                }
            }
            c->setCurrentIndex(current);
            connect(c, &QComboBox::activated, this, [this, c, unit](int index) {
                const QVariant data = c->itemData(index);
                if (!data.isValid())
                    return; // Custom: whatever the drag left, left alone
                const QRectF now = m_canvas->selectionBounds();
                if (now.isNull())
                    return;
                const QPointF place = data.toPointF();
                const QPointF at(now.left() + place.x() * now.width(),
                                 now.top() + place.y() * now.height());
                // Choosing Centre puts the pivot back to *following* the
                // selection rather than pinning it where the centre is today.
                m_canvas->setRotationCentre(at, index != 0);
                // Centre X and Centre Y are the same pivot, so they are put in
                // step here. Not by rebuilding the bar: that would delete this
                // combo while it is still inside its own `activated`.
                const auto show = [this, unit](const char *name, double points) {
                    auto *spin = m_contextBar
                        ? m_contextBar->findChild<QDoubleSpinBox *>(
                              QStringLiteral("context:%1").arg(QLatin1String(name)))
                        : nullptr;
                    if (spin)
                        spin->setValue(
                            Units::fromPoints(points, unit, m_publication->scale()));
                };
                show("Centre X", at.x());
                show("Centre Y", at.y());
            });
            return true;
        }
        if (label == QLatin1String("Centre X") || label == QLatin1String("Centre Y")) {
            QDoubleSpinBox *s = asSpin();
            if (!s || !first)
                return false;
            const bool horizontal = label == QLatin1String("Centre X");
            const QPointF at = m_canvas->rotationCentre();
            s->setSuffix(QStringLiteral(" ") + Units::suffix(unit));
            s->setDecimals(Units::decimals(unit));
            s->setValue(
                Units::fromPoints(horizontal ? at.x() : at.y(), unit, m_publication->scale()));
            connect(s, &QDoubleSpinBox::editingFinished, this, [this, s, horizontal, unit] {
                const QPointF was = m_canvas->rotationCentre();
                const double want = Units::pointsFrom(s->value(), unit, m_publication->scale());
                m_canvas->setRotationCentre(horizontal ? QPointF(want, was.y())
                                                       : QPointF(was.x(), want));
            });
            return true;
        }
        if (label == QLatin1String("Shear X") || label == QLatin1String("Shear Y")) {
            QDoubleSpinBox *s = asSpin();
            if (!s || !first)
                return false;
            const bool horizontal = label == QLatin1String("Shear X");
            s->setRange(-89, 89);
            s->setSuffix(QStringLiteral("°"));
            s->setValue(horizontal ? first->shearX : first->shearY);
            connect(s, &QDoubleSpinBox::editingFinished, this,
                    [this, s, ids, horizontal] {
                        const PageObject *o = m_publication->object(ids.value(0));
                        if (!o)
                            return;
                        m_undo->begin();
                        m_publication->shearObjects(ids, horizontal ? s->value() : o->shearX,
                                                    horizontal ? o->shearY : s->value());
                        m_undo->commit(QStringLiteral("Shear Object"));
                        m_undo->breakMerge();
                    });
            return true;
        }
        if (label == QLatin1String("Rotate Left"))
            return fromAction(QStringLiteral("arrange.rotate-left"));
        if (label == QLatin1String("Rotate Right"))
            return fromAction(QStringLiteral("arrange.rotate-right"));
        if (label == QLatin1String("Reset Rotation")) {
            return button([this] {
                const QStringList targets = objectTargets();
                const PageObject *o = m_publication->object(targets.value(0));
                if (!o)
                    return;
                m_undo->begin();
                m_publication->rotateObjects(targets, -o->rotation);
                m_publication->shearObjects(targets, 0, 0);
                m_undo->commit(QStringLiteral("Reset Rotation"));
                m_undo->breakMerge();
            });
        }
        return false;
    }

    // --- §9.21–§9.23: the three drawing tools ----------------------------
    if (rowId == QLatin1String("pencil") || rowId == QLatin1String("pen")
        || rowId == QLatin1String("straight-line")) {
        // The stroke and fill group first: it is the same five controls here,
        // on §9.24 and on §9.30, and it answers for none of this row's own.
        if (wireStrokeAndFillControl(rowId, label, widget))
            return true;
        if (label == QLatin1String("Smoothness")) {
            QDoubleSpinBox *s = asSpin();
            if (!s)
                return false;
            s->setRange(0, 100);
            s->setDecimals(0);
            s->setSuffix(QStringLiteral("%"));
            s->setValue(m_canvas->pencilSmoothness() * 100.0);
            connect(s, &QDoubleSpinBox::valueChanged, this,
                    [this](double value) { m_canvas->setPencilSmoothness(value / 100.0); });
            return true;
        }
        if (label == QLatin1String("Segment Type")) {
            static const QStringList modes = {QStringLiteral("straight"),
                                              QStringLiteral("bezier"),
                                              QStringLiteral("smooth")};
            const QStringList names = {QStringLiteral("Straight"), QStringLiteral("Bézier"),
                                       QStringLiteral("Smooth")};
            return cycle(names, modes.indexOf(m_canvas->penSegment()),
                         [this](int index) {
                             m_canvas->setPenSegment(modes.at(index));
                             refreshContextToolbar();
                         });
        }
        if (label == QLatin1String("Constrain")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            c->addItem(QStringLiteral("Free"), 0.0);
            c->addItem(QStringLiteral("15°"), 15.0);
            c->addItem(QStringLiteral("45°"), 45.0);
            c->addItem(QStringLiteral("90°"), 90.0);
            c->setCurrentIndex(c->findData(m_canvas->constrainAngle()));
            connect(c, &QComboBox::activated, this, [this, c](int index) {
                m_canvas->setConstrainAngle(c->itemData(index).toDouble());
            });
            return true;
        }
        if (label == QLatin1String("Close Curve"))
            return button([this] { m_canvas->closeSelectedCurve(); });
        if (label == QLatin1String("Smooth"))
            return button([this] { m_canvas->smoothSelectedNodes(); });
        if (label == QLatin1String("Break Curve"))
            return button([this] { m_canvas->breakSelectedCurve(); });
        return false;
    }

    // --- §9.24: the Smart Shapes bar -------------------------------------
    if (rowId == QLatin1String("smart-shapes")) {
        if (wireStrokeAndFillControl(rowId, label, widget))
            return true;
        if (label == QLatin1String("Shape")) {
            QListWidget *list = asList();
            if (!list)
                return false;
            list->setViewMode(QListView::ListMode);
            list->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
            list->setFlow(QListView::LeftToRight);
            for (const Doc::Shapes::Definition &d : Doc::Shapes::all()) {
                auto *item = new QListWidgetItem(d.name, list);
                item->setData(Qt::UserRole, d.id);
                const QIcon icon = Icons::icon(QStringLiteral("shape-") + d.id);
                if (!icon.isNull())
                    item->setIcon(icon);
            }
            const QString current = first && first->type == Doc::ObjectType::SmartShape
                ? first->shapeId
                : m_canvas->shapeId();
            for (int i = 0; i < list->count(); ++i) {
                if (list->item(i)->data(Qt::UserRole).toString() == current)
                    list->setCurrentRow(i);
            }
            // Choosing a shape with something selected swaps it in place,
            // which is §9.24's own note and the reason the gallery is here
            // rather than only on the rail.
            connect(list, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
                const QString id = item->data(Qt::UserRole).toString();
                m_canvas->setShapeId(id);
                m_canvas->swapShape(id);
            });
            connect(list, &QListWidget::currentItemChanged, this,
                    [this](QListWidgetItem *item) {
                        if (!item)
                            return;
                        const QString id = item->data(Qt::UserRole).toString();
                        m_canvas->setShapeId(id);
                        m_canvas->swapShape(id);
                    });
            return true;
        }
        if (label.startsWith(QLatin1String("Shape Parameter"))) {
            QDoubleSpinBox *s = asSpin();
            if (!s)
                return false;
            const int which = label.endsWith(QLatin1Char('2')) ? 1 : 0;
            const QString shape = first && first->type == Doc::ObjectType::SmartShape
                ? first->shapeId
                : m_canvas->shapeId();
            const Doc::Shapes::Definition *definition = Doc::Shapes::find(shape);
            if (!definition || which >= definition->parameters.size())
                return false;
            s->setRange(0, 100);
            s->setDecimals(0);
            s->setSuffix(QStringLiteral("%"));
            // The control's sentence, then which of the shape's figures this
            // one is — the parameter's name on its own replaced the hint
            // rather than adding to it (JAN-726).
            s->setToolTip(Hints::tipFor(label, {definition->parameters.at(which).label}));
            const double value = first && which < first->shapeParameters.size()
                ? first->shapeParameters.at(which)
                : definition->parameters.at(which).value;
            s->setValue(value * 100.0);
            connect(s, &QDoubleSpinBox::valueChanged, this, [this, which](double v) {
                m_canvas->setShapeParameter(which, v / 100.0);
            });
            return true;
        }
        if (label == QLatin1String("Convert to Curves"))
            return fromAction(QStringLiteral("arrange.convert-to-curves"));
        return false;
    }

    // --- §9.25: the Curve bar --------------------------------------------
    if (rowId == QLatin1String("curve-a-node-or-segment-selected")) {
        const QString target = m_canvas->nodeEditTarget();
        const PageObject *curve = target.isEmpty() ? nullptr : m_publication->object(target);
        const QVector<int> nodes = m_canvas->nodeSelection();
        if (!curve)
            return false;

        if (label == QLatin1String("Nodes")) {
            QLabel *l = asLabel();
            if (!l)
                return false;
            l->setText(QStringLiteral("%1 of %2 nodes")
                           .arg(nodes.size())
                           .arg(curve->curve.nodeCount()));
            return true;
        }
        if (label == QLatin1String("Node Type")) {
            const QStringList names = {QStringLiteral("Sharp"), QStringLiteral("Smooth"),
                                       QStringLiteral("Symmetric")};
            const Doc::CurveNode *node = nodes.isEmpty() ? nullptr
                                                         : curve->curve.node(nodes.first());
            return cycle(names, node ? int(node->type) : 0, [this](int index) {
                m_canvas->setSelectedNodeType(Doc::NodeType(index));
                refreshContextToolbar();
            });
        }
        if (label == QLatin1String("Segment Type")) {
            const QStringList names = {QStringLiteral("Straight"), QStringLiteral("Curved")};
            return cycle(names, 0, [this](int index) {
                m_canvas->setSelectedSegmentStraight(index == 0);
                refreshContextToolbar();
            });
        }
        if (label == QLatin1String("Node X") || label == QLatin1String("Node Y")) {
            QDoubleSpinBox *s = asSpin();
            if (!s || nodes.isEmpty())
                return false;
            const bool horizontal = label == QLatin1String("Node X");
            const QPointF at = m_canvas->selectedNodePosition();
            s->setSuffix(QStringLiteral(" ") + Units::suffix(unit));
            s->setDecimals(Units::decimals(unit));
            s->setValue(
                Units::fromPoints(horizontal ? at.x() : at.y(), unit, m_publication->scale()));
            connect(s, &QDoubleSpinBox::editingFinished, this,
                    [this, s, horizontal, unit] {
                        const QPointF was = m_canvas->selectedNodePosition();
                        const double want =
                            Units::pointsFrom(s->value(), unit, m_publication->scale());
                        m_canvas->moveSelectedNode(horizontal ? QPointF(want, was.y())
                                                              : QPointF(was.x(), want));
                    });
            return true;
        }
        if (label == QLatin1String("Add Node"))
            return button([this] { m_canvas->addNodeToSelectedSegment(); });
        if (label == QLatin1String("Delete Node"))
            return button([this] { m_canvas->deleteSelectedNodes(); });
        if (label == QLatin1String("Join Nodes"))
            return button([this] { m_canvas->joinSelectedNodes(); });
        if (label == QLatin1String("Break Curve"))
            return button([this] { m_canvas->breakSelectedCurve(); });
        if (label == QLatin1String("Close Curve"))
            return button([this] { m_canvas->closeSelectedCurve(); });
        if (label == QLatin1String("Reverse Curve"))
            return button([this] { m_canvas->reverseSelectedCurve(); });
        if (label == QLatin1String("Smooth Selection"))
            return button([this] { m_canvas->smoothSelectedNodes(); });
        if (label == QLatin1String("Select All Nodes"))
            return button([this] { m_canvas->selectAllNodes(); });
        return false;
    }

    // --- §9.29: the Mesh Warp bar ----------------------------------------
    if (rowId == QLatin1String("mesh-warp")) {
        const QString target = m_canvas->warpTarget();
        const PageObject *warped = target.isEmpty() ? nullptr : m_publication->object(target);

        if (label == QLatin1String("Preset Warp")) {
            QListWidget *list = asList();
            if (!list)
                return false;
            list->setViewMode(QListView::ListMode);
            list->setFlow(QListView::LeftToRight);
            list->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
            for (const QString &preset : Doc::Mesh::presets()) {
                auto *item = new QListWidgetItem(Doc::Mesh::presetName(preset), list);
                item->setData(Qt::UserRole, preset);
            }
            if (warped && warped->mesh.isSet()) {
                const int at = Doc::Mesh::presets().indexOf(warped->mesh.preset);
                if (at >= 0)
                    list->setCurrentRow(at);
            }
            connect(list, &QListWidget::currentItemChanged, this,
                    [this](QListWidgetItem *item) {
                        if (item)
                            m_canvas->applyWarpPreset(item->data(Qt::UserRole).toString());
                    });
            return true;
        }
        if (label == QLatin1String("Mesh")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            for (int cells : {2, 3, 4})
                c->addItem(QStringLiteral("%1 × %1").arg(cells), cells);
            c->setCurrentIndex(warped && warped->mesh.isSet()
                                   ? qMax(0, c->findData(warped->mesh.columns))
                                   : 0);
            connect(c, &QComboBox::activated, this, [this, c](int index) {
                const int cells = c->itemData(index).toInt();
                m_canvas->applyWarpPreset(QString(), cells, cells);
            });
            return true;
        }
        if (label == QLatin1String("Enable Warp")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(!warped || !warped->mesh.isSet() || warped->mesh.enabled);
            connect(b, &QToolButton::toggled, this,
                    [this](bool on) { m_canvas->setWarpEnabled(on); });
            return true;
        }
        if (label == QLatin1String("Warp Fills")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(!warped || !warped->mesh.isSet() || warped->mesh.warpFills);
            connect(b, &QToolButton::toggled, this,
                    [this](bool on) { m_canvas->setWarpFills(on); });
            return true;
        }
        if (label == QLatin1String("Node Type")) {
            const QStringList names = {QStringLiteral("Sharp"), QStringLiteral("Smooth")};
            const bool smooth = !warped || !warped->mesh.isSet() || warped->mesh.smooth;
            return cycle(names, smooth ? 1 : 0, [this](int index) {
                m_canvas->setWarpNodesSmooth(index == 1);
                refreshContextToolbar();
            });
        }
        // The same gap as §9.5's pivot, the other way round: dragging a mesh
        // node works and the readout beside it never wrote back. Both halves
        // go through CanvasView::warpNodePosition() / moveWarpNode(), which is
        // the drag's own operation — so typing 120 moves the node the hand
        // last touched to exactly where dragging it there would have put it.
        if (label == QLatin1String("Node X") || label == QLatin1String("Node Y")) {
            QDoubleSpinBox *s = asSpin();
            if (!s || target.isEmpty())
                return false;
            const bool horizontal = label == QLatin1String("Node X");
            const QPointF at = m_canvas->warpNodePosition();
            s->setSuffix(QStringLiteral(" ") + Units::suffix(unit));
            s->setDecimals(Units::decimals(unit));
            s->setValue(
                Units::fromPoints(horizontal ? at.x() : at.y(), unit, m_publication->scale()));
            connect(s, &QDoubleSpinBox::editingFinished, this, [this, s, horizontal, unit] {
                const QPointF was = m_canvas->warpNodePosition();
                const double want = Units::pointsFrom(s->value(), unit, m_publication->scale());
                m_canvas->moveWarpNode(horizontal ? QPointF(want, was.y())
                                                  : QPointF(was.x(), want));
            });
            return true;
        }
        if (label == QLatin1String("Reset Mesh"))
            return button([this] { m_canvas->resetWarpMesh(); });
        if (label == QLatin1String("Reattach Warp"))
            return button([this] { m_canvas->applyWarpPreset(QString()); });
        if (label == QLatin1String("Remove Warp"))
            return button([this] { m_canvas->removeWarp(); });
        return false;
    }

    // PhotoCraft's `SAMPLE_SIZES` (engine-core `sample_cmds.rs`), for the
    // Magic Wand's and the Eyedropper's Sample Size.
    const auto sampleSize = [&](int current, void (CanvasView::*set)(int)) {
        QComboBox *c = asCombo();
        if (!c)
            return false;
        for (const int side : Pic::kSampleSizes)
            c->addItem(side == 1 ? QStringLiteral("Point Sample")
                                 : QStringLiteral("%1 by %1 Average").arg(side),
                       side);
        c->setCurrentIndex(qMax(0, c->findData(current)));
        connect(c, &QComboBox::currentIndexChanged, this,
                [this, c, set] { (m_canvas->*set)(c->currentData().toInt()); });
        return true;
    };

    // --- §9.39: the Eyedropper (JAN-1067) ---------------------------------
    // Its own Sample Size; its two colours are the Fill tool's, wired with
    // them (MainWindowColour.cpp).
    if (rowId == QLatin1String("eyedropper") && label == QLatin1String("Sample Size"))
        return sampleSize(m_canvas->eyedropperSampleSize(), &CanvasView::setEyedropperSampleSize);

    // --- §9.36: the Magic Wand (JAN-1061) --------------------------------
    // The tool's own settings, like the Fill tool's: no selection needed and
    // no undo entry.
    if (rowId == QLatin1String("magic-wand")) {
        const auto toggle = [&](bool on, void (CanvasView::*set)(bool)) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(on);
            connect(b, &QToolButton::toggled, m_canvas, set);
            return true;
        };
        if (label == QLatin1String("Tolerance")) {
            QDoubleSpinBox *s = asSpin();
            if (!s)
                return false;
            s->setRange(0, 255);
            s->setDecimals(0);
            s->setValue(m_canvas->wandTolerance());
            connect(s, &QDoubleSpinBox::valueChanged, this,
                    [this](double v) { m_canvas->setWandTolerance(qRound(v)); });
            return true;
        }
        if (label == QLatin1String("Contiguous"))
            return toggle(m_canvas->wandContiguous(), &CanvasView::setWandContiguous);
        if (label == QLatin1String("Anti-alias"))
            return toggle(m_canvas->wandAntiAlias(), &CanvasView::setWandAntiAlias);
        if (label == QLatin1String("Sample Size"))
            return sampleSize(m_canvas->wandSampleSize(), &CanvasView::setWandSampleSize);
        // Selection Mode is the Lasso's own, and falls through to it.
    }

    // --- §9.37: the Brush (JAN-1064) -------------------------------------
    // The tool's own tip, like the Magic Wand's settings: no selection needed
    // and no undo entry. The Foreground Colour is the Fill tool's, wired with
    // it (MainWindowColour.cpp). [ and ] change the size and the hardness on
    // the canvas, and the bar is rebuilt to show them (brushTipChanged).
    // §9.38, the Eraser (JAN-1065), has the same tip controls and they set
    // its own tip (CanvasView::activeTip()), with its Mode in place of the
    // colour and of Pixel. In Block mode the square is 16 screen pixels and
    // the tip's controls do not apply, so they are shown greyed.
    const bool eraserRow = rowId == QLatin1String("eraser");
    if (eraserRow && label == QLatin1String("Eraser Mode")) {
        QComboBox *c = asCombo();
        if (!c)
            return false;
        c->addItem(QStringLiteral("Brush"), QStringLiteral("brush"));
        c->addItem(QStringLiteral("Pencil"), QStringLiteral("pencil"));
        c->addItem(QStringLiteral("Block"), QStringLiteral("block"));
        c->setCurrentIndex(qMax(0, c->findData(m_canvas->eraserMode())));
        connect(c, &QComboBox::currentIndexChanged, this, [this, c] {
            m_canvas->setEraserMode(c->currentData().toString());
            // The bar is rebuilt to grey the tip's controls in Block mode.
            Q_EMIT m_canvas->brushTipChanged();
        });
        return true;
    }
    if (rowId == QLatin1String("brush") || eraserRow) {
        const bool block = eraserRow && m_canvas->eraserMode() == QLatin1String("block");
        const auto percent = [&](double value, void (CanvasView::*set)(double)) {
            QDoubleSpinBox *s = asSpin();
            if (!s)
                return false;
            s->setEnabled(!block);
            s->setRange(0, 100);
            s->setDecimals(0);
            s->setSuffix(QStringLiteral("%"));
            s->setValue(value * 100.0);
            connect(s, &QDoubleSpinBox::valueChanged, this,
                    [this, set](double v) { (m_canvas->*set)(v / 100.0); });
            return true;
        };
        if (label == QLatin1String("Brush Size")) {
            QDoubleSpinBox *s = asSpin();
            if (!s)
                return false;
            s->setRange(1, 5000);
            s->setDecimals(0);
            s->setSuffix(QStringLiteral(" px"));
            s->setValue(m_canvas->brushSize());
            s->setEnabled(!block);
            connect(s, &QDoubleSpinBox::valueChanged, m_canvas, &CanvasView::setBrushSize);
            return true;
        }
        if (label == QLatin1String("Hardness"))
            return percent(m_canvas->brushHardness(), &CanvasView::setBrushHardness);
        if (label == QLatin1String("Brush Opacity"))
            return percent(m_canvas->brushOpacity(), &CanvasView::setBrushOpacity);
        if (label == QLatin1String("Pixel")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(m_canvas->brushPixel());
            connect(b, &QToolButton::toggled, m_canvas, &CanvasView::setBrushPixel);
            return true;
        }
        // The Foreground Colour falls through, to the Fill tool's swatch.
    }

    // --- §9.4: the Lasso -------------------------------------------------
    if (rowId == QLatin1String("lasso") || rowId == QLatin1String("magic-wand")) {
        if (label == QLatin1String("Selection Mode")) {
            const QStringList names = {QStringLiteral("Replace"), QStringLiteral("Add"),
                                       QStringLiteral("Subtract"), QStringLiteral("Intersect")};
            return cycle(names, int(m_canvas->selectionMode()), [this](int index) {
                m_canvas->setSelectionMode(CanvasView::SelectionMode(index));
                refreshContextToolbar();
            });
        }
        if (label == QLatin1String("Enclose Entirely")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(m_canvas->enclosesEntirely());
            connect(b, &QToolButton::toggled, this,
                    [this](bool on) { m_canvas->setEnclosesEntirely(on); });
            return true;
        }
        // JAN-1063: the selection tools' edge, PhotoCraft's options bar
        // (`select.rect`'s `antiAlias` and `feather`).
        if (label == QLatin1String("Anti-alias")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(m_canvas->selectAntiAlias());
            connect(b, &QToolButton::toggled, m_canvas, &CanvasView::setSelectAntiAlias);
            return true;
        }
        if (label == QLatin1String("Feather")) {
            QDoubleSpinBox *s = asSpin();
            if (!s)
                return false;
            s->setRange(0, 250);
            s->setDecimals(1);
            s->setSuffix(QStringLiteral(" px"));
            s->setValue(m_canvas->selectFeather());
            connect(s, &QDoubleSpinBox::valueChanged, m_canvas, &CanvasView::setSelectFeather);
            return true;
        }
        if (label == QLatin1String("Include Locked")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(m_canvas->includesLocked());
            connect(b, &QToolButton::toggled, this,
                    [this](bool on) { m_canvas->setIncludesLocked(on); });
            return true;
        }
        if (label == QLatin1String("Cross Layers")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(m_publication->editAllLayers());
            connect(b, &QToolButton::toggled, this,
                    [this](bool on) { m_publication->setEditAllLayers(on); });
            return true;
        }
        return false;
    }

    // §9.16–§9.20: the picture, crop and QR-code bars (MainWindowPictures.cpp).
    const bool wired = wirePictureControl(rowId, label, widget);
    // JAN-1076: a crop tool can be chosen with nothing selected, and then its
    // bar's numbers and outline gallery have no picture to change. They are
    // disabled rather than left to swallow the edit; the buttons say why when
    // pressed, and the bar is built again when a picture is selected.
    if (wired && (rowId == QLatin1String("square-crop") || rowId == QLatin1String("irregular-crop"))
        && (qobject_cast<QDoubleSpinBox *>(widget) || qobject_cast<QListWidget *>(widget))
        && pictureTarget().isEmpty())
        widget->setEnabled(false);
    return wired;
}
