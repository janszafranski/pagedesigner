#pragma once

#include "Story.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>
#include <memory>

// Text ▸ Translate Publication… (JAN-1095): every story, note and table cell
// of a publication put into another language, on this computer's CPU.
//
// The models are Opus-MT (Tiedemann and Thottingal, University of Helsinki),
// one Marian transformer per language pair, as the int8 ONNX exports Xenova
// made of them for Transformers.js. Each pair is about 107 MB, downloaded the
// first time it is chosen after its size and licence have been said, with the
// licence read from the original Helsinki-NLP package and kept beside it.
//
// Argos Translate was the card's first choice. Its models are the same kind of
// Marian model, but in CTranslate2's format, and CTranslate2 is not packaged
// for this machine's distribution; these run on the ONNX Runtime Magic Eraser
// already opens, so translating needs nothing installed that was not already.
// SentencePiece's tokenising is written here (Tokeniser) for the same reason.
//
// A pair with no model of its own goes through English, as Argos does.
namespace Text::Translate {

/** One downloadable file of a model, pinned by checksum. */
struct File
{
    QString name;    ///< in the repository, "onnx/encoder_model_quantized.onnx"
    QString sha256;  ///< lower-case hex
    qint64 bytes = 0;
};

/** One direction of one language pair: an Opus-MT model. */
struct Pair
{
    QString from;  ///< ISO 639-1, "en"
    QString to;
    QString commit;          ///< of Xenova/opus-mt-<from>-<to>
    QString originalCommit;  ///< of Helsinki-NLP/opus-mt-<from>-<to>
    QString licence;         ///< as the original package's card declares it
    /** The original package has a LICENSE file of its own; otherwise the
     *  licence's text is fetched from its publisher. */
    bool licenceFile = false;
    /** The target-language token a many-language model needs first,
     *  ">>cmn_Hans<<", or empty. */
    QString prefix;
    QVector<File> files;  ///< encoder, decoder, source.spm, vocab.json, config.json
    QString repository() const;  ///< "Xenova/opus-mt-en-de"
    QString original() const;    ///< "Helsinki-NLP/opus-mt-en-de"
    qint64 bytes() const;
    QString licenceUrl() const;
};

/** A language this can translate from or to, with its name in English. */
struct Language
{
    QString code;  ///< "de"
    QString name;  ///< "German"
};
/** Every language offered, English first and then by name. */
QVector<Language> languages();
QString languageName(const QString &code);
/** The language of a CharFormat::language value — "de" for "de_DE". */
QString codeOf(const QString &locale);
/** The locale translated text is marked with, so spelling and hyphenation
 *  follow it: "de_DE" for "de". */
QString localeFor(const QString &code);

const Pair *pair(const QString &from, const QString &to);
/** The models that take @a from to @a to: one when there is a direct one, two
 *  through English otherwise, none when there is no way. */
QVector<const Pair *> route(const QString &from, const QString &to);
/** The languages @a from can be translated into. */
QStringList targets(const QString &from);

/** Where every model is kept: the application's data folder,
 *  `models/opus-mt/`, one folder per pair. $PAGEDESIGNER_TRANSLATE_MODELS
 *  names another, which is how the tests point at one. */
QString modelRoot();
QString modelDirectory(const Pair &p);
bool isInstalled(const Pair &p);
/** Fetch @a p's files and its licence into modelDirectory(@a p), each file
 *  checked against its checksum before it is kept. Blocking; @a progress
 *  hears bytes so far and in all, and returning false from it cancels. */
bool download(const Pair &p, const std::function<bool(qint64, qint64)> &progress,
              QString *error);

/** SentencePiece's unigram model, read from a `.spm` file, and the Marian
 *  vocabulary that numbers its pieces. */
class Tokeniser
{
public:
    Tokeniser();
    ~Tokeniser();
    bool load(const QString &spmPath, const QString &vocabPath, QString *error);
    /** @a text as model ids, ending with </s>. */
    QVector<qint64> encode(const QString &text) const;
    /** The id of one piece of the vocabulary, or -1. */
    qint64 id(const QString &piece) const;
    /** The pieces encode() cuts @a text into, for the tests. */
    QStringList pieces(const QString &text) const;
    /** Ids back to text, special ids left out. */
    QString decode(const QVector<qint64> &ids) const;

private:
    struct Private;
    std::unique_ptr<Private> d;
};

/** One loaded model. Loading takes a second and about 300 MB. */
class Engine
{
public:
    Engine();
    ~Engine();
    Engine(const Engine &) = delete;
    Engine &operator=(const Engine &) = delete;

    /** Load @a p's model from modelDirectory(@a p): its encoder, decoder,
     *  tokeniser and config. False, with @a error, when it cannot be. */
    bool load(const Pair &p, QString *error);
    bool isLoaded() const;
    /** One sentence. Safe on a worker thread, one call at a time. Null (and
     *  @a error) on failure or after cancel(). */
    QString translate(const QString &sentence, QString *error);
    void cancel();

private:
    struct Private;
    std::unique_ptr<Private> d;
};

/** The sentences of @a paragraphs that need translating, in order, each once.
 *  What translated() will ask @a translator for, so a caller can count them
 *  and translate them in one go. */
QStringList sentencesOf(const QVector<Paragraph> &paragraphs);

/** @a paragraphs with every sentence replaced by @a done's translation of it.
 *  Paragraph styles and formats are kept. Each translated sentence takes the
 *  character formatting of most of the sentence it replaces, marked with
 *  @a locale. Anchors, note marks, tabs and breaks stay where they were
 *  between the sentences. @a mixed counts sentences whose formatting changed
 *  inside them and so now take one formatting. */
QVector<Paragraph> translated(const QVector<Paragraph> &paragraphs,
                              const QHash<QString, QString> &done, const QString &locale,
                              int *mixed = nullptr);

} // namespace Text::Translate
