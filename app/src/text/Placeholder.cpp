#include "Placeholder.h"

#include <QtGlobal>

#include <cmath>

namespace Text {
namespace Placeholder {

QStringList sentences()
{
    // `LOREM_SENTENCES` from apps/pagecreator/pagecreator.py, ported as it
    // stands. It is Jan's copy and docs/CLEAN-ROOM.md says anything in that
    // file may be lifted outright.
    return {
        QStringLiteral("Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod "
                       "tempor incididunt ut labore et dolore magna aliqua."),
        QStringLiteral("Ut enim ad minim veniam, quis nostrud exercitation ullamco laboris nisi "
                       "ut aliquip ex ea commodo consequat."),
        QStringLiteral("Duis aute irure dolor in reprehenderit in voluptate velit esse cillum "
                       "dolore eu fugiat nulla pariatur."),
        QStringLiteral("Excepteur sint occaecat cupidatat non proident, sunt in culpa qui officia "
                       "deserunt mollit anim id est laborum."),
        QStringLiteral("Sed ut perspiciatis unde omnis iste natus error sit voluptatem "
                       "accusantium doloremque laudantium, totam rem aperiam."),
        QStringLiteral("Nemo enim ipsam voluptatem quia voluptas sit aspernatur aut odit aut "
                       "fugit, sed quia consequuntur magni dolores."),
        QStringLiteral("Neque porro quisquam est, qui dolorem ipsum quia dolor sit amet, "
                       "consectetur, adipisci velit."),
        QStringLiteral("Quis autem vel eum iure reprehenderit qui in ea voluptate velit esse quam "
                       "nihil molestiae consequatur."),
        QStringLiteral("At vero eos et accusamus et iusto odio dignissimos ducimus qui blanditiis "
                       "praesentium voluptatum deleniti."),
        QStringLiteral("Et harum quidem rerum facilis est et expedita distinctio nam libero "
                       "tempore, cum soluta nobis est eligendi."),
    };
}

QString text(int paragraphs, int sentencesEach, int salt)
{
    const QStringList pool = sentences();
    const int count = qMax(1, paragraphs);
    const int each = qMax(1, sentencesEach);
    QStringList out;
    int at = salt;
    for (int paragraph = 0; paragraph < count; ++paragraph) {
        QStringList line;
        for (int i = 0; i < each; ++i)
            line << pool.at(qAbs(at + i) % pool.size());
        at += each;
        out << line.join(QLatin1Char(' '));
    }
    return out.join(QLatin1Char('\n'));
}

QString forFrame(double height, double pointSize, double lineHeight, int columns,
                 const QString &salt)
{
    const double size = qMax(6.0, pointSize);
    const double spacing = lineHeight > 0 ? lineHeight : 1.4;
    const int lines = qMax(1, int(std::floor(height / (size * spacing))));
    const int paragraphs = qMax(1, int(qRound(lines * qMax(1, columns) / 4.0)));

    // The same salt the Python app uses: the characters of the object's id
    // added up, so two frames on a page are filled from different points in
    // the list and no two read the same.
    int seed = 0;
    for (const QChar c : salt)
        seed += c.unicode();
    return text(paragraphs, 4, seed);
}

QString heading()
{
    return QStringLiteral("Your heading here");
}

} // namespace Placeholder
} // namespace Text
