#include "BrandKitDialog.h"

#include "../pic/ImageStore.h"

#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace {

QIcon colourIcon(const QColor &colour)
{
    QPixmap pixmap(28, 28);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setBrush(colour);
    p.setPen(QColor(0, 0, 0, 60));
    p.drawRect(0, 0, 27, 27);
    return QIcon(pixmap);
}

QIcon logoIcon(const QString &dataUri)
{
    const Pic::Bits bits = Pic::readDataUri(dataUri, QSize(64, 64));
    if (bits.isNull())
        return {};
    return QIcon(QPixmap::fromImage(
        bits.image.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
}

QString fileFilter()
{
    return QStringLiteral("Brand kits (*.%1)").arg(Asset::brandKitSuffix());
}

} // namespace

BrandKitDialog::BrandKitDialog(QWidget *parent)
    : QDialog(parent)
    , m_kits(Asset::brandKits())
{
    setObjectName(QStringLiteral("brandKitDialog"));
    setWindowTitle(QStringLiteral("Brand Kit"));
    build();
    fillKits();
    setCurrentIndex(m_kits.isEmpty() ? -1 : 0);
}

void BrandKitDialog::build()
{
    auto *layout = new QVBoxLayout(this);
    auto *intro = new QLabel(
        QStringLiteral("Your colours, fonts and logos, kept on this computer and "
                       "offered in every publication: the colours in the Swatches "
                       "panel, the fonts and logos in Assets ▸ Brand Kit."),
        this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto *columns = new QHBoxLayout;
    layout->addLayout(columns, 1);

    // --- the kits ----------------------------------------------------------
    auto *left = new QVBoxLayout;
    m_kitList = new QListWidget(this);
    m_kitList->setObjectName(QStringLiteral("brandKitList"));
    m_kitList->setMinimumWidth(160);
    left->addWidget(m_kitList, 1);
    auto *kitButtons = new QGridLayout;
    auto *newKit = new QPushButton(QStringLiteral("New Kit"), this);
    newKit->setObjectName(QStringLiteral("brandKitNew"));
    m_delete = new QPushButton(QStringLiteral("Delete Kit"), this);
    m_delete->setObjectName(QStringLiteral("brandKitDelete"));
    auto *import = new QPushButton(QStringLiteral("Import…"), this);
    import->setObjectName(QStringLiteral("brandKitImport"));
    m_export = new QPushButton(QStringLiteral("Export…"), this);
    m_export->setObjectName(QStringLiteral("brandKitExport"));
    kitButtons->addWidget(newKit, 0, 0);
    kitButtons->addWidget(m_delete, 0, 1);
    kitButtons->addWidget(import, 1, 0);
    kitButtons->addWidget(m_export, 1, 1);
    left->addLayout(kitButtons);
    columns->addLayout(left);

    // --- the kit -------------------------------------------------------------
    m_editor = new QWidget(this);
    auto *right = new QVBoxLayout(m_editor);
    right->setContentsMargins(0, 0, 0, 0);
    columns->addWidget(m_editor, 1);

    auto *nameForm = new QFormLayout;
    m_name = new QLineEdit(m_editor);
    m_name->setObjectName(QStringLiteral("brandKitName"));
    nameForm->addRow(QStringLiteral("Name"), m_name);
    right->addLayout(nameForm);

    auto *colourBox = new QGroupBox(QStringLiteral("Colours"), m_editor);
    auto *colourLayout = new QVBoxLayout(colourBox);
    m_colours = new QListWidget(colourBox);
    m_colours->setObjectName(QStringLiteral("brandKitColours"));
    m_colours->setViewMode(QListView::IconMode);
    m_colours->setIconSize(QSize(28, 28));
    m_colours->setGridSize(QSize(84, 56));
    m_colours->setWrapping(true);
    m_colours->setMovement(QListView::Static);
    m_colours->setMinimumHeight(70);
    colourLayout->addWidget(m_colours);
    auto *colourButtons = new QHBoxLayout;
    auto *addColour = new QPushButton(QStringLiteral("Add Colour…"), colourBox);
    addColour->setObjectName(QStringLiteral("brandKitAddColour"));
    auto *removeColour = new QPushButton(QStringLiteral("Remove Colour"), colourBox);
    removeColour->setObjectName(QStringLiteral("brandKitRemoveColour"));
    colourButtons->addWidget(addColour);
    colourButtons->addWidget(removeColour);
    colourButtons->addStretch(1);
    colourLayout->addLayout(colourButtons);
    right->addWidget(colourBox);

    auto *fontBox = new QGroupBox(QStringLiteral("Fonts"), m_editor);
    auto *fontForm = new QFormLayout(fontBox);
    // Plain rows rather than a row drawn in each face: measuring seven hundred
    // typefaces to open a dialog is the cost tools/check-font-combo.py exists
    // to keep out. The sample beside each choice shows the one face chosen.
    QStringList families = QFontDatabase::families();
    families.prepend(QString());
    for (Asset::BrandFont role : Asset::brandFonts()) {
        const int i = int(role);
        m_fonts[i] = new QComboBox(fontBox);
        m_fonts[i]->setObjectName(QStringLiteral("brandKitFont:%1")
                                      .arg(Asset::brandFontToken(role)));
        m_fonts[i]->addItems(families);
        m_fonts[i]->setItemText(0, QStringLiteral("(none)"));
        m_fonts[i]->setMaxVisibleItems(20);
        m_samples[i] = new QLabel(fontBox);
        m_samples[i]->setMinimumWidth(140);
        auto *row = new QHBoxLayout;
        row->addWidget(m_fonts[i], 1);
        row->addWidget(m_samples[i]);
        fontForm->addRow(Asset::brandFontName(role), row);
        connect(m_fonts[i], &QComboBox::currentIndexChanged, this, [this, role, i] {
            if (m_filling)
                return;
            setFont(role, m_fonts[i]->currentIndex() > 0 ? m_fonts[i]->currentText()
                                                         : QString());
        });
    }
    right->addWidget(fontBox);

    auto *logoBox = new QGroupBox(QStringLiteral("Logos"), m_editor);
    auto *logoLayout = new QVBoxLayout(logoBox);
    m_logos = new QListWidget(logoBox);
    m_logos->setObjectName(QStringLiteral("brandKitLogos"));
    m_logos->setViewMode(QListView::IconMode);
    m_logos->setIconSize(QSize(64, 64));
    m_logos->setGridSize(QSize(96, 92));
    m_logos->setWrapping(true);
    m_logos->setMovement(QListView::Static);
    m_logos->setMinimumHeight(100);
    logoLayout->addWidget(m_logos);
    auto *logoButtons = new QHBoxLayout;
    auto *addLogo = new QPushButton(QStringLiteral("Add Logo…"), logoBox);
    addLogo->setObjectName(QStringLiteral("brandKitAddLogo"));
    auto *removeLogo = new QPushButton(QStringLiteral("Remove Logo"), logoBox);
    removeLogo->setObjectName(QStringLiteral("brandKitRemoveLogo"));
    logoButtons->addWidget(addLogo);
    logoButtons->addWidget(removeLogo);
    logoButtons->addStretch(1);
    logoLayout->addLayout(logoButtons);
    right->addWidget(logoBox);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    // --- what the buttons do -----------------------------------------------
    connect(m_kitList, &QListWidget::currentRowChanged, this, [this] {
        if (!m_filling)
            showCurrent();
    });
    connect(m_name, &QLineEdit::textEdited, this, [this](const QString &text) {
        if (Asset::BrandKit *kit = current()) {
            kit->name = text;
            if (QListWidgetItem *item = m_kitList->currentItem())
                item->setText(text);
        }
    });
    connect(newKit, &QPushButton::clicked, this, [this] {
        bool ok = false;
        const QString name = QInputDialog::getText(this, QStringLiteral("New Brand Kit"),
                                                   QStringLiteral("Name"), QLineEdit::Normal,
                                                   QStringLiteral("My Brand"), &ok);
        if (ok && !name.trimmed().isEmpty())
            this->newKit(name.trimmed());
    });
    connect(m_delete, &QPushButton::clicked, this, [this] { deleteCurrent(); });
    connect(addColour, &QPushButton::clicked, this, [this] {
        if (!current())
            return;
        const QColor colour = QColorDialog::getColor(Qt::black, this,
                                                     QStringLiteral("Brand Colour"));
        if (!colour.isValid())
            return;
        bool ok = false;
        const QString name = QInputDialog::getText(
            this, QStringLiteral("Brand Colour"), QStringLiteral("Name"), QLineEdit::Normal,
            colour.name(QColor::HexRgb).toUpper(), &ok);
        if (ok)
            this->addColour(name.trimmed().isEmpty() ? colour.name().toUpper() : name.trimmed(),
                      colour);
    });
    connect(removeColour, &QPushButton::clicked, this,
            [this] { this->removeColour(m_colours->currentRow()); });
    connect(addLogo, &QPushButton::clicked, this, [this] {
        if (!current())
            return;
        const QStringList paths = QFileDialog::getOpenFileNames(
            this, QStringLiteral("Add Logo"),
            QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
            Pic::openFilter());
        for (const QString &path : paths) {
            QString error;
            if (!this->addLogo(path, &error))
                QMessageBox::warning(this, QStringLiteral("Add Logo"),
                                     QStringLiteral("%1\n\n%2").arg(path, error));
        }
    });
    connect(removeLogo, &QPushButton::clicked, this,
            [this] { this->removeLogo(m_logos->currentRow()); });
    connect(import, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("Import Brand Kit"),
            QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation), fileFilter());
        QString error;
        if (!path.isEmpty() && !importFile(path, &error))
            QMessageBox::warning(this, QStringLiteral("Import Brand Kit"), error);
    });
    connect(m_export, &QPushButton::clicked, this, [this] {
        const Asset::BrandKit *kit = current();
        if (!kit)
            return;
        QString path = QFileDialog::getSaveFileName(
            this, QStringLiteral("Export Brand Kit"),
            QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                + QLatin1Char('/') + kit->name + QLatin1Char('.') + Asset::brandKitSuffix(),
            fileFilter());
        if (path.isEmpty())
            return;
        if (!path.endsWith(QLatin1Char('.') + Asset::brandKitSuffix()))
            path += QLatin1Char('.') + Asset::brandKitSuffix();
        QString error;
        if (!exportCurrent(path, &error))
            QMessageBox::warning(this, QStringLiteral("Export Brand Kit"), error);
    });
}

