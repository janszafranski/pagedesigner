#pragma once

#include "../asset/BrandKit.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

/** Format ▸ Brand Kit… (§14.45, JAN-1086): every brand kit on this computer,
 *  in one window.
 *
 *  The kits down the left, with New, Delete, Import and Export under them;
 *  the one chosen on the right — its name, its colours, its heading,
 *  subheading and body fonts, and its logos. Nothing is written until OK, so
 *  Cancel leaves the store as it was, an import included.
 *
 *  The operations the buttons perform are public, without the file and colour
 *  choosers in front of them, so `tst_window` drives the same code the
 *  buttons do. */
class BrandKitDialog : public QDialog
{
    Q_OBJECT

public:
    explicit BrandKitDialog(QWidget *parent = nullptr);

    /** The kits as the dialog has them, edits included. */
    QVector<Asset::BrandKit> kits() const { return m_kits; }
    int currentIndex() const;
    /** The id of the kit on the right, or empty. */
    QString currentKitId() const;
    void setCurrentIndex(int index);

    /** New Kit: an empty kit called @a name, made current. */
    void newKit(const QString &name);
    void deleteCurrent();
    void addColour(const QString &name, const QColor &colour);
    void removeColour(int index);
    void setFont(Asset::BrandFont role, const QString &family);
    /** Add the picture at @a path as a logo. False, with the reason in
     *  @a error, when it cannot be read. */
    bool addLogo(const QString &path, QString *error = nullptr);
    void removeLogo(int index);
    /** Import: the kit in @a path, added and made current. */
    bool importFile(const QString &path, QString *error = nullptr);
    /** Export: the current kit to @a path. */
    bool exportCurrent(const QString &path, QString *error = nullptr);

    /** Save the kits, which is what OK does before it closes. */
    bool save(QString *error = nullptr);

    void accept() override;

private:
    void build();
    void fillKits();
    void showCurrent();
    Asset::BrandKit *current();

    QVector<Asset::BrandKit> m_kits;
    QListWidget *m_kitList = nullptr;
    QLineEdit *m_name = nullptr;
    QListWidget *m_colours = nullptr;
    QComboBox *m_fonts[3] = {nullptr};
    QLabel *m_samples[3] = {nullptr};
    QListWidget *m_logos = nullptr;
    QWidget *m_editor = nullptr;
    QPushButton *m_delete = nullptr;
    QPushButton *m_export = nullptr;
    bool m_filling = false;
};

namespace ColourDialogs {
/** Open Format ▸ Brand Kit…. True when the kits were saved, with the kit
 *  that was chosen when OK was pressed in @a kitId. */
bool brandKits(QWidget *parent, QString *kitId = nullptr);
}
