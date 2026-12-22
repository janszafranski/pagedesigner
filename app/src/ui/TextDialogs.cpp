#include "TextDialogs.h"

#include "../doc/Publication.h"
#include "../doc/UndoStack.h"
#include "../out/Zip.h"
#include "../text/FindReplace.h"
#include "../text/Hyphenator.h"
#include "../text/SpellChecker.h"
#include "../text/Notes.h"
#include "../text/TextLayout.h"
#include "../text/TextStyles.h"
#include "CanvasView.h"
#include "TextEditor.h"
#include "TextPanels.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QSet>
#include <QXmlStreamReader>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStringDecoder>
#include <QTableWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

using Doc::PageObject;

namespace TextDialogs {

namespace {

QDialog *makeDialog(QWidget *parent, const QString &title, const QString &objectName)
{
    auto *dialog = new QDialog(parent);
    dialog->setWindowTitle(title);
    dialog->setObjectName(objectName);
    dialog->setModal(true);
    return dialog;
}

QDialogButtonBox *buttons(QDialog *dialog, QDialogButtonBox::StandardButtons which =
                                               QDialogButtonBox::Ok | QDialogButtonBox::Cancel)
{
    auto *box = new QDialogButtonBox(which, dialog);
    QObject::connect(box, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(box, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return box;
}

/** Every text frame named in @a ids that is on the current page or master. */
QVector<PageObject> framesOf(Doc::Publication *publication, const QStringList &ids)
{
    QVector<PageObject> out;
    if (!publication)
        return out;
    for (const QString &id : ids) {
        const PageObject *object = publication->object(id);
        if (object && Doc::isTextual(object->type))
            out.append(*object);
    }
    return out;
}

QDoubleSpinBox *points(QWidget *parent, double from, double to, double value)
{
    auto *box = new QDoubleSpinBox(parent);
    box->setRange(from, to);
    box->setDecimals(2);
    box->setSuffix(QStringLiteral(" pt"));
    box->setValue(value);
    return box;
}

/** A panel in a window, with Close. The Character and Paragraph dialogs are
 *  the panels: the specification lists the same controls for both, because
 *  they are the same operations reached two ways. */
bool panelDialog(QWidget *parent, CanvasView *canvas, TextPanel *panel, const QString &title,
                 const QString &objectName)
{
    QDialog *dialog = makeDialog(parent, title, objectName);
    auto *layout = new QVBoxLayout(dialog);
    panel->setParent(dialog);
    panel->setCanvas(canvas);
    auto *scroll = new QScrollArea(dialog);
    scroll->setWidget(panel);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    layout->addWidget(scroll, 1);
    layout->addWidget(buttons(dialog, QDialogButtonBox::Close));
    dialog->resize(360, 560);
    // The panel writes through as it is used, so there is nothing to apply on
    // close and nothing to lose on cancel — which is why the only button is
    // Close.
    dialog->exec();
    dialog->deleteLater();
    return true;
}

} // namespace

bool character(QWidget *parent, CanvasView *canvas)
{
    return panelDialog(parent, canvas, new CharacterPanel, QStringLiteral("Character"),
                       QStringLiteral("dialog:character"));
}

bool paragraph(QWidget *parent, CanvasView *canvas)
{
    return panelDialog(parent, canvas, new ParagraphPanel, QStringLiteral("Paragraph"),
                       QStringLiteral("dialog:paragraph"));
}

// ------------------------------------------------ the named styles themselves ---

namespace {

/** The four values the list drop offers. Unset is inherit, a set-but-empty
 *  `ListFormat` is "no list", and the two schemes are the ones the Bulleted
 *  and Numbered toggles apply. */
const QLatin1String kListInherit("inherit");
const QLatin1String kListNone("none");
const QLatin1String kListBullets("bullets");
const QLatin1String kListNumbers("numbers");

QString listTokenOf(const Text::ParaFormat &format)
{
    if (!format.list)
        return kListInherit;
    if (format.list->isEmpty())
        return kListNone;
    return format.list->levels.first().kind == Text::ListKind::Number ? kListNumbers
                                                                      : kListBullets;
}

/** Rename @a from to @a to everywhere the *text* names it, which
 *  `StyleSheet::rename()` cannot reach: that follows the based-on and
 *  next-style references inside the sheet, and a paragraph's `style` and a
 *  run's `charStyle` live in the stories. Without this half, renaming a style
 *  detaches every paragraph using it and the text falls back to the defaults —
 *  which on the page is indistinguishable from the style having been deleted. */
void renameInStories(Doc::Publication *publication, const QString &from, const QString &to)
{
    for (const QString &id : publication->storyIds()) {
        const Text::Story *current = publication->story(id);
        if (!current)
            continue;
        Text::Story story = *current;
        bool touched = false;
        if (story.baseStyle == from) {
            story.baseStyle = to;
            touched = true;
        }
        for (Text::Paragraph &paragraph : story.paragraphs) {
            if (paragraph.style == from) {
                paragraph.style = to;
                touched = true;
            }
            for (Text::Run &run : paragraph.runs) {
                if (run.format.charStyle && *run.format.charStyle == from) {
                    run.format.charStyle = to;
                    touched = true;
                }
            }
        }
        if (touched)
            publication->setStory(story);
    }
}

/** The styles @a style may be based on: the same kind, never itself, and never
 *  one that already inherits from it — `setStyle()` refuses a cycle, and a
 *  drop-down offering a value the model will reject is a worse answer than one
 *  that does not list it. */
QStringList basesFor(const Text::StyleSheet &sheet, const Text::Style &style)
{
    const QStringList descendants = sheet.descendants(style.name);
    QStringList out;
    for (const Text::Style &other : sheet.styles()) {
        if (other.kind != style.kind || other.name == style.name
            || descendants.contains(other.name))
            continue;
        out << other.name;
    }
    return out;
}

} // namespace

bool modifyTextStyle(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                     const QString &name)
{
    const Text::Style *existing = publication ? publication->textStyles().style(name) : nullptr;
    if (!existing) {
        QMessageBox::information(parent, QStringLiteral("Modify Text Style"),
                                 QStringLiteral("Choose a style to modify first."));
        return false;
    }
    const Text::Style was = *existing;
    const bool isParagraph = was.kind == Text::StyleKind::Paragraph;

    QDialog *dialog = makeDialog(parent, QStringLiteral("Modify Text Style"),
                                 QStringLiteral("dialog:modify-text-style"));
    auto *layout = new QVBoxLayout(dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *field = new QLineEdit(was.name, dialog);
    field->setObjectName(QStringLiteral("style:name"));
    form->addRow(QStringLiteral("Name"), field);

    auto *basedOn = new QComboBox(dialog);
    basedOn->setObjectName(QStringLiteral("style:based-on"));
    basedOn->addItem(QStringLiteral("Nothing — this is a root style"), QString());
    for (const QString &base : basesFor(publication->textStyles(), was))
        basedOn->addItem(base, base);
    basedOn->setCurrentIndex(qMax(0, basedOn->findData(was.basedOn)));
    form->addRow(QStringLiteral("Based on"), basedOn);

    // Paragraph styles only. A character style applies to a run inside a
    // paragraph, so there is no "paragraph after it" for one to name and no
    // list for it to be — `Style::nextStyle` and `Style::paragraph` both say
    // as much.
    auto *nextStyle = new QComboBox(dialog);
    nextStyle->setObjectName(QStringLiteral("style:next"));
    auto *list = new QComboBox(dialog);
    list->setObjectName(QStringLiteral("style:list"));
    if (isParagraph) {
        nextStyle->addItem(QStringLiteral("The same style again"), QString());
        for (const Text::Style &other : publication->textStyles().styles()) {
            if (other.kind == Text::StyleKind::Paragraph)
                nextStyle->addItem(other.name, other.name);
        }
        nextStyle->setCurrentIndex(qMax(0, nextStyle->findData(was.nextStyle)));
        form->addRow(QStringLiteral("Style of the next paragraph"), nextStyle);

        list->addItem(QStringLiteral("From the style it is based on"), kListInherit);
        list->addItem(QStringLiteral("Not a list"), kListNone);
        list->addItem(QStringLiteral("Bulleted"), kListBullets);
        list->addItem(QStringLiteral("Numbered"), kListNumbers);
        list->setCurrentIndex(qMax(0, list->findData(listTokenOf(was.paragraph))));
        form->addRow(QStringLiteral("List format"), list);
    }

    auto *note = new QLabel(
        QStringLiteral("The formatting itself comes from Update from Selection, or from the "
                       "Character and Paragraph panels with text in this style selected."),
        dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addWidget(buttons(dialog));

    const bool accepted = dialog->exec() == QDialog::Accepted;
    const QString newName = field->text().trimmed();
    const QString newBase = basedOn->currentData().toString();
    const QString newNext = isParagraph ? nextStyle->currentData().toString() : QString();
    const QString newList = isParagraph ? list->currentData().toString() : kListInherit;
    dialog->deleteLater();
    if (!accepted || newName.isEmpty())
        return false;

    Text::Style edited = was;
    edited.basedOn = newBase;
    edited.nextStyle = newNext;
    if (isParagraph && newList != listTokenOf(was.paragraph)) {
        if (newList == kListInherit)
            edited.paragraph.list.reset();
        else if (newList == kListNone)
            edited.paragraph.list = Text::ListFormat();
        else if (newList == kListBullets)
            edited.paragraph.list = Text::ListFormat::bullets();
        else
            edited.paragraph.list = Text::ListFormat::numbers();
    }

    undo->begin();
    Text::StyleSheet sheet = publication->textStyles();
    if (!sheet.setStyle(edited)) {
        undo->abandon();
        QMessageBox::information(parent, QStringLiteral("Modify Text Style"),
                                 QStringLiteral("That would make the style based on itself."));
        return false;
    }
    // The rename last, and through the sheet rather than by writing the name
    // into `edited`: `setStyle()` is keyed on the name, so renaming first
    // would add a second style beside the one that is there rather than move
    // it.
    if (newName != was.name && !sheet.rename(was.name, newName)) {
        undo->abandon();
        QMessageBox::information(parent, QStringLiteral("Modify Text Style"),
                                 QStringLiteral("There is already a style of that name."));
        return false;
    }
    publication->setTextStyles(sheet);
    if (newName != was.name)
        renameInStories(publication, was.name, newName);
    undo->commit(QStringLiteral("Modify Text Style"));
    undo->breakMerge();
    return true;
}

bool textStylePalette(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (!publication)
        return false;

    QDialog *dialog = makeDialog(parent, QStringLiteral("Text Style Palette"),
                                 QStringLiteral("dialog:text-style-palette"));
    auto *layout = new QVBoxLayout(dialog);
    auto *body = new QHBoxLayout;
    layout->addLayout(body, 1);

    auto *tree = new QTreeWidget(dialog);
    tree->setObjectName(QStringLiteral("palette:styles"));
    tree->setHeaderLabels({QStringLiteral("Style"), QStringLiteral("Next paragraph")});
    tree->setColumnWidth(0, 240);
    body->addWidget(tree, 1);

    auto *side = new QVBoxLayout;
    auto *modify = new QPushButton(QStringLiteral("Modify…"), dialog);
    modify->setObjectName(QStringLiteral("palette:modify"));
    auto *remove = new QPushButton(QStringLiteral("Delete"), dialog);
    remove->setObjectName(QStringLiteral("palette:delete"));
    side->addWidget(modify);
    side->addWidget(remove);
    side->addStretch(1);
    body->addLayout(side);

    bool changed = false;

    const auto selectedStyle = [tree]() -> QString {
        QTreeWidgetItem *item = tree->currentItem();
        return item ? item->data(0, Qt::UserRole).toString() : QString();
    };

    // Every style, both kinds, under the style it is based on — which is what
    // makes this window worth opening over the panel's flat list. The chain is
    // the only mechanism that lets one edit reach a family of styles, and
    // nothing in the application drew it before.
    const auto rebuild = [&] {
        const QString was = selectedStyle();
        tree->clear();
        const Text::StyleSheet &sheet = publication->textStyles();
        QHash<QString, QTreeWidgetItem *> placed;
        QTreeWidgetItem *selected = nullptr;
        for (const Text::StyleKind kind :
             {Text::StyleKind::Paragraph, Text::StyleKind::Character}) {
            auto *group = new QTreeWidgetItem(
                tree, {kind == Text::StyleKind::Paragraph ? QStringLiteral("Paragraph styles")
                                                          : QStringLiteral("Character styles")});
            group->setFlags(Qt::ItemIsEnabled);
            // Base before derived, whatever order the sheet holds them in, so
            // a style whose parent has not been placed yet is not stranded at
            // the top level.
            QVector<Text::Style> pending;
            for (const Text::Style &style : sheet.styles()) {
                if (style.kind == kind)
                    pending.append(style);
            }
            while (!pending.isEmpty()) {
                const int before = pending.size();
                for (int i = 0; i < pending.size();) {
                    const Text::Style style = pending.at(i);
                    QTreeWidgetItem *under =
                        style.basedOn.isEmpty() ? group : placed.value(style.basedOn, nullptr);
                    if (!under) {
                        ++i;
                        continue;
                    }
                    auto *item = new QTreeWidgetItem(under, {style.name, style.nextStyle});
                    item->setData(0, Qt::UserRole, style.name);
                    if (style.builtIn)
                        item->setToolTip(0, QStringLiteral("Ships with the application"));
                    placed.insert(style.name, item);
                    if (style.name == was)
                        selected = item;
                    pending.remove(i);
                }
                // A chain that cannot be laid out — a based-on naming a style
                // of the other kind, or one that is not in the sheet — would
                // loop here for ever, so whatever is left goes under its group.
                if (pending.size() == before) {
                    for (const Text::Style &style : pending) {
                        auto *item = new QTreeWidgetItem(group, {style.name, style.nextStyle});
                        item->setData(0, Qt::UserRole, style.name);
                        placed.insert(style.name, item);
                        if (style.name == was)
                            selected = item;
                    }
                    pending.clear();
                }
            }
        }
        tree->expandAll();
        if (selected)
            tree->setCurrentItem(selected);
    };

    const auto syncButtons = [&] {
        const QString name = selectedStyle();
        const Text::Style *style =
            name.isEmpty() ? nullptr : publication->textStyles().style(name);
        modify->setEnabled(style != nullptr);
        remove->setEnabled(style && !style->builtIn);
    };

    QObject::connect(tree, &QTreeWidget::currentItemChanged, dialog, [&] { syncButtons(); });
    QObject::connect(modify, &QPushButton::clicked, dialog, [&] {
        if (modifyTextStyle(dialog, publication, undo, selectedStyle())) {
            changed = true;
            rebuild();
        }
        syncButtons();
    });
    QObject::connect(remove, &QPushButton::clicked, dialog, [&] {
        Text::StyleSheet sheet = publication->textStyles();
        undo->begin();
        if (!sheet.remove(selectedStyle())) {
            undo->abandon();
            return;
        }
        publication->setTextStyles(sheet);
        undo->commit(QStringLiteral("Delete Text Style"));
        undo->breakMerge();
        changed = true;
        rebuild();
        syncButtons();
    });

    rebuild();
    syncButtons();
    layout->addWidget(buttons(dialog, QDialogButtonBox::Close));
    dialog->resize(520, 440);
    dialog->exec();
    dialog->deleteLater();
    return changed;
}

// ------------------------------------------------------- frame properties ---

bool frameProperties(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                     const QStringList &frameIds)
{
    const QVector<PageObject> frames = framesOf(publication, frameIds);
    if (frames.isEmpty()) {
        QMessageBox::information(parent, QStringLiteral("Text Frame Properties"),
                                 QStringLiteral("Select a text frame first."));
        return false;
    }
    const PageObject &first = frames.first();
    const Text::Story *story = publication->storyForFrame(first.id);

    QDialog *dialog = makeDialog(parent, QStringLiteral("Text Frame Properties"),
                                 QStringLiteral("dialog:frame-properties"));
    auto *layout = new QVBoxLayout(dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *inset = points(dialog, 0, 300, first.style.inset);
    inset->setObjectName(QStringLiteral("frame:inset"));
    form->addRow(QStringLiteral("Margin inside the frame"), inset);

    auto *columns = new QSpinBox(dialog);
    columns->setRange(1, 20);
    columns->setValue(qMax(1, first.style.columns));
    columns->setObjectName(QStringLiteral("frame:columns"));
    form->addRow(QStringLiteral("Columns"), columns);

    auto *gap = points(dialog, 0, 300, first.style.columnGap);
    gap->setObjectName(QStringLiteral("frame:columnGap"));
    form->addRow(QStringLiteral("Gutter between columns"), gap);

    auto *balance = new QCheckBox(QStringLiteral("Even the columns out"), dialog);
    balance->setChecked(first.balanceColumns);
    balance->setObjectName(QStringLiteral("frame:balance"));
    form->addRow(QString(), balance);

    // X9's Autofit Options, on the frame's story because that is what they
    // act on: a chain of frames fits or overflows as one thing.
    auto *autofit = new QComboBox(dialog);
    autofit->addItem(QStringLiteral("No autofit"), int(Text::Autofit::None));
    autofit->addItem(QStringLiteral("Shrink the text on overflow"),
                     int(Text::Autofit::ShrinkOnOverflow));
    autofit->addItem(QStringLiteral("Autofit — shrink or grow to fill"),
                     int(Text::Autofit::Autofit));
    autofit->addItem(QStringLiteral("Auto-frame — make and remove frames"),
                     int(Text::Autofit::AutoFrame));
    autofit->setCurrentIndex(
        autofit->findData(int(story ? story->autofit : Text::Autofit::None)));
    autofit->setObjectName(QStringLiteral("frame:autofit"));
    form->addRow(QStringLiteral("When the text does not fit"), autofit);

    auto *status = new QLabel(dialog);
    status->setWordWrap(true);
    if (story) {
        const Text::Result &laid = publication->layoutFor(story->id);
        status->setText(QStringLiteral("This story runs through %1 frame%2 and is %3.")
                            .arg(story->frames.size())
                            .arg(story->frames.size() == 1 ? QString() : QStringLiteral("s"),
                                 laid.overflows ? QStringLiteral("overflowing")
                                                : QStringLiteral("all showing")));
    }
    layout->addWidget(status);
    layout->addWidget(buttons(dialog));

    const bool accepted = dialog->exec() == QDialog::Accepted;
    const double newInset = inset->value();
    const int newColumns = columns->value();
    const double newGap = gap->value();
    const bool newBalance = balance->isChecked();
    const auto newAutofit = Text::Autofit(autofit->currentData().toInt());
    dialog->deleteLater();
    if (!accepted)
        return false;

    undo->begin();
    for (const PageObject &frame : frames) {
        PageObject edited = frame;
        edited.style.inset = newInset;
        edited.style.columns = newColumns;
        edited.style.columnGap = newGap;
        edited.balanceColumns = newBalance;
        publication->updateObject(edited);
        if (const Text::Story *each = publication->storyForFrame(frame.id)) {
            if (each->autofit != newAutofit) {
                Text::Story updated = *each;
                updated.autofit = newAutofit;
                updated.fitScale = 100.0;
                publication->setStory(updated);
                publication->applyAutofit(updated.id);
            }
        }
    }
    undo->commit(QStringLiteral("Text Frame Properties"));
    undo->breakMerge();
    return true;
}

bool frameColumns(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                  const QStringList &frameIds)
{
    const QVector<PageObject> frames = framesOf(publication, frameIds);
    if (frames.isEmpty()) {
        QMessageBox::information(parent, QStringLiteral("Frame Columns"),
                                 QStringLiteral("Select a text frame first."));
        return false;
    }

    QDialog *dialog = makeDialog(parent, QStringLiteral("Frame Columns"),
                                 QStringLiteral("dialog:frame-columns"));
    auto *layout = new QVBoxLayout(dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);
    auto *columns = new QSpinBox(dialog);
    columns->setRange(1, 20);
    columns->setValue(qMax(1, frames.first().style.columns));
    columns->setObjectName(QStringLiteral("columns:count"));
    form->addRow(QStringLiteral("Number of columns"), columns);
    auto *gap = points(dialog, 0, 300, frames.first().style.columnGap);
    gap->setObjectName(QStringLiteral("columns:gap"));
    form->addRow(QStringLiteral("Gutter"), gap);
    auto *balance = new QCheckBox(QStringLiteral("Even the columns out"), dialog);
    balance->setChecked(frames.first().balanceColumns);
    form->addRow(QString(), balance);
    layout->addWidget(buttons(dialog));

    const bool accepted = dialog->exec() == QDialog::Accepted;
    const int count = columns->value();
    const double gutter = gap->value();
    const bool even = balance->isChecked();
    dialog->deleteLater();
    if (!accepted)
        return false;

    undo->begin();
    for (const PageObject &frame : frames) {
        PageObject edited = frame;
        edited.style.columns = count;
        edited.style.columnGap = gutter;
        edited.balanceColumns = even;
        publication->updateObject(edited);
    }
    undo->commit(QStringLiteral("Frame Columns"));
    undo->breakMerge();
    return true;
}

// ------------------------------------------------------------- text wrap ---

bool textWrap(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
              const QStringList &objectIds)
{
    QVector<PageObject> objects;
    for (const QString &id : objectIds)
        if (const PageObject *object = publication->object(id))
            objects.append(*object);
    if (objects.isEmpty()) {
        QMessageBox::information(parent, QStringLiteral("Text Wrap"),
                                 QStringLiteral("Select an object first."));
        return false;
    }
    const Doc::TextWrap &was = objects.first().wrap;

    QDialog *dialog = makeDialog(parent, QStringLiteral("Text Wrap"),
                                 QStringLiteral("dialog:text-wrap"));
    auto *layout = new QVBoxLayout(dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *mode = new QComboBox(dialog);
    mode->addItem(QStringLiteral("None — text runs under the object"),
                  int(Text::WrapMode::None));
    mode->addItem(QStringLiteral("Square — keep out of its box"), int(Text::WrapMode::Square));
    mode->addItem(QStringLiteral("Tight — keep out of its wrap outline"),
                  int(Text::WrapMode::Tight));
    mode->addItem(QStringLiteral("Above and below"), int(Text::WrapMode::Jump));
    mode->addItem(QStringLiteral("Left only"), int(Text::WrapMode::Left));
    mode->addItem(QStringLiteral("Right only"), int(Text::WrapMode::Right));
    mode->setCurrentIndex(mode->findData(int(was.mode)));
    mode->setObjectName(QStringLiteral("wrap:mode"));
    form->addRow(QStringLiteral("Wrap"), mode);

    auto *left = points(dialog, 0, 300, was.insetLeft);
    auto *right = points(dialog, 0, 300, was.insetRight);
    auto *top = points(dialog, 0, 300, was.insetTop);
    auto *bottom = points(dialog, 0, 300, was.insetBottom);
    left->setObjectName(QStringLiteral("wrap:left"));
    form->addRow(QStringLiteral("Distance, left"), left);
    form->addRow(QStringLiteral("Distance, right"), right);
    form->addRow(QStringLiteral("Distance, above"), top);
    form->addRow(QStringLiteral("Distance, below"), bottom);

    auto *note = new QLabel(
        was.outline.isEmpty()
            ? QStringLiteral("This object has no wrap outline of its own, so a tight wrap "
                             "uses its shape. Text ▸ Edit Wrap Outline draws one — the wrap "
                             "outline and the crop outline are separate things.")
            : QStringLiteral("This object has its own wrap outline, which is not its crop "
                             "outline. Text ▸ Edit Wrap Outline changes it."),
        dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addWidget(buttons(dialog));

    const bool accepted = dialog->exec() == QDialog::Accepted;
    Doc::TextWrap wrap = was;
    wrap.mode = Text::WrapMode(mode->currentData().toInt());
    wrap.insetLeft = left->value();
    wrap.insetRight = right->value();
    wrap.insetTop = top->value();
    wrap.insetBottom = bottom->value();
    dialog->deleteLater();
    if (!accepted)
        return false;

    undo->begin();
    for (const PageObject &object : objects) {
        PageObject edited = object;
        edited.wrap.mode = wrap.mode;
        edited.wrap.insetLeft = wrap.insetLeft;
        edited.wrap.insetRight = wrap.insetRight;
        edited.wrap.insetTop = wrap.insetTop;
        edited.wrap.insetBottom = wrap.insetBottom;
        publication->updateObject(edited);
    }
    undo->commit(QStringLiteral("Text Wrap"));
    undo->breakMerge();
    return true;
}

// -------------------------------------------------- bullets, numbers, tabs ---

bool bulletsAndNumbering(QWidget *parent, CanvasView *canvas)
{
    TextEditor *text = canvas ? canvas->textEditor() : nullptr;
    if (!text || !text->isActive()) {
        QMessageBox::information(parent, QStringLiteral("Bullets and Numbering"),
                                 QStringLiteral("Put the caret in some text first."));
        return false;
    }
    const Text::ResolvedPara was = text->resolvedParaFormat();
    const Text::ListLevel wasLevel = was.list.level(was.listLevel);

    QDialog *dialog = makeDialog(parent, QStringLiteral("Bullets and Numbering"),
                                 QStringLiteral("dialog:bullets"));
    auto *layout = new QVBoxLayout(dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *kind = new QComboBox(dialog);
    kind->addItem(QStringLiteral("None"), int(Text::ListKind::None));
    kind->addItem(QStringLiteral("Bulleted"), int(Text::ListKind::Bullet));
    kind->addItem(QStringLiteral("Numbered"), int(Text::ListKind::Number));
    kind->setCurrentIndex(kind->findData(int(was.list.isEmpty() ? Text::ListKind::None
                                                                : wasLevel.kind)));
    kind->setObjectName(QStringLiteral("bullets:kind"));
    form->addRow(QStringLiteral("List"), kind);

    auto *level = new QSpinBox(dialog);
    level->setRange(1, 9);
    level->setValue(was.listLevel + 1);
    level->setObjectName(QStringLiteral("bullets:level"));
    form->addRow(QStringLiteral("Level"), level);

    auto *bullet = new QLineEdit(wasLevel.bullet, dialog);
    bullet->setObjectName(QStringLiteral("bullets:character"));
    form->addRow(QStringLiteral("Bullet character"), bullet);

    auto *format = new QComboBox(dialog);
    format->addItem(QStringLiteral("1, 2, 3"), int(Text::NumberFormat::Arabic));
    format->addItem(QStringLiteral("I, II, III"), int(Text::NumberFormat::RomanUpper));
    format->addItem(QStringLiteral("i, ii, iii"), int(Text::NumberFormat::RomanLower));
    format->addItem(QStringLiteral("A, B, C"), int(Text::NumberFormat::AlphaUpper));
    format->addItem(QStringLiteral("a, b, c"), int(Text::NumberFormat::AlphaLower));
    format->setCurrentIndex(format->findData(int(wasLevel.format)));
    format->setObjectName(QStringLiteral("bullets:format"));
    form->addRow(QStringLiteral("Numbering"), format);

    auto *startAt = new QSpinBox(dialog);
    startAt->setRange(1, 99999);
    startAt->setValue(wasLevel.startAt);
    form->addRow(QStringLiteral("Start at"), startAt);

    auto *prefix = new QLineEdit(wasLevel.prefix, dialog);
    auto *suffix = new QLineEdit(wasLevel.suffix, dialog);
    form->addRow(QStringLiteral("Before the number"), prefix);
    form->addRow(QStringLiteral("After the number"), suffix);

    auto *parents = new QCheckBox(QStringLiteral("Include the levels above: 1.2.3"), dialog);
    parents->setChecked(wasLevel.includeParentNumbers);
    form->addRow(QString(), parents);

    auto *markerIndent = points(dialog, -300, 300, wasLevel.markerIndent);
    auto *textIndent = points(dialog, -300, 300, wasLevel.textIndent);
    form->addRow(QStringLiteral("Marker at"), markerIndent);
    form->addRow(QStringLiteral("Text at"), textIndent);

    layout->addWidget(buttons(dialog));
    const bool accepted = dialog->exec() == QDialog::Accepted;

    const auto chosenKind = Text::ListKind(kind->currentData().toInt());
    Text::ListLevel chosen;
    chosen.kind = chosenKind;
    chosen.bullet = bullet->text().isEmpty() ? QString(QChar(0x2022)) : bullet->text();
    chosen.format = Text::NumberFormat(format->currentData().toInt());
    chosen.startAt = startAt->value();
    chosen.prefix = prefix->text();
    chosen.suffix = suffix->text();
    chosen.includeParentNumbers = parents->isChecked();
    chosen.markerIndent = markerIndent->value();
    chosen.textIndent = textIndent->value();
    const int chosenLevel = level->value() - 1;
    dialog->deleteLater();
    if (!accepted)
        return false;

    Text::ParaFormat applied;
    if (chosenKind == Text::ListKind::None) {
        applied.list = Text::ListFormat();
        applied.listLevel = 0;
    } else {
        // The whole scheme is kept and only the level being edited is
        // replaced, so a three-level list stays a three-level list.
        Text::ListFormat scheme = was.list;
        if (scheme.levels.isEmpty())
            scheme = chosenKind == Text::ListKind::Bullet ? Text::ListFormat::bullets()
                                                          : Text::ListFormat::numbers();
        while (scheme.levels.size() <= chosenLevel)
            scheme.levels.append(chosen);
        scheme.levels[chosenLevel] = chosen;
        applied.list = scheme;
        applied.listLevel = chosenLevel;
    }
    text->applyParaFormat(applied, QStringLiteral("Bullets and Numbering"));
    return true;
}

bool tabs(QWidget *parent, CanvasView *canvas)
{
    TextEditor *text = canvas ? canvas->textEditor() : nullptr;
    if (!text || !text->isActive()) {
        QMessageBox::information(parent, QStringLiteral("Tabs"),
                                 QStringLiteral("Put the caret in some text first."));
        return false;
    }
    const Text::ResolvedPara was = text->resolvedParaFormat();

    QDialog *dialog = makeDialog(parent, QStringLiteral("Tabs"), QStringLiteral("dialog:tabs"));
    auto *layout = new QVBoxLayout(dialog);

    auto *table = new QTableWidget(0, 3, dialog);
    table->setHorizontalHeaderLabels(
        {QStringLiteral("Position"), QStringLiteral("Kind"), QStringLiteral("Leader")});
    table->setObjectName(QStringLiteral("tabs:table"));
    const auto addRow = [table](const Text::TabStop &stop) {
        const int row = table->rowCount();
        table->insertRow(row);
        table->setItem(row, 0, new QTableWidgetItem(QString::number(stop.position, 'f', 2)));
        auto *kind = new QComboBox(table);
        kind->addItem(QStringLiteral("Left"), int(Text::TabKind::Left));
        kind->addItem(QStringLiteral("Centre"), int(Text::TabKind::Centre));
        kind->addItem(QStringLiteral("Right"), int(Text::TabKind::Right));
        kind->addItem(QStringLiteral("Decimal"), int(Text::TabKind::Decimal));
        kind->setCurrentIndex(kind->findData(int(stop.kind)));
        table->setCellWidget(row, 1, kind);
        table->setItem(row, 2,
                       new QTableWidgetItem(stop.leader.isNull() ? QString()
                                                                 : QString(stop.leader)));
    };
    for (const Text::TabStop &stop : was.tabs)
        addRow(stop);
    layout->addWidget(table, 1);

    auto *buttonsRow = new QHBoxLayout;
    auto *add = new QPushButton(QStringLiteral("Add"), dialog);
    add->setObjectName(QStringLiteral("tabs:add"));
    auto *remove = new QPushButton(QStringLiteral("Remove"), dialog);
    buttonsRow->addWidget(add);
    buttonsRow->addWidget(remove);
    buttonsRow->addStretch(1);
    layout->addLayout(buttonsRow);

    auto *form = new QFormLayout;
    auto *defaultWidth = points(dialog, 1, 300, was.defaultTabWidth);
    defaultWidth->setObjectName(QStringLiteral("tabs:default"));
    form->addRow(QStringLiteral("Default tab every"), defaultWidth);
    layout->addLayout(form);
    layout->addWidget(buttons(dialog));

    QObject::connect(add, &QPushButton::clicked, dialog, [&] {
        Text::TabStop stop;
        stop.position = table->rowCount() == 0 ? 36.0
                                               : table->item(table->rowCount() - 1, 0)
                                                         ->text()
                                                         .toDouble()
                                                     + 36.0;
        addRow(stop);
    });
    QObject::connect(remove, &QPushButton::clicked, dialog, [table] {
        if (table->currentRow() >= 0)
            table->removeRow(table->currentRow());
    });

    const bool accepted = dialog->exec() == QDialog::Accepted;
    QVector<Text::TabStop> stops;
    for (int row = 0; row < table->rowCount(); ++row) {
        Text::TabStop stop;
        stop.position = table->item(row, 0) ? table->item(row, 0)->text().toDouble() : 0;
        if (auto *kind = qobject_cast<QComboBox *>(table->cellWidget(row, 1)))
            stop.kind = Text::TabKind(kind->currentData().toInt());
        const QString leader = table->item(row, 2) ? table->item(row, 2)->text() : QString();
        if (!leader.isEmpty())
            stop.leader = leader.at(0);
        stops.append(stop);
    }
    const double width = defaultWidth->value();
    dialog->deleteLater();
    if (!accepted)
        return false;

    std::sort(stops.begin(), stops.end(),
              [](const Text::TabStop &a, const Text::TabStop &b) {
                  return a.position < b.position;
              });
    Text::ParaFormat format;
    format.tabs = stops;
    format.defaultTabWidth = width;
    text->applyParaFormat(format, QStringLiteral("Tabs"));
    return true;
}

// --------------------------------------------------------- baseline grid ---

bool baselineGrid(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (!publication)
        return false;
    const Doc::PageSetup was = publication->setup();

    QDialog *dialog = makeDialog(parent, QStringLiteral("Baseline Grid"),
                                 QStringLiteral("dialog:baseline-grid"));
    auto *layout = new QVBoxLayout(dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);
    auto *spacing = points(dialog, 1, 300, was.baselineSpacing > 0 ? was.baselineSpacing : 14.0);
    spacing->setObjectName(QStringLiteral("baseline:spacing"));
    form->addRow(QStringLiteral("Line spacing"), spacing);
    auto *start = points(dialog, 0, 3000, was.baselineStart);
    start->setObjectName(QStringLiteral("baseline:start"));
    form->addRow(QStringLiteral("First baseline at"), start);

    auto *note = new QLabel(
        QStringLiteral("A paragraph only sits on the grid when it is set to. The Paragraph "
                       "panel's “Lock to the baseline grid” does that, and Text ▸ Lock to "
                       "Baseline does it to the paragraph the caret is in."),
        dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addWidget(buttons(dialog));

    const bool accepted = dialog->exec() == QDialog::Accepted;
    const double newSpacing = spacing->value();
    const double newStart = start->value();
    dialog->deleteLater();
    if (!accepted)
        return false;

    Doc::PageSetup setup = was;
    setup.baselineSpacing = newSpacing;
    setup.baselineStart = newStart;
    undo->begin();
    publication->setSetup(setup);
    undo->commit(QStringLiteral("Baseline Grid"));
    undo->breakMerge();
    return true;
}

// -------------------------------------------- footnotes and endnotes §14.43 ---

namespace {

/** The numbering half of §14.43, as a group box over @a options. The same
 *  widget whether it was reached from Insert ▸ Footnote or from the options
 *  item on its own, because it is the same setting. */
QGroupBox *numberingGroup(QWidget *parent, Text::NoteOptions *options, bool endnote)
{
    auto *group = new QGroupBox(endnote ? QStringLiteral("Endnote numbering")
                                        : QStringLiteral("Footnote numbering"),
                               parent);
    auto *form = new QFormLayout(group);

    auto *scope = new QComboBox(group);
    scope->setObjectName(QStringLiteral("note:scope"));
    scope->addItem(QStringLiteral("Continuous"), int(Text::NoteScope::Continuous));
    scope->addItem(QStringLiteral("Restart every page"), int(Text::NoteScope::PerPage));
    scope->addItem(QStringLiteral("Restart every section"), int(Text::NoteScope::PerSection));
    // PerChapter is deliberately not offered: the book facility is a separate
    // card, and an option that cannot do anything yet is worse than one that is
    // not there. The *value* exists so that adding the row later is a row.
    const Text::NoteScope was = endnote ? options->endnoteScope : options->footnoteScope;
    scope->setCurrentIndex(qMax(0, scope->findData(int(was))));
    form->addRow(QStringLiteral("Numbering"), scope);

    auto *format = new QComboBox(group);
    format->setObjectName(QStringLiteral("note:format"));
    format->addItem(QStringLiteral("1, 2, 3"), int(Text::NoteFormat::Decimal));
    format->addItem(QStringLiteral("i, ii, iii"), int(Text::NoteFormat::LowerRoman));
    format->addItem(QStringLiteral("I, II, III"), int(Text::NoteFormat::UpperRoman));
    format->addItem(QStringLiteral("a, b, c"), int(Text::NoteFormat::LowerAlpha));
    format->addItem(QStringLiteral("A, B, C"), int(Text::NoteFormat::UpperAlpha));
    format->addItem(QStringLiteral("*, †, ‡, §, ¶"),
                    int(Text::NoteFormat::Symbols));
    const Text::NoteFormat wasFormat = endnote ? options->endnoteFormat : options->footnoteFormat;
    format->setCurrentIndex(qMax(0, format->findData(int(wasFormat))));
    form->addRow(QStringLiteral("Format"), format);

    auto *start = new QSpinBox(group);
    start->setObjectName(QStringLiteral("note:start"));
    start->setRange(1, 9999);
    start->setValue(endnote ? options->endnoteStart : options->footnoteStart);
    form->addRow(QStringLiteral("Start at"), start);

    auto *rule = new QCheckBox(QStringLiteral("Rule above the notes"), group);
    rule->setObjectName(QStringLiteral("note:rule"));
    rule->setChecked(!qFuzzyIsNull(options->separatorLength)
                     && options->separatorThickness > 0);
    form->addRow(QString(), rule);

    auto *length = points(group, 0, 2000, qMax(0.0, options->separatorLength));
    length->setObjectName(QStringLiteral("note:rule-length"));
    length->setSpecialValueText(QStringLiteral("the column width"));
    form->addRow(QStringLiteral("Rule length"), length);
    auto *thickness = points(group, 0.1, 12, qMax(0.1, options->separatorThickness));
    thickness->setObjectName(QStringLiteral("note:rule-thickness"));
    form->addRow(QStringLiteral("Rule weight"), thickness);
    QObject::connect(rule, &QCheckBox::toggled, length, &QWidget::setEnabled);
    QObject::connect(rule, &QCheckBox::toggled, thickness, &QWidget::setEnabled);
    length->setEnabled(rule->isChecked());
    thickness->setEnabled(rule->isChecked());

    auto *above = points(group, 0, 200, options->separatorSpaceAbove);
    above->setObjectName(QStringLiteral("note:space-above"));
    form->addRow(QStringLiteral("Space above"), above);

    // The read-back, as an action on the group rather than a pile of
    // out-parameters: the caller wants one call and one answer, and the
    // window's own Ok is the only thing that triggers it.
    auto *apply = new QAction(group);
    apply->setObjectName(QStringLiteral("note:apply"));
    QObject::connect(apply, &QAction::triggered, group,
                     [options, endnote, scope, format, start, rule, length, thickness, above] {
                         const auto chosenScope =
                             Text::NoteScope(scope->currentData().toInt());
                         const auto chosenFormat =
                             Text::NoteFormat(format->currentData().toInt());
                         if (endnote) {
                             options->endnoteScope = chosenScope;
                             options->endnoteFormat = chosenFormat;
                             options->endnoteStart = start->value();
                         } else {
                             options->footnoteScope = chosenScope;
                             options->footnoteFormat = chosenFormat;
                             options->footnoteStart = start->value();
                         }
                         // A length of 0 in the box means "the column width",
                         // which the model says with a negative number so that
                         // zero can go on meaning "no rule at all".
                         options->separatorLength = !rule->isChecked() ? 0.0
                             : (qFuzzyIsNull(length->value()) ? -1.0 : length->value());
                         options->separatorThickness = thickness->value();
                         options->separatorSpaceAbove = above->value();
                     });
    return group;
}

/** @a text as paragraphs, one per line, in the note's own style. */
QVector<Text::Paragraph> noteParagraphs(const QString &text, const QString &style)
{
    QVector<Text::Paragraph> out;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        Text::Paragraph paragraph;
        paragraph.text = line;
        paragraph.style = style;
        paragraph.normalise();
        out.append(paragraph);
    }
    if (out.isEmpty())
        out.append(Text::Paragraph());
    return out;
}

QString noteText(const Text::Note &note)
{
    QStringList lines;
    for (const Text::Paragraph &paragraph : note.paragraphs)
        lines << paragraph.text;
    return lines.join(QLatin1Char('\n'));
}

} // namespace

bool note(QWidget *parent, CanvasView *canvas, bool endnote, const QString &noteId)
{
    TextEditor *editor = canvas ? canvas->textEditor() : nullptr;
    Doc::Publication *publication = canvas ? canvas->publication() : nullptr;
    Doc::UndoStack *undo = canvas ? canvas->undoStack() : nullptr;
    if (!publication || !undo || !editor || !editor->isActive())
        return false;
    const Text::Story *story = publication->story(editor->storyId());
    if (!story)
        return false;

    const Text::Note *existing = noteId.isEmpty() ? nullptr : story->note(noteId);
    if (!noteId.isEmpty() && !existing)
        return false;
    const bool isEndnote = existing ? existing->kind == Text::NoteKind::Endnote : endnote;

    QDialog *dialog = makeDialog(parent,
                                 isEndnote ? QStringLiteral("Endnote")
                                           : QStringLiteral("Footnote"),
                                 QStringLiteral("dialog:note"));
    auto *layout = new QVBoxLayout(dialog);

    auto *label = new QLabel(existing
                                 ? QStringLiteral("The note's text. Its number is worked out "
                                                  "from where the mark lands.")
                                 : QStringLiteral("The note's text. A reference mark goes in "
                                                  "at the caret, and the note goes at the "
                                                  "foot of the page that mark lands on."),
                             dialog);
    label->setWordWrap(true);
    layout->addWidget(label);

    auto *text = new QPlainTextEdit(dialog);
    text->setObjectName(QStringLiteral("note:text"));
    text->setPlainText(existing ? noteText(*existing) : QString());
    text->setMinimumHeight(90);
    layout->addWidget(text);

    Doc::PageSetup setup = publication->setup();
    layout->addWidget(numberingGroup(dialog, &setup.notes, isEndnote));
    layout->addWidget(buttons(dialog));
    text->setFocus();

    const bool accepted = dialog->exec() == QDialog::Accepted;
    const QString written = text->toPlainText();
    if (accepted) {
        if (QAction *apply = dialog->findChild<QAction *>(QStringLiteral("note:apply")))
            apply->trigger();
    }
    dialog->deleteLater();
    if (!accepted)
        return false;

    // One undo entry for the whole sitting: the note and the numbering it is
    // numbered by went in together, and undoing half of that would leave a
    // publication nobody asked for.
    undo->begin();
    if (setup.notes != publication->setup().notes)
        publication->setSetup(setup);
    const QString style = isEndnote ? QStringLiteral("Endnote Text")
                                    : QStringLiteral("Footnote Text");
    if (existing)
        editor->setNoteText(noteId, noteParagraphs(written, style));
    else
        editor->insertNote(isEndnote, noteParagraphs(written, style));
    undo->commit(existing ? QStringLiteral("Edit Note")
                          : (isEndnote ? QStringLiteral("Insert Endnote")
                                       : QStringLiteral("Insert Footnote")));
    undo->breakMerge();
    return true;
}

bool noteOptions(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (!publication || !undo)
        return false;
    QDialog *dialog = makeDialog(parent, QStringLiteral("Footnote and Endnote Options"),
                                 QStringLiteral("dialog:note-options"));
    auto *layout = new QVBoxLayout(dialog);
    Doc::PageSetup setup = publication->setup();
    layout->addWidget(numberingGroup(dialog, &setup.notes, false));
    QGroupBox *endGroup = numberingGroup(dialog, &setup.notes, true);
    // The separator belongs to the page and not to one kind of note, so the
    // endnote half of the window does not ask about it twice.
    for (const char *name : {"note:rule", "note:rule-length", "note:rule-thickness",
                             "note:space-above"}) {
        if (QWidget *widget = endGroup->findChild<QWidget *>(QLatin1String(name)))
            widget->setVisible(false);
        if (auto *form = qobject_cast<QFormLayout *>(endGroup->layout())) {
            if (QWidget *widget = endGroup->findChild<QWidget *>(QLatin1String(name))) {
                if (QWidget *label = form->labelForField(widget))
                    label->setVisible(false);
            }
        }
    }
    layout->addWidget(endGroup);
    layout->addWidget(buttons(dialog));

    const bool accepted = dialog->exec() == QDialog::Accepted;
    if (accepted) {
        // The footnote group first, then the endnote group: the second writes
        // only the endnote fields, so the order does not matter, and saying so
        // is cheaper than making it matter.
        for (QAction *apply : dialog->findChildren<QAction *>(QStringLiteral("note:apply")))
            apply->trigger();
    }
    dialog->deleteLater();
    if (!accepted || setup.notes == publication->setup().notes)
        return false;

    undo->begin();
    publication->setSetup(setup);
    undo->commit(QStringLiteral("Footnote and Endnote Options"));
    undo->breakMerge();
    return true;
}

// ----------------------------------------------------------- hyphenation ---

bool hyphenation(QWidget *parent, CanvasView *canvas)
{
    TextEditor *text = canvas ? canvas->textEditor() : nullptr;
    Doc::Publication *publication = canvas ? canvas->publication() : nullptr;
    if (!publication)
        return false;

    QDialog *dialog = makeDialog(parent, QStringLiteral("Hyphenation"),
                                 QStringLiteral("dialog:hyphenation"));
    auto *layout = new QVBoxLayout(dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    const Text::ResolvedPara was = text && text->isActive() ? text->resolvedParaFormat()
                                                            : Text::ResolvedPara();
    auto *on = new QCheckBox(QStringLiteral("Hyphenate this paragraph"), dialog);
    on->setChecked(was.hyphenate);
    on->setObjectName(QStringLiteral("hyphenation:on"));
    form->addRow(QString(), on);
    auto *minWord = new QSpinBox(dialog);
    minWord->setRange(3, 20);
    minWord->setValue(was.hyphenMinWord);
    form->addRow(QStringLiteral("Shortest word to break"), minWord);
    auto *prefix = new QSpinBox(dialog);
    prefix->setRange(1, 10);
    prefix->setValue(was.hyphenMinPrefix);
    prefix->setObjectName(QStringLiteral("hyphenation:prefix"));
    form->addRow(QStringLiteral("Letters before the break"), prefix);
    auto *suffix = new QSpinBox(dialog);
    suffix->setRange(1, 10);
    suffix->setValue(was.hyphenMinSuffix);
    form->addRow(QStringLiteral("Letters after the break"), suffix);
    // The zone, in the same points and over the same 0…999 the Paragraph
    // panel's box offers, so the two surfaces on this field cannot disagree
    // (JAN-970). The ranges have to match: a dialog offering a value the panel
    // could not hold would have that value clamped the moment the panel next
    // showed the paragraph, which is the quiet downgrade JAN-825 was opened
    // for. "Save at least" is the honest wording — the zone is how much
    // raggedness a break has to buy back before it is worth a broken word.
    QDoubleSpinBox *zone = points(dialog, 0, 999, was.hyphenZone);
    zone->setSpecialValueText(QStringLiteral("any break"));
    zone->setObjectName(QStringLiteral("hyphenation:zone"));
    form->addRow(QStringLiteral("Break only to save at least"), zone);
    auto *consecutive = new QSpinBox(dialog);
    consecutive->setRange(0, 10);
    consecutive->setValue(was.hyphenMaxConsecutive);
    consecutive->setSpecialValueText(QStringLiteral("no limit"));
    form->addRow(QStringLiteral("Hyphens in a row, at most"), consecutive);

    // What we actually found, named. With no dictionary the honest answer is
    // "nothing was hyphenated", and this is where it is said rather than left
    // for the user to deduce from flush-right ragged text.
    const QHash<QString, QString> found = Text::Hyphenator::available();
    QString report;
    if (found.isEmpty()) {
        report = QStringLiteral(
            "No hyphenation dictionary was found, so nothing is hyphenated. These are "
            "system files and are not shipped with the application — install the Hunspell "
            "hyphenation dictionary for your language (hyph_en_GB.dic and the like) and it "
            "will be picked up. Looked in:\n  %1")
                     .arg(Text::Hyphenator::searchPaths().join(QStringLiteral("\n  ")));
    } else {
        QStringList languages = found.keys();
        languages.sort();
        report = QStringLiteral("Dictionaries found for: %1.")
                     .arg(languages.join(QStringLiteral(", ")));
    }
    auto *note = new QLabel(report, dialog);
    note->setWordWrap(true);
    note->setObjectName(QStringLiteral("hyphenation:report"));
    layout->addWidget(note);
    layout->addWidget(buttons(dialog));

    const bool accepted = dialog->exec() == QDialog::Accepted;
    Text::ParaFormat format;
    format.hyphenate = on->isChecked();
    format.hyphenMinWord = minWord->value();
    format.hyphenMinPrefix = prefix->value();
    format.hyphenMinSuffix = suffix->value();
    format.hyphenZone = zone->value();
    format.hyphenMaxConsecutive = consecutive->value();
    dialog->deleteLater();
    if (!accepted || !text || !text->isActive())
        return false;
    text->applyParaFormat(format, QStringLiteral("Hyphenation"));
    return true;
}

// ----------------------------------------------------------- spell check ---

bool spellCheck(QWidget *parent, CanvasView *canvas)
{
    Doc::Publication *publication = canvas ? canvas->publication() : nullptr;
    if (!publication)
        return false;

    auto *checker = new Text::SpellChecker;
    const QString language = publication->textStyles().baseChar().language;
    const bool ready = Text::SpellChecker::isSupported() && checker->setLanguage(language)
        && checker->isAvailable();

    QDialog *dialog = makeDialog(parent, QStringLiteral("Spell Check"),
                                 QStringLiteral("dialog:spell-check"));
    auto *layout = new QVBoxLayout(dialog);

    if (!ready) {
        auto *note = new QLabel(
            Text::SpellChecker::isSupported()
                ? QStringLiteral("No dictionary was found for %1. Spelling dictionaries are "
                                 "system files and are not shipped with the application — "
                                 "install the Hunspell dictionary for your language and it "
                                 "will be picked up.")
                      .arg(language)
                : QStringLiteral("This build has no spell checker: Hunspell was not found "
                                 "when it was compiled."),
            dialog);
        note->setWordWrap(true);
        note->setObjectName(QStringLiteral("spell:unavailable"));
        layout->addWidget(note);
        layout->addWidget(buttons(dialog, QDialogButtonBox::Close));
        dialog->exec();
        dialog->deleteLater();
        delete checker;
        return false;
    }

    // Every misspelling in the publication, story by story, in flow order.
    struct Found
    {
        QString storyId;
        Text::Misspelling miss;
    };
    QVector<Found> all;
    for (const QString &storyId : publication->storyIds()) {
        const Text::Story *story = publication->story(storyId);
        if (!story)
            continue;
        for (const Text::Misspelling &miss : checker->check(story->plainText()))
            all.append({storyId, miss});
    }

    auto *list = new QListWidget(dialog);
    list->setObjectName(QStringLiteral("spell:list"));
    for (const Found &one : all)
        list->addItem(one.miss.word);
    layout->addWidget(list, 1);

    auto *suggestions = new QListWidget(dialog);
    suggestions->setObjectName(QStringLiteral("spell:suggestions"));
    layout->addWidget(suggestions, 1);

    auto *replacement = new QLineEdit(dialog);
    replacement->setObjectName(QStringLiteral("spell:replacement"));
    layout->addWidget(replacement);

    auto *row = new QHBoxLayout;
    auto *change = new QPushButton(QStringLiteral("Change"), dialog);
    change->setObjectName(QStringLiteral("spell:change"));
    auto *ignore = new QPushButton(QStringLiteral("Ignore All"), dialog);
    auto *add = new QPushButton(QStringLiteral("Add to Dictionary"), dialog);
    row->addWidget(change);
    row->addWidget(ignore);
    row->addWidget(add);
    layout->addLayout(row);
    layout->addWidget(buttons(dialog, QDialogButtonBox::Close));

    auto *status = new QLabel(dialog);
    status->setText(all.isEmpty() ? QStringLiteral("No misspellings found.")
                                  : QStringLiteral("%1 word%2 to look at.")
                                        .arg(all.size())
                                        .arg(all.size() == 1 ? QString()
                                                             : QStringLiteral("s")));
    layout->addWidget(status);

    int changed = 0;
    QObject::connect(list, &QListWidget::currentRowChanged, dialog, [&](int row) {
        suggestions->clear();
        replacement->clear();
        if (row < 0 || row >= all.size())
            return;
        suggestions->addItems(all.at(row).miss.suggestions);
        if (!all.at(row).miss.suggestions.isEmpty())
            replacement->setText(all.at(row).miss.suggestions.first());
    });
    QObject::connect(suggestions, &QListWidget::currentTextChanged, replacement,
                     &QLineEdit::setText);
    QObject::connect(change, &QPushButton::clicked, dialog, [&] {
        const int row = list->currentRow();
        if (row < 0 || row >= all.size() || replacement->text().isEmpty())
            return;
        const Found one = all.at(row);
        const Text::Story *story = publication->story(one.storyId);
        if (!story)
            return;
        Text::Story copy = *story;
        const Text::Range range(copy.fromOffset(one.miss.offset),
                                copy.fromOffset(one.miss.offset + one.miss.length));
        Text::Find::replace(copy, range, replacement->text());
        if (Doc::UndoStack *undo = canvas->undoStack())
            undo->begin();
        publication->setStory(copy);
        if (Doc::UndoStack *undo = canvas->undoStack()) {
            undo->commit(QStringLiteral("Correct Spelling"));
            undo->breakMerge();
        }
        ++changed;
        // The offsets after this one moved, so the list is rebuilt rather
        // than patched: a stale offset would correct the wrong word.
        const int shift = replacement->text().size() - one.miss.length;
        for (int i = row + 1; i < all.size(); ++i)
            if (all[i].storyId == one.storyId)
                all[i].miss.offset += shift;
        delete list->takeItem(row);
        all.remove(row);
    });
    QObject::connect(ignore, &QPushButton::clicked, dialog, [&] {
        const int row = list->currentRow();
        if (row < 0 || row >= all.size())
            return;
        const QString word = all.at(row).miss.word;
        checker->ignore(word);
        for (int i = all.size() - 1; i >= 0; --i) {
            if (all.at(i).miss.word != word)
                continue;
            delete list->takeItem(i);
            all.remove(i);
        }
    });
    QObject::connect(add, &QPushButton::clicked, dialog, [&] {
        const int row = list->currentRow();
        if (row < 0 || row >= all.size())
            return;
        checker->addToDictionary(all.at(row).miss.word);
        delete list->takeItem(row);
        all.remove(row);
    });

    if (!all.isEmpty())
        list->setCurrentRow(0);
    dialog->resize(420, 520);
    dialog->exec();
    dialog->deleteLater();
    delete checker;
    return changed > 0;
}

// ------------------------------------------------------- find and replace ---

bool findAndReplace(QWidget *parent, CanvasView *canvas)
{
    Doc::Publication *publication = canvas ? canvas->publication() : nullptr;
    if (!publication)
        return false;

    QDialog *dialog = makeDialog(parent, QStringLiteral("Find and Replace"),
                                 QStringLiteral("dialog:find-replace"));
    auto *layout = new QVBoxLayout(dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *what = new QLineEdit(dialog);
    what->setObjectName(QStringLiteral("find:what"));
    form->addRow(QStringLiteral("Find"), what);
    auto *with = new QLineEdit(dialog);
    with->setObjectName(QStringLiteral("find:with"));
    form->addRow(QStringLiteral("Replace with"), with);

    auto *matchCase = new QCheckBox(QStringLiteral("Match case"), dialog);
    matchCase->setObjectName(QStringLiteral("find:case"));
    auto *wholeWord = new QCheckBox(QStringLiteral("Whole words only"), dialog);
    wholeWord->setObjectName(QStringLiteral("find:word"));
    auto *regular = new QCheckBox(QStringLiteral("Regular expression"), dialog);
    regular->setObjectName(QStringLiteral("find:regex"));
    for (QCheckBox *box : {matchCase, wholeWord, regular})
        layout->addWidget(box);

    auto *row = new QHBoxLayout;
    auto *findNext = new QPushButton(QStringLiteral("Find Next"), dialog);
    findNext->setObjectName(QStringLiteral("find:next"));
    auto *replaceOne = new QPushButton(QStringLiteral("Replace"), dialog);
    replaceOne->setObjectName(QStringLiteral("find:replace"));
    auto *replaceAll = new QPushButton(QStringLiteral("Replace All"), dialog);
    replaceAll->setObjectName(QStringLiteral("find:replaceAll"));
    row->addWidget(findNext);
    row->addWidget(replaceOne);
    row->addWidget(replaceAll);
    layout->addLayout(row);

    auto *status = new QLabel(dialog);
    status->setObjectName(QStringLiteral("find:status"));
    status->setWordWrap(true);
    layout->addWidget(status);
    layout->addWidget(buttons(dialog, QDialogButtonBox::Close));

    int replaced = 0;

    const auto options = [&] {
        Text::Find::Options o;
        o.what = what->text();
        o.matchCase = matchCase->isChecked();
        o.wholeWord = wholeWord->isChecked();
        o.regularExpression = regular->isChecked();
        return o;
    };

    // "Across the publication": the search walks the stories in the order the
    // publication lists them, carrying on from where the caret is in the one
    // it is in. Only the publication knows that order, which is why the
    // search itself is a story-level operation and this is the loop.
    const auto findFrom = [&](bool fromCaret) -> bool {
        const Text::Find::Options o = options();
        if (o.what.isEmpty())
            return false;
        TextEditor *text = canvas->textEditor();
        const QStringList stories = publication->storyIds();
        if (stories.isEmpty())
            return false;

        int start = 0;
        Text::Caret from;
        if (fromCaret && text && text->isActive()) {
            start = qMax(0, stories.indexOf(text->storyId()));
            from = text->selection().to;
        }
        for (int step = 0; step <= stories.size(); ++step) {
            const QString storyId = stories.at((start + step) % stories.size());
            const Text::Story *story = publication->story(storyId);
            if (!story)
                continue;
            Text::Find::Options scoped = o;
            // Only the story the caret is in starts part way through, and
            // only it wraps — otherwise a search would loop inside one story
            // and never reach the next.
            scoped.wrap = false;
            const Text::Find::Match match =
                Text::Find::find(*story, scoped, step == 0 ? from : story->begin());
            if (!match.found)
                continue;
            // Go there: the frame that shows it, on the page that holds it.
            const Text::Result &laid = publication->layoutFor(storyId);
            QString frameId;
            Text::caretRect(laid, match.range.from, &frameId);
            if (frameId.isEmpty() && !story->frames.isEmpty())
                frameId = story->frames.first();
            const Doc::Publication::FrameSite site = publication->frameSite(frameId);
            if (site.found && site.page >= 0)
                publication->setCurrentPageIndex(site.page);
            canvas->beginTextEdit(frameId);
            if (TextEditor *editor = canvas->textEditor())
                editor->setSelection(match.range);
            status->setText(QStringLiteral("Found “%1”.").arg(match.text));
            return true;
        }
        status->setText(QStringLiteral("“%1” is not in this publication.").arg(o.what));
        return false;
    };

    QObject::connect(findNext, &QPushButton::clicked, dialog, [&] { findFrom(true); });
    QObject::connect(replaceOne, &QPushButton::clicked, dialog, [&] {
        TextEditor *text = canvas->textEditor();
        if (!text || !text->isActive() || !text->hasSelection()) {
            findFrom(true);
            return;
        }
        text->insertText(with->text());
        ++replaced;
        findFrom(true);
    });
    QObject::connect(replaceAll, &QPushButton::clicked, dialog, [&] {
        const Text::Find::Options o = options();
        if (o.what.isEmpty())
            return;
        Doc::UndoStack *undo = canvas->undoStack();
        if (undo)
            undo->begin();
        int count = 0;
        for (const QString &storyId : publication->storyIds()) {
            const Text::Story *story = publication->story(storyId);
            if (!story)
                continue;
            Text::Story copy = *story;
            const int here = Text::Find::replaceAll(copy, o, with->text());
            if (here == 0)
                continue;
            publication->setStory(copy);
            publication->applyAutofit(storyId);
            count += here;
        }
        if (undo) {
            undo->commit(QStringLiteral("Replace All"));
            undo->breakMerge();
        }
        replaced += count;
        status->setText(count == 0
                            ? QStringLiteral("“%1” is not in this publication.").arg(o.what)
                            : QStringLiteral("Replaced %1 of “%2”.").arg(count).arg(o.what));
    });
    QObject::connect(what, &QLineEdit::returnPressed, dialog, [&] { findFrom(true); });

    TextEditor *text = canvas->textEditor();
    if (text && text->isActive() && text->hasSelection()) {
        const Text::Story *story = publication->story(text->storyId());
        if (story)
            what->setText(story->textOf(text->selection()));
    }
    dialog->exec();
    dialog->deleteLater();
    return replaced > 0;
}

// ---------------------------------------------------- word count, story ---

void wordCount(QWidget *parent, CanvasView *canvas)
{
    Doc::Publication *publication = canvas ? canvas->publication() : nullptr;
    if (!publication)
        return;
    TextEditor *text = canvas->textEditor();

    Text::Counts story;
    if (text && text->isActive()) {
        if (const Text::Story *one = publication->story(text->storyId()))
            story = Text::count(*one, &publication->layoutFor(one->id));
    }
    Text::Counts whole;
    for (const QString &id : publication->storyIds()) {
        const Text::Story *one = publication->story(id);
        if (!one)
            continue;
        const Text::Counts each = Text::count(*one, &publication->layoutFor(id));
        whole.characters += each.characters;
        whole.charactersNoSpaces += each.charactersNoSpaces;
        whole.words += each.words;
        whole.paragraphs += each.paragraphs;
        whole.lines += each.lines;
    }

    const auto describe = [](const Text::Counts &c) {
        return QStringLiteral("%1 words, %2 characters (%3 without spaces), %4 paragraphs, "
                              "%5 lines")
            .arg(c.words)
            .arg(c.characters)
            .arg(c.charactersNoSpaces)
            .arg(c.paragraphs)
            .arg(c.lines);
    };
    QString body;
    if (text && text->isActive())
        body += QStringLiteral("This story:\n    %1\n\n").arg(describe(story));
    body += QStringLiteral("The whole publication:\n    %1").arg(describe(whole));

    QMessageBox box(parent);
    box.setObjectName(QStringLiteral("dialog:word-count"));
    box.setWindowTitle(QStringLiteral("Word Count"));
    box.setText(body);
    box.exec();
}

bool anchorProperties(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                      const QString &objectId)
{
    const PageObject *object = publication ? publication->object(objectId) : nullptr;
    if (!object || !object->anchor.isAnchored()) {
        QMessageBox::information(parent, QStringLiteral("Anchor Properties"),
                                 QStringLiteral("That object is not anchored into any text."));
        return false;
    }

    QDialog *dialog = makeDialog(parent, QStringLiteral("Anchor Properties"),
                                 QStringLiteral("dialog:anchor"));
    auto *layout = new QVBoxLayout(dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *position = new QComboBox(dialog);
    position->addItem(QStringLiteral("In the line"), int(Doc::AnchorPosition::Inline));
    position->addItem(QStringLiteral("Above the line"), int(Doc::AnchorPosition::AboveLine));
    position->addItem(QStringLiteral("Below the line"), int(Doc::AnchorPosition::BelowLine));
    position->addItem(QStringLiteral("At a fixed offset"), int(Doc::AnchorPosition::Fixed));
    position->setCurrentIndex(position->findData(int(object->anchor.position)));
    position->setObjectName(QStringLiteral("anchor:position"));
    form->addRow(QStringLiteral("Position"), position);

    auto *relative = new QComboBox(dialog);
    relative->addItem(QStringLiteral("The anchor"), int(Doc::AnchorRelativeTo::Anchor));
    relative->addItem(QStringLiteral("The column"), int(Doc::AnchorRelativeTo::Column));
    relative->addItem(QStringLiteral("The frame"), int(Doc::AnchorRelativeTo::Frame));
    relative->addItem(QStringLiteral("The margins"), int(Doc::AnchorRelativeTo::Margin));
    relative->addItem(QStringLiteral("The page"), int(Doc::AnchorRelativeTo::Page));
    relative->setCurrentIndex(relative->findData(int(object->anchor.relativeTo)));
    relative->setObjectName(QStringLiteral("anchor:relative"));
    form->addRow(QStringLiteral("Relative to"), relative);

    auto *offsetX = points(dialog, -3000, 3000, object->anchor.offsetX);
    auto *offsetY = points(dialog, -3000, 3000, object->anchor.offsetY);
    form->addRow(QStringLiteral("Offset across"), offsetX);
    form->addRow(QStringLiteral("Offset down"), offsetY);
    layout->addWidget(buttons(dialog));

    const bool accepted = dialog->exec() == QDialog::Accepted;
    Doc::Anchor anchor = object->anchor;
    anchor.position = Doc::AnchorPosition(position->currentData().toInt());
    anchor.relativeTo = Doc::AnchorRelativeTo(relative->currentData().toInt());
    anchor.offsetX = offsetX->value();
    anchor.offsetY = offsetY->value();
    dialog->deleteLater();
    if (!accepted)
        return false;

    PageObject edited = *object;
    edited.anchor = anchor;
    undo->begin();
    publication->updateObject(edited);
    publication->placeAnchoredObjects(anchor.storyId);
    undo->commit(QStringLiteral("Anchor Properties"));
    undo->breakMerge();
    return true;
}

// --------------------------------------------------------------- importing ---

QString textImportFilter()
{
    return QStringLiteral("Text documents (*.txt *.text *.md *.rtf *.docx *.odt);;"
                          "Plain text (*.txt *.text *.md);;Rich Text (*.rtf);;"
                          "Word (*.docx);;OpenDocument Text (*.odt);;All files (*)");
}

// --------------------------------------------------------- DOCX and ODT ---
//
// Both are zipped XML, and `Out::Zip` has read a ZIP's central directory and
// inflated its entries since `P8` put the Canva bridge's `.pptx` import
// through it — so this needed no reader and no dependency, which is what
// section M's note had been waiting on a decision about.
//
// What is read is the **words**, in paragraphs. Not the typography: a
// word-processor's styles, numbering, sections and tables are a model of their
// own, and reading one in properly is a different job from reading the
// manuscript in. The words are what a person importing a manuscript wants;
// the styling they will set here, which is the same bargain the RTF reader
// above strikes and says so.

namespace {

/** The paragraph text of a flat-ish XML document, by local element name.
 *
 *  @a paragraphEnds are the elements that finish a paragraph, @a textRuns the
 *  elements whose character data is text, @a tabs and @a breaks the empty
 *  elements that stand for a tab and a line break. Namespaces are ignored
 *  deliberately: a `.docx` written by Word, by LibreOffice and by Pages all
 *  prefix differently and all mean `w:p`. */
QString xmlParagraphs(const QByteArray &xml, const QSet<QString> &paragraphEnds,
                      const QSet<QString> &textRuns, const QSet<QString> &tabs,
                      const QSet<QString> &breaks, const QString &spaceElement,
                      const QSet<QString> &skip)
{
    QXmlStreamReader reader(xml);
    QStringList paragraphs;
    QString current;
    // A depth and not a flag: ODT's text lives in the paragraph element
    // itself and can be wrapped in any number of `text:span`s, so leaving one
    // span must not stop the rest of the paragraph being read.
    int textDepth = 0;
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            const QString name = reader.name().toString();
            // A whole subtree that is not text: a paragraph's properties, a
            // run's, a table's, a deletion's. DOCX puts its tab *stops* in
            // `w:pPr/w:tabs/w:tab`, which would otherwise read as a tab
            // character in the words.
            if (skip.contains(name)) {
                reader.skipCurrentElement();
                continue;
            }
            if (textRuns.contains(name))
                ++textDepth;
            if (tabs.contains(name))
                current += QLatin1Char('\t');
            else if (breaks.contains(name))
                current += QLatin1Char('\n');
            else if (!spaceElement.isEmpty() && name == spaceElement) {
                // ODT's `<text:s text:c="4"/>` — a run of spaces, which it
                // does not keep as character data.
                const QXmlStreamAttributes attributes = reader.attributes();
                const int count = attributes.hasAttribute(QStringLiteral("text:c"))
                    ? attributes.value(QStringLiteral("text:c")).toInt()
                    : 1;
                current += QString(qBound(1, count, 1000), QLatin1Char(' '));
            }
            continue;
        }
        if (reader.isEndElement()) {
            const QString name = reader.name().toString();
            if (textRuns.contains(name))
                textDepth = qMax(0, textDepth - 1);
            // Not an `else`: in ODT the paragraph element *is* the text
            // element, so the same tag does both.
            if (paragraphEnds.contains(name)) {
                paragraphs.append(current.trimmed());
                current.clear();
                textDepth = 0;
            }
            continue;
        }
        if (reader.isCharacters() && textDepth > 0)
            current += reader.text().toString();
    }
    if (!current.trimmed().isEmpty())
        paragraphs.append(current.trimmed());
    // An empty paragraph in the middle is a blank line the author put there;
    // the trailing ones are the document's own padding and are dropped.
    while (!paragraphs.isEmpty() && paragraphs.last().isEmpty())
        paragraphs.removeLast();
    return paragraphs.join(QLatin1Char('\n'));
}

} // namespace

QString readDocx(const QString &path, QString *error)
{
    QString zipError;
    const QByteArray document = Out::Zip::read(path, QStringLiteral("word/document.xml"));
    if (document.isEmpty()) {
        // Say which of the two it is: a file that is not a ZIP at all and a
        // ZIP with no Word document in it are different mistakes.
        const QStringList names = Out::Zip::names(path, &zipError);
        if (error) {
            *error = !zipError.isEmpty()
                ? zipError
                : (names.isEmpty()
                       ? QStringLiteral("that file is not a Word document")
                       : QStringLiteral("that .docx has no word/document.xml in it"));
        }
        return {};
    }
    if (error)
        error->clear();
    return xmlParagraphs(document, {QStringLiteral("p")}, {QStringLiteral("t")},
                         {QStringLiteral("tab")},
                         {QStringLiteral("br"), QStringLiteral("cr")}, QString(),
                         {QStringLiteral("pPr"), QStringLiteral("rPr"),
                          QStringLiteral("sectPr"), QStringLiteral("tblPr"),
                          QStringLiteral("trPr"), QStringLiteral("tcPr"),
                          QStringLiteral("numPr"), QStringLiteral("tabs"),
                          QStringLiteral("instrText"), QStringLiteral("del")});
}

QString readOdt(const QString &path, QString *error)
{
    QString zipError;
    const QByteArray content = Out::Zip::read(path, QStringLiteral("content.xml"));
    if (content.isEmpty()) {
        const QStringList names = Out::Zip::names(path, &zipError);
        if (error) {
            *error = !zipError.isEmpty()
                ? zipError
                : (names.isEmpty()
                       ? QStringLiteral("that file is not an OpenDocument text document")
                       : QStringLiteral("that .odt has no content.xml in it"));
        }
        return {};
    }
    if (error)
        error->clear();
    // ODT keeps its text as the character data of the paragraph itself rather
    // than of a run inside it, so the paragraph element is also the text
    // element — and a heading is a paragraph.
    return xmlParagraphs(content, {QStringLiteral("p"), QStringLiteral("h")},
                         {QStringLiteral("p"), QStringLiteral("h"), QStringLiteral("span"),
                          QStringLiteral("a")},
                         {QStringLiteral("tab")}, {QStringLiteral("line-break")},
                         // The *local* name: QXmlStreamReader has already
                         // taken the prefix off, and a document written by a
                         // tool that prefixes differently still means this.
                         QStringLiteral("s"),
                         {QStringLiteral("tracked-changes"), QStringLiteral("annotation"),
                          QStringLiteral("automatic-styles"), QStringLiteral("styles")});
}

QString readTextFile(const QString &path, QString *error)
{
    if (path.endsWith(QLatin1String(".docx"), Qt::CaseInsensitive))
        return readDocx(path, error);
    if (path.endsWith(QLatin1String(".odt"), Qt::CaseInsensitive))
        return readOdt(path, error);

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return {};
    }
    const QByteArray bytes = file.readAll();

    if (!path.endsWith(QLatin1String(".rtf"), Qt::CaseInsensitive)
        && !bytes.startsWith("{\\rtf")) {
        // Plain text. UTF-8 if it is valid UTF-8, and the local encoding if
        // it is not — which is what a file written by a Windows word
        // processor a decade ago actually is.
        auto decoder = QStringDecoder(QStringDecoder::Utf8);
        const QString text = decoder.decode(bytes);
        if (!decoder.hasError())
            return text;
        return QString::fromLocal8Bit(bytes);
    }

    // RTF, unwrapped to its text. Not a formatting importer: RTF's groups,
    // control words and destinations are a language of their own, and reading
    // the words out of one is a different job from reading its typography in.
    // The words are what a person importing a manuscript wants; the styling
    // they will set here.
    QString out;
    const QString source = QString::fromLatin1(bytes);
    int depth = 0;
    QVector<bool> skipping;
    bool skip = false;
    for (int i = 0; i < source.size(); ++i) {
        const QChar c = source.at(i);
        if (c == QLatin1Char('{')) {
            skipping.append(skip);
            ++depth;
            continue;
        }
        if (c == QLatin1Char('}')) {
            if (!skipping.isEmpty()) {
                skip = skipping.takeLast();
                --depth;
            }
            continue;
        }
        if (c == QLatin1Char('\\')) {
            // A control word, a control symbol, or an escape.
            if (i + 1 >= source.size())
                break;
            const QChar next = source.at(i + 1);
            if (next == QLatin1Char('\'') && i + 3 < source.size()) {
                // \'xx is a byte in the document's code page.
                const QString hex = source.mid(i + 2, 2);
                bool ok = false;
                const int value = hex.toInt(&ok, 16);
                if (ok && !skip)
                    out.append(QChar(value));
                i += 3;
                continue;
            }
            if (!next.isLetter()) {
                if (!skip && (next == QLatin1Char('\\') || next == QLatin1Char('{')
                              || next == QLatin1Char('}')))
                    out.append(next);
                ++i;
                continue;
            }
            int j = i + 1;
            while (j < source.size() && source.at(j).isLetter())
                ++j;
            const QString word = source.mid(i + 1, j - i - 1);
            // An optional numeric parameter.
            int k = j;
            if (k < source.size() && (source.at(k) == QLatin1Char('-')
                                      || source.at(k).isDigit())) {
                ++k;
                while (k < source.size() && source.at(k).isDigit())
                    ++k;
            }
            if (k < source.size() && source.at(k) == QLatin1Char(' '))
                ++k;
            i = k - 1;

            if (word == QLatin1String("par") || word == QLatin1String("line"))
                out.append(QLatin1Char('\n'));
            else if (word == QLatin1String("tab"))
                out.append(QLatin1Char('\t'));
            else if (word == QLatin1String("emdash"))
                out.append(QChar(0x2014));
            else if (word == QLatin1String("endash"))
                out.append(QChar(0x2013));
            else if (word == QLatin1String("lquote"))
                out.append(QChar(0x2018));
            else if (word == QLatin1String("rquote"))
                out.append(QChar(0x2019));
            else if (word == QLatin1String("ldblquote"))
                out.append(QChar(0x201C));
            else if (word == QLatin1String("rdblquote"))
                out.append(QChar(0x201D));
            else if (word == QLatin1String("fonttbl") || word == QLatin1String("colortbl")
                     || word == QLatin1String("stylesheet")
                     || word == QLatin1String("info") || word == QLatin1String("pict")
                     || word == QLatin1String("header") || word == QLatin1String("footer")
                     || word == QLatin1String("footnote"))
                skip = true; // a destination whose contents are not the text
            continue;
        }
        if (c == QLatin1Char('\n') || c == QLatin1Char('\r'))
            continue; // RTF's own line endings are not the document's
        if (!skip)
            out.append(c);
    }
    Q_UNUSED(depth);
    return out;
}

bool importTextFile(QWidget *parent, CanvasView *canvas)
{
    Doc::Publication *publication = canvas ? canvas->publication() : nullptr;
    if (!publication)
        return false;

    const QString path = QFileDialog::getOpenFileName(parent, QStringLiteral("Import Text"),
                                                      QString(), textImportFilter());
    if (path.isEmpty())
        return false;
    QString error;
    const QString text = readTextFile(path, &error);
    if (text.isEmpty()) {
        QMessageBox::warning(parent, QStringLiteral("Import Text"),
                             error.isEmpty()
                                 ? QStringLiteral("There is no text in that file.")
                                 : QStringLiteral("That file could not be read: %1").arg(error));
        return false;
    }

    TextEditor *editor = canvas->textEditor();
    Doc::UndoStack *undo = canvas->undoStack();
    if (editor && editor->isActive()) {
        editor->insertText(text);
        return true;
    }

    // No caret: the text goes into a new frame inside the page's margins,
    // which is where a manuscript being placed belongs.
    const QRectF margins = publication->setup().marginRect();
    if (undo)
        undo->begin();
    const QString id = publication->addTextFrame(margins);
    const PageObject *frame = publication->object(id);
    if (frame && !frame->storyId.isEmpty()) {
        Text::Story story = *publication->story(frame->storyId);
        story = Text::Story::fromPlainText(story.id, text);
        story.addFrame(id);
        publication->setStory(story);
    }
    if (undo) {
        undo->commit(QStringLiteral("Import Text"));
        undo->breakMerge();
    }
    canvas->setSelection({id});
    // And flow it: a manuscript is longer than one frame, and AutoFlow is
    // what the import is for.
    publication->autoFlow(id, true);
    return true;
}

} // namespace TextDialogs
