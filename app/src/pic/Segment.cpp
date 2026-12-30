#include "Segment.h"

#include "SelectionMask.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>

#include <algorithm>
#include <cmath>

#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
#define ORT_API_MANUAL_INIT
#include <onnxruntime_cxx_api.h>
#undef ORT_API_MANUAL_INIT
#endif

namespace Pic::Segment {

namespace {

const QString kCommit = QStringLiteral("0d3b403339b4674a82493d5e97964dd78089ddc8");
const QString kLicence = QStringLiteral("https://raw.githubusercontent.com/ChaoningZhang/MobileSAM/"
                                        "f706ad9c4eb7f219c00d9050e46328518ffb65d2/LICENSE");
const QString kHome = QStringLiteral("https://github.com/ChaoningZhang/MobileSAM");

Pic::Inpaint::Model file(const QString &name, const QString &sha256, qint64 bytes)
{
    return {QStringLiteral("MobileSAM"),
            name,
            QStringLiteral("https://huggingface.co/Acly/MobileSAM/resolve/%1/%2").arg(kCommit, name),
            sha256,
            bytes,
            QStringLiteral("Apache-2.0"),
            kLicence,
            kHome};
}

/** How many of the decoder's logit units make the soft edge: −2…2 is 0…255,
 *  a pixel or two at the encoder's scale. */
constexpr float kEdge = 4.f;

} // namespace

const Pic::Inpaint::Model &encoder()
{
    static const Pic::Inpaint::Model m =
        file(QStringLiteral("mobile_sam_image_encoder.onnx"),
             QStringLiteral("580f5fb648ea1062c0aabc26217aed56921985f03f0cbbd852bba81d760cc749"),
             28157093);
    return m;
}

const Pic::Inpaint::Model &decoder()
{
    static const Pic::Inpaint::Model m =
        file(QStringLiteral("sam_mask_decoder_multi.onnx"),
             QStringLiteral("8976b90a87ba50a6a72217a5ff994f7d25ce16f2229fcc1ed259e1294c622ffe"),
             16496559);
    return m;
}

const Pic::Inpaint::Model &model()
{
    static const Pic::Inpaint::Model m = [] {
        Pic::Inpaint::Model both = encoder();
        both.fileName.clear();
        both.url.clear();
        both.sha256.clear();
        both.bytes = encoder().bytes + decoder().bytes;
        return both;
    }();
    return m;
}

QString modelDirectory()
{
    const QString named = qEnvironmentVariable("PAGEDESIGNER_SEGMENT_MODEL");
    if (!named.isEmpty())
        return named;
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/models/mobilesam");
}

QString encoderPath()
{
    return modelDirectory() + QLatin1Char('/') + encoder().fileName;
}

QString decoderPath()
{
    return modelDirectory() + QLatin1Char('/') + decoder().fileName;
}

bool isInstalled()
{
    const QFileInfo a(encoderPath()), b(decoderPath());
    return a.isFile() && a.size() == encoder().bytes && b.isFile() && b.size() == decoder().bytes;
}

bool download(const std::function<bool(qint64, qint64)> &progress, QString *error)
{
    const QString used = QStringLiteral("segmentation model, used by PAGEdesigner's Magic Grab");
    const QString original =
        QStringLiteral("MobileSAM, Chaoning Zhang et al., github.com/ChaoningZhang/MobileSAM, "
                       "weights/mobile_sam.pt (sha256 6dbb90523a35330fedd7f1d3dfc66f995213d81b29"
                       "a5ca8108dbcdd4e37d6c2f), exported to ONNX by Acly/MobileSAM with its "
                       "weights unchanged");
    const qint64 total = model().bytes;
    qint64 before = 0;
    const auto both = [&](qint64 got, qint64) { return !progress || progress(before + got, total); };
    const QFileInfo first(encoderPath());
    if (!(first.isFile() && first.size() == encoder().bytes)
        && !Pic::Inpaint::fetchModel(encoder(), modelDirectory(), encoderPath(), used, original,
                                     both, error))
        return false;
    before = encoder().bytes;
    if (!Pic::Inpaint::fetchModel(decoder(), modelDirectory(), decoderPath(), used, original, both,
                                  error))
        return false;

    // fetchModel() wrote a SOURCE.txt for the file it fetched last; this one
    // names both.
    QSaveFile about(modelDirectory() + QStringLiteral("/SOURCE.txt"));
    if (about.open(QIODevice::WriteOnly)) {
        QString text = QStringLiteral("MobileSAM, the %1.\n\n").arg(used);
        for (const Pic::Inpaint::Model *m : {&encoder(), &decoder()})
            text += QStringLiteral("File:     %1\nFrom:     %2\nSHA-256:  %3\n\n")
                        .arg(m->fileName, m->url, m->sha256);
        text += QStringLiteral("About:    %1\n"
                               "Licence:  Apache-2.0 (LICENSE.txt, from %2)\n"
                               "Original: %3\n"
                               "Fetched:  %4\n\n"
                               "Delete this folder to remove it; PAGEdesigner offers to fetch it "
                               "again the next time it is needed.\n")
                    .arg(kHome, kLicence, original,
                         QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        about.write(text.toUtf8());
        about.commit();
    }
    return true;
}

void encodePrompt(const Prompt &prompt, double scale, std::vector<float> *coords,
                  std::vector<float> *labels)
{
    coords->clear();
    labels->clear();
    const auto put = [&](const QPointF &p, float label) {
        coords->push_back(float(p.x() * scale));
        coords->push_back(float(p.y() * scale));
        labels->push_back(label);
    };
    for (const QPointF &p : prompt.add)
        put(p, 1);
    for (const QPointF &p : prompt.remove)
        put(p, 0);
    const QRectF b = prompt.box.normalized();
    if (!b.isEmpty()) {
        put(b.topLeft(), 2);
        put(b.bottomRight(), 3);
    } else {
        // SAM's exported decoder expects a box; without one it is told so by
        // a point labelled −1.
        put(QPointF(0, 0), -1);
    }
}

QVector<int> offered(const QVector<Candidate> &answers, const Prompt &prompt, int *start)
{
    QVector<int> list;
    // One click alone is ambiguous — a face, a head, a person — and SAM's
    // three multi-mask answers are its three readings of it. Anything more is
    // not, and its single answer (0) is in the running too.
    const bool oneClick =
        prompt.add.size() == 1 && prompt.remove.isEmpty() && prompt.box.normalized().isEmpty();
    for (int i = oneClick ? 1 : 0; i < answers.size(); ++i)
        if (answers.at(i).area > 0)
            list << i;
    std::stable_sort(list.begin(), list.end(),
                     [&](int a, int b) { return answers.at(a).area < answers.at(b).area; });
    if (start) {
        // The biggest answer the model is nearly as sure of as its best: the
        // whole person rather than the face (0.98 against 0.99), but not a
        // disc and the ground round it (0.79 against 1.00).
        float best = -1;
        for (int i : list)
            best = std::max(best, answers.at(i).score);
        *start = -1;
        for (int n = 0; n < list.size(); ++n)
            if (answers.at(list.at(n)).score >= best - 0.05f)
                *start = n;
    }
    return list;
}

QImage withoutSpecks(const QImage &mask)
{
    if (mask.isNull())
        return mask;
    QImage out = mask.convertToFormat(QImage::Format_Grayscale8);
    const int w = out.width(), h = out.height();
    // Patches of any coverage at all, so a soft edge goes with its patch.
    std::vector<int> label(size_t(w) * h, -1);
    std::vector<qint64> sizes;
    std::vector<int> stack;
    for (int y0 = 0; y0 < h; ++y0)
        for (int x0 = 0; x0 < w; ++x0) {
            if (label[size_t(y0) * w + x0] >= 0 || out.constScanLine(y0)[x0] == 0)
                continue;
            const int id = int(sizes.size());
            qint64 inside = 0;
            stack.assign(1, y0 * w + x0);
            label[size_t(y0) * w + x0] = id;
            while (!stack.empty()) {
                const int i = stack.back();
                stack.pop_back();
                const int x = i % w, y = i / w;
                if (out.constScanLine(y)[x] >= 128)
                    ++inside;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = x + dx, ny = y + dy;
                        if (nx < 0 || ny < 0 || nx >= w || ny >= h)
                            continue;
                        const size_t n = size_t(ny) * w + nx;
                        if (label[n] >= 0 || out.constScanLine(ny)[nx] == 0)
                            continue;
                        label[n] = id;
                        stack.push_back(int(n));
                    }
            }
            sizes.push_back(inside);
        }
    if (sizes.size() < 2)
        return out;
    const qint64 biggest = *std::max_element(sizes.begin(), sizes.end());
    for (int y = 0; y < h; ++y) {
        uchar *line = out.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const int id = label[size_t(y) * w + x];
            if (id >= 0 && sizes[id] * 50 < biggest)
                line[x] = 0;
        }
    }
    return out;
}

