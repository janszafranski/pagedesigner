#include "TextFloatBar.h"

#include "../Hints.h"
#include "../IconLoader.h"
#include "../Tokens.h"
#include "../colour/Pipeline.h"
#include "../doc/UndoStack.h"
#include "CanvasView.h"
#include "TextEditor.h"

#include <QActionGroup>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <QtMath>

#include <functional>

namespace {

constexpr const char *kOwner = "Text Bar";

/** One hue of the colour pulldown: what it is called, the letters in it, and
 *  the two strengths of highlight behind them. The reference's ten, in its
 *  order; the values are ours. */
struct Hue
{
    const char *name;
    QColor text;
    QColor pale;   // a highlight dark letters read on
    QColor strong; // a highlight white letters read on
};

const QVector<Hue> &hues()
{
    static const QVector<Hue> list = {
        {"Default", QColor(), QColor(), QColor(0x37, 0x41, 0x4a)},
        {"Grey", QColor(0x78, 0x77, 0x74), QColor(0xe9, 0xe9, 0xe7), QColor(0x8a, 0x8f, 0x94)},
        {"Brown", QColor(0x9f, 0x6b, 0x53), QColor(0xf2, 0xe6, 0xdf), QColor(0xa0, 0x52, 0x3a)},
        {"Orange", QColor(0xd9, 0x73, 0x0d), QColor(0xfb, 0xe9, 0xd7), QColor(0xe0, 0x6a, 0x1b)},
        {"Yellow", QColor(0xc2, 0x8b, 0x00), QColor(0xfb, 0xf3, 0xcf), QColor(0xd9, 0xa4, 0x00)},
        {"Green", QColor(0x3e, 0x8e, 0x5e), QColor(0xdf, 0xf2, 0xe4), QColor(0x2f, 0x9e, 0x55)},
        {"Teal", QColor(0x1f, 0x86, 0x8a), QColor(0xd9, 0xf0, 0xf0), QColor(0x13, 0x8a, 0x8f)},
        {"Blue", QColor(0x2f, 0x6f, 0xd0), QColor(0xdd, 0xe9, 0xfb), QColor(0x2f, 0x6f, 0xd0)},
        {"Purple", QColor(0x8a, 0x55, 0xc9), QColor(0xec, 0xe3, 0xf7), QColor(0x7d, 0x4c, 0xd6)},
        {"Pink", QColor(0xc6, 0x3f, 0x82), QColor(0xf9, 0xe1, 0xec), QColor(0xc9, 0x3a, 0x7d)},
    };
    return list;
}

/** A swatch: @a background behind an "A" in @a letter, or a ring when there is
 *  no background, so the text row reads as letters and the highlight rows as
 *  fills. */
QIcon swatchIcon(const QColor &letter, const QColor &background, const QColor &ring, int side)
{
    const qreal dpr = 2.0;
    QPixmap pixmap(QSize(side, side) * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF box(0.5, 0.5, side - 1.0, side - 1.0);
    p.setPen(QPen(ring, 1.0));
    p.setBrush(background.isValid() ? QBrush(background) : QBrush(Qt::NoBrush));
    p.drawRoundedRect(box, 4, 4);
    if (letter.isValid()) {
        QFont font;
        font.setPixelSize(qRound(side * 0.6));
        font.setBold(false);
        p.setFont(font);
        p.setPen(letter);
        p.drawText(box, Qt::AlignCenter, QStringLiteral("A"));
    }
    return QIcon(pixmap);
}

/** An icon that is a short piece of text — "H1", "T", "…" — in @a colour. */
QIcon glyphIcon(const QString &glyph, const QColor &colour, int side, bool bold = true)
{
    const qreal dpr = 2.0;
    QPixmap pixmap(QSize(side, side) * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::TextAntialiasing);
    QFont font;
    font.setPixelSize(qRound(side * (glyph.size() > 1 ? 0.55 : 0.8)));
    font.setBold(bold);
    p.setFont(font);
    p.setPen(colour);
    p.drawText(QRectF(0, 0, side, side), Qt::AlignCenter, glyph);
    return QIcon(pixmap);
}

QColor themed(const char *token, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(token));
    return c.isValid() ? c : fallback;
}

QString styleGlyph(const QString &style)
{
    if (style.startsWith(QLatin1String("Heading ")))
        return QStringLiteral("H") + style.mid(8);
    if (style == QLatin1String("Code"))
        return QStringLiteral("</>");
    if (style == QLatin1String("Callout"))
        return QStringLiteral("\u2139"); // ℹ, an aside
    if (style == QLatin1String("Quote"))
        return QStringLiteral("\u201d");
    return QStringLiteral("T");
}

/** Put @a name, and whatever it is based on, into @a pub's style sheet from
 *  the defaults when the publication has no style of that name — a file saved
 *  before Heading 4, Code, Callout and Quote were built in. */
void ensureStyle(Doc::Publication *pub, const QString &name)
{
    Text::StyleSheet sheet = pub->textStyles();
    if (sheet.contains(name))
        return;
    const Text::StyleSheet defaults = Text::StyleSheet::withDefaults();
    QStringList chain;
    for (QString at = name; !at.isEmpty() && !sheet.contains(at);) {
        const Text::Style *style = defaults.style(at);
        if (!style || chain.contains(at))
            break;
        chain.prepend(at);
        at = style->basedOn;
    }
    if (chain.isEmpty())
        return;
    for (const QString &each : std::as_const(chain))
        sheet.setStyle(*defaults.style(each));
    pub->setTextStyles(sheet);
}

} // namespace

