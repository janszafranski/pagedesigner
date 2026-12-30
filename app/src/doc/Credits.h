#pragma once

#include "Publication.h"

#include <QString>
#include <QVector>

namespace Doc {

/** Insert ▸ Credits… and Preflight's attribution check (JAN-1097): what the
 *  pictures and icons from Assets ▸ Online need said about them. */

/** One line for @a credit: its own attribution when it has one, otherwise
 *  "Title" by Creator, Licence, Source — the shape Creative Commons asks for. */
QString creditLine(const Credit &credit);

/** Every credit in @a publication, on its pages and its masters, in page
 *  order, one entry per work: the same photo placed twice is credited once. */
QVector<Credit> credits(const Publication &publication);

/** The credits as text, one line each, under a "Credits" heading — what Copy
 *  puts on the clipboard and Place as Text puts on the page. Empty when there
 *  are none. */
QString creditsText(const Publication &publication);

/** Whether @a credit is said anywhere a reader can see it: the whole line in
 *  the text of some story or field, or the creator's name and the licence
 *  both in one. A credits page at the back counts, which is where a printed
 *  publication usually puts them. */
bool isCredited(const Publication &publication, const Credit &credit);

} // namespace Doc
