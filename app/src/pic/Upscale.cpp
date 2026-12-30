#include "Upscale.h"

#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QThread>

#include <algorithm>
#include <cmath>
#include <vector>

#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
#define ORT_API_MANUAL_INIT
#include <onnxruntime_cxx_api.h>
#undef ORT_API_MANUAL_INIT
#endif

namespace Pic::Upscale {

namespace {

constexpr int kScale = 4;

QImage failWith(QString *error, const QString &why)
{
    if (error)
        *error = why;
    return QImage();
}

} // namespace

const Pic::Inpaint::Model &model()
{
    static const Pic::Inpaint::Model m{
        QStringLiteral("Real-ESRGAN"),
        QStringLiteral("realesr-general-x4v3.onnx"),
        QStringLiteral("https://huggingface.co/vlad-grig/realesr-general-x4v3-onnx/resolve/"
                       "0e95d93e454cf6b5de9bdf5a1c9e7ec340d38231/onnx/model.onnx"),
        QStringLiteral("7b10e80021ec3e0ff35017ae5022791879d93a799b2e201e1010a37510202266"),
        4866420,
        QStringLiteral("BSD-3-Clause"),
        QStringLiteral("https://raw.githubusercontent.com/xinntao/Real-ESRGAN/"
                       "a4abfb2979a7bbff3f69f58f58ae324608821e27/LICENSE"),
        QStringLiteral("https://github.com/xinntao/Real-ESRGAN"),
    };
    return m;
}

QString modelDirectory()
{
    const QString named = qEnvironmentVariable("PAGEDESIGNER_UPSCALE_MODEL");
    if (!named.isEmpty())
        return QFileInfo(named).absolutePath();
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/models/realesrgan");
}

QString modelPath()
{
    const QString named = qEnvironmentVariable("PAGEDESIGNER_UPSCALE_MODEL");
    if (!named.isEmpty())
        return named;
    return modelDirectory() + QLatin1Char('/') + model().fileName;
}

bool isInstalled()
{
    const QFileInfo file(modelPath());
    return file.isFile() && file.size() == model().bytes;
}

bool download(const std::function<bool(qint64, qint64)> &progress, QString *error)
{
    return Pic::Inpaint::fetchModel(
        model(), modelDirectory(), modelPath(),
        QStringLiteral("super-resolution model (realesr-general-x4v3), used by PAGEdesigner's "
                       "Upscale"),
        QStringLiteral("Real-ESRGAN, Xintao Wang et al., github.com/xinntao/Real-ESRGAN, "
                       "release v0.2.5.0 realesr-general-x4v3.pth (sha256 8dc7edb9ac80ccdc30c3"
                       "a5dca6616509367f05fbc184ad95b731f05bece96292), exported to ONNX with "
                       "its weights unchanged"),
        progress, error);
}

QVector<Tile> tiles(const QSize &size, int side, int margin)
{
    QVector<Tile> out;
    if (size.isEmpty() || side <= 0)
        return out;
    const QRect bounds(QPoint(0, 0), size);
    for (int y = 0; y < size.height(); y += side)
        for (int x = 0; x < size.width(); x += side) {
            const QRect keep = QRect(x, y, side, side) & bounds;
            out << Tile{keep.adjusted(-margin, -margin, margin, margin) & bounds, keep};
        }
    return out;
}

QImage upscale(const QImage &image, int factor, const Enlarger &enlarge,
               const std::function<bool(int, int)> &progress, QString *error)
{
    if (image.isNull())
        return failWith(error, QStringLiteral("There is no picture to upscale."));
    if (factor != 2 && factor != 4)
        return failWith(error, QStringLiteral("Upscale makes a picture two or four times bigger."));
    if (qint64(image.width()) * image.height() * factor * factor > kMostPixels)
        return failWith(error, QStringLiteral("%1 × %2 would be bigger than PAGEdesigner can "
                                              "make on this computer (%3 megapixels at most).")
                                   .arg(image.width() * factor)
                                   .arg(image.height() * factor)
                                   .arg(kMostPixels / 1'000'000));

    const QImage rgb = image.convertToFormat(QImage::Format_RGB888);
    const bool alpha = image.hasAlphaChannel();
    QImage result(image.size() * factor, alpha ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    if (result.isNull())
        return failWith(error, QStringLiteral("Not enough memory for a picture that big."));

    const QVector<Tile> squares = tiles(image.size());
    const int halve = kScale / factor;  // 1 for ×4, 2 for ×2
    for (int n = 0; n < squares.size(); ++n) {
        if (progress && !progress(n, squares.size()))
            return failWith(error, QStringLiteral("Cancelled."));
        const Tile &t = squares.at(n);
        QString why;
        const QImage big = enlarge(rgb.copy(t.square), &why);
        if (big.isNull() || big.size() != t.square.size() * kScale)
            return failWith(error, why.isEmpty() ? QStringLiteral("The model gave nothing back.")
                                                 : why);
        const QImage in = big.convertToFormat(QImage::Format_RGB888);
        // The kept part, out of the margin, at the result's scale; for ×2
        // each 2 × 2 of the model's answer averaged into one pixel.
        const QPoint from = (t.keep.topLeft() - t.square.topLeft()) * kScale;
        for (int y = 0; y < t.keep.height() * factor; ++y) {
            QRgb *dst = reinterpret_cast<QRgb *>(result.scanLine(t.keep.top() * factor + y))
                + t.keep.left() * factor;
            for (int x = 0; x < t.keep.width() * factor; ++x) {
                int sum[3] = {0, 0, 0};
                for (int dy = 0; dy < halve; ++dy) {
                    const uchar *p = in.constScanLine(from.y() + y * halve + dy)
                        + 3 * (from.x() + x * halve);
                    for (int dx = 0; dx < halve; ++dx)
                        for (int c = 0; c < 3; ++c)
                            sum[c] += p[3 * dx + c];
                }
                const int k = halve * halve;
                dst[x] = qRgb((sum[0] + k / 2) / k, (sum[1] + k / 2) / k, (sum[2] + k / 2) / k);
            }
        }
    }
    if (progress)
        progress(squares.size(), squares.size());

    if (alpha) {
        const QImage a = image.convertToFormat(QImage::Format_ARGB32)
                             .scaled(result.size(), Qt::IgnoreAspectRatio,
                                     Qt::SmoothTransformation);
        for (int y = 0; y < result.height(); ++y) {
            QRgb *dst = reinterpret_cast<QRgb *>(result.scanLine(y));
            const QRgb *src = reinterpret_cast<const QRgb *>(a.constScanLine(y));
            for (int x = 0; x < result.width(); ++x)
                dst[x] = (dst[x] & 0x00ffffff) | (src[x] & 0xff000000);
        }
    }
    // Pixels to the metre go up with the pixels, so the picture is the same
    // size on the page and only sharper.
    result.setDotsPerMeterX(image.dotsPerMeterX() * factor);
    result.setDotsPerMeterY(image.dotsPerMeterY() * factor);
    if (error)
        error->clear();
    return result;
}

// ------------------------------------------------------------------- Engine

struct Engine::Private
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    std::unique_ptr<Ort::Env> env;
    std::unique_ptr<Ort::Session> session;
    std::unique_ptr<Ort::RunOptions> run;
    std::string input, output;
#endif
};

Engine::Engine()
    : d(std::make_unique<Private>())
{
}

Engine::~Engine() = default;

bool Engine::isLoaded() const
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    return d->session != nullptr;
#else
    return false;
#endif
}