QStringList TextFloatBar::blockStyles()
{
    return {QStringLiteral("Normal"),    QStringLiteral("Heading 1"), QStringLiteral("Heading 2"),
            QStringLiteral("Heading 3"), QStringLiteral("Heading 4"), QStringLiteral("Code"),
            QStringLiteral("Callout"),   QStringLiteral("Quote")};
}

TextFloatBar::TextFloatBar(CanvasView *canvas)
    : QFrame(canvas->viewport()), m_canvas(canvas)
{
    setObjectName(QStringLiteral("textBar"));
    setAttribute(Qt::WA_StyledBackground);
    setFocusPolicy(Qt::NoFocus);
    auto *row = new QHBoxLayout(this);
    const int pad = Tokens::px(QStringLiteral("space-2"), 4);
    row->setContentsMargins(pad, pad, pad, pad);
    row->setSpacing(Tokens::px(QStringLiteral("space-1"), 2));

    // Labels are the window's own control names, so the hints are the ones
    // the context toolbar's controls of the same name carry.
    addMenu(QStringLiteral("style"), addButton(QStringLiteral("style"), QStringLiteral("Style"), {}));
    auto *rule = new QFrame(this);
    rule->setObjectName(QStringLiteral("textBarRule"));
    rule->setFrameShape(QFrame::VLine);
    row->addWidget(rule);
    addButton(QStringLiteral("bold"), QStringLiteral("Bold"), QStringLiteral("text-bold"));
    addButton(QStringLiteral("italic"), QStringLiteral("Italic"), QStringLiteral("text-italic"));
    addButton(QStringLiteral("underline"), QStringLiteral("Underline"),
              QStringLiteral("text-underline"));
    addButton(QStringLiteral("strikethrough"), QStringLiteral("Strikethrough"),
              QStringLiteral("text-strikethrough"));
    addMenu(QStringLiteral("colour"),
            addButton(QStringLiteral("colour"), QStringLiteral("Text Colour"), {}));
    addMenu(QStringLiteral("align"),
            addButton(QStringLiteral("align"), QStringLiteral("Align"), QStringLiteral("text-left")));
    auto *rule2 = new QFrame(this);
    rule2->setObjectName(QStringLiteral("textBarRule"));
    rule2->setFrameShape(QFrame::VLine);
    row->addWidget(rule2);
    addMenu(QStringLiteral("more"),
            addButton(QStringLiteral("more"), QStringLiteral("More Text Commands"), {}));

    for (const QString &key : {QStringLiteral("bold"), QStringLiteral("italic"),
                               QStringLiteral("underline"), QStringLiteral("strikethrough")}) {
        QToolButton *b = m_buttons.value(key);
        b->setCheckable(true);
        connect(b, &QToolButton::clicked, this, [this, key] { toggleChar(key); });
    }

    m_hoverOpen.setSingleShot(true);
    m_hoverOpen.setInterval(kHoverOpenMs);
    connect(&m_hoverOpen, &QTimer::timeout, this, [this] {
        if (!m_hoverKey.isEmpty())
            openHover(m_hoverKey);
    });
    m_hoverClose.setSingleShot(true);
    m_hoverClose.setInterval(kHoverCloseMs);
    connect(&m_hoverClose, &QTimer::timeout, this, [this] {
        if (m_openMenu)
            m_openMenu->close();
    });

    buildStyleMenu();
    buildColourMenu();
    buildAlignMenu();
    buildMoreMenu();
    paintIcons();
    hide();

    TextEditor *text = canvas->textEditor();
    connect(text, &TextEditor::changed, this, &TextFloatBar::refresh);
    connect(canvas, &CanvasView::textEditingChanged, this, &TextFloatBar::refresh);
    connect(canvas, &CanvasView::pointerReleased, this, &TextFloatBar::refresh);
    connect(canvas, &CanvasView::viewChanged, this, &TextFloatBar::refresh);
}