QImage toPicture(const QImage &mask, const QSize &size)
{
    if (mask.isNull() || size.isEmpty())
        return {};
    QImage out = mask.convertToFormat(QImage::Format_Grayscale8)
                     .scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                     .convertToFormat(QImage::Format_Grayscale8);
    // Enlarging spreads the edge over as many more pixels; steepen it back.
    const double k = std::max(1.0, double(size.width()) / mask.width());
    if (k > 1.01) {
        uchar ramp[256];
        for (int v = 0; v < 256; ++v)
            ramp[v] = uchar(std::clamp((v - 127.5) * k + 127.5, 0.0, 255.0) + 0.5);
        for (int y = 0; y < out.height(); ++y) {
            uchar *line = out.scanLine(y);
            for (int x = 0; x < out.width(); ++x)
                line[x] = ramp[line[x]];
        }
    }
    return out;
}

QImage liftOut(const QImage &picture, const QImage &mask)
{
    if (picture.isNull() || mask.size() != picture.size())
        return {};
    QImage out = picture.convertToFormat(QImage::Format_ARGB32);
    const QImage m = mask.convertToFormat(QImage::Format_Grayscale8);
    for (int y = 0; y < out.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        const uchar *a = m.constScanLine(y);
        for (int x = 0; x < out.width(); ++x)
            line[x] = qRgba(qRed(line[x]), qGreen(line[x]), qBlue(line[x]),
                            qAlpha(line[x]) * a[x] / 255);
    }
    return out;
}

