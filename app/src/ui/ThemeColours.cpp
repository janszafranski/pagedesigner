#include "ThemeColours.h"

#include "../app/Options.h"
#include "../doc/Publication.h"
#include "TemplateList.h"

#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QVBoxLayout>

namespace {

/** A colour as the scheme stores it. CMYK, the way the presets are, because
 *  this is a print application: an RGB colour in every text frame of a CMYK
 *  job would be a preflight warning per frame. The conversion is the same
 *  one `Ink::presetSchemes()` uses, so a company colour separates exactly as
 *  a preset of the same screen colour would. */
Ink::Colour stored(const QColor &c)
{
    const double rgb[3] = {c.redF(), c.greenF(), c.blueF()};
    double cmyk[4];
    Ink::rgbToCmyk(rgb, cmyk);
    return Ink::Colour::cmyk(cmyk[0], cmyk[1], cmyk[2], cmyk[3]);
}

QColor shown(const Ink::Colour &c)
{
    return c.isSet() ? c.rgbApproximation() : QColor();
}

QIcon swatch(const QColor &c)
{
    QPixmap pixmap(28, 18);
    pixmap.fill(c.isValid() ? c : QColor(Qt::transparent));
    QPainter p(&pixmap);
    p.setPen(QColor(0, 0, 0, 90));
    p.drawRect(0, 0, 27, 17);
    return QIcon(pixmap);
}

} // namespace

QString ThemeColoursEditor::slotRole(int number)
{
    // The presets' own recipe (`Ink::schemeFromHue`), said as what each colour
    // ends up doing in a template, which is the only meaning a slot number has.
    switch (number) {
    case 1:
        return QStringLiteral("Dark — text and headings");
    case 2:
        return QStringLiteral("Main — your brand colour");
    case 3:
        return QStringLiteral("Light — backgrounds and panels");
    case 4:
        return QStringLiteral("Contrast — highlights");
    case 5:
        return QStringLiteral("Accent — rules and details");
    default:
        return {};
    }
}

ThemeColoursEditor::ThemeColoursEditor(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("themeColoursEditor"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    auto *blurb = new QLabel(
        QStringLiteral("Your company's colours, set once. Every new publication starts in "
                       "them — a blank one, and any template you start from, unless you pick "
                       "another Theme for it. Format ▸ Colour Schemes can still change one "
                       "publication afterwards."),
        this);
    blurb->setWordWrap(true);
    layout->addWidget(blurb);

    auto *form = new QFormLayout;
    m_name = new QLineEdit(this);
    m_name->setObjectName(QStringLiteral("themeColoursName"));
    m_name->setPlaceholderText(QStringLiteral("Your company's name"));
    form->addRow(QStringLiteral("Name"), m_name);

    m_startFrom = new QComboBox(this);
    m_startFrom->setObjectName(QStringLiteral("themeColoursStartFrom"));
    m_startFrom->addItem(QStringLiteral("Choose one to start from…"), QString());
    for (const Ink::Scheme &preset : Ink::presetSchemes())
        m_startFrom->addItem(preset.name, preset.id);
    m_startFrom->setToolTip(
        QStringLiteral("Fills the five colours from one of the ready-made schemes, so you "
                       "only change the ones that are yours."));
    form->addRow(QStringLiteral("Start from"), m_startFrom);

    // Hex, because that is how a company's colours are written down: on the
    // brand sheet, in the website's CSS, in the logo file.
    const auto *hexOnly = new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("#?[0-9A-Fa-f]{0,6}")), this);
    for (int i = 0; i < Ink::Scheme::Slots; ++i) {
        const int number = i + 1;
        auto *row = new QHBoxLayout;
        m_swatch[i] = new QPushButton(this);
        m_swatch[i]->setObjectName(QStringLiteral("themeColoursSwatch%1").arg(number));
        m_swatch[i]->setIconSize(QSize(28, 18));
        m_swatch[i]->setToolTip(QStringLiteral("Pick colour %1").arg(number));
        m_hex[i] = new QLineEdit(this);
        m_hex[i]->setObjectName(QStringLiteral("themeColoursHex%1").arg(number));
        m_hex[i]->setValidator(hexOnly);
        m_hex[i]->setPlaceholderText(QStringLiteral("#RRGGBB"));
        m_hex[i]->setMaximumWidth(110);
        row->addWidget(m_swatch[i]);
        row->addWidget(m_hex[i]);
        row->addStretch(1);
        form->addRow(slotRole(number), row);

        connect(m_swatch[i], &QPushButton::clicked, this, [this, number] {
            const QColor now = shown(m_work.colourFor(number));
            const QColor chosen = QColorDialog::getColor(
                now.isValid() ? now : QColor(Qt::white), this, slotRole(number));
            if (chosen.isValid())
                setSlot(number, chosen);
        });
        connect(m_hex[i], &QLineEdit::editingFinished, this, [this, number, i] {
            QString text = m_hex[i]->text().trimmed();
            if (!text.startsWith(QLatin1Char('#')))
                text.prepend(QLatin1Char('#'));
            const QColor typed(text);
            if (text.size() == 7 && typed.isValid())
                setSlot(number, typed);
            else
                refresh();
        });
    }
    layout->addLayout(form);

    // The five as a strip, which is how the Colour Schemes panel shows a
    // scheme — so the one he made looks like the ones he can choose from.
    m_strip = new QLabel(this);
    m_strip->setObjectName(QStringLiteral("themeColoursStrip"));
    m_strip->setFixedHeight(28);
    layout->addWidget(m_strip);

    auto *buttons = new QHBoxLayout;
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("themeColoursStatus"));
    m_status->setWordWrap(true);
    buttons->addWidget(m_status, 1);
    m_remove = new QPushButton(QStringLiteral("Remove"), this);
    m_remove->setObjectName(QStringLiteral("themeColoursRemove"));
    m_remove->setToolTip(QStringLiteral("Forget the company colours. New publications go back "
                                        "to each template's own."));
    buttons->addWidget(m_remove);
    m_save = new QPushButton(QStringLiteral("Save Theme Colours"), this);
    m_save->setObjectName(QStringLiteral("themeColoursSave"));
    buttons->addWidget(m_save);
    layout->addLayout(buttons);
    layout->addStretch(1);

    connect(m_startFrom, &QComboBox::activated, this, [this] {
        const Ink::Scheme preset = Ink::presetScheme(m_startFrom->currentData().toString());
        if (preset.isEmpty())
            return;
        for (int n = 1; n <= Ink::Scheme::Slots; ++n)
            m_work.setColourFor(n, preset.colourFor(n));
        m_startFrom->setCurrentIndex(0);
        refresh();
    });
    connect(m_save, &QPushButton::clicked, this, &ThemeColoursEditor::save);
    connect(m_remove, &QPushButton::clicked, this, &ThemeColoursEditor::remove);

    setScheme(App::preferences().companyScheme);
}

