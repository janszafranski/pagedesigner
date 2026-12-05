#pragma once

#include <QByteArray>
#include <QImage>
#include <QSize>
#include <QString>
#include <QUrl>

// A picture from a description — docs/CARRY-OVER.md §1's "Create with AI".
//
// **One provider, and it is the free one.** The Python PAGEdesigner offers
// three — Pollinations, OpenAI and Stability — and two of them need the user's
// own API key, kept in `PAGEdesigner.conf` and typed into a settings page.
// Jan settled that on JAN-284: carry the feature, do not carry the provider
// picker and do not carry the key fields, so that this application has no
// credential field anywhere in it and nothing to keep secret on disk.
//
// Pollinations is what the Python app already defaults to, and it needs
// nothing: the request is a plain GET whose path *is* the prompt, and the
// answer is the image bytes. There is no account, no sign-in, no token and no
// header. What it does need is the internet, so every failure here ends in one
// sentence a person can act on rather than in an empty frame.
//
// **Measured against the live endpoint on 2026-12-05**, because "it still
// needs no key" is the assumption the whole decision rests on and is not ours
// to assume:
//
//  * `GET /prompt/a%20stone%20lighthouse?width=…&height=…&nologo=true&model=flux`
//    with no credential of any kind answers `200`, `image/jpeg`. The free tier
//    is real and `flux` is in it.
//  * It serves **one picture every 45 seconds per address** and refuses the
//    rest with `402 FREE_LIMIT`, naming the seconds to wait in the sentence of
//    a JSON body — and `503` when the whole free service is at its limit.
//    Pressing Generate twice in a minute is a normal thing to do, so those two
//    get busyMessage() and not a message about the description. Both refusals
//    advertise an API key; this application does not take one and says
//    "wait", which is the honest version of the same information.
//  * `nologo=true` is sent, as the Python app sends it, and the free tier
//    **marks the picture anyway** — a small `pollinations.ai` in the corner.
//    That is the free service's own attribution and this does not go looking
//    for a way round it; the dialog says so instead, because the next thing
//    this application does with a picture is put it in a press-ready PDF and
//    a mark discovered on the proof is a mark discovered too late.
//
// Synchronous, for the reason `app/src/app/Update.h` gives about the update
// check: this is only ever called from a dialog the user has just pressed
// Generate in, and a result that arrives after the window has moved on is a
// harder thing to get right than it is worth. The timeout is what keeps it
// honest.
namespace Pic {
namespace Ai {

/** The provider's name, as the dialog and every message say it. One name,
 *  because there is one provider. */
QString providerName();

/** `https://image.pollinations.ai/prompt/` — the prompt goes on the end. */
QString defaultEndpoint();

/** The endpoint in force. Overridable **in this process only**: it is not a
 *  preference, it is not read from or written to `PAGEdesigner.conf`, and no
 *  dialog shows it. It exists so the tests can drive the whole of generate()
 *  with no internet: at an address with nothing listening for the failure
 *  messages, and at a provider of their own on the loopback interface for the
 *  success path. The same seam `App::Update`'s test uses, for the same
 *  reason. */
QString endpoint();
/** @a base empty restores defaultEndpoint(). */
void setEndpoint(const QString &base);

/** The URL a prompt is fetched from. Public because "what did it ask for" is
 *  the first question about a request that went wrong. */
QUrl imageUrl(const QString &prompt, const QSize &size);

/** The default picture size, 1024×1024 — the Python app's, and a square is
 *  what the free endpoint is quickest at. */
QSize defaultSize();

struct Result
{
    /** True when `image` holds a picture. False means nothing was made, and
     *  `error` is the one sentence to show. */
    bool ok = false;
    QImage image;
    QString error;
};

/** The sentences generate() can fail with. Public so a test asserts the
 *  message a person reads rather than an error code, and so the wording lives
 *  in one place. */
QString noPromptMessage();
QString unreachableMessage();
QString timedOutMessage(int timeoutMs);
/** The free service's own limit, which is the refusal a person will actually
 *  meet: measured against the live endpoint on 2026-12-05, it serves one
 *  picture every 45 seconds per address and says so with HTTP 402
 *  `FREE_LIMIT`. Pressing Generate twice in a minute is a normal thing to do,
 *  so it gets a sentence about waiting rather than one about the description.
 *  @a retryAfterSeconds of 0 means the provider did not say how long. */
QString busyMessage(int retryAfterSeconds);
QString refusedMessage(int httpStatus);
QString notAPictureMessage();

/** How long the provider asked us to wait, in seconds, or 0 when it did not
 *  say. Public so the test can assert the parse against the refusal the live
 *  endpoint really sends. */
int retryAfterSeconds(const QByteArray &retryAfterHeader, const QByteArray &body);

/** Make a picture from @a prompt.
 *
 *  Two minutes by default, because the free endpoint queues and a slow answer
 *  is still an answer; the dialog says what is happening while it waits. */
Result generate(const QString &prompt, const QSize &size = defaultSize(),
                int timeoutMs = 120000);

} // namespace Ai
} // namespace Pic