QImage hole(const QImage &mask)
{
    if (mask.isNull())
        return {};
    QImage hard = mask.convertToFormat(QImage::Format_Grayscale8);
    for (int y = 0; y < hard.height(); ++y) {
        uchar *line = hard.scanLine(y);
        for (int x = 0; x < hard.width(); ++x)
            line[x] = line[x] >= 32 ? 255 : 0;
    }
    const int grow = std::max(3, qRound(std::max(hard.width(), hard.height()) / 250.0));
    return Pic::expandMask(hard, grow);
}

// ------------------------------------------------------------------- Engine

struct Engine::Private
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    std::unique_ptr<Ort::Env> env;
    std::unique_ptr<Ort::Session> encoder, decoder;
    std::unique_ptr<Ort::RunOptions> run;
#endif
    std::vector<float> embedding;  ///< 1 × 256 × 64 × 64, once see() has run
    QSize picture;                 ///< the picture's own size
    QSize seen;                    ///< the size the encoder read it at
};

Engine::Engine()
    : d(std::make_unique<Private>())
{
}

Engine::~Engine() = default;

bool Engine::isLoaded() const
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    return d->encoder && d->decoder;
#else
    return false;
#endif
}

bool Engine::hasSeen() const
{
    return !d->embedding.empty();
}