void BrandKitDialog::fillKits()
{
    m_filling = true;
    const int keep = m_kitList->currentRow();
    m_kitList->clear();
    for (const Asset::BrandKit &kit : m_kits)
        m_kitList->addItem(kit.name);
    m_kitList->setCurrentRow(qMin(keep, int(m_kits.size()) - 1));
    m_filling = false;
}

int BrandKitDialog::currentIndex() const
{
    return m_kitList->currentRow();
}

QString BrandKitDialog::currentKitId() const
{
    const int at = m_kitList->currentRow();
    return at >= 0 && at < m_kits.size() ? m_kits.at(at).id : QString();
}

void BrandKitDialog::setCurrentIndex(int index)
{
    m_filling = true;
    m_kitList->setCurrentRow(index);
    m_filling = false;
    showCurrent();
}

Asset::BrandKit *BrandKitDialog::current()
{
    const int at = m_kitList->currentRow();
    return at >= 0 && at < m_kits.size() ? &m_kits[at] : nullptr;
}

void BrandKitDialog::showCurrent()
{
    const Asset::BrandKit *kit = current();
    m_editor->setEnabled(kit != nullptr);
    m_delete->setEnabled(kit != nullptr);
    m_export->setEnabled(kit != nullptr);
    m_filling = true;
    m_name->setText(kit ? kit->name : QString());
    m_colours->clear();
    m_logos->clear();
    if (kit) {
        for (const Ink::Swatch &s : kit->colours) {
            auto *item = new QListWidgetItem(colourIcon(s.colour.rgbApproximation()), s.name,
                                             m_colours);
            item->setToolTip(s.name);
        }
        for (const Asset::BrandLogo &logo : kit->logos) {
            auto *item = new QListWidgetItem(logoIcon(logo.dataUri), logo.name, m_logos);
            item->setToolTip(logo.name);
        }
    }
    for (Asset::BrandFont role : Asset::brandFonts()) {
        const int i = int(role);
        const QString family = kit ? kit->font(role) : QString();
        int at = family.isEmpty() ? 0 : m_fonts[i]->findText(family);
        if (at < 0) {
            // A kit imported from a machine with a face this one has not got
            // keeps its choice rather than losing it: the text is set in it
            // the moment the face is installed.
            m_fonts[i]->addItem(family);
            at = m_fonts[i]->count() - 1;
        }
        m_fonts[i]->setCurrentIndex(at);
        QFont sample(family.isEmpty() ? font().family() : family);
        sample.setPointSizeF(font().pointSizeF() * (role == Asset::BrandFont::Body ? 1.0 : 1.3));
        sample.setBold(role == Asset::BrandFont::Heading);
        m_samples[i]->setFont(sample);
        m_samples[i]->setText(family.isEmpty() ? QString() : Asset::brandFontName(role));
    }
    m_filling = false;
}

