#pragma once

#include "Story.h"

#include <QString>
#include <QVector>

// Find and Replace (parity E, "Find and Replace across the publication").
//
// It works on `Story::plainText()` and maps the answer back through
// `Story::toOffset()` and `fromOffset()`, which are exact inverses. That is
// why a search can be a plain string search over a flat string and still
// return a structured range: the structure and the flat string are two views
// of the same thing, not two copies of it.
//
// "Across the publication" is the caller's loop — a publication holds stories
// and this holds the search — because what counts as the next story depends on
// where the frames are, and only the publication knows that.
namespace Text {
namespace Find {

struct Options
{
    QString what;
    bool matchCase = false;
    bool wholeWord = false;
    /** Treat `what` as a regular expression. PagePlus does not offer this;
     *  it costs nothing here and the Find dialog has the checkbox. */
    bool regularExpression = false;
    /** Search up the story rather than down it. */
    bool backwards = false;
    /** Carry on from the other end when the end is reached. */
    bool wrap = true;
};

struct Match
{
    bool found = false;
    Range range;
    /** What was actually matched, for the dialog's "replaced 'x' with 'y'". */
    QString text;
};

/** The first match at or after @a from — or, searching backwards, the last one
 *  that ends at or before it. */
Match find(const Story &story, const Options &options, const Caret &from);

/** Replace @a range with @a with and return where the replacement ends, so
 *  that Replace-then-Find does not match inside its own replacement. */
Caret replace(Story &story, const Range &range, const QString &with);

/** Replace every match in @a story. Returns how many. */
int replaceAll(Story &story, const Options &options, const QString &with);

/** Every match in @a story, for a count and for the "found 12" readout. */
QVector<Range> all(const Story &story, const Options &options);

} // namespace Find
} // namespace Text