bool Engine::load(const QString &encoderPath, const QString &decoderPath, QString *error)
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    if (!Pic::Inpaint::isSupported(error))
        return false;
    try {
        d->env = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_ERROR, "pagedesigner-segment");
        Ort::SessionOptions options;
        // As Magic Eraser: half the cores, at most four (a desktop in use).
        options.SetIntraOpNumThreads(std::clamp(QThread::idealThreadCount() / 2, 1, 4));
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        const QByteArray a = QFile::encodeName(encoderPath), b = QFile::encodeName(decoderPath);
        d->encoder = std::make_unique<Ort::Session>(*d->env, a.constData(), options);
        d->decoder = std::make_unique<Ort::Session>(*d->env, b.constData(), options);
        if (d->encoder->GetInputCount() != 1 || d->decoder->GetInputCount() != 6
            || d->decoder->GetOutputCount() < 2)
            throw Ort::Exception("the files are not MobileSAM's encoder and decoder",
                                 ORT_INVALID_GRAPH);
        d->run = std::make_unique<Ort::RunOptions>();
        d->embedding.clear();
        return true;
    } catch (const Ort::Exception &e) {
        d->encoder.reset();
        d->decoder.reset();
        d->run.reset();
        if (error)
            *error = QStringLiteral("Could not load the model: %1").arg(QString::fromUtf8(e.what()));
        return false;
    }
#else
    Q_UNUSED(encoderPath);
    Q_UNUSED(decoderPath);
    return Pic::Inpaint::isSupported(error);
#endif
}

void Engine::cancel()
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    if (d->run)
        d->run->SetTerminate();
#endif
}

bool Engine::see(const QImage &picture, QString *error)
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    if (!isLoaded()) {
        if (error)
            *error = QStringLiteral("The model is not loaded.");
        return false;
    }
    if (picture.isNull()) {
        if (error)
            *error = QStringLiteral("There is no picture to look at.");
        return false;
    }
    d->embedding.clear();
    // The longer side to 1024; the encoder pads the rest itself. It takes
    // height × width × RGB, 0…255, and normalises them itself too.
    const double scale = double(kSide) / std::max(picture.width(), picture.height());
    const QSize seen(std::max(1, qRound(picture.width() * scale)),
                     std::max(1, qRound(picture.height() * scale)));
    const QImage rgb = picture.convertToFormat(QImage::Format_RGB888)
                           .scaled(seen, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                           .convertToFormat(QImage::Format_RGB888);
    std::vector<float> pixels(size_t(seen.width()) * seen.height() * 3);
    for (int y = 0; y < seen.height(); ++y) {
        const uchar *p = rgb.constScanLine(y);
        float *q = pixels.data() + size_t(y) * seen.width() * 3;
        for (int x = 0; x < seen.width() * 3; ++x)
            q[x] = p[x];
    }
    try {
        const auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        const int64_t shape[] = {seen.height(), seen.width(), 3};
        Ort::Value input =
            Ort::Value::CreateTensor<float>(memory, pixels.data(), pixels.size(), shape, 3);
        const char *in[] = {"input_image"};
        const char *out[] = {"image_embeddings"};
        d->run->UnsetTerminate();
        auto outputs = d->encoder->Run(*d->run, in, &input, 1, out, 1);
        const auto info = outputs.front().GetTensorTypeAndShapeInfo();
        const float *data = outputs.front().GetTensorData<float>();
        d->embedding.assign(data, data + info.GetElementCount());
        d->picture = picture.size();
        d->seen = seen;
        return true;
    } catch (const Ort::Exception &e) {
        if (error)
            *error = QString::fromUtf8(e.what()).contains(QLatin1String("terminate"),
                                                          Qt::CaseInsensitive)
                ? QStringLiteral("Cancelled.")
                : QStringLiteral("The model failed: %1").arg(QString::fromUtf8(e.what()));
        return false;
    }
#else
    Q_UNUSED(picture);
    Pic::Inpaint::isSupported(error);
    return false;
#endif
}