void BrandKitDialog::newKit(const QString &name)
{
    Asset::BrandKit kit;
    kit.name = name;
    kit.id = Asset::newBrandKitId(name, m_kits);
    m_kits.append(kit);
    fillKits();
    setCurrentIndex(m_kits.size() - 1);
}

void BrandKitDialog::deleteCurrent()
{
    const int at = m_kitList->currentRow();
    if (at < 0 || at >= m_kits.size())
        return;
    m_kits.removeAt(at);
    fillKits();
    setCurrentIndex(qMin(at, int(m_kits.size()) - 1));
}

void BrandKitDialog::addColour(const QString &name, const QColor &colour)
{
    Asset::BrandKit *kit = current();
    if (!kit || name.isEmpty() || !colour.isValid())
        return;
    const Ink::Swatch swatch{name, Ink::Colour::fromQColor(colour), false};
    // A name already in the kit is that colour changed, as a palette does it.
    for (Ink::Swatch &s : kit->colours) {
        if (s.name == name) {
            s = swatch;
            showCurrent();
            return;
        }
    }
    kit->colours.append(swatch);
    showCurrent();
}

void BrandKitDialog::removeColour(int index)
{
    Asset::BrandKit *kit = current();
    if (!kit || index < 0 || index >= kit->colours.size())
        return;
    kit->colours.removeAt(index);
    showCurrent();
}