bool Engine::load(const QString &path, QString *error)
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    // Opens ONNX Runtime and sets up its API for this file too.
    if (!Pic::Inpaint::isSupported(error))
        return false;
    try {
        d->env = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_ERROR, "pagedesigner-upscale");
        Ort::SessionOptions options;
        // As Magic Eraser: half the cores, at most four (a desktop in use).
        options.SetIntraOpNumThreads(std::clamp(QThread::idealThreadCount() / 2, 1, 4));
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        const QByteArray file = QFile::encodeName(path);
        d->session = std::make_unique<Ort::Session>(*d->env, file.constData(), options);
        if (d->session->GetInputCount() != 1 || d->session->GetOutputCount() != 1)
            throw Ort::Exception("the file is not the upscaling model", ORT_INVALID_GRAPH);
        Ort::AllocatorWithDefaultOptions allocator;
        d->input = d->session->GetInputNameAllocated(0, allocator).get();
        d->output = d->session->GetOutputNameAllocated(0, allocator).get();
        d->run = std::make_unique<Ort::RunOptions>();
        return true;
    } catch (const Ort::Exception &e) {
        d->session.reset();
        d->run.reset();
        if (error)
            *error = QStringLiteral("Could not load the model: %1").arg(QString::fromUtf8(e.what()));
        return false;
    }