void ThemeColoursEditor::setScheme(const Ink::Scheme &scheme)
{
    m_work = scheme;
    m_name->setText(scheme.name);
    refresh();
}

void ThemeColoursEditor::setSlot(int number, const QColor &colour)
{
    m_work.setColourFor(number, stored(colour));
    refresh();
}

void ThemeColoursEditor::refresh()
{
    QPixmap strip(Ink::Scheme::Slots * 48, 24);
    strip.fill(Qt::transparent);
    QPainter p(&strip);
    for (int i = 0; i < Ink::Scheme::Slots; ++i) {
        const QColor c = shown(m_work.colourFor(i + 1));
        m_swatch[i]->setIcon(swatch(c));
        m_hex[i]->setText(c.isValid() ? c.name().toUpper() : QString());
        p.fillRect(i * 48, 0, 48, 24, c.isValid() ? c : QColor(Qt::white));
    }
    p.setPen(QColor(0, 0, 0, 60));
    p.drawRect(0, 0, strip.width() - 1, 23);
    p.end();
    m_strip->setPixmap(strip);

    const Ink::Scheme saved = App::preferences().companyScheme;
    m_remove->setEnabled(!saved.isEmpty());
    m_save->setEnabled(!m_work.isEmpty());
    m_status->setText(saved.isEmpty()
                          ? QStringLiteral("No company colours yet.")
                          : QStringLiteral("New publications start in “%1”.")
                                .arg(TemplateList::themeFor(TemplateList::companyId()).name));
}

void ThemeColoursEditor::save()
{
    if (m_work.isEmpty())
        return;
    m_work.id = TemplateList::companyId();
    m_work.name = m_name->text().trimmed();
    if (m_work.name.isEmpty())
        m_work.name = QStringLiteral("Company colours");
    // Any slot left unset takes the preset Harbour's, so a company with two
    // brand colours still gets a scheme every template can be drawn in: a
    // template that reaches for slot 5 and finds nothing draws nothing.
    const Ink::Scheme fallback = Ink::presetSchemes().first();
    for (int n = 1; n <= Ink::Scheme::Slots; ++n)
        if (!m_work.colourFor(n).isSet())
            m_work.setColourFor(n, fallback.colourFor(n));
    App::Preferences p = App::preferences();
    p.companyScheme = m_work;
    App::setPreferences(p);
    m_name->setText(m_work.name);
    refresh();
    Q_EMIT changed();
}

void ThemeColoursEditor::remove()
{
    App::Preferences p = App::preferences();
    if (p.companyScheme.isEmpty())
        return;
    p.companyScheme = Ink::Scheme();
    App::setPreferences(p);
    refresh();
    Q_EMIT changed();
}

namespace ThemeColours {

bool edit(QWidget *parent)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("themeColoursDialog"));
    dialog.setWindowTitle(QStringLiteral("Theme Colours"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *editor = new ThemeColoursEditor(&dialog);
    layout->addWidget(editor);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    bool changed = false;
    QObject::connect(editor, &ThemeColoursEditor::changed, &dialog,
                     [&changed] { changed = true; });
    dialog.resize(520, dialog.sizeHint().height());
    dialog.exec();
    return changed;
}

Doc::Publication *blankPublication(QObject *parent)
{
    Doc::Publication *publication = Doc::Publication::createDefault(parent);
    const Ink::Scheme company = App::preferences().companyScheme;
    if (!company.isEmpty()) {
        publication->setScheme(company);
        // Nothing he did: closing it straight away should not ask to save.
        publication->setModified(false);
    }
    return publication;
}

} // namespace ThemeColours
