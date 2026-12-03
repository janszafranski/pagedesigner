#include "Cms.h"

#include <QColorSpace>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

#ifdef PAGEDESIGNER_HAVE_LCMS
#include <lcms2.h>
#endif

namespace Ink {

QString intentToken(Intent intent)
{
    switch (intent) {
    case Intent::Perceptual:
        return QStringLiteral("perceptual");
    case Intent::RelativeColorimetric:
        return QStringLiteral("relative");
    case Intent::Saturation:
        return QStringLiteral("saturation");
    case Intent::AbsoluteColorimetric:
        return QStringLiteral("absolute");
    }
    return QStringLiteral("relative");
}

Intent intentFromToken(const QString &token)
{
    if (token == QLatin1String("perceptual"))
        return Intent::Perceptual;
    if (token == QLatin1String("saturation"))
        return Intent::Saturation;
    if (token == QLatin1String("absolute"))
        return Intent::AbsoluteColorimetric;
    return Intent::RelativeColorimetric;
}

QString intentName(Intent intent)
{
    switch (intent) {
    case Intent::Perceptual:
        return QStringLiteral("Perceptual");
    case Intent::RelativeColorimetric:
        return QStringLiteral("Relative Colorimetric");
    case Intent::Saturation:
        return QStringLiteral("Saturation");
    case Intent::AbsoluteColorimetric:
        return QStringLiteral("Absolute Colorimetric");
    }
    return QStringLiteral("Relative Colorimetric");
}

// ---------------------------------------------------------------- settings

QJsonObject CmsSettings::toJson() const
{
    QJsonObject o;
    if (enabled)
        o[QStringLiteral("enabled")] = true;
    o[QStringLiteral("primary")] = spaceToken(primary);
    if (!rgbProfile.isEmpty())
        o[QStringLiteral("rgbProfile")] = rgbProfile;
    if (!cmykProfile.isEmpty())
        o[QStringLiteral("cmykProfile")] = cmykProfile;
    if (!greyProfile.isEmpty())
        o[QStringLiteral("greyProfile")] = greyProfile;
    if (!displayProfile.isEmpty())
        o[QStringLiteral("displayProfile")] = displayProfile;
    o[QStringLiteral("intent")] = intentToken(intent);
    if (!blackPointCompensation)
        o[QStringLiteral("blackPointCompensation")] = false;
    if (!convertImages)
        o[QStringLiteral("convertImages")] = false;
    return o;
}

CmsSettings CmsSettings::fromJson(const QJsonObject &o)
{
    CmsSettings s;
    s.enabled = o.value(QStringLiteral("enabled")).toBool();
    bool ok = false;
    const Space primary = spaceFromToken(o.value(QStringLiteral("primary")).toString(), &ok);
    // Only the two the control offers. A file saying "hsl" is a file that was
    // hand-edited, and CMYK is the safer of the two to fall back to in a print
    // application.
    s.primary = (ok && (primary == Space::Rgb || primary == Space::Cmyk)) ? primary
                                                                         : Space::Cmyk;
    s.rgbProfile = o.value(QStringLiteral("rgbProfile")).toString();
    s.cmykProfile = o.value(QStringLiteral("cmykProfile")).toString();
    s.greyProfile = o.value(QStringLiteral("greyProfile")).toString();
    s.displayProfile = o.value(QStringLiteral("displayProfile")).toString();
    s.intent = intentFromToken(o.value(QStringLiteral("intent")).toString());
    s.blackPointCompensation =
        o.value(QStringLiteral("blackPointCompensation")).toBool(true);
    s.convertImages = o.value(QStringLiteral("convertImages")).toBool(true);
    return s;
}

bool CmsSettings::operator==(const CmsSettings &o) const
{
    return enabled == o.enabled && primary == o.primary && rgbProfile == o.rgbProfile
        && cmykProfile == o.cmykProfile && greyProfile == o.greyProfile
        && displayProfile == o.displayProfile && intent == o.intent
        && blackPointCompensation == o.blackPointCompensation
        && convertImages == o.convertImages;
}

// --------------------------------------------------------------------- impl

#ifdef PAGEDESIGNER_HAVE_LCMS
namespace {

cmsUInt32Number lcmsIntent(Intent intent)
{
    switch (intent) {
    case Intent::Perceptual:
        return INTENT_PERCEPTUAL;
    case Intent::RelativeColorimetric:
        return INTENT_RELATIVE_COLORIMETRIC;
    case Intent::Saturation:
        return INTENT_SATURATION;
    case Intent::AbsoluteColorimetric:
        return INTENT_ABSOLUTE_COLORIMETRIC;
    }
    return INTENT_RELATIVE_COLORIMETRIC;
}

/** A profile handle that closes itself. The engine holds several and is built
 *  and thrown away whenever the settings change, so leaking one would leak a
 *  few megabytes per visit to the Options dialog. */
struct ProfileHandle
{
    cmsHPROFILE h = nullptr;
    ProfileHandle() = default;
    explicit ProfileHandle(cmsHPROFILE p)
        : h(p)
    {
    }
    ~ProfileHandle()
    {
        if (h)
            cmsCloseProfile(h);
    }
    ProfileHandle(const ProfileHandle &) = delete;
    ProfileHandle &operator=(const ProfileHandle &) = delete;
};

struct TransformHandle
{
    cmsHTRANSFORM h = nullptr;
    TransformHandle() = default;
    ~TransformHandle()
    {
        if (h)
            cmsDeleteTransform(h);
    }
    TransformHandle(const TransformHandle &) = delete;
    TransformHandle &operator=(const TransformHandle &) = delete;
};

} // namespace
#endif

struct Cms::Impl
{
    CmsSettings settings;
    QString error;
    bool managed = false;
    bool haveOutput = false;

#ifdef PAGEDESIGNER_HAVE_LCMS
    ProfileHandle rgb;
    ProfileHandle cmyk;
    ProfileHandle grey;
    ProfileHandle display;
    ProfileHandle lab;