#else
    Q_UNUSED(path);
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

QImage Engine::enlarge(const QImage &image, QString *error)
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    if (!d->session)
        return failWith(error, QStringLiteral("The model is not loaded."));
    const QImage rgb = image.convertToFormat(QImage::Format_RGB888);
    const int w = rgb.width(), h = rgb.height();
    if (w <= 0 || h <= 0)
        return failWith(error, QStringLiteral("Nothing to enlarge."));
    // Three planes of 0…1 in, three planes of about 0…1 out, four times as
    // wide and high.
    const size_t plane = size_t(w) * h;
    std::vector<float> pixels(3 * plane);
    for (int y = 0; y < h; ++y) {
        const uchar *p = rgb.constScanLine(y);
        for (int x = 0; x < w; ++x)
            for (int c = 0; c < 3; ++c)
                pixels[c * plane + size_t(y) * w + x] = p[3 * x + c] / 255.f;
    }
    try {
        const auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        const int64_t shape[] = {1, 3, h, w};
        Ort::Value input =
            Ort::Value::CreateTensor<float>(memory, pixels.data(), pixels.size(), shape, 4);
        const char *inputNames[] = {d->input.c_str()};
        const char *outputNames[] = {d->output.c_str()};
        d->run->UnsetTerminate();
        auto outputs = d->session->Run(*d->run, inputNames, &input, 1, outputNames, 1);
        const auto dims = outputs.front().GetTensorTypeAndShapeInfo().GetShape();
        if (dims.size() != 4 || dims[1] != 3 || dims[2] != h * kScale || dims[3] != w * kScale)
            return failWith(error, QStringLiteral("The model did not make the picture four times "
                                                  "bigger."));
        const float *out = outputs.front().GetTensorData<float>();
        const int W = w * kScale, H = h * kScale;
        const size_t big = size_t(W) * H;
        QImage result(W, H, QImage::Format_RGB888);
        for (int y = 0; y < H; ++y) {
            uchar *p = result.scanLine(y);
            for (int x = 0; x < W; ++x)
                for (int c = 0; c < 3; ++c)
                    p[3 * x + c] = uchar(
                        std::clamp(out[c * big + size_t(y) * W + x] * 255.f + 0.5f, 0.f, 255.f));
        }
        return result;
    } catch (const Ort::Exception &e) {
        return failWith(error,
                        QString::fromUtf8(e.what()).contains(QLatin1String("terminate"),
                                                             Qt::CaseInsensitive)
                            ? QStringLiteral("Cancelled.")
                            : QStringLiteral("The model failed: %1")
                                  .arg(QString::fromUtf8(e.what())));
    }
#else
    Q_UNUSED(image);
    Pic::Inpaint::isSupported(error);
    return {};
#endif
}

} // namespace Pic::Upscale
