#pragma once

#include "../doc/Publication.h"

#include <QString>
#include <QStringList>

// EPS export (parity J, "EPS export with compatibility, colour and overprint
// settings"; one of X9's own new features).
//
// Encapsulated PostScript is one page, meant to be *placed* in something else.
// That is what shapes the file: a `%%BoundingBox` a host application can read
// without interpreting anything, no `showpage` that would eject a sheet, and
// a preview the host can draw when it cannot run PostScript itself.
//
// It is written by the same route the PDF is: a `QPaintEngine`, so
// `Render::paintPage()` draws it and there is no second renderer. The
// operators are different and the limits are real — PostScript has no
// transparency, so anything transparent is rasterised and the result says so.
namespace Out {

/** Which PostScript the file may use. */
enum class PostScriptLevel {
    /** Level 2: no shadings, no smooth gradients. The safest thing to send to
     *  a device nobody has told you about. */
    Level2,
    /** Level 3: `shfill` shadings, so a gradient stays a gradient. */
    Level3,
};

QString postScriptLevelToken(PostScriptLevel level);
PostScriptLevel postScriptLevelFromToken(const QString &token, bool *ok = nullptr);
QString postScriptLevelName(PostScriptLevel level);

/** What ink the file is written in. */
enum class EpsColour {
    /** `setcmykcolor`, from the authored channels. A press job. */
    Cmyk,
    /** `setrgbcolor`. */
    Rgb,
    /** `setgray`. */
    Grey,
};

QString epsColourToken(EpsColour colour);
EpsColour epsColourFromToken(const QString &token, bool *ok = nullptr);
QString epsColourName(EpsColour colour);

struct EpsOptions
{
    PostScriptLevel level = PostScriptLevel::Level3;
    EpsColour colour = EpsColour::Cmyk;

    /** Spot inks as PostScript `Separation` colour spaces rather than
     *  converted to process. Level 2 and above only, which is every level
     *  this writes. */
    bool keepSpotInks = true;
    /** Black that overprints rather than knocking out — `setoverprint`. */
    bool overprintBlack = false;

    /** Include the bleed area. */
    bool includeBleed = false;
    /** Which page. */
    int page = 0;
    /** Only the selected objects, on a bounding box of their own. */
    bool selectionOnly = false;

    /** Embed a preview the host application can draw without a PostScript
     *  interpreter, as an EPSI (hex ASCII) block after the trailer. Off makes
     *  a smaller file that shows as a grey box in anything that cannot
     *  interpret it. */
    bool preview = true;
    int previewDpi = 72;

    /** The resolution anything that has to be rasterised — transparency,
     *  filter effects, bitmap fills — is made at. */
    int resolution = 300;
};

struct EpsResult
{
    bool ok = false;
    QString error;
    QStringList warnings;
    QString file;
    QStringList spotInks;
    QRectF boundingBox;
};

EpsResult exportEps(const Doc::Publication *publication, const EpsOptions &options,
                    const QString &path, const QStringList &selection = {});

} // namespace Out