    TransformHandle rgbToDisplay;
    TransformHandle cmykToDisplay;
    TransformHandle greyToDisplay;
    TransformHandle rgbToCmykOut;
    TransformHandle cmykToLab;
    TransformHandle rgbToLab;

    cmsHPROFILE open(const QString &path, cmsUInt32Number expected, const char *what)
    {
        if (path.isEmpty())
            return nullptr;
        if (!QFileInfo::exists(path)) {
            error = QStringLiteral("The %1 profile is not where the publication says it is: %2")
                        .arg(QString::fromLatin1(what), path);
            return nullptr;
        }
        cmsHPROFILE p = cmsOpenProfileFromFile(path.toLocal8Bit().constData(), "r");
        if (!p) {
            error = QStringLiteral("The %1 profile could not be read: %2")
                        .arg(QString::fromLatin1(what), path);
            return nullptr;
        }
        if (cmsGetColorSpace(p) != expected) {
            cmsCloseProfile(p);
            error = QStringLiteral("%1 is not a %2 profile")
                        .arg(QFileInfo(path).fileName(), QString::fromLatin1(what));
            return nullptr;
        }
        return p;
    }

    void build()
    {
        if (!settings.enabled)
            return;

        // Silence LittleCMS's own stderr handler: a profile this application
        // chose to try is not a reason to write on the terminal, and the
        // reason a load failed is reported through errorString() instead.
        cmsSetLogErrorHandler(nullptr);

        rgb.h = open(settings.rgbProfile, cmsSigRgbData, "RGB");
        if (!rgb.h)
            rgb.h = cmsCreate_sRGBProfile();
        cmyk.h = open(settings.cmykProfile, cmsSigCmykData, "CMYK");
        grey.h = open(settings.greyProfile, cmsSigGrayData, "greyscale");
        display.h = open(settings.displayProfile, cmsSigRgbData, "display");
        if (!display.h)
            display.h = cmsCreate_sRGBProfile();
        lab.h = cmsCreateLab4Profile(nullptr);

        const cmsUInt32Number in = lcmsIntent(settings.intent);
        const cmsUInt32Number flags =
            settings.blackPointCompensation ? cmsFLAGS_BLACKPOINTCOMPENSATION : 0;

        if (rgb.h && display.h)
            rgbToDisplay.h = cmsCreateTransform(rgb.h, TYPE_RGB_DBL, display.h, TYPE_RGB_DBL,
                                                in, flags);
        if (cmyk.h && display.h)
            cmykToDisplay.h = cmsCreateTransform(cmyk.h, TYPE_CMYK_DBL, display.h,
                                                 TYPE_RGB_DBL, in, flags);
        if (grey.h && display.h)
            greyToDisplay.h = cmsCreateTransform(grey.h, TYPE_GRAY_DBL, display.h,
                                                 TYPE_RGB_DBL, in, flags);
        if (rgb.h && cmyk.h)
            rgbToCmykOut.h = cmsCreateTransform(rgb.h, TYPE_RGB_DBL, cmyk.h, TYPE_CMYK_DBL,
                                                in, flags);
        if (cmyk.h && lab.h)
            cmykToLab.h = cmsCreateTransform(cmyk.h, TYPE_CMYK_DBL, lab.h, TYPE_Lab_DBL,
                                             INTENT_RELATIVE_COLORIMETRIC, 0);
        if (rgb.h && lab.h)
            rgbToLab.h = cmsCreateTransform(rgb.h, TYPE_RGB_DBL, lab.h, TYPE_Lab_DBL,
                                            INTENT_RELATIVE_COLORIMETRIC, 0);

        haveOutput = cmyk.h != nullptr;
        managed = rgbToDisplay.h != nullptr || cmykToDisplay.h != nullptr;
    }
#else
    void build() {}
#endif
};

bool Cms::isSupported()
{
#ifdef PAGEDESIGNER_HAVE_LCMS
    return true;
#else
    return false;
#endif
}

Cms::Cms()
    : m_impl(std::make_shared<Impl>())
{
}

Cms::Cms(const CmsSettings &settings)
    : m_impl(std::make_shared<Impl>())
{
    m_impl->settings = settings;
    if (settings.enabled && !isSupported())
        m_impl->error =
            QStringLiteral("This build has no ICC engine, so colour management is off. "
                           "Install LittleCMS (lcms2) and rebuild.");
    m_impl->build();
}

const CmsSettings &Cms::settings() const
{
    return m_impl->settings;
}

bool Cms::isManaged() const
{
    return m_impl->managed;
}

bool Cms::hasOutputProfile() const
{
    return m_impl->haveOutput;
}

QString Cms::errorString() const
{
    return m_impl->error;
}

QString Cms::profileDescription(const QString &path) const
{
#ifdef PAGEDESIGNER_HAVE_LCMS
    if (path.isEmpty())
        return QString();
    cmsSetLogErrorHandler(nullptr);
    cmsHPROFILE p = cmsOpenProfileFromFile(path.toLocal8Bit().constData(), "r");
    if (!p)
        return QString();
    char text[256] = {0};
    cmsGetProfileInfoASCII(p, cmsInfoDescription, "en", "GB", text, sizeof(text) - 1);
    cmsCloseProfile(p);
    const QString description = QString::fromLatin1(text).trimmed();
    return description.isEmpty() ? QFileInfo(path).fileName() : description;
#else
    return path.isEmpty() ? QString() : QFileInfo(path).fileName();
#endif
}

QColor Cms::displayColour(const Colour &colour) const
{
    const Colour c = colour.tinted();
    if (!c.isSet())
        return QColor();

#ifdef PAGEDESIGNER_HAVE_LCMS
    const Impl &impl = *m_impl;
    const auto out = [&c](const double rgb[3]) {
        QColor q = QColor::fromRgbF(float(std::clamp(rgb[0], 0.0, 1.0)),
                                    float(std::clamp(rgb[1], 0.0, 1.0)),
                                    float(std::clamp(rgb[2], 0.0, 1.0)));
        q.setAlphaF(float(std::clamp(c.alpha, 0.0, 1.0)));
        return q;
    };
    if (c.space == Space::Rgb && impl.rgbToDisplay.h) {
        const double in[3] = {c.ch[0], c.ch[1], c.ch[2]};
        double rgb[3] = {0, 0, 0};
        cmsDoTransform(impl.rgbToDisplay.h, in, rgb, 1);
        return out(rgb);
    }
    if (c.space == Space::Cmyk && impl.cmykToDisplay.h) {
        // LittleCMS reads CMYK doubles as percentages, where the model holds
        // them as fractions. This is the only place the two meet.
        const double in[4] = {c.ch[0] * 100.0, c.ch[1] * 100.0, c.ch[2] * 100.0,
                              c.ch[3] * 100.0};
        double rgb[3] = {0, 0, 0};
        cmsDoTransform(impl.cmykToDisplay.h, in, rgb, 1);
        return out(rgb);
    }
    if (c.space == Space::Grey && impl.greyToDisplay.h) {
        const double in = (1.0 - c.ch[0]) * 100.0;
        double rgb[3] = {0, 0, 0};
        cmsDoTransform(impl.greyToDisplay.h, &in, rgb, 1);
        return out(rgb);
    }
#endif
    // Unmanaged, or a space with no profile for it: the textbook conversion,
    // which is what the whole application used before this phase.
    return c.rgbApproximation();
}

void Cms::toOutput(const Colour &colour, double cmyk[4]) const
{
    cmyk[0] = cmyk[1] = cmyk[2] = cmyk[3] = 0;
    const Colour c = colour.tinted();
    if (!c.isSet())
        return;

    switch (c.space) {
    case Space::Cmyk:
        // Already ink. This is the case the whole pipeline exists for: an
        // authored CMYK value reaches the plate as the numbers that were
        // typed, with no profile in the way and nothing to drift.
        for (int i = 0; i < 4; ++i)
            cmyk[i] = c.ch[i];
        return;
    case Space::Grey:
        cmyk[3] = c.ch[0];
        return;
    case Space::Registration:
        cmyk[0] = cmyk[1] = cmyk[2] = cmyk[3] = 1.0;
        return;
    case Space::Rgb:
    case Space::Hsl:
        break;
    case Space::Spot:
    case Space::Scheme:
    case Space::None:
        // Not this function's business: Pipeline.cpp resolves a named colour
        // before it gets here, and a spot's own plate is not process ink.
        return;
    }

    double rgb[3];
    if (c.space == Space::Hsl) {
        const QColor q = c.rgbApproximation();
        rgb[0] = q.redF();
        rgb[1] = q.greenF();
        rgb[2] = q.blueF();
    } else {
        rgb[0] = c.ch[0];
        rgb[1] = c.ch[1];
        rgb[2] = c.ch[2];
    }

#ifdef PAGEDESIGNER_HAVE_LCMS
    if (m_impl->rgbToCmykOut.h) {
        double out[4] = {0, 0, 0, 0};
        cmsDoTransform(m_impl->rgbToCmykOut.h, rgb, out, 1);
        for (int i = 0; i < 4; ++i)
            cmyk[i] = std::clamp(out[i] / 100.0, 0.0, 1.0);
        return;
    }
#endif
    rgbToCmyk(rgb, cmyk);
}

bool Cms::isOutOfGamut(const Colour &colour) const
{
    if (!hasOutputProfile())
        return false;
#ifdef PAGEDESIGNER_HAVE_LCMS
    const Colour c = colour.tinted();
    if (!c.isSet() || c.isNamed())
        return false;
    // CMYK and greyscale are the output's own spaces: a colour already
    // expressed in ink is printable by definition.
    if (c.isProcess() || c.space == Space::Registration)
        return false;

    const Impl &impl = *m_impl;
    if (!impl.rgbToLab.h || !impl.cmykToLab.h)
        return false;

    double rgb[3];
    const QColor q = c.rgbApproximation();
    if (c.space == Space::Hsl) {
        rgb[0] = q.redF();
        rgb[1] = q.greenF();
        rgb[2] = q.blueF();
    } else {
        rgb[0] = c.ch[0];
        rgb[1] = c.ch[1];
        rgb[2] = c.ch[2];
    }

    // Where it wants to be, and where the press can actually put it. A colour
    // the output profile has to clip comes back a measurably different colour,
    // and that difference is what "out of gamut" means.
    cmsCIELab wanted = {0, 0, 0};
    cmsDoTransform(impl.rgbToLab.h, rgb, &wanted, 1);
    double ink[4] = {0, 0, 0, 0};
    toOutput(c, ink);
    const double inkPercent[4] = {ink[0] * 100.0, ink[1] * 100.0, ink[2] * 100.0,
                                  ink[3] * 100.0};
    cmsCIELab got = {0, 0, 0};
    cmsDoTransform(impl.cmykToLab.h, inkPercent, &got, 1);

    const double dL = wanted.L - got.L;
    const double da = wanted.a - got.a;
    const double db = wanted.b - got.b;
    // ΔE*ab. Two and a half is about where a careful eye starts to see a
    // difference side by side, and it is the threshold the mark is worth
    // showing at: lower and every photograph is flagged.
    return std::sqrt(dL * dL + da * da + db * db) > 2.5;
#else
    return false;
#endif
}

QImage Cms::convertImage(const QImage &image) const
{
    // `X5` p. 680's "allow or ignore image colour conversion to the
    // document's working space". Qt reads a picture's embedded ICC profile
    // into QImage::colorSpace(), which is why this needs no engine: the
    // conversion is a Qt one, and the only decision here is whether to make
    // it.
    if (image.isNull() || !m_impl->settings.convertImages)
        return image;
    const QColorSpace embedded = image.colorSpace();
    if (!embedded.isValid())
        return image;

    QColorSpace working = QColorSpace(QColorSpace::SRgb);
    const QString path = m_impl->settings.rgbProfile;
    if (!path.isEmpty()) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            const QColorSpace fromFile = QColorSpace::fromIccProfile(f.readAll());
            if (fromFile.isValid())
                working = fromFile;
        }
    }
    if (embedded == working)
        return image;
    return image.convertedToColorSpace(working);
}

