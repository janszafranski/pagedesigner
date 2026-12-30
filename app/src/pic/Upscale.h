#pragma once

#include "Inpaint.h"

#include <QImage>
#include <QRect>
#include <QSize>
#include <QString>
#include <QVector>

#include <functional>
#include <memory>

// Upscale (JAN-1092): a photograph made two or four times bigger and sharper
// by a super-resolution model run on this computer's CPU.
//
// The model is Real-ESRGAN's realesr-general-x4v3 (Xintao Wang et al.,
// BSD-3-Clause), the small SRVGGNetCompact network Real-ESRGAN suggests for
// general photographs: 4.9 MB, four times bigger in one pass, any input size.
// It is the official v0.2.5.0 weights exported to ONNX unchanged; each of the
// 101 weight tensors of the official .pth is in the ONNX file byte for byte.
// Downloaded once on first use after the person has been told the size, with
// its licence written beside it, as Magic Eraser's model is.
//
// The picture goes through in squares with a margin round each that is thrown
// away afterwards, so memory stays flat whatever the photograph's size and no
// seam shows where two squares meet. ×2 is ×4 with each square halved (2 × 2
// pixels averaged) as it comes back, so a ×2 never holds the ×4 picture.
// Alpha is not the model's: it is scaled smoothly to match.
namespace Pic::Upscale {

/** The model, and where it comes from. Pinned and checksummed. */
const Pic::Inpaint::Model &model();

/** `models/realesrgan/` in the application's data folder.
 *  $PAGEDESIGNER_UPSCALE_MODEL names a model file directly (the tests). */
QString modelDirectory();
QString modelPath();
bool isInstalled();

/** Fetch the model and its licence, as Pic::Inpaint::download() does. */
bool download(const std::function<bool(qint64 received, qint64 total)> &progress,
              QString *error);

/** The biggest picture Upscale makes, in pixels. A 64-megapixel picture is
 *  256 MB while it is worked on and about as much again in the publication;
 *  past that this desktop starts to swap. */
constexpr qint64 kMostPixels = 64'000'000;

/** One square of the source the model is given, and the part of it whose
 *  answer is kept (the rest is margin, done again by the square next to it). */
struct Tile
{
    QRect square;
    QRect keep;
};
/** The squares for a picture of @a size: @a side pixels kept from each, with
 *  @a margin more round it where the picture goes on. Public for the tests. */
QVector<Tile> tiles(const QSize &size, int side = 256, int margin = 16);

/** Four times @a image (RGB888, any size), or null with @a error. */
using Enlarger = std::function<QImage(const QImage &image, QString *error)>;

/** A loaded model. Small: loading takes a fraction of a second. */
class Engine
{
public:
    Engine();
    ~Engine();
    Engine(const Engine &) = delete;
    Engine &operator=(const Engine &) = delete;

    bool load(const QString &path, QString *error);
    bool isLoaded() const;
    /** @a image four times bigger. Worker-thread safe, one call at a time. */
    QImage enlarge(const QImage &image, QString *error);
    /** Stop an enlarge() that is running, from any thread; it returns null. */
    void cancel();

private:
    struct Private;
    std::unique_ptr<Private> d;
};

/** @a image made @a factor (2 or 4) times bigger, every square through
 *  @a enlarge. @a progress hears "square n of m" before each and may return
 *  false to stop. The result has @a factor times the dots per metre, so it
 *  is the same size on the page; null with @a error when it could not be. */
QImage upscale(const QImage &image, int factor, const Enlarger &enlarge,
               const std::function<bool(int done, int total)> &progress, QString *error);

} // namespace Pic::Upscale