void BrandKitDialog::setFont(Asset::BrandFont role, const QString &family)
{
    if (Asset::BrandKit *kit = current()) {
        kit->setFont(role, family);
        showCurrent();
    }
}

bool BrandKitDialog::addLogo(const QString &path, QString *error)
{
    Asset::BrandKit *kit = current();
    if (!kit) {
        if (error)
            *error = QStringLiteral("Make a kit first.");
        return false;
    }
    const Asset::BrandLogo logo = Asset::logoFromFile(path, error);
    if (logo.dataUri.isEmpty())
        return false;
    kit->logos.append(logo);
    showCurrent();
    return true;
}

void BrandKitDialog::removeLogo(int index)
{
    Asset::BrandKit *kit = current();
    if (!kit || index < 0 || index >= kit->logos.size())
        return;
    kit->logos.removeAt(index);
    showCurrent();
}

bool BrandKitDialog::importFile(const QString &path, QString *error)
{
    Asset::BrandKit kit = Asset::readBrandKitFile(path, error);
    if (kit.name.isEmpty())
        return false;
    kit.id = Asset::newBrandKitId(kit.id.isEmpty() ? kit.name : kit.id, m_kits);
    m_kits.append(kit);
    fillKits();
    setCurrentIndex(m_kits.size() - 1);
    return true;
}

bool BrandKitDialog::exportCurrent(const QString &path, QString *error)
{
    const Asset::BrandKit *kit = current();
    if (!kit) {
        if (error)
            *error = QStringLiteral("There is no kit to export.");
        return false;
    }
    return Asset::exportBrandKit(*kit, path, error);
}

bool BrandKitDialog::save(QString *error)
{
    return Asset::saveBrandKits(m_kits, error);
}

void BrandKitDialog::accept()
{
    QString error;
    if (!save(&error)) {
        QMessageBox::warning(this, QStringLiteral("Brand Kit"),
                             QStringLiteral("The brand kits could not be saved: %1").arg(error));
        return;
    }
    QDialog::accept();
}

namespace ColourDialogs {

bool brandKits(QWidget *parent, QString *kitId)
{
    BrandKitDialog dialog(parent);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    if (kitId)
        *kitId = dialog.currentKitId();
    return true;
}

} // namespace ColourDialogs