QStringList Cms::installedProfiles()
{
    QStringList directories;
    // The freedesktop locations, then Qt's own idea of where shared data is,
    // so a profile installed by a distribution and one installed by the user
    // are both found.
    directories << QStringLiteral("/usr/share/color/icc") << QStringLiteral("/usr/local/share/color/icc")
                << QDir::homePath() + QStringLiteral("/.local/share/color/icc")
                << QDir::homePath() + QStringLiteral("/.color/icc")
                << QStringLiteral("/Library/ColorSync/Profiles")
                << QStringLiteral("C:/Windows/System32/spool/drivers/color");
    for (const QString &base : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        directories << base + QStringLiteral("/color/icc");

    QStringList out;
    for (const QString &directory : directories) {
        QDir dir(directory);
        if (!dir.exists())
            continue;
        const QStringList filter{QStringLiteral("*.icc"), QStringLiteral("*.icm"),
                                 QStringLiteral("*.ICC"), QStringLiteral("*.ICM")};
        const QFileInfoList found =
            dir.entryInfoList(filter, QDir::Files | QDir::Readable, QDir::Name);
        for (const QFileInfo &info : found)
            out.append(info.absoluteFilePath());
        // One level down, which is where distributions put a vendor's set.
        const QFileInfoList subdirectories =
            dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &sub : subdirectories) {
            const QFileInfoList inner =
                QDir(sub.absoluteFilePath())
                    .entryInfoList(filter, QDir::Files | QDir::Readable, QDir::Name);
            for (const QFileInfo &info : inner)
                out.append(info.absoluteFilePath());
        }
    }
    out.removeDuplicates();
    return out;
}

} // namespace Ink
