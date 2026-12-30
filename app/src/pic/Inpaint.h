#pragma once

#include <QImage>
#include <QMargins>
#include <QRect>
#include <QString>
#include <QVector>

#include <functional>
#include <memory>

// Magic Eraser (JAN-1090): brush over something in a photograph and it is
// filled in from what is round it, by an inpainting model run on this
// computer's CPU.
//
// The model is LaMa (Suvorov et al., Samsung AI), Apache-2.0, in Carve's ONNX
// port: a fixed 512 × 512 input, 208 MB, downloaded once on first use after the
// person has been told the size, with its licence written beside it. MI-GAN was
// the first choice and is not used: its authors' README says the MIT licence
// covers their code only, and that the weights are for "research or
// evaluation purposes only" (Picsart-AI-Research/MI-GAN, 28 Dec 2026).
//
// ONNX Runtime is opened at run time rather than linked, so a machine without
// it starts the application as before and Magic Eraser says what is missing.
// Only its headers are needed to build, and a build without them has
// isSupported() false.
//
// The model sees 512-pixel squares. erase() cuts one square of context round
// each separate patch of brushwork, scales it to 512, fills it, scales the
// fill back and lays it over the picture only where the brush went — so a
// small blemish is filled at the picture's own resolution and the rest of the
// photograph is never touched.
namespace Pic::Inpaint {

/** The one model, and where it comes from. Pinned to a commit and a checksum,
 *  so what is downloaded is the file that was tested. */
struct Model
{
    QString name;        ///< "LaMa"
    QString fileName;    ///< what it is kept as
    QString url;         ///< the model, at a pinned revision
    QString sha256;      ///< of the model file, lower-case hex
    qint64 bytes = 0;    ///< the model's size, said before it is fetched
    QString licence;     ///< "Apache-2.0"
    QString licenceUrl;  ///< the licence text, fetched and kept beside it
    QString homepage;    ///< where the model is described
};
const Model &model();

/** Whether this build can run a model at all: built against ONNX Runtime's
 *  headers, and the library is on this machine. Says why not in @a why. */
bool isSupported(QString *why = nullptr);

/** Where the model and its licence are kept: the application's data folder,
 *  `models/lama/`. $PAGEDESIGNER_INPAINT_MODEL names a model file directly,
 *  which is how the tests point at one. */
QString modelDirectory();
QString modelPath();
/** The model file is there and is the size it should be. */
bool isInstalled();

/** Fetch the model and its licence into modelDirectory(). Blocking, with an
 *  event loop of its own; @a progress is told bytes so far and in all, and
 *  returning false from it cancels. The file is checked against
 *  Model::sha256 before it is kept. */
bool download(const std::function<bool(qint64 received, qint64 total)> &progress,
              QString *error);

/** What download() does, for any model: @a m and its licence fetched into
 *  @a folder, the model kept as @a path once its checksum is right, with
 *  LICENSE.txt and a SOURCE.txt of @a used (what uses it) beside it. Upscale
 *  keeps its model this way too. */
bool fetchModel(const Model &m, const QString &folder, const QString &path, const QString &used,
                const QString &original,
                const std::function<bool(qint64 received, qint64 total)> &progress,
                QString *error);

/** The squares the model will be given for @a mask (any non-zero pixel is to
 *  be filled): one per separate patch of brushwork, patches close enough to
 *  share their surroundings taken together. Each is at least @a side pixels
 *  where the picture is that big, square where it fits, and inside the
 *  picture. Public so the tiling can be tested without a model. */
QVector<QRect> tiles(const QImage &mask, int side = 512);

/** Fill one model-sized square: @a image is 512 × 512 RGB888, @a holes is
 *  512 × 512 Grayscale8 with 255 where to fill. Returns 512 × 512 RGB888, or
 *  a null image with @a error said. */
using Filler = std::function<QImage(const QImage &image, const QImage &holes, QString *error)>;

/** A loaded model. Loading takes a second or two and a few hundred MB, so a
 *  dialog keeps one for as long as it is open and lets it go when it closes. */
class Engine
{
public:
    Engine();
    ~Engine();
    Engine(const Engine &) = delete;
    Engine &operator=(const Engine &) = delete;

    /** Load @a path. False, with @a error, when it cannot be. */
    bool load(const QString &path, QString *error);
    bool isLoaded() const;
    /** One 512 square through the model. Safe to call from a worker thread,
     *  one call at a time. */
    QImage fill(const QImage &image, const QImage &holes, QString *error);
    /** Stop a fill() that is running, from any thread; it returns null. */
    void cancel();

private:
    struct Private;
    std::unique_ptr<Private> d;
};

/** Fill the brushed part of @a image. @a mask is the brushwork at the
 *  picture's size (Grayscale8 or Alpha8, non-zero where to fill). Every tile
 *  goes through @a fill; @a progress hears "tile n of m" before each and may
 *  return false to stop. Returns the picture with the holes filled, in
 *  @a image's own format, alpha untouched — or a null image and @a error. */
QImage erase(const QImage &image, const QImage &mask, const Filler &fill,
             const std::function<bool(int done, int total)> &progress, QString *error);

/** Magic Expand (JAN-1091): the picture made bigger by @a added pixels on
 *  each side, the new strips made up by the same model from what is next to
 *  them. The original pixels are left exactly as they were; only the strips
 *  are new. Good at sky, wall, grass, water and texture; it does not invent
 *  objects, and much more than a quarter at a time goes soft and repetitive.
 *  @a progress and the result are as erase()'s. */
QImage expand(const QImage &image, const QMargins &added, const Filler &fill,
              const std::function<bool(int done, int total)> &progress, QString *error);

/** One square expand() gives the model, and the part of it whose fill is
 *  kept: the rest is the overlap the next square along does again. */
struct ExpandTile
{
    QRect square;
    QRect keep;
};
/** The squares for a picture grown to @a grown by @a added: along each new
 *  strip, flush with the outer edge, twice as deep as the strip (at least
 *  @a side) and overlapping. Public for the tests. */
QVector<ExpandTile> expandTiles(const QSize &grown, const QMargins &added, int side = 512);

/** What to add to a picture of @a size to make it @a ratio (width over
 *  height) by growing one way only, the picture placed by @a anchor — centred,
 *  or against one side so all the growth is on the other. */
QMargins marginsForShape(const QSize &size, double ratio, Qt::Alignment anchor = Qt::AlignCenter);

} // namespace Pic::Inpaint