QToolButton *TextFloatBar::addButton(const QString &key, const QString &label,
                                     const QString &icon)
{
    auto *b = new QToolButton(this);
    b->setObjectName(QStringLiteral("textBar:") + key);
    b->setAutoRaise(true);
    // Never the focus: the caret stays in the story, so typing carries on
    // straight after a click on the bar.
    b->setFocusPolicy(Qt::NoFocus);
    const int side = Tokens::px(QStringLiteral("icon"), 16);
    b->setIconSize(QSize(side, side));
    if (!icon.isEmpty())
        b->setIcon(Icons::icon(icon));
    Hints::seat(b, label, Hints::tipFor(label));
    layout()->addWidget(b);
    m_buttons.insert(key, b);
    return b;
}

QMenu *TextFloatBar::addMenu(const QString &key, QToolButton *button)
{
    auto *menu = new QMenu(button);
    menu->setObjectName(QStringLiteral("textBar:%1Menu").arg(key));
    Hints::showOnHover(menu);
    button->setMenu(menu);
    button->setPopupMode(QToolButton::InstantPopup);
    m_menus.insert(key, menu);
    // JAN-1150: the pulldowns open on hover. The button says when the pointer
    // arrives; the menu, which has the pointer to itself while it is open,
    // says where it goes next.
    button->setProperty("textBarMenu", key);
    button->installEventFilter(this);
    menu->installEventFilter(this);
    connect(menu, &QMenu::aboutToShow, this, [this, menu] {
        m_openMenu = menu;
        m_hoverClose.stop();
    });
    connect(menu, &QMenu::aboutToHide, this, [this, menu, button] {
        if (m_openMenu == menu)
            m_openMenu = nullptr;
        button->setDown(false);
        m_hoverClose.stop();
    });
    return menu;
}

void TextFloatBar::buildStyleMenu()
{
    QMenu *menu = m_menus.value(QStringLiteral("style"));
    auto *group = new QActionGroup(menu);
    for (const QString &style : blockStyles()) {
        // The reference puts Callout and Quote under a rule of their own.
        if (style == QLatin1String("Callout"))
            menu->addSeparator();
        QAction *a = menu->addAction(style);
        a->setObjectName(QStringLiteral("textBar:style:") + style);
        a->setCheckable(true);
        a->setActionGroup(group);
        a->setToolTip(Hints::forMenuItem(QLatin1String(kOwner), style));
        connect(a, &QAction::triggered, this, [this, style] { applyStyle(style); });
    }
    connect(menu, &QMenu::aboutToShow, this, [this, menu] {
        TextEditor *t = m_canvas->textEditor();
        const QString now = t ? t->shownParagraphStyle() : QString();
        for (QAction *a : menu->actions())
            if (a->isCheckable())
                a->setChecked(a->text() == now);
    });
}

