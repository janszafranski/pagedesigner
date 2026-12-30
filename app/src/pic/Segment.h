#pragma once

#include "Inpaint.h"

#include <QImage>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QString>
#include <QVector>

#include <functional>
#include <memory>
#include <vector>

// Magic Grab (JAN-1093): click on something in a photograph, or drag a box
// round it, and it is found — its outline, as a mask — by a segmentation
// model run on this computer's CPU. Magic Grab lifts it out as a picture of
// its own; Cutout keeps it; Auto Focus (JAN-1094) can ask for a subject the
// same way.
//
// The model is MobileSAM (Chaoning Zhang et al., Apache-2.0): Segment
// Anything's prompt encoder and mask decoder with a small TinyViT image
// encoder in place of SAM's ViT-H. It is two ONNX files, 44.7 MB together,
// from Acly/MobileSAM on Hugging Face, which exported the official
// `weights/mobile_sam.pt` without changing it: every weight of the official
// checkpoint is in them — byte for byte, transposed where ONNX stores a
// matrix the other way round, or folded into its convolution where a batch
// norm is — except the ImageNet classifier head SAM never uses (JAN-1093's
// measurements). Downloaded once on first use after the person has been told
// the size, with MobileSAM's licence beside it, as Magic Eraser's model is.
//
// It works in two steps, which is what makes it interactive. The encoder
// reads the picture once, at 1024 pixels along its longer side (about a
// second here); after that each click or box is the small decoder only
// (about a tenth of a second), so the outline can follow the clicks.
namespace Pic::Segment {

/** The encoder and the decoder, each pinned to a commit and a checksum. */
const Pic::Inpaint::Model &encoder();
const Pic::Inpaint::Model &decoder();
/** The two as one, for saying what will be downloaded: MobileSAM, its
 *  licence, and the two files' sizes added together. */
const Pic::Inpaint::Model &model();

/** `models/mobilesam/` in the application's data folder.
 *  $PAGEDESIGNER_SEGMENT_MODEL names a folder holding the two files directly
 *  (the tests). */
QString modelDirectory();
QString encoderPath();
QString decoderPath();
/** Both files are there and are the sizes they should be. */
bool isInstalled();

/** Fetch both files and the licence, as Pic::Inpaint::download() does;
 *  @a progress hears the two as one download. */
bool download(const std::function<bool(qint64 received, qint64 total)> &progress,
              QString *error);

/** The side the encoder reads the picture at. */
constexpr int kSide = 1024;

/** What the person has said about the object, in the picture's own pixels:
 *  points on it, points not on it, and a box round it. */
struct Prompt
{
    QVector<QPointF> add;
    QVector<QPointF> remove;
    QRectF box;

    bool isEmpty() const { return add.isEmpty() && box.normalized().isEmpty(); }
};

/** @a prompt as the decoder takes it: points scaled by @a scale (encoder
 *  pixels over picture pixels), labelled 1 on and 0 off, a box as its two
 *  corners labelled 2 and 3, and SAM's padding point (0, 0, −1) when there is
 *  no box. Public for the tests. */
void encodePrompt(const Prompt &prompt, double scale, std::vector<float> *coords,
                  std::vector<float> *labels);

/** One of the decoder's answers: a mask at the encoder's scale (Grayscale8,
 *  255 in, 0 out, a pixel or so of soft edge) and how sure the model is of
 *  it, 0…1. */
struct Candidate
{
    QImage mask;
    float score = 0;
    qint64 area = 0;  ///< pixels at least half in
};

/** Which of the decoder's four answers to offer for @a prompt, smallest
 *  first, and which of those to start on (an index into the list returned).
 *  SAM's answers 1, 2 and 3 are a part, a bigger part and the whole object;
 *  answer 0 is its one best guess when the prompt says more than one click.
 *  Magic Grab starts on the biggest answer the model is within 0.05 as sure
 *  of as its best, because "click on it to lift it out" means the thing, not
 *  a piece of it — but not the thing and the ground round it. */
QVector<int> offered(const QVector<Candidate> &answers, const Prompt &prompt, int *start);

/** @a mask without the specks: every separate patch less than 2 % of the
 *  biggest is dropped. A lit window across the street that the model thought
 *  might belong is not part of the person being lifted out. */
QImage withoutSpecks(const QImage &mask);

/** @a mask (at the encoder's scale) enlarged to @a size, the picture's own,
 *  with its edge kept about a pixel soft rather than enlarged into a blur. */
QImage toPicture(const QImage &mask, const QSize &size);

/** What Magic Grab hands over: @a picture with everything outside @a mask
 *  made transparent, the same size as the picture (so it lies exactly over
 *  it), ARGB32. */
QImage liftOut(const QImage &picture, const QImage &mask);

/** The hole Magic Eraser is to fill once the object has gone: the mask made
 *  hard and grown by a few pixels, so the object's soft edge and the halo a
 *  photograph has round anything goes with it. Grayscale8, 255 to fill. */
QImage hole(const QImage &mask);

/** A loaded model. Loading takes a fraction of a second and about 170 MB;
 *  reading a picture takes about a second and brings it to about 700 MB. A
 *  dialog keeps one for as long as it is open. */
class Engine
{
public:
    Engine();
    ~Engine();
    Engine(const Engine &) = delete;
    Engine &operator=(const Engine &) = delete;

    bool load(const QString &encoderPath, const QString &decoderPath, QString *error);
    bool isLoaded() const;
    /** Read @a picture with the encoder. Worker-thread safe, one call at a
     *  time; the slow step. */
    bool see(const QImage &picture, QString *error);
    /** Whether see() has been given a picture. */
    bool hasSeen() const;
    /** The decoder's four answers for @a prompt (picture pixels), or none
     *  with @a error said. Fast; fine on the window's own thread. */
    QVector<Candidate> answers(const Prompt &prompt, QString *error);
    /** Stop a see() that is running, from any thread. */
    void cancel();

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace Pic::Segment
