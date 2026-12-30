#pragma once

#include "../doc/Publication.h"

#include <QString>

class QWidget;

// Text ▸ Translate Publication… (JAN-1095, UI spec §14.51): which language,
// the model fetched if this is its first use, and every sentence of the
// publication translated on this computer under a progress bar with Cancel.
// MainWindow makes the copy the translations go into, so the publication
// being translated is never changed.
namespace TranslateDialog {

struct Outcome
{
    bool ok = false;
    QString from, to;  ///< ISO 639-1
    /** Every sentence of the publication and its translation. */
    QHash<QString, QString> done;
    double seconds = 0;
};

/** Ask, fetch and translate. Not ok when Cancel was pressed or the model
 *  could not be had or run, having said why. */
Outcome run(QWidget *parent, const Doc::Publication &publication);

/** The language most of @a publication's words are marked with, "en" when
 *  nothing says. */
QString languageOf(const Doc::Publication &publication);

} // namespace TranslateDialog