void TextFloatBar::buildColourMenu()
{
    QMenu *menu = m_menus.value(QStringLiteral("colour"));
    auto *panel = new QWidget(menu);
    panel->setObjectName(QStringLiteral("textBar:colourPanel"));
    auto *column = new QVBoxLayout(panel);
    const int pad = Tokens::px(QStringLiteral("space-3"), 8);
    column->setContentsMargins(pad, pad, pad, pad);
    column->setSpacing(Tokens::px(QStringLiteral("space-2"), 4));
    const int side = 24;

    const auto heading = [&](const QString &text) {
        auto *l = new QLabel(text, panel);
        l->setObjectName(QStringLiteral("textBarColourHeading"));
        column->addWidget(l);
        return l;
    };
    QGridLayout *grid = nullptr;
    const auto newGrid = [&] {
        grid = new QGridLayout;
        grid->setSpacing(Tokens::px(QStringLiteral("space-2"), 4));
        column->addLayout(grid);
    };
    // By value throughout: the palette row below is rebuilt from it every
    // time the menu opens, long after this function has returned.
    const auto swatch = [this, panel, menu, side](QGridLayout *into, const QString &key, int r,
                                                  int c, const QString &tip,
                                                  const std::function<void()> &run) {
        auto *b = new QToolButton(panel);
        b->setObjectName(QStringLiteral("textBar:colour:") + key);
        b->setAutoRaise(true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setFixedSize(side + 4, side + 4);
        b->setIconSize(QSize(side, side));
        b->setToolTip(tip);
        connect(b, &QToolButton::clicked, this, [menu, run] {
            menu->close();
            run();
        });
        into->addWidget(b, r, c);
        return b;
    };

    // PAGE calls the background behind letters their highlight, so the
    // second heading is the Character panel's word rather than the
    // reference's.
    heading(QStringLiteral("Text Colour"));
    newGrid();
    for (int i = 0; i < hues().size(); ++i) {
        const Hue &hue = hues().at(i);
        swatch(grid, QStringLiteral("text:%1").arg(i), 0, i,
               QStringLiteral("%1 letters").arg(QLatin1String(hue.name)), [this, i] {
                   const Hue &h = hues().at(i);
                   const Ink::Colour colour = h.text.isValid() ? Ink::Colour::fromQColor(h.text)
                                                               : Ink::Colour::defaultInk();
                   applyColours(&colour, nullptr, QStringLiteral("Text Colour"));
               });
    }
    heading(QStringLiteral("Highlight"));
    newGrid();
    for (int row = 0; row < 2; ++row) {
        for (int i = 0; i < hues().size(); ++i) {
            const Hue &hue = hues().at(i);
            const bool none = row == 0 && i == 0;
            swatch(grid, QStringLiteral("highlight:%1:%2").arg(row).arg(i), row, i,
                   none ? QStringLiteral("No highlight")
                        : QStringLiteral("%1 highlight%2")
                                  .arg(QLatin1String(hue.name),
                                       row == 0 ? QString() : QStringLiteral(", strong")),
                   [this, row, i, none] {
                       const Hue &h = hues().at(i);
                       const Ink::Colour colour = none
                               ? Ink::Colour::none()
                               : Ink::Colour::fromQColor(row == 0 ? h.pale : h.strong);
                       applyColours(nullptr, &colour, QStringLiteral("Highlight"));
                   });
        }
    }
    heading(QStringLiteral("Recommended"));
    newGrid();
    for (int row = 0; row < 2; ++row) {
        for (int i = 0; i < hues().size(); ++i) {
            const Hue &hue = hues().at(i);
            if (row == 0 && i == 0)
                continue; // default letters on no highlight is the text row's first
            swatch(grid, QStringLiteral("pair:%1:%2").arg(row).arg(i), row, i,
                   row == 0 ? QStringLiteral("%1 letters on %1 highlight")
                                      .arg(QLatin1String(hue.name))
                            : QStringLiteral("White letters on strong %1 highlight")
                                      .arg(QLatin1String(hue.name)),
                   [this, row, i] {
                       const Hue &h = hues().at(i);
                       const Ink::Colour letters = row == 0
                               ? Ink::Colour::fromQColor(h.text)
                               : Ink::Colour::fromQColor(Qt::white);
                       const Ink::Colour behind = Ink::Colour::fromQColor(row == 0 ? h.pale
                                                                                   : h.strong);
                       applyColours(&letters, &behind, QStringLiteral("Text Colour"));
                   });
        }
    }
    // The publication's own swatches, when it has any: a colour somebody has
    // already chosen for this job is likelier to be wanted than any of ours.
    QLabel *ownHeading = heading(QStringLiteral("Publication Swatches"));
    newGrid();
    QGridLayout *own = grid;
    column->addStretch();

    auto *action = new QWidgetAction(menu);
    action->setObjectName(QStringLiteral("textBar:colourPanelAction"));
    action->setText(QStringLiteral("Colours"));
    action->setToolTip(Hints::forMenuItem(QLatin1String(kOwner), QStringLiteral("Colours")));
    action->setDefaultWidget(panel);
    menu->addAction(action);

    connect(menu, &QMenu::aboutToShow, this, [this, own, ownHeading, swatch, side] {
        // Rebuilt each time: the palette is the publication's and changes.
        while (QLayoutItem *item = own->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        Doc::Publication *pub = m_canvas->publication();
        int n = 0;
        if (pub) {
            const Ink::Context context = pub->inkContext();
            for (const Ink::Swatch &s : pub->palette().swatches()) {
                if (n >= 20)
                    break;
                const Ink::Colour colour = s.colour;
                const QColor shown = Ink::display(colour, context);
                const int index = n++;
                const QString name = s.name.isEmpty() ? shown.name() : s.name;
                QToolButton *b = swatch(own, QStringLiteral("swatch:%1").arg(index), index / 10,
                                        index % 10, QStringLiteral("%1 letters").arg(name),
                                        [this, colour] {
                                            applyColours(&colour, nullptr,
                                                         QStringLiteral("Text Colour"));
                                        });
                b->setIcon(swatchIcon(shown, QColor(),
                                      themed("border-hard", palette().color(QPalette::Mid)),
                                      side));
            }
        }
        ownHeading->setVisible(n > 0);
        paintIcons();
    });
}

void TextFloatBar::buildAlignMenu()
{
    QMenu *menu = m_menus.value(QStringLiteral("align"));
    auto *group = new QActionGroup(menu);
    struct Stop { const char *label; const char *icon; Text::Align align; };
    // PAGE spells it Centre, and has the Justify the reference does not.
    static const Stop stops[] = {
        {"Left", "text-left", Text::Align::Left},
        {"Centre", "text-centre", Text::Align::Centre},
        {"Right", "text-right", Text::Align::Right},
        {"Justify", "text-justify", Text::Align::Justify},
    };
    for (const Stop &stop : stops) {
        const QString label = QString::fromLatin1(stop.label);
        QAction *a = menu->addAction(Icons::icon(QString::fromLatin1(stop.icon)), label);
        a->setObjectName(QStringLiteral("textBar:align:") + label);
        a->setCheckable(true);
        a->setActionGroup(group);
        a->setToolTip(Hints::forMenuItem(QLatin1String(kOwner), label));
        const Text::Align align = stop.align;
        connect(a, &QAction::triggered, this, [this, align] {
            TextEditor *t = m_canvas->textEditor();
            if (!t || !t->isActive())
                return;
            Text::ParaFormat format;
            format.align = align;
            t->applyParaFormat(format, QStringLiteral("Alignment"));
        });
    }
    menu->addSeparator();
    for (const char *label : {"Increase Indent", "Decrease Indent"}) {
        const QString text = QString::fromLatin1(label);
        const bool increase = text.startsWith(QLatin1String("Increase"));
        QAction *a = menu->addAction(
                Icons::icon(increase ? QStringLiteral("text-increase-indent")
                                     : QStringLiteral("text-decrease-indent")),
                text);
        a->setObjectName(QStringLiteral("textBar:align:") + text);
        a->setToolTip(Hints::forMenuItem(QLatin1String(kOwner), text));
        // The same step and the same undo entry as §9.12's two buttons.
        connect(a, &QAction::triggered, this, [this, increase] {
            TextEditor *t = m_canvas->textEditor();
            if (!t || !t->isActive())
                return;
            Text::ParaFormat format;
            format.indentLeft = qMax(0.0, t->resolvedParaFormat().indentLeft
                                                  + (increase ? 18.0 : -18.0));
            t->applyParaFormat(format, QStringLiteral("Indent"));
        });
    }
    connect(menu, &QMenu::aboutToShow, this, [this, menu] {
        TextEditor *t = m_canvas->textEditor();
        if (!t)
            return;
        const Text::Align now = t->resolvedParaFormat().align;
        for (QAction *a : menu->actions()) {
            if (!a->isCheckable())
                continue;
            const QString label = a->text();
            a->setChecked((label == QLatin1String("Left") && now == Text::Align::Left)
                          || (label == QLatin1String("Centre") && now == Text::Align::Centre)
                          || (label == QLatin1String("Right") && now == Text::Align::Right)
                          || (label == QLatin1String("Justify") && Text::isJustified(now)));
        }
    });
}

void TextFloatBar::buildMoreMenu()
{
    QMenu *menu = m_menus.value(QStringLiteral("more"));
    const auto item = [this](QMenu *into, const QString &key, const QString &label,
                             const QString &icon, const std::function<void(TextEditor *)> &run) {
        QAction *a = icon.isEmpty() ? into->addAction(label)
                                    : into->addAction(Icons::icon(icon), label);
        a->setObjectName(QStringLiteral("textBar:more:") + key);
        a->setToolTip(Hints::forMenuItem(QLatin1String(kOwner), label));
        connect(a, &QAction::triggered, this, [this, run] {
            TextEditor *t = m_canvas->textEditor();
            if (t && t->isActive())
                run(t);
        });
        return a;
    };

    QMenu *lists = menu->addMenu(Icons::icon(QStringLiteral("text-bullets")),
                                 QStringLiteral("Lists"));
    lists->setObjectName(QStringLiteral("textBar:listsMenu"));
    lists->menuAction()->setObjectName(QStringLiteral("textBar:more:lists"));
    lists->menuAction()->setToolTip(Hints::forMenuItem(QLatin1String(kOwner),
                                                       QStringLiteral("Lists")));
    Hints::showOnHover(lists);
    item(lists, QStringLiteral("bullets"), QStringLiteral("Bulleted List"),
         QStringLiteral("text-bullets"), [](TextEditor *t) { t->setList(Text::ListKind::Bullet); });
    item(lists, QStringLiteral("numbers"), QStringLiteral("Numbered List"),
         QStringLiteral("text-numbering"),
         [](TextEditor *t) { t->setList(Text::ListKind::Number); });
    item(lists, QStringLiteral("no-list"), QStringLiteral("No List"), {},
         [](TextEditor *t) { t->setList(Text::ListKind::None); });

    // Mark as Code is PAGE's Monospace character style: the letters in the
    // mono face, kerning off, and Clear Formatting takes it away again.
    QAction *code = item(menu, QStringLiteral("code"), QStringLiteral("Mark as Code"), {},
                         [](TextEditor *t) {
                             const bool on = t->shownCharFormat().charStyle.value_or(QString())
                                     == QLatin1String("Monospace");
                             t->setCharacterStyle(on ? QString() : QStringLiteral("Monospace"));
                         });
    code->setCheckable(true);
    menu->addSeparator();
    item(menu, QStringLiteral("clear"), QStringLiteral("Clear Formatting"),
         QStringLiteral("text-clear-formatting"), [](TextEditor *t) { t->clearFormatting(); });

    QMenu *colours = menu->addMenu(QStringLiteral("Colour"));
    colours->setObjectName(QStringLiteral("textBar:coloursMenu"));
    colours->menuAction()->setObjectName(QStringLiteral("textBar:more:colour"));
    colours->menuAction()->setToolTip(Hints::forMenuItem(QLatin1String(kOwner),
                                                         QStringLiteral("Colour")));
    Hints::showOnHover(colours);
    for (int i = 0; i < hues().size(); ++i) {
        const QString name = QString::fromLatin1(hues().at(i).name);
        QAction *a = colours->addAction(name);
        a->setObjectName(QStringLiteral("textBar:more:colour:") + name);
        a->setToolTip(QStringLiteral("Set the selected letters in %1").arg(name.toLower()));
        connect(a, &QAction::triggered, this, [this, i] {
            const Hue &h = hues().at(i);
            const Ink::Colour colour = h.text.isValid() ? Ink::Colour::fromQColor(h.text)
                                                        : Ink::Colour::defaultInk();
            applyColours(&colour, nullptr, QStringLiteral("Text Colour"));
        });
    }
    menu->addSeparator();
    item(menu, QStringLiteral("insert-above"), QStringLiteral("Insert Above"), {},
         [](TextEditor *t) { t->insertParagraph(true); });
    item(menu, QStringLiteral("insert-below"), QStringLiteral("Insert Below"), {},
         [](TextEditor *t) { t->insertParagraph(false); });
    item(menu, QStringLiteral("copy"), QStringLiteral("Copy"), QStringLiteral("std-copy"),
         [](TextEditor *t) { t->copy(); });
    item(menu, QStringLiteral("delete"), QStringLiteral("Delete"), QStringLiteral("act-delete"),
         [](TextEditor *t) { t->deleteSelection(); });

    connect(menu, &QMenu::aboutToShow, this, [this, code] {
        TextEditor *t = m_canvas->textEditor();
        code->setChecked(t && t->shownCharFormat().charStyle.value_or(QString())
                                      == QLatin1String("Monospace"));
    });
}

void TextFloatBar::paintIcons()
{
    // Painted from the theme's tokens rather than loaded, so they follow light
    // and dark with everything else on the bar. Not the widget palette: the
    // stylesheet that themes the bar does not change it.
    const QColor ink = themed("text", palette().color(QPalette::ButtonText));
    const QColor ring = themed("border-hard", palette().color(QPalette::Mid));
    const int side = Tokens::px(QStringLiteral("icon"), 16);
    if (QToolButton *b = m_buttons.value(QStringLiteral("more")))
        b->setIcon(glyphIcon(QStringLiteral("\u22ef"), ink, side));

    TextEditor *t = m_canvas->textEditor();
    const bool editing = t && t->isActive();
    if (QToolButton *b = m_buttons.value(QStringLiteral("style")))
        b->setIcon(glyphIcon(styleGlyph(editing ? t->shownParagraphStyle() : QString()), ink,
                             side));
    if (QToolButton *b = m_buttons.value(QStringLiteral("colour"))) {
        QColor letters = ink;
        QColor behind;
        if (editing && m_canvas->publication()) {
            const Text::ResolvedChar shown = t->resolvedCharFormat();
            const Ink::Context context = m_canvas->publication()->inkContext();
            if (shown.colour != Ink::Colour::defaultInk())
                letters = Ink::display(shown.colour, context);
            if (shown.highlight.isSet())
                behind = Ink::display(shown.highlight, context);
        }
        b->setIcon(swatchIcon(letters, behind, ring, side));
    }

    if (QMenu *menu = m_menus.value(QStringLiteral("style"))) {
        const QColor menuInk = ink;
        for (QAction *a : menu->actions())
            if (!a->isSeparator())
                a->setIcon(glyphIcon(styleGlyph(a->text()), menuInk, side));
    }

    QMenu *colour = m_menus.value(QStringLiteral("colour"));
    if (!colour)
        return;
    const QColor menuInk = ink;
    const QColor menuRing = ring;
    const int swatchSide = 24;
    for (int i = 0; i < hues().size(); ++i) {
        const Hue &hue = hues().at(i);
        const QColor letters = hue.text.isValid() ? hue.text : menuInk;
        if (auto *b = colour->findChild<QToolButton *>(QStringLiteral("textBar:colour:text:%1").arg(i)))
            b->setIcon(swatchIcon(letters, QColor(), menuRing, swatchSide));
        for (int row = 0; row < 2; ++row) {
            if (auto *b = colour->findChild<QToolButton *>(
                        QStringLiteral("textBar:colour:highlight:%1:%2").arg(row).arg(i))) {
                const QColor fill = row == 0 ? hue.pale : hue.strong;
                b->setIcon(swatchIcon(QColor(), fill, menuRing, swatchSide));
            }
            if (auto *b = colour->findChild<QToolButton *>(
                        QStringLiteral("textBar:colour:pair:%1:%2").arg(row).arg(i))) {
                b->setIcon(row == 0 ? swatchIcon(hue.text, hue.pale, menuRing, swatchSide)
                                    : swatchIcon(Qt::white, hue.strong, menuRing, swatchSide));
            }
        }
    }
}

void TextFloatBar::openHover(const QString &key)
{
    QMenu *menu = m_menus.value(key);
    QToolButton *button = m_buttons.value(key);
    if (!menu || !button || !isVisible())
        return;
    if (m_openMenu == menu && menu->isVisible())
        return;
    if (m_openMenu)
        m_openMenu->close();
    button->setDown(true);
    menu->popup(button->mapToGlobal(QPoint(0, button->height())));
}

QString TextFloatBar::menuKeyAt(const QPoint &global) const
{
    for (auto it = m_menus.cbegin(); it != m_menus.cend(); ++it) {
        const QToolButton *b = m_buttons.value(it.key());
        if (b && b->isVisible() && b->rect().contains(b->mapFromGlobal(global)))
            return it.key();
    }
    return {};
}

bool TextFloatBar::eventFilter(QObject *watched, QEvent *event)
{
    if (auto *button = qobject_cast<QToolButton *>(watched)) {
        const QString key = button->property("textBarMenu").toString();
        if (event->type() == QEvent::Enter && !key.isEmpty()) {
            m_hoverKey = key;
            m_hoverClose.stop();
            m_hoverOpen.start();
        } else if (event->type() == QEvent::Leave && m_hoverKey == key) {
            m_hoverKey.clear();
            m_hoverOpen.stop();
        }
        return QFrame::eventFilter(watched, event);
    }
    auto *menu = qobject_cast<QMenu *>(watched);
    if (!menu || menu != m_openMenu)
        return QFrame::eventFilter(watched, event);
    switch (event->type()) {
    case QEvent::MouseMove: {
        // While a pulldown is open it is sent every move, wherever the pointer
        // is in the window — which is what lets it follow the pointer along
        // the bar and notice it going away.
        const QPoint global = static_cast<QMouseEvent *>(event)->globalPosition().toPoint();
        const bool onBar = rect().contains(mapFromGlobal(global));
        if (menu->geometry().contains(global) || onBar) {
            m_hoverClose.stop();
            const QString key = menuKeyAt(global);
            if (!key.isEmpty() && m_menus.value(key) != menu) {
                m_hoverKey = key;
                // Queued: this menu is still delivering the move.
                QMetaObject::invokeMethod(this, [this, key] { openHover(key); },
                                          Qt::QueuedConnection);
            }
        } else if (!m_hoverClose.isActive()) {
            m_hoverClose.start();
        }
        break;
    }
    case QEvent::Enter:
        m_hoverClose.stop();
        break;
    case QEvent::Leave:
        if (!m_hoverClose.isActive())
            m_hoverClose.start();
        break;
    default:
        break;
    }
    return QFrame::eventFilter(watched, event);
}

bool TextFloatBar::event(QEvent *event)
{
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)
        paintIcons();
    return QFrame::event(event);
}

void TextFloatBar::refresh()
{
    TextEditor *t = m_canvas->textEditor();
    const bool wanted = t && t->isActive() && t->hasSelection() && m_canvas->publication()
            && !m_canvas->textSelectionOnScreen().isEmpty();
    if (!wanted) {
        hide();
        return;
    }
    const Text::ResolvedChar shown = t->resolvedCharFormat();
    m_buttons.value(QStringLiteral("bold"))->setChecked(shown.bold);
    m_buttons.value(QStringLiteral("italic"))->setChecked(shown.italic);
    m_buttons.value(QStringLiteral("underline"))->setChecked(shown.underline);
    m_buttons.value(QStringLiteral("strikethrough"))->setChecked(shown.strikethrough);
    const Text::Align align = t->resolvedParaFormat().align;
    m_buttons.value(QStringLiteral("align"))
            ->setIcon(Icons::icon(align == Text::Align::Centre  ? QStringLiteral("text-centre")
                                  : align == Text::Align::Right ? QStringLiteral("text-right")
                                  : Text::isJustified(align)    ? QStringLiteral("text-justify")
                                                                : QStringLiteral("text-left")));
    paintIcons();
    place();
    show();
    raise();
}

void TextFloatBar::place()
{
    const QVector<QRectF> rects = m_canvas->textSelectionOnScreen();
    QRectF selection;
    for (const QRectF &r : rects)
        selection = selection.isNull() ? r : selection.united(r);
    adjustSize();
    const QRect area = parentWidget()->rect();
    const int gap = Tokens::px(QStringLiteral("space-3"), 8);
    // Above the selection, starting where it starts — the reference's place.
    // Below it when the top of the view is in the way, so it never covers the
    // letters it is about.
    int y = qFloor(selection.top()) - height() - gap;
    if (y < area.top())
        y = qCeil(selection.bottom()) + gap;
    if (y + height() > area.bottom())
        y = qMax(area.top(), qFloor(selection.top()) - height() - gap);
    int x = qFloor(selection.left());
    x = qBound(area.left(), x, qMax(area.left(), area.right() - width()));
    // JAN-1150: and clear of the turn knob, which a text tool now shows just
    // above the box — over it when there is room, under the selection when
    // there is not.
    if (m_canvas->showsTurnHandle()) {
        const QPointF knob = m_canvas->toViewport(m_canvas->turnKnob());
        // The knob's own radius and a couple of pixels (CanvasTools.cpp).
        const double reach = Tokens::px(QStringLiteral("handle"), 7) + 3.0;
        const QRectF keepClear(knob - QPointF(reach, reach), knob + QPointF(reach, reach));
        if (keepClear.intersects(QRectF(x, y, width(), height()))) {
            const int above = qFloor(keepClear.top()) - height();
            y = above >= area.top() ? above : qCeil(selection.bottom()) + gap;
        }
    }
    move(x, y);
}

void TextFloatBar::toggleChar(const QString &key)
{
    TextEditor *t = m_canvas->textEditor();
    if (!t || !t->isActive())
        return;
    const Text::ResolvedChar shown = t->resolvedCharFormat();
    Text::CharFormat format;
    QString what;
    if (key == QLatin1String("bold")) {
        format.bold = !shown.bold;
        what = QStringLiteral("Bold");
    } else if (key == QLatin1String("italic")) {
        format.italic = !shown.italic;
        what = QStringLiteral("Italic");
    } else if (key == QLatin1String("underline")) {
        format.underline = !shown.underline;
        what = QStringLiteral("Underline");
    } else {
        format.strikethrough = !shown.strikethrough;
        what = QStringLiteral("Strikethrough");
    }
    t->applyCharFormat(format, what);
}

void TextFloatBar::applyStyle(const QString &style)
{
    TextEditor *t = m_canvas->textEditor();
    Doc::Publication *pub = m_canvas->publication();
    Doc::UndoStack *undo = m_canvas->undoStack();
    if (!t || !t->isActive() || !pub)
        return;
    // One undo entry for both halves: a style the file did not have yet, and
    // the paragraphs set in it.
    if (undo)
        undo->begin();
    ensureStyle(pub, style);
    t->setParagraphStyle(style);
    if (undo)
        undo->commit(QStringLiteral("Apply Paragraph Style"));
}

void TextFloatBar::applyColours(const Ink::Colour *text, const Ink::Colour *highlight,
                                const QString &what)
{
    TextEditor *t = m_canvas->textEditor();
    if (!t || !t->isActive())
        return;
    Text::CharFormat format;
    if (text)
        format.colour = *text;
    if (highlight)
        format.highlight = *highlight;
    t->applyCharFormat(format, what);
}
