#pragma once

#include "Colour.h"

#include <QImage>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <memory>

// ICC colour management (parity H, "Colour management: ICC profiles for display
// and output").
//
// Three profiles decide what a colour looks like and what it prints as:
//
//   - the **working** RGB and CMYK profiles, which say what the publication's
//     own numbers mean,
//   - the **display** profile, which says what this screen does with them,
//   - and the embedded profile of every placed picture, which says what *that
//     file's* numbers mean.
//
// Without management, the application uses the textbook conversions in
// Colour.cpp and says so. That is a real mode and not a failure: it is what a
// publication destined for a laser printer wants, and it is the only mode
// available on a machine with no profiles installed. What it must never do is
// pretend: `isManaged()` answers which of the two is running, and the Colour
// panel's out-of-gamut mark is only shown when there is an output profile to
// be out of the gamut of.
namespace Ink {

/** The rendering intent, ICC's four. */
enum class Intent {
    Perceptual,
    RelativeColorimetric,
    Saturation,
    AbsoluteColorimetric,
};

QString intentToken(Intent intent);
Intent intentFromToken(const QString &token);
QString intentName(Intent intent);

/** The publication's colour management, saved with it.
 *
 *  Paths rather than embedded profiles: a profile is the printer's, it is
 *  often megabytes, and a publication that carried a copy would go stale the
 *  moment the printer sent a new one. `P8`'s PDF/X export embeds the output
 *  profile in the PDF, where it belongs. */
struct CmsSettings
{
    /** Off by default. X9 is the same: colour management is something you turn
     *  on when the job needs it (`X9` p. 10, Publication Setup ▸ Intent). */
    bool enabled = false;
    /** The publication's primary colour mode — `Space::Rgb` or `Space::Cmyk`.
     *  It is what a new colour is authored in and what the preflight check
     *  measures a job against, not a conversion applied to anything. */
    Space primary = Space::Cmyk;

    QString rgbProfile;     //!< empty means built-in sRGB
    QString cmykProfile;    //!< empty means the textbook conversion
    QString greyProfile;
    QString displayProfile; //!< empty means "assume the screen is sRGB"

    Intent intent = Intent::RelativeColorimetric;
    bool blackPointCompensation = true;
    /** Convert a placed picture from its own embedded profile into the
     *  publication's working space, or leave its numbers alone (`X5`'s
     *  "allow or ignore image colour conversion to the document's working
     *  space"). */
    bool convertImages = true;

    QJsonObject toJson() const;
    static CmsSettings fromJson(const QJsonObject &o);
    bool operator==(const CmsSettings &o) const;
    bool operator!=(const CmsSettings &o) const { return !(*this == o); }
};

/** The engine: the loaded profiles and the transforms between them.
 *
 *  Copying one is cheap and shares the loaded profiles, so a publication can
 *  hand it out by value. Building one loads profiles from disk, which is why
 *  it is built once per settings change rather than per colour.
 */
class Cms
{
public:
    /** Whether this build has an ICC engine at all. False is a build without
     *  LittleCMS, where the textbook conversions are used throughout and
     *  `isManaged()` is always false. */
    static bool isSupported();

    Cms();
    explicit Cms(const CmsSettings &settings);

    const CmsSettings &settings() const;
    /** True when a transform is actually in use — management is on, the engine
     *  is there, and the profiles it needs loaded. */
    bool isManaged() const;
    /** True when there is a CMYK output profile, which is what separation and
     *  the gamut check need. */
    bool hasOutputProfile() const;
    /** Why a profile did not load, or empty. Shown in the Options dialog
     *  rather than swallowed: a printer's profile that silently failed to load
     *  is a job printed in the wrong colours. */
    QString errorString() const;
    /** The loaded profiles' own descriptions, for the Options dialog. */
    QString profileDescription(const QString &path) const;

    /** @a colour as this display should show it. Takes an unnamed colour — a
     *  spot or a scheme slot has to be resolved against the palette first, and
     *  Ink::display() in Pipeline.h is the function that does both. */
    QColor displayColour(const Colour &colour) const;

    /** @a colour as process ink for the output profile, 0…1 per channel.
     *  Unmanaged, this is Colour.cpp's conversion; managed, it is the output
     *  profile's. Either way it is the one place an RGB colour becomes ink. */
    void toOutput(const Colour &colour, double cmyk[4]) const;

    /** True when @a colour cannot be printed by the output profile — the
     *  Colour panel's out-of-gamut mark. False when there is no output profile
     *  to judge against, because "unknown" must not read as "out of gamut". */
    bool isOutOfGamut(const Colour &colour) const;

    /** @a image converted from its own embedded profile into the working RGB
     *  space, when `convertImages` says to and the image says what it is.
     *  Returns the image unchanged otherwise — which is a decision and not a
     *  failure (`X5` p. 680). */
    QImage convertImage(const QImage &image) const;

    /** Profiles found on this machine, as paths. The Options dialog's
     *  drop-downs are built from this; it is a search of the usual
     *  directories, so an empty list means "none installed" rather than
     *  "none supported". */
    static QStringList installedProfiles();

private:
    struct Impl;
    std::shared_ptr<Impl> m_impl;
};

} // namespace Ink