QVector<Candidate> Engine::answers(const Prompt &prompt, QString *error)
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    if (!isLoaded() || d->embedding.empty()) {
        if (error)
            *error = QStringLiteral("The picture has not been read yet.");
        return {};
    }
    if (prompt.isEmpty())
        return {};
    std::vector<float> coords, labels;
    encodePrompt(prompt, double(d->seen.width()) / d->picture.width(), &coords, &labels);
    const int64_t n = int64_t(labels.size());
    std::vector<float> noMask(256 * 256, 0.f);
    float hasMask = 0;
    // Asked for at the size the encoder read, not the picture's own: four
    // float masks of a 24-megapixel photograph would be 384 MB.
    float size[] = {float(d->seen.height()), float(d->seen.width())};
    try {
        const auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        const int64_t embeddingShape[] = {1, 256, 64, 64};
        const int64_t coordShape[] = {1, n, 2}, labelShape[] = {1, n};
        const int64_t maskShape[] = {1, 1, 256, 256}, one[] = {1}, two[] = {2};
        Ort::Value inputs[] = {
            Ort::Value::CreateTensor<float>(memory, d->embedding.data(), d->embedding.size(),
                                            embeddingShape, 4),
            Ort::Value::CreateTensor<float>(memory, coords.data(), coords.size(), coordShape, 3),
            Ort::Value::CreateTensor<float>(memory, labels.data(), labels.size(), labelShape, 2),
            Ort::Value::CreateTensor<float>(memory, noMask.data(), noMask.size(), maskShape, 4),
            Ort::Value::CreateTensor<float>(memory, &hasMask, 1, one, 1),
            Ort::Value::CreateTensor<float>(memory, size, 2, two, 1)};
        const char *in[] = {"image_embeddings", "point_coords", "point_labels",
                            "mask_input",       "has_mask_input", "orig_im_size"};
        const char *out[] = {"masks", "iou_predictions"};
        Ort::RunOptions run;
        auto outputs = d->decoder->Run(run, in, inputs, 6, out, 2);
        const auto dims = outputs[0].GetTensorTypeAndShapeInfo().GetShape();
        if (dims.size() != 4 || dims[2] != d->seen.height() || dims[3] != d->seen.width()) {
            if (error)
                *error = QStringLiteral("The model gave back masks of the wrong size.");
            return {};
        }
        const int count = int(dims[1]), w = int(dims[3]), h = int(dims[2]);
        const float *logits = outputs[0].GetTensorData<float>();
        const float *scores = outputs[1].GetTensorData<float>();
        QVector<Candidate> found;
        for (int k = 0; k < count; ++k) {
            Candidate c;
            c.score = scores[k];
            c.mask = QImage(w, h, QImage::Format_Grayscale8);
            const float *plane = logits + size_t(k) * w * h;
            for (int y = 0; y < h; ++y) {
                uchar *line = c.mask.scanLine(y);
                for (int x = 0; x < w; ++x) {
                    const float l = plane[size_t(y) * w + x];
                    if (l > 0)
                        ++c.area;
                    line[x] = uchar(std::clamp(0.5f + l / kEdge, 0.f, 1.f) * 255.f + 0.5f);
                }
            }
            found << c;
        }
        return found;
    } catch (const Ort::Exception &e) {
        if (error)
            *error = QStringLiteral("The model failed: %1").arg(QString::fromUtf8(e.what()));
        return {};
    }
#else
    Q_UNUSED(prompt);
    Pic::Inpaint::isSupported(error);
    return {};
#endif
}

} // namespace Pic::Segment
