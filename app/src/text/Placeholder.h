#pragma once

#include <QString>
#include <QStringList>

// Fill with Placeholder Text — `F5`, carried over from the Python
// PAGEdesigner (`fill_placeholder_text()`, docs/CARRY-OVER.md §1) and also
// PagePlus's own Text ▸ Fill with Placeholder Text.
//
// The sentences are Jan's own list, ported outright as docs/CLEAN-ROOM.md
// allows, and so is the salting: two frames on one page are filled from
// different points in the list so that they do not read identically. Pressing
// `F5` again on the same frame gives different copy, which is what the current
// app does and what makes it usable for roughing out a layout.
namespace Text {
namespace Placeholder {

/** The ten greeking sentences, in order. */
QStringList sentences();

/** @a paragraphs paragraphs of @a sentencesEach sentences, starting at the
 *  sentence @a salt picks. Paragraphs are separated by newlines, which is what
 *  Story::fromPlainText and Story::insert both read as paragraph breaks. */
QString text(int paragraphs = 3, int sentencesEach = 4, int salt = 0);

/** Enough paragraphs to fill a frame of @a height points whose text is set at
 *  @a pointSize with @a lineHeight line spacing, over @a columns columns —
 *  the arithmetic the Python app does before calling `lorem_html`. @a salt is
 *  usually the object's id, so each frame on a page reads differently. */
QString forFrame(double height, double pointSize, double lineHeight, int columns,
                 const QString &salt);

/** A single line for an artistic-text object, which wants a heading and not a
 *  paragraph of greeking. */
QString heading();

} // namespace Placeholder
} // namespace Text
