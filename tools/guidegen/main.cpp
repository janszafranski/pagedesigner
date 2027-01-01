// guidegen — the User Guide and the Quick Start guide, generated.
//
// docs/CARRY-OVER.md §1: "User Guide and Quick Start, as HTML *and* PDF …
// Real documentation already written for this app. **Regenerate it against the
// new app**; do not start a new manual from nothing."
//
// So this is a regeneration and not a rewrite, and it is generated for the same
// reason the icon set and the specification JSON are: a manual maintained by
// hand describes the application as it was on the day somebody last read it.
// Everything structural here is read out of the artefacts that *are* the
// application —
//
//   - the menu bar, item for item, with its shortcuts  (spec/ui-spec.json)
//   - every tool on the rail, with the hint bar's own line for it
//   - the Studio panels and the rail overlays, with their controls
//   - the modal studios and dialogs
//   - the whole keyboard register, sorted and de-duplicated
//   - every How To topic, with its steps   (app/src/asset/HowTo.h)
//   - the design templates and the themes      (app/src/asset/Templates.h)
//   - where every file is kept                 (app/src/app/)
//
// — so a menu item added tomorrow is in the guide the next time it is built,
// and a shortcut that changes changes here too. The prose between the generated
// parts is written, because "Open ▸ opens" is not a sentence worth generating.
//
// It links `pagedesigner-core` rather than re-reading the JSON by hand, which
// is what makes "the guide describes this build" true rather than hoped.
#include "UiSpec.h"
#include "app/Collection.h"
#include "app/Fonts.h"
#include "app/Options.h"
#include "app/Session.h"
#include "app/Update.h"
#include "app/Versions.h"
#include "asset/Assets.h"
#include "asset/BrandKit.h"
#include "asset/Gallery.h"
#include "asset/HowTo.h"
#include "asset/PagePlusPack.h"
#include "asset/Templates.h"
#include "doc/PagcFile.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHashSeed>
#include <QImage>
#include <QPageSize>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QTextStream>
#include <QUrl>
#include <QUuid>

#include <algorithm>
#include <functional>
#include <optional>

namespace {

QString escape(const QString &text)
{
    return text.toHtmlEscaped();
}

/** The XDG roots the application resolves its paths against, each paired with
 *  the variable a reader can type, and with the default the specification gives
 *  when the variable is unset. */
struct XdgRoot
{
    QStandardPaths::StandardLocation location;
    const char *variable;
    const char *fallback;
};
const XdgRoot kXdgRoots[] = {
    {QStandardPaths::GenericConfigLocation, "$XDG_CONFIG_HOME", "~/.config"},
    {QStandardPaths::GenericDataLocation, "$XDG_DATA_HOME", "~/.local/share"},
    {QStandardPaths::GenericCacheLocation, "$XDG_CACHE_HOME", "~/.cache"},
};

/** The session's XDG roots as they resolved here, longest first — a session can
 *  nest one inside another, and the longest match is the honest one. */
QVector<QPair<QString, QString>> resolvedRoots()
{
    QVector<QPair<QString, QString>> out;
    for (const XdgRoot &root : kXdgRoots) {
        const QString resolved = QStandardPaths::writableLocation(root.location);
        // A root of "/" would match every path in the guide and say nothing.
        if (resolved.size() > 1)
            out.append({resolved, QString::fromLatin1(root.variable)});
    }
    std::sort(out.begin(), out.end(), [](const auto &a, const auto &b) {
        return a.first.size() > b.first.size();
    });
    return out;
}

/** A path the application computed, written the way the reader can act on it:
 *  `$XDG_DATA_HOME/justapagecreator/PAGEdesigner/recovery` rather than whatever
 *  that resolved to on the machine that happened to run the generator.
 *
 *  JAN-211: the paths still come out of the application — `recoveryDirectory()`
 *  and the rest — because a guide that re-derived them by hand would drift from
 *  the code the moment one moved. Only the *root* is put back into the variable
 *  it came from, which is what makes the Where table true for the reader rather
 *  than true for the build machine, and what makes `--check` a test of the
 *  repository rather than of whoever's environment generated the file. */
QString xdgForm(const QString &path)
{
    for (const auto &root : resolvedRoots()) {
        if (path == root.first)
            return root.second;
        if (path.startsWith(root.first + QLatin1Char('/')))
            return root.second + path.mid(root.first.size());
    }
    return path;
}

/** The first path in a finished guide that belongs to this session rather than
 *  to the repository, or empty when there is none.
 *
 *  The guard behind `xdgForm()`: every path printed in a guide has to go
 *  through it, and the way to keep that true a year from now is to refuse to
 *  write a guide with a machine's own directories in it. Without this, the only
 *  thing that notices is `guides-lint` failing on somebody else's clone. */
QString sessionSpecificPath(const QString &html)
{
    QStringList roots;
    for (const auto &root : resolvedRoots())
        roots.append(root.first);
    const QString home = QDir::homePath();
    if (home.size() > 1)
        roots.append(home);
    for (const QString &root : roots) {
        if (html.contains(root))
            return root;
    }
    return {};
}

/** The stylesheet. Deliberately plain and print-first: this is read in a
 *  browser and printed to A4, and a guide that needed a web font would be a
 *  guide that looked wrong on the one machine without it. */
const char *const kStyle = R"CSS(
  body { font-family: "Noto Serif", Georgia, serif; line-height: 1.5;
         max-width: 46em; margin: 2em auto; padding: 0 1em; color: #1b2026; }
  h1 { font-size: 2.1em; margin: 0 0 .2em; }
  h2 { font-size: 1.5em; margin: 2em 0 .4em; border-bottom: 2px solid #d6dde4;
       padding-bottom: .2em; }
  h3 { font-size: 1.15em; margin: 1.6em 0 .3em; }
  p, li { font-size: 1em; }
  code, kbd { font-family: "Noto Sans Mono", monospace; font-size: .92em;
              background: #f2f4f7; padding: .1em .3em; border-radius: 3px; }
  kbd { border: 1px solid #c8d0d8; }
  table { border-collapse: collapse; width: 100%; margin: .8em 0; }
  th, td { text-align: left; vertical-align: top; padding: .3em .5em;
           border-bottom: 1px solid #e4e9ee; font-size: .95em; }
  th { background: #f2f4f7; }
  .lede { font-size: 1.1em; color: #4b5a63; }
  .note { background: #f6f8fa; border-left: 3px solid #2a7d6b; padding: .6em 1em;
          margin: 1em 0; }
  .toc a { text-decoration: none; }
  .figure { text-align: center; margin: 1em 0; }
  .figure img { max-width: 100%; height: auto; }
  ol.parts li { font-size: .95em; }
  footer { margin-top: 3em; padding-top: 1em; border-top: 1px solid #d6dde4;
           color: #6b7680; font-size: .9em; }
)CSS";

/** The repository the guide is generated from, for the pictures under
 *  `assets/guide/` — set once by main(). */
QString g_root;
/** Pictures a guide asked for that are not there: main() refuses to write
 *  a guide with a hole in it. */
QStringList g_missingPictures;

/** A document being built: the HTML, and the table of contents it collects as
 *  it goes. */
class Guide
{
public:
    Guide(const QString &title, const QString &lede)
        : m_title(title)
        , m_lede(lede)
    {
    }

    void chapter(const QString &heading)
    {
        const QString id = slug(heading);
        m_contents.append({heading, id});
        m_body += QStringLiteral("<h2 id=\"%1\">%2</h2>\n").arg(id, escape(heading));
    }
    void section(const QString &heading)
    {
        m_body += QStringLiteral("<h3>%1</h3>\n").arg(escape(heading));
    }
    /** Prose. The one thing here that is written rather than generated, so it
     *  takes HTML as it is. */
    void prose(const QString &html) { m_body += QStringLiteral("<p>%1</p>\n").arg(html); }
    /** One of the pictures of the window `tools/howto-shots.sh` takes
     *  (JAN-1121), from `assets/guide/`, written into the page itself: the
     *  guide is one file wherever it is installed or published, so a picture
     *  beside it would be a picture that is not there. Shown at its own
     *  logical size, which is half its pixels, never wider than a page. */
    void picture(const QString &file, const QString &alt)
    {
        const QString path = g_root + QStringLiteral("/assets/guide/") + file;
        QFile f(path);
        const QImage image(path);
        if (!f.open(QIODevice::ReadOnly) || image.isNull()) {
            g_missingPictures.append(path);
            return;
        }
        constexpr int kPageWidth = 640;
        const QSizeF logical = QSizeF(image.size()) / Asset::kHowToShotRatio;
        const qreal scale = qMin<qreal>(1.0, kPageWidth / logical.width());
        // line-height on the paragraph and not only in the stylesheet:
        // QTextDocument applies the body's 1.5 to the line the picture
        // stands in, which left half a picture's height of white under each
        // one in the PDF.
        m_body += QStringLiteral("<p class=\"figure\" style=\"line-height: 100%\"><img src=\"data:image/png;base64,%1\" "
                                 "width=\"%2\" height=\"%3\" alt=\"%4\"></p>\n")
                      .arg(QString::fromLatin1(f.readAll().toBase64()))
                      .arg(qRound(logical.width() * scale))
                      .arg(qRound(logical.height() * scale))
                      .arg(escape(alt));
    }
    void note(const QString &html)
    {
        m_body += QStringLiteral("<div class=\"note\">%1</div>\n").arg(html);
    }
    void list(const QStringList &items, bool numbered = false, const QString &cls = QString())
    {
        if (items.isEmpty())
            return;
        const QString attr =
            cls.isEmpty() ? QString() : QStringLiteral(" class=\"%1\"").arg(cls);
        m_body += numbered ? QStringLiteral("<ol%1>\n").arg(attr)
                           : QStringLiteral("<ul%1>\n").arg(attr);
        for (const QString &item : items)
            m_body += QStringLiteral("<li>%1</li>\n").arg(item);
        m_body += numbered ? QStringLiteral("</ol>\n") : QStringLiteral("</ul>\n");
    }
    void table(const QStringList &headings, const QVector<QStringList> &rows)
    {
        if (rows.isEmpty())
            return;
        m_body += QStringLiteral("<table>\n<tr>");
        for (const QString &heading : headings)
            m_body += QStringLiteral("<th>%1</th>").arg(escape(heading));
        m_body += QStringLiteral("</tr>\n");
        for (const QStringList &row : rows) {
            m_body += QStringLiteral("<tr>");
            for (const QString &cell : row)
                m_body += QStringLiteral("<td>%1</td>").arg(cell);
            m_body += QStringLiteral("</tr>\n");
        }
        m_body += QStringLiteral("</table>\n");
    }

    QString html() const
    {
        QString contents;
        if (m_contents.size() > 2) {
            contents = QStringLiteral("<h2>Contents</h2>\n<ol class=\"toc\">\n");
            for (const auto &entry : m_contents) {
                contents += QStringLiteral("<li><a href=\"#%1\">%2</a></li>\n")
                                .arg(entry.second, escape(entry.first));
            }
            contents += QStringLiteral("</ol>\n");
        }
        return QStringLiteral(
                   "<!DOCTYPE html>\n<html lang=\"en-GB\">\n<head>\n"
                   "<meta charset=\"utf-8\">\n"
                   "<meta name=\"viewport\" content=\"width=device-width, "
                   "initial-scale=1\">\n"
                   "<title>%1</title>\n<style>%2</style>\n</head>\n<body>\n"
                   "<h1>%1</h1>\n<p class=\"lede\">%3</p>\n%4%5\n"
                   "<footer><p>just a… PAGEdesigner %6 — this guide is generated from "
                   "the application's own specification by "
                   "<code>tools/guidegen</code>, so what it describes is what this "
                   "build does.</p></footer>\n</body>\n</html>\n")
            .arg(escape(m_title), QString::fromLatin1(kStyle), m_lede, contents, m_body,
                 QStringLiteral(PAGEDESIGNER_VERSION));
    }

private:
    static QString slug(const QString &text)
    {
        QString out;
        for (const QChar c : text.toLower()) {
            if (c.isLetterOrNumber())
                out.append(c);
            else if (!out.endsWith(QLatin1Char('-')))
                out.append(QLatin1Char('-'));
        }
        while (out.endsWith(QLatin1Char('-')))
            out.chop(1);
        return out;
    }

    QString m_title;
    QString m_lede;
    QString m_body;
    QVector<QPair<QString, QString>> m_contents;
};

QString kbd(const QString &shortcut)
{
    return shortcut.isEmpty() ? QString()
                              : QStringLiteral("<kbd>%1</kbd>").arg(escape(shortcut));
}

/** Every menu item, flattened, as (route, shortcut). The route reads the way a
 *  person would say it: "File ▸ Export ▸ PDF…". */
QVector<QPair<QString, QString>> menuItems()
{
    QVector<QPair<QString, QString>> out;
    const std::function<void(const QString &, const QVector<UiSpec::MenuItem> &)> walk =
        [&](const QString &prefix, const QVector<UiSpec::MenuItem> &items) {
            for (const UiSpec::MenuItem &item : items) {
                if (item.kind == QLatin1String("sep"))
                    continue;
                const QString route = prefix.isEmpty()
                    ? item.label
                    : QStringLiteral("%1 ▸ %2").arg(prefix, item.label);
                if (!item.items.isEmpty()) {
                    walk(route, item.items);
                    continue;
                }
                out.append({route, item.shortcut});
            }
        };
    for (const UiSpec::Menu &menu : UiSpec::menus())
        walk(menu.label, menu.items);
    return out;
}

// ------------------------------------------------------------- the chapters

void theWindow(Guide &g)
{
    g.chapter(QStringLiteral("The window"));
    // The whole window first, before a single part of it is named (JAN-1121,
    // Jan: "there is no picture for them to know what an 'icon rail' is").
    g.picture(Asset::windowShotFile(),
              QStringLiteral("The PAGEdesigner window with a poster open, its parts numbered"));
    QStringList parts;
    for (const Asset::WindowPart &part : Asset::windowParts())
        parts.append(QStringLiteral("<b>%1</b> — %2").arg(escape(part.name), escape(part.what)));
    g.list(parts, /*numbered=*/true, QStringLiteral("parts"));
    g.prose(QStringLiteral(
        "Everything is where PagePlus put it, because that is the point: the menu "
        "bar across the top, the Standard, Attributes and Arrange toolbars under it, "
        "a <b>context toolbar</b> that swaps its whole contents for the tool you are "
        "holding and the thing you have selected, the Tools rail down the left, the "
        "Studio on the right, and the status and hint bars along the bottom."));

    g.section(QStringLiteral("The regions"));
    QVector<QStringList> regions;
    for (const UiSpec::Region &region : UiSpec::regions())
        regions.append({escape(region.name), escape(region.size), escape(region.notes)});
    g.table({QStringLiteral("Region"), QStringLiteral("Size"), QStringLiteral("Notes")},
            regions);

    g.section(QStringLiteral("The menu bar and the toolbars"));
    g.prose(QStringLiteral(
        "The <b>Standard toolbar</b> is the row under the menu bar: the commands "
        "you reach for most, each also on a menu."));
    g.picture(Asset::windowShotFile(QStringLiteral("standard-toolbar")),
              QStringLiteral("The Standard toolbar"));
    g.prose(QStringLiteral(
        "The <b>context toolbar</b> under it is the one that changes. With a text "
        "frame selected, as here, it holds the frame's columns, gutter, inset and "
        "linking, and its position and size; with a picture, a shape, text being "
        "typed or a different tool it holds theirs. Shown in two halves here. "
        "<b>View ▸ Toolbars</b> turns any of the rows on and off."));
    g.picture(Asset::windowShotFile(QStringLiteral("context-toolbar")),
              QStringLiteral("The context toolbar, with a text frame selected"));

    g.section(QStringLiteral("The Tools rail"));
    g.picture(Asset::windowShotFile(QStringLiteral("tools-rail")),
              QStringLiteral("The Tools rail, in two halves"));
    g.prose(QStringLiteral(
        "Shown above in two halves, top and bottom side by side. "
        "Each slot has a single-key shortcut, and eight of them are flyouts holding a "
        "family — the Smart Shapes slot alone holds 24. The hint bar's line for each "
        "is the third column, which is what it says when you hover."));
    QVector<QStringList> tools;
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        QString members;
        for (const UiSpec::ToolMember &member : slot.members) {
            if (!members.isEmpty())
                members += QStringLiteral(", ");
            members += escape(member.label);
        }
        tools.append({escape(slot.label), kbd(slot.key),
                      escape(UiSpec::toolHint(slot.id)),
                      members.isEmpty() ? QStringLiteral("—") : members});
    }
    g.table({QStringLiteral("Tool"), QStringLiteral("Key"), QStringLiteral("What it does"),
             QStringLiteral("Flyout")},
            tools);

    g.section(QStringLiteral("The Studio"));
    g.picture(Asset::windowShotFile(QStringLiteral("studio")),
              QStringLiteral("A Studio group: its header, its tabs and the panel showing"));
    g.prose(QStringLiteral(
        "The property panels are in three groups down the <b>right</b> edge, each a tab "
        "strip, and the three asset browsers are a fourth group down the <b>left</b>. "
        "Groups are collapsible and re-dockable — the <b>&lt;</b> and <b>&gt;</b> on a "
        "group's own header move it between the two columns — and the arrangement is "
        "remembered: <b>View ▸ Workspace</b> has three built-in arrangements and as "
        "many of your own as you save."));
    QVector<QStringList> panels;
    for (const UiSpec::DockGroup &group : UiSpec::dockGroups()) {
        panels.append({QStringLiteral("%1 (%2)")
                           .arg(escape(group.group),
                                group.side == Qt::LeftDockWidgetArea
                                    ? QStringLiteral("left")
                                    : QStringLiteral("right")),
                       escape(group.tabs.join(QStringLiteral(" · ")))});
    }
    for (const UiSpec::DockGroup &group : UiSpec::bottomDockGroups()) {
        panels.append({QStringLiteral("Bottom dock (%1)").arg(escape(group.group)),
                       escape(group.tabs.join(QStringLiteral(" · ")))});
    }
    g.table({QStringLiteral("Where"), QStringLiteral("Panels")}, panels);
    g.note(QStringLiteral(
        "<b>Assets, Gallery and How To are the left-hand group</b>, and it is there "
        "when you first open the application rather than something to drag into place. "
        "They are browsers rather than property sheets and each wants 420px, which is "
        "more than the right-hand column has — so they have a column of their own, and "
        "no property panel is any narrower for it. They stay open until you close them."));

    g.section(QStringLiteral("The status bar"));
    g.picture(Asset::windowShotFile(QStringLiteral("status-bar")),
              QStringLiteral("The status bar, in two halves"));
    QStringList segments;
    for (const UiSpec::StatusSegment &segment : UiSpec::statusBar())
        segments.append(escape(segment.segment));
    g.prose(QStringLiteral(
        "Along the bottom of the window, shown here in two halves. From the left: %1. "
        "The page number can be typed over to go to that page, and the dot at the "
        "end is the preflight check — green, amber or red — which opens the "
        "Preflight panel when clicked. The <b>hint bar</b>, the line just above it, "
        "says what the thing under the pointer does.")
                .arg(segments.join(QStringLiteral(", "))));

    g.section(QStringLiteral("The mouse wheel"));
    g.prose(QStringLiteral(
        "<b>The wheel zooms</b>, in and out about the pointer, so the place you are "
        "looking at is the place that stays still. <b>Ctrl</b> and the wheel zooms "
        "too, the way it does everywhere else. Hold <b>Shift</b> to scroll across "
        "instead. A plain wheel zooming is the opposite way round from most of the "
        "desktop, and it is the same as GRAPHICartist: the two applications ship "
        "together and you are holding one mouse."));
    g.prose(QStringLiteral(
        "A notch of the wheel is one step of the Zoom box's own list of percentages, "
        "so the wheel can only land somewhere you could have typed. To scroll down, "
        "use the scroll bar or <b>Page Up</b> and <b>Page Down</b>; the Pan tool is "
        "there for getting about in any direction, and "
        "<b>View ▸ Fit Page</b> (<b>Ctrl+0</b>) always brings the whole page back."));

    g.section(QStringLiteral("The right button"));
    g.prose(QStringLiteral(
        "<b>Right-click</b> anything on the page for a menu of what you can do to it: "
        "Cut, Copy, Paste, Delete and Duplicate; Bring to Front and Send to Back; "
        "Group, Ungroup, Lock Object and Lock Position; Fill…, Line and Border… and "
        "Alt Text…; "
        "and Transform, which shows the Transform panel. Lock Object fixes "
        "everything about an object. Lock Position fixes only where it sits, its "
        "size and its angle, so you can still retype it, recolour it and give it "
        "effects; its handles turn amber and a pin shows by the corner. Text adds <b>Edit Text</b> at the top, and "
        "a text frame adds Text Frame Properties…. Right-clicking something you have "
        "not selected selects it first. Right-clicking inside a selection keeps all "
        "of it, so the menu acts on everything selected. Right-click the empty page "
        "for Paste, Select All and Layout Guides…. The <b>Menu</b> key opens the "
        "same menu over what is selected."));
    g.prose(QStringLiteral(
        "With the <b>Fill</b> tool, a click recolours what is under the pointer "
        "with the foreground colour, and a right-click with the background colour "
        "instead of opening the menu: just the letter, the outline or the inside of "
        "a shape you clicked, the patch of a picture whose colour matches within the "
        "<b>Tolerance</b>, or on the empty page the page's background. With "
        "<b>Contiguous</b> off it takes every matching colour in what you clicked. "
        "With <b>Anti-alias</b> on, the edge of a picture fill blends into what is "
        "beside it instead of leaving a stair-stepped ring. A click on a "
        "transparent part of a selected picture fills all the transparency it "
        "touches, whatever colour it hides. The colours, Tolerance, Contiguous and Anti-alias are on the Fill "
        "bar. The <b>Menu</b> "
        "key still opens the menu."));
    g.prose(QStringLiteral(
        "The <b>Lasso</b>, <b>Rectangle Select</b> and <b>Ellipse Select</b>, on the "
        "Pointer's flyout, select "
        "part of a picture when the drag starts on one: marching ants stay round it "
        "until you press <b>Esc</b>, choose Edit ▸ Deselect All or click away. Fill, "
        "Delete, Cut, Copy and a colour from the Colour or Swatches panel then change "
        "only what is inside them, and Paste puts copied pixels back where they came "
        "from as a picture of their own. Held as you press, <b>Shift</b> adds to the "
        "selection, <b>Alt</b> or <b>Ctrl</b> takes away, and both together keep only "
        "the overlap. With no ants on show, Shift makes the box a square (the ellipse a "
        "circle) and Alt or Ctrl draws it out from where you pressed; hold <b>Space</b> "
        "while dragging to move the box. Edit ▸ "
        "Select All and Invert Selection work on the ants while they are there. A drag "
        "that starts anywhere else selects the objects inside it."));
    g.prose(QStringLiteral(
        "A selection's edge is soft. With <b>Anti-alias</b> on, the edge pixels of a "
        "loop or an ellipse are selected by how much of them is inside, and "
        "<b>Feather</b>, on the same bar, softens the edge of the next area you drag by "
        "that many pixels. Fill, Delete and Cut fade out across the soft edge; the "
        "ants go round the pixels at least half selected. Cut deselects, and Edit ▸ "
        "Select ▸ <b>Reselect</b> brings the ants back. Edit ▸ Modify Selection "
        "<b>Expands</b>, <b>Contracts</b>, <b>Feathers</b>, <b>Borders</b> (a ring "
        "along the edge) or <b>Smooths</b> the selection by the radius you type. Edit "
        "▸ Select ▸ <b>Grow</b> adds the pixels joined to it whose colour is within the "
        "Magic Wand's Tolerance of a selected one, and <b>Similar</b> every such pixel "
        "of the picture."));
    g.prose(QStringLiteral(
        "The <b>Polygonal Lasso</b>, on the same flyout, selects a straight-sided area: "
        "click at each corner. Click on the first corner again (a ring on the cursor "
        "shows when the next click will close), click twice on the last, press "
        "<b>Enter</b> or <b>Ctrl</b>-click to close it. <b>Backspace</b> or "
        "<b>Delete</b> takes back the last corner and <b>Esc</b> starts again. Hold "
        "<b>Shift</b> to keep the next side level, upright or at 45°. Shift, Alt or Ctrl "
        "on the first click add, take away or keep the overlap as with the Lasso."));
    g.prose(QStringLiteral(
        "The <b>Magic Wand</b>, on the same flyout, selects by colour: click a picture "
        "and the pixels like the one you clicked get the marching ants. "
        "<b>Tolerance</b> (0 to 255) is how different a colour may be and still count, "
        "<b>Contiguous</b> keeps to the connected patch round the click, and "
        "<b>Sample Size</b> compares against the average of a square instead of one "
        "pixel. Shift adds, Alt or Ctrl takes away, and both together keep the overlap. "
        "A click on a transparent part selects the transparency."));
    g.prose(QStringLiteral(
        "The <b>Brush</b>, on the Pencil's flyout, paints a picture's own pixels in the "
        "Fill tool's foreground colour: drag on a picture and the paint goes on, and one "
        "Undo takes the whole stroke back. <b>Brush Size</b> is in the picture's pixels, "
        "<b>Hardness</b> is how much of the tip is solid before its edge fades, and "
        "<b>Brush Opacity</b> is the most one stroke covers. <b>Pixel</b> paints hard "
        "whole pixels, as a pencil does. The ring round the pointer is the tip; "
        "<b>[</b> and <b>]</b> make it smaller and bigger, and with Shift softer and "
        "harder. Shift-click draws a straight line on from where the last stroke ended, "
        "and Shift-drag keeps the stroke level or upright. With marching ants on the "
        "picture the paint stays inside them. The Pencil itself still draws lines on "
        "the page."));
    g.prose(QStringLiteral(
        "The <b>Eraser</b>, beside the Brush, rubs a picture's pixels out to "
        "transparent, so whatever is behind the picture shows through. It has the "
        "Brush's size, hardness, opacity, ring, Shift-click and Shift-drag, kept apart "
        "from the Brush's own. <b>Eraser Mode</b> picks a soft round tip, the "
        "<b>Pencil</b>'s hard whole pixels, or a <b>Block</b>, a square 16 screen pixels "
        "across whatever the zoom. One Undo puts a whole stroke back, and with marching "
        "ants on the picture only the pixels inside them go. To remove a whole object, "
        "select it and press Delete."));
    g.prose(QStringLiteral(
        "To take something <i>out of</i> a photograph, such as a person in the background, "
        "a wire or some words, use <b>Magic Eraser</b>: select the picture and press "
        "the button on the picture bar, or choose <b>Edit ▸ Magic Eraser…</b>. Brush "
        "over the thing, in red, and press <b>Erase</b>. It is filled in from what is "
        "round it. Brush and Erase again as often as you like, then press OK, and one "
        "Undo takes it all back. The filling is done on this computer by a free model "
        "called LaMa. The first Erase asks to download it (208 MB, once) and then it "
        "works without the internet, taking a few seconds for each patch you brushed. "
        "The erased picture is kept inside the publication, and the photo file it came "
        "from is left as it was. <b>Spot Repair</b> is still there for dust and small "
        "blemishes."));
    g.prose(QStringLiteral(
        "To make a photograph <i>bigger</i> than it is, say to fill a wider frame or to give "
        "a headline some sky to sit in, use <b>Magic Expand</b>: select the picture and press "
        "the button on the picture bar, or choose <b>Edit ▸ Magic Expand…</b>. Tick the sides "
        "to grow, or choose a shape such as the frame's own or a square, and press "
        "<b>Expand</b>. The new strip is made up from what is next to it by the same free "
        "model as Magic Eraser. It does sky, walls, grass, water and textures well, but it "
        "will not invent things that are not there, and it works best a quarter at a time, so "
        "press Expand again for more. On OK the frame grows to show the new strip and what was "
        "on the page stays where it was. One Undo takes it back, and the photo file is left as "
        "it was."));
    g.prose(QStringLiteral(
        "If a photograph looks soft or blocky at the size it is on the page, select it and "
        "press <b>Upscale</b> on the picture bar, or choose <b>Edit ▸ Upscale…</b>. Choose "
        "<b>2 × bigger</b> or <b>4 × bigger</b>; each says how many pixels the picture would "
        "have and how sharp that is on the page. Edges, lines and faces come out crisper and "
        "JPEG blocks are cleaned up, but fine texture such as grass comes out smoother, and it "
        "will not invent detail that is not there. If the picture is already sharp enough for "
        "print, the dialog says so. It is done on this computer by a free model, about half a "
        "minute for an ordinary photo. The picture stays the same size on the page, one Undo "
        "takes it back, and the photo file is left as it was."));
    g.prose(QStringLiteral(
        "To take something out of a photograph — a person, a cup, a dog — select the photo "
        "and press <b>Magic Grab</b> on the picture bar, or choose <b>Edit ▸ Magic "
        "Grab…</b>. Click on the thing, or drag a box round it, and its outline is drawn. "
        "<b>Shift</b>-click on a part it missed, <b>Alt</b>-click on a part it should leave, "
        "and use <b>Smaller</b> or <b>Bigger</b> if it took a face when you wanted the whole "
        "person, or the other way round. <b>Lift Out</b> makes it a picture of its own, in "
        "the same place, ready to drag somewhere else, and fills in the hole it leaves. "
        "<b>Use as Cutout</b> keeps only the thing in the photo instead, and Cutout's brushes "
        "can tidy the edge after. It is done on this computer by a free model, a second to "
        "look at the photo and a moment for each click. One Undo takes it back, and the "
        "photo file is left as it was."));
    g.prose(QStringLiteral(
        "Two of the Photo Filters are for portraits. <b>Auto Focus</b>, under Effects, keeps "
        "the person sharp and blurs everything behind them, as a camera with a wide-open lens "
        "does. Adding it opens a window with its guess at the subject outlined; if the guess "
        "is wrong, click on the subject or drag a box round it, then press <b>Keep This "
        "Sharp</b>. <b>Strength</b> sets how blurred the background is. Its brush paints more "
        "blur on and rubs it off, and <b>Pick the Subject Again…</b> asks again. The subject "
        "is found on this computer by the same free model as Magic Grab. <b>Face Retouch</b>, "
        "under Adjustments, smooths skin and leaves eyes, brows, lips and hair as sharp as they "
        "were; <b>Strength</b> sets how much. Both are kept with the picture like any other "
        "filter, so they can be changed, switched off or removed later, and the photo file is "
        "left as it was."));
    g.prose(QStringLiteral(
        "To crop a picture, select it with the Pointer, hold <b>Shift</b> and drag one "
        "of its eight handles. That edge of what shows moves in or out and the picture "
        "itself stays where it is. A drag without Shift resizes, as before. While Shift "
        "is held, the handles turn into crop marks and the pointer into the crop "
        "pointer, so you can see which one a drag will do. Shift counts at the moment "
        "you press the mouse button: letting it go during the drag still crops, and "
        "pressing it only after a resize has started keeps that resize's proportions. "
        "One Undo puts each crop back."));
    g.prose(QStringLiteral(
        "To turn something, select it with the Pointer. A thin line runs straight up "
        "from the small block in its middle, past its top edge, to a round "
        "<b>knob</b>; the pointer turns into curved arrows over it. Drag the knob and "
        "the selection turns about the block, and the angle shows by the pointer. "
        "The line and knob turn with the object, so the knob is always above its "
        "top as the object sees it. Near <b>0°, 90°, 180° and 270°</b> it catches: "
        "within a degree of one of them it goes to exactly that angle, so a picture "
        "dragged roughly level comes out level. Hold <b>Shift</b> to turn in 15° "
        "steps instead. One Undo puts a turn back. The knob is a fixed distance "
        "outside the object however small it is; when the top of the object is at "
        "the top of the window, the knob goes below the object instead. "
        "<b>Ctrl</b>-drag the block to turn about somewhere else, and double-click "
        "it to put it back in the middle. A locked object has no knob, and the "
        "status line says why. All eight handles resize. The same knob turns the "
        "pixels inside marching ants. An angle typed in the Transform panel is "
        "kept exactly as typed."));
    g.prose(QStringLiteral(
        "To work on part of a picture rather than the whole object, drag over it with "
        "<b>Rectangle Select</b>: the marching ants mark an area of its pixels, and "
        "the picture's handles go, because you have not picked up the picture. A "
        "colour from the Colour or Swatches panel, or the Fill tool, fills just that "
        "area. <b>Delete</b> clears it to transparent, and Crop to Selection crops to "
        "it. Starting the drag on the picture, or on something on top of it, does not "
        "move either."));
    g.prose(QStringLiteral(
        "To crop a picture to the marching ants, choose <b>Square Crop</b>: the frame "
        "closes in on the ants' edges and the ants go. Nothing is deleted. The picture "
        "stays where it was, and the handles still move every edge, outwards as well "
        "as in. <b>Irregular Crop</b> does the same and takes the ants' shape for its "
        "outline, so a lasso loop becomes the crop. <b>Crop to Selection</b> does it "
        "from any tool: it is on the Crop button, on the selection tools' bar while the "
        "ants are showing, and on the Arrange menu. If a crop control cannot act on what "
        "is selected, the hint line at the bottom of the window says why."));
    g.prose(QStringLiteral(
        "The <b>Eyedropper</b>, beside the Fill tool, picks a colour from the page. "
        "Over a picture it reads the picture's own pixels, whatever the zoom, so a "
        "photograph gives the colour of its pixel and not a blend of what the screen "
        "shows; <b>Sample Size</b> averages a square of them. Over a shape it gives the "
        "shape's own colour. A click makes it the foreground colour and gives it to "
        "what is selected, as the Colour panel's Fill, Line or Text switch says; "
        "Alt-click makes it the background colour. Drag to keep picking. With the Fill "
        "tool or the Brush, hold Alt and click to pick without changing tools. "
        "<b>Pick from Screen</b> on the Colour panel is still there for other windows."));
    g.prose(QStringLiteral(
        "<b>Right-drag</b> pans instead, whatever tool you are holding, like dragging "
        "with the middle button. Once the pointer has moved a few pixels with the "
        "button down, it is a pan and no menu opens."));

    g.section(QStringLiteral("Text, shapes and layers"));
    g.prose(QStringLiteral(
        "With the <b>Artistic Text</b> tool, drag a box and the capitals fill its "
        "height: the top edge is the top of the capitals and the bottom edge is the "
        "line they stand on. The width follows the text as you type, and Enter adds "
        "lines at the same size. Or click once and type at the blinking caret; no box "
        "is drawn until you click away or press Esc. Resizing the box afterwards "
        "rescales the letters. <b>Right-click</b> any text and choose "
        "<b>Properties…</b> for its font, size, fill, outline colour and width, bold, "
        "italic, alignment and line spacing. Each change shows at once and is one "
        "Undo; with letters selected only they change."));
    g.prose(QStringLiteral(
        "The Artistic Text bar's <b>Text Effects</b> button, also on the Frame Text "
        "bar, gives one-click looks: Echo, Hollow, Splice, Neon, Glitch and Background "
        "Box, each in the text's own colour, and None to take it off. Edit Effects "
        "then adjusts the look. <b>Curve</b>, on the same bar, bends the line from "
        "straight (0) up over a circle or down round one, all the way round at ±100, "
        "and the letters keep their size."));
    g.prose(QStringLiteral(
        "A new shape is drawn in the last fill colour you picked — the bar's Fill "
        "swatch, Format ▸ Fill, or the Colour or Swatches panel with nothing selected "
        "— and until you pick one, in pale blue with a dark outline, whatever the "
        "desktop's colours. A selected shape has Fill, Line Colour, Line Width and Line "
        "Style on its bar. Format ▸ Fill has a <b>Colour</b> row: No Fill, the "
        "publication's colours, and <b>Choose…</b> for the Colour Selector."));
    g.prose(QStringLiteral(
        "A picture frame's Fill shows only where the picture does not cover the "
        "frame; when the picture covers all of it, the hint line says so and what "
        "will work. To colour a strip of page beside a picture, use the Fill tool on "
        "the page, or select an area that runs past the picture's edge and pick a "
        "colour: the part off the picture is filled as a shape. The Brush paints "
        "only a picture's pixels, and on bare page it says to use the Fill tool."));
    g.prose(QStringLiteral(
        "The <b>Layers</b> panel opens in the right-hand column under Colour. Each "
        "layer is a row with its objects listed under it, front to back; the eye, "
        "lock and printer columns show, lock and print the layer, and the current "
        "layer is in bold. Drag a layer row up or down to restack it, as one Undo. "
        "<b>Move to</b> puts the selected objects on the layer you choose. Ctrl-click "
        "or Shift-click several layers and <b>Flatten Layers</b> merges them into the "
        "top one; <b>Flatten All</b> merges every layer of the page. Both are also on "
        "the panel's right-click menu, keep every object where it was on the page, and "
        "ask first when a hidden, locked or not-printed layer would be merged."));
    g.prose(QStringLiteral(
        "To make the publication in another language, choose <b>Text ▸ Translate "
        "Publication…</b>, pick the language it is in and the one you want, and press "
        "<b>Translate</b>. A copy opens in a new window with every story, footnote, "
        "table cell and alt text translated and the styles kept; your publication is "
        "not changed. If a frame's text no longer fits, a list says which, and a "
        "double-click goes to it. It is done on this computer by a free model, about 107 "
        "MB to download the first time you use a pair of languages; no text leaves the "
        "computer. Read the result through before it goes out: a model's translation "
        "is a good first draft, not a translator's."));
}

void theMenus(Guide &g)
{
    g.chapter(QStringLiteral("Every menu item"));
    g.prose(QStringLiteral(
        "All of them, in the order the menus list them. A command reachable from two "
        "menus shows its shortcut in both places and is bound once."));
    QVector<QStringList> rows;
    for (const auto &item : menuItems())
        rows.append({escape(item.first), kbd(item.second)});
    g.table({QStringLiteral("Command"), QStringLiteral("Shortcut")}, rows);
}

void howDoI(Guide &g)
{
    g.chapter(QStringLiteral("How do I…?"));
    g.prose(QStringLiteral(
        "The same topics the <b>How To</b> panel carries — <b>Help ▸ How To "
        "Panel</b> — where each one also has a <b>Do It</b> button that runs the "
        "command it is about."));
    for (const QString &group : Asset::howToGroups()) {
        g.section(group);
        for (const Asset::HowToTopic &topic : Asset::howToTopicsIn(group)) {
            g.prose(QStringLiteral("<b>%1</b>").arg(escape(topic.title)));
            QStringList steps;
            for (const QString &step : topic.steps)
                steps.append(escape(step));
            g.list(steps, /*numbered=*/true);
        }
    }
}

/** The whole keyboard register — every menu item's key and every tool's —
 *  sorted by what it does. One function, so the User Guide's chapter and the
 *  Quick Start's are the same table (JAN-980). */
QVector<QStringList> shortcutRows()
{
    QVector<QStringList> rows;
    for (const auto &item : menuItems()) {
        if (!item.second.isEmpty())
            rows.append({kbd(item.second), escape(item.first)});
    }
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (!slot.key.isEmpty())
            rows.append({kbd(slot.key), QStringLiteral("the %1 tool").arg(escape(slot.label))});
    }
    std::sort(rows.begin(), rows.end(),
              [](const QStringList &a, const QStringList &b) { return a.at(1) < b.at(1); });
    return rows;
}

/** The keys of the guide's own window (ui/GuideWindow.h), which both guides
 *  name — a guide that lists shortcuts and answers none of its own would be a
 *  poor advertisement for them. */
QString guideWindowKeys()
{
    return QStringLiteral(
        "In the guide's own window: <kbd>Esc</kbd> or <kbd>Ctrl+W</kbd> closes it, "
        "<kbd>Ctrl+P</kbd> prints it, <kbd>F11</kbd> fills the screen with it, "
        "<kbd>Ctrl+-</kbd> and <kbd>Ctrl++</kbd> make the text smaller and bigger, and "
        "<kbd>Ctrl+0</kbd> puts it back to 100%.");
}

void shortcuts(Guide &g)
{
    g.chapter(QStringLiteral("Keyboard shortcuts"));
    g.prose(QStringLiteral(
        "The whole register. Three of them differ from what a word processor would "
        "do, and on purpose: <kbd>Ctrl+L</kbd> locks an object rather than aligning "
        "text left, because that is the binding already in Jan's fingers; "
        "<kbd>F9</kbd> recalculates a table, so Preflight is <kbd>Ctrl+F9</kbd>; and "
        "<kbd>F5</kbd> and <kbd>F7</kbd> are Placeholder Text and Spell Check, "
        "carried across from the app this one replaces."));

    g.table({QStringLiteral("Keys"), QStringLiteral("Command")}, shortcutRows());
    g.prose(guideWindowKeys());
}

void assetsAndTemplates(Guide &g)
{
    g.chapter(QStringLiteral("Assets, templates and themes"));
    g.prose(QStringLiteral(
        "Everything in the browsers is <b>generated</b> rather than shipped as "
        "artwork, which is why an asset arrives as real, editable objects and in "
        "<b>your publication's own scheme colours</b> — change the scheme and the "
        "asset changes with it."));

    // "yours" by the category and not by the count: the user's own categories
    // are read from the user's own folders, so their size is a fact about one
    // machine. Writing the number when there happened to be one made this
    // committed guide reproducible only where it was generated, and `--check`
    // a test of the generating machine's Pictures folder (JAN-261) — the same
    // mistake `xdgForm()` undoes for paths.
    g.section(QStringLiteral("The Asset Browser"));
    // And a count is what *this application draws*, which is the number a
    // reader of the repository can check. Said out loud, because the browser in
    // front of them may hold more than the table says: `main()` reads no packs.
    g.prose(QStringLiteral(
        "How many is what PAGEdesigner itself draws. If you own PagePlus or "
        "WebPlus and its <b>asset packs</b> are on this machine, their artwork is "
        "offered in Graphics, Backgrounds and Picture Frames as well, so those "
        "three categories will hold more than the numbers below. Nothing from a "
        "pack is part of PAGEdesigner: the artwork stays in your own copy, which "
        "is read and never written to. Pictures and My Designs are "
        "<i>yours</i>: they list "
        "your own folders, so how many is however many you have put there."));
    QVector<QStringList> categories;
    for (Asset::Category category : Asset::categories()) {
        categories.append(
            {escape(Asset::categoryName(category)),
             Asset::isUserSupplied(category)
                 ? QStringLiteral("yours")
                 : QString::number(Asset::items(category).size())});
    }
    g.table({QStringLiteral("Category"), QStringLiteral("How many")}, categories);

    g.section(QStringLiteral("The Gallery"));
    QVector<QStringList> galleries;
    for (Asset::GalleryCategory category : Asset::galleryCategories()) {
        galleries.append(
            {escape(Asset::galleryCategoryName(category)),
             Asset::isUserSupplied(category)
                 ? QStringLiteral("yours")
                 : QString::number(Asset::galleryItems(category).size())});
    }
    g.table({QStringLiteral("Category"), QStringLiteral("How many")}, galleries);

    g.section(QStringLiteral("Design templates"));
    QVector<QStringList> templates;
    for (const Asset::Template &one : Asset::templates()) {
        templates.append({escape(one.name), escape(one.family), escape(one.kind),
                          QStringLiteral("%1 × %2 mm")
                              .arg(qRound(one.page.width() * 25.4 / 72.0))
                              .arg(qRound(one.page.height() * 25.4 / 72.0))});
    }
    g.table({QStringLiteral("Template"), QStringLiteral("Family"), QStringLiteral("Kind"),
             QStringLiteral("Page")},
            templates);

    g.section(QStringLiteral("Theme layouts"));
    g.prose(QStringLiteral("Pick a theme, pick what you want to make in it, and every "
                           "layout arrives as a page in those colours and those two "
                           "faces. Delete the pages you do not want."));
    QVector<QStringList> themes;
    for (const Asset::Theme &theme : Asset::themes()) {
        themes.append({escape(theme.name), escape(theme.headingFamily),
                       escape(theme.bodyFamily)});
    }
    g.table({QStringLiteral("Theme"), QStringLiteral("Headings"), QStringLiteral("Text")},
            themes);

    g.section(QStringLiteral("Theme Colours"));
    g.prose(QStringLiteral(
        "<b>File ▸ Theme Colours…</b>, or the Startup Assistant's Theme Colours route, "
        "holds your company's colours: a name and five colours, each typed as a hex "
        "code from your brand sheet or picked from a swatch, or filled from one of the "
        "themes above with <i>Start from</i>. The five are the same five every scheme "
        "has — dark for text, your main colour, a light one for backgrounds, a "
        "contrast and an accent — and any you leave empty are filled for you. Once "
        "saved, every new publication starts in them: <b>File ▸ New</b>, and any "
        "design template or theme layout, whose <i>Theme</i> list has them selected. "
        "<i>Remove</i> forgets them. <b>Format ▸ Colour Schemes</b> still changes one "
        "publication on its own."));

    g.section(QStringLiteral("Brand Kit"));
    g.prose(QStringLiteral(
        "<b>Format ▸ Brand Kit…</b> keeps your brand's colours, fonts and logos on this "
        "computer, so they are there in every publication you open. Make a kit with "
        "<i>New Kit</i>, then give it named colours with <i>Add Colour…</i>, a Heading, "
        "Subheading and Body font, and logos with <i>Add Logo…</i>. You can have more "
        "than one kit. <i>Export…</i> writes a kit to a <code>.pagebrand</code> file, "
        "logos and all, and <i>Import…</i> reads one back on this or another computer. "
        "Nothing is saved until you press OK. In any publication, the kit's colours are "
        "an entry in the Swatches panel's <i>Palette</i> list, and a new publication "
        "opens on your first kit. Its fonts and logos are in <b>Assets ▸ Brand Kit</b>. "
        "One click on a font sets the selected text in it, or adds a heading, "
        "subheading or body text in that font when nothing is selected. Insert a logo "
        "as you would any asset. A logo is copied into the publication, so the file "
        "does not need the kit to open."));

    g.section(QStringLiteral("Alt text and accessible PDFs"));
    g.prose(QStringLiteral(
        "<b>Format ▸ Alt Text…</b>, also on the right-click menu and in Picture Frame "
        "Properties, says in words what a picture or graphic shows. A screen reader "
        "reads it out in place of the picture. Tick <i>Decorative</i> for a rule, a "
        "border or a flourish that carries no meaning, and it is skipped. Both are "
        "saved in the publication. <b>Preflight</b> has an <i>Accessibility</i> "
        "group that lists every picture with no alt text, text too pale against what "
        "is behind it to meet WCAG AA, and body text too small to read comfortably. "
        "Double-click one to select it. <b>File ▸ Export ▸ PDF</b> writes a "
        "<i>tagged</i> PDF in every profile but the PDF/X ones: headings from the "
        "paragraph styles, paragraphs in reading order, each picture with its alt "
        "text, the document's language, and the master page's running heads and "
        "page numbers marked as page furniture. The box is on the Options tab."));

    g.section(QStringLiteral("A PDF with a password"));
    g.prose(QStringLiteral(
        "The <b>Security</b> tab of <b>File ▸ Export ▸ PDF</b> protects the file. A "
        "<i>password to open</i> is asked for before anything in it can be read. A "
        "<i>permissions password</i> lets you untick <i>Allow printing</i>, <i>Allow "
        "copying text and pictures</i> and <i>Allow editing</i>; whoever opens the file "
        "without that password gets only what is ticked, and filling in its form fields "
        "is always allowed. Use either password or both. The file is encrypted with "
        "AES-256, the PDF 2.0 standard, which Okular, Firefox, Chrome and Acrobat all "
        "open. The passwords are not saved anywhere, the publication included, so "
        "keep a note of them. The PDF/X profiles cannot have a password, because the "
        "standards forbid encryption: a press has to be able to open the file. For "
        "those profiles the tab is greyed out and says why."));

    g.section(QStringLiteral("Presenting, with speaker notes"));
    g.prose(QStringLiteral(
        "Under the page is a <b>Notes</b> field: what you want to say when you show "
        "that page. Every page has its own, they are saved in the publication, and they "
        "are never printed or published. <b>View ▸ Page Notes</b> hides the field. "
        "<b>View ▸ Present</b> (<i>Shift+F5</i>) shows the pages one at a time, full "
        "screen, from the page you are on. With a second screen, the audience's screen "
        "shows only the page and yours shows the presenter view: this page, the next "
        "one, your notes, how long you have been going (<i>Reset Timer</i> starts it "
        "again) and the clock. With one screen, press <i>N</i> to lay your notes over "
        "the foot of the page and again to take them off. The right arrow, Space or a "
        "click goes on; the left arrow or a right-click goes back; Home and End go to "
        "the first and last page; Esc stops, leaving you on the page you stopped at."));

    g.section(QStringLiteral("PagePlus templates"));
    g.prose(QStringLiteral(
        "Jan's PagePlus X8 Premium Template Pack is offered in the Startup Assistant "
        "when the archive is on the machine, with Serif's own preview for each, in the "
        "same list and the same pulldowns as the design templates. "
        "Picking one <b>imports</b> it: the <code>.ppp</code> is opened read-only and "
        "what comes out is a new, unsaved publication. Nothing from the pack is part "
        "of this application — it is read from <code>~/serif-archive</code>, or from "
        "wherever <code>PAGEDESIGNER_PAGEPLUS_TEMPLATES</code> points."));
}

void filesAndPreferences(Guide &g)
{
    g.chapter(QStringLiteral("Files, preferences and where everything is kept"));

    g.section(QStringLiteral("What it opens and what it writes"));
    g.table({QStringLiteral("Format"), QStringLiteral("Read"), QStringLiteral("Written")},
            {{QStringLiteral("<code>.pagc</code> — this application's publication"),
              QStringLiteral("versions 1, 2, 3 and 4"),
              QStringLiteral("version %1").arg(Doc::PagcFile::currentVersion())},
             {QStringLiteral("<code>.ppp</code> — Serif PagePlus"),
              QStringLiteral("yes, read-only, onto a new publication"),
              QStringLiteral("never")},
             {QStringLiteral("PDF"), QStringLiteral("placed as content"),
              QStringLiteral("PDF, and PDF/X-1, X-1a, X-3, X-4, X-5")},
             {QStringLiteral("Pictures"),
              QStringLiteral("PNG, JPEG, TIFF, BMP, GIF, WebP, SVG, PSD, camera RAW"),
              QStringLiteral("PNG, JPEG, TIFF, GIF, BMP, WebP, SVG")},
             {QStringLiteral("eBooks"), QStringLiteral("—"),
              QStringLiteral("EPUB, reflowable or fixed-layout")},
             {QStringLiteral("Other"), QStringLiteral("RTF, plain text, CSV, iCalendar"),
              QStringLiteral("EPS, PowerPoint (for Canva)")}});
    g.note(QStringLiteral(
        "A publication saved by a <b>newer</b> version than yours is refused rather "
        "than half-read. Half-reading loses the half it did not understand the next "
        "time you save."));

    g.section(QStringLiteral("Going back to an earlier save"));
    g.prose(QStringLiteral(
        "Every time you save, a compressed copy of what was saved is kept on this "
        "computer — not beside the file, and nothing is sent anywhere. <b>File ▸ "
        "Version History…</b> lists them, newest first, with the day, the time and a "
        "picture of the first page. Choose one and press <b>Restore as Copy</b>: it "
        "opens in a new window with no file yet, so nothing is written over. The "
        "history goes with the file when you rename or move it; <b>Save As</b> to a "
        "new file starts a new one."));
    g.prose(QStringLiteral(
        "Every save from today is kept, then the last of each day for a month, then "
        "the last of each week. <b>Tools ▸ Options ▸ Saving</b> sets how much room "
        "they may take — the oldest go first, and the last save of a publication is "
        "never removed — and can turn it off."));

    g.section(QStringLiteral("Preferences"));
    g.prose(QStringLiteral(
        "<b>Tools ▸ Options</b>, in nine pages: General, Saving, Layout, Appearance, "
        "Accessibility, Colour, Details, Updates and <b>Where</b> — which lists every "
        "path below, on the machine, so you never have to guess."));
    const QVector<QStringList> places = {
        {QStringLiteral("Settings"), xdgForm(App::preferencesPath())},
        {QStringLiteral("Recovery copies"), xdgForm(App::Session::recoveryDirectory())},
        {QStringLiteral("Version History"), xdgForm(App::Versions::directory())},
        {QStringLiteral("Templates saved from a publication"),
         xdgForm(Asset::userTemplateDirectory())},
        {QStringLiteral("My Designs"), xdgForm(Asset::myDesignsPath())},
        {QStringLiteral("Brand kits"), xdgForm(Asset::brandKitsPath())},
        {QStringLiteral("Bundled typefaces"), xdgForm(App::Fonts::sessionFontDirectory())},
    };
    QVector<QStringList> rows;
    for (const QStringList &place : places) {
        rows.append({place.at(0),
                     QStringLiteral("<code>%1</code>").arg(escape(place.at(1)))});
    }
    g.table({QStringLiteral("What"), QStringLiteral("Where")}, rows);
    // What each root in the table above defaults to — the roots the table
    // actually used, so a path that moves between them takes this sentence
    // with it.
    QStringList defaults;
    for (const XdgRoot &root : kXdgRoots) {
        const QString variable = QString::fromLatin1(root.variable);
        const bool used = std::any_of(places.cbegin(), places.cend(),
                                      [&variable](const QStringList &place) {
                                          return place.at(1).startsWith(variable);
                                      });
        if (used) {
            defaults.append(QStringLiteral("<code>%1</code> (<code>%2</code> when your "
                                           "session does not set it)")
                                .arg(variable, QString::fromLatin1(root.fallback)));
        }
    }
    g.note(QStringLiteral(
               "These follow your session's XDG directories rather than "
               "<code>$HOME</code>. That is not pedantry: a session that sets "
               "<code>XDG_CONFIG_HOME</code> somewhere unusual, as Jan's does, would "
               "otherwise get an application that starts, looks right, and silently "
               "has defaults. The roots are %1.")
               .arg(defaults.size() > 1
                        ? QStringLiteral("%1 and %2")
                              .arg(QStringList(defaults.mid(0, defaults.size() - 1))
                                       .join(QStringLiteral(", ")),
                                   defaults.last())
                        : defaults.value(0)));
    g.prose(QStringLiteral(
        "For the resolved paths on <i>this</i> machine, in <i>this</i> session, the "
        "application is the one to ask: <b>Tools ▸ Options ▸ Where</b> lists them, and "
        "<code>pagedesigner --paths</code> prints them. The guide prints the roots "
        "rather than one machine's answer, because a printed path from somebody "
        "else's session is worse than no path at all."));

    // JAN-1132. Written rather than generated: View ▸ Appearance is not in the
    // specification's menu tree (MainWindow.cpp says why), so "Every menu
    // item" cannot reach it. No picture: a picture of glass is a picture of
    // whatever desktop it was taken on, and the guide's pictures are solid.
    g.section(QStringLiteral("Light, dark and glass"));
    g.prose(QStringLiteral(
        "<b>View ▸ Appearance</b> and <b>Tools ▸ Options ▸ Appearance</b> choose "
        "<i>Follow desktop</i>, <i>Light</i> or <i>Dark</i>, and the choice is the same "
        "in every just a… window. Beside it is <b>Glass</b>, a switch of its own. With "
        "it on, the window is see-through and the desktop frosts what is behind it, in "
        "light or dark, whichever is in force. The page stays solid paper, and so do "
        "dialogs. The glass is made as solid as the wallpaper needs for the text on it "
        "to stay readable."));
    g.list({QStringLiteral("Glass is <b>off</b> until you switch it on, and the choice is "
                           "remembered."),
            QStringLiteral("Switching it off takes effect at once. Switching it on in a "
                           "window that opened without glass takes effect the next time "
                           "PAGEdesigner opens, and the line under the switch says so."),
            QStringLiteral("Glass needs a desktop that frosts the window: Hyprland, with frost "
                           "on for PAGEdesigner's windows. Anywhere else the switch is "
                           "greyed out with a line saying why, and the window keeps its "
                           "solid look."),
            QStringLiteral("The menus, right-click menus, icon-bar and text-bar pulldowns, "
                           "drop-down lists and tooltips are glass too when the desktop "
                           "frosts pop-up menus (on Hyprland, "
                           "<code>decoration:blur:popups</code>). Where it does not, and "
                           "on Windows, they keep the solid look. Flyouts, dialogs and "
                           "the Startup Assistant are always solid."),
            QStringLiteral("The window opens already glass: PAGEdesigner remembers what the "
                           "desktop said last time, and still asks it every time it opens."),
            QStringLiteral("From a terminal, <code>pagedesigner --glass on</code> stores the "
                           "same setting without opening a window, for switching glass on "
                           "once when PAGEdesigner is installed; "
                           "<code>--glass off</code> puts it back.")});
    g.note(QStringLiteral("The pictures in this guide are always taken without glass."));

    g.section(QStringLiteral("Updates"));
    g.prose(QStringLiteral(
        "<b>Help ▸ Check for Updates</b> reads <code>%1</code> and compares it with "
        "this build (%2). When there is an update and you are running out of a "
        "checkout, it gives you the command that applies it.")
                .arg(escape(App::Update::versionUrl()),
                     escape(App::Update::installedVersion())));
}

void credits(Guide &g)
{
    g.chapter(QStringLiteral("Credits and licences"));
    g.prose(QStringLiteral(
        "This application is a <b>clean-room</b> reimplementation: it was written "
        "against Serif's published user guides, which describe what each tool does, "
        "and not against any Serif binary, code or artwork. Its icon set, its "
        "textures, its assets and its file format are its own."));
    g.list({QStringLiteral("<b>Qt 6</b> under the LGPL-3, dynamically linked."),
            QStringLiteral("<b>%1 bundled typefaces</b>, every one under the SIL Open "
                           "Font Licence 1.1 or the Apache Licence 2.0. The notice "
                           "travels with them.")
                .arg(App::Fonts::bundledFamilies().size()),
            QStringLiteral("<b>Hunspell</b> and <b>LittleCMS</b> where the system has "
                           "them; the application says so when it has not."),
            QStringLiteral("<b>zlib</b>, for the ZIP containers EPUB and the Canva "
                           "bridge are.")});
    g.prose(QStringLiteral(
        "The full list, with what is deliberately <i>not</i> included, is in "
        "<code>docs/THIRD-PARTY.md</code>."));
}

// -------------------------------------------------------------------- output

bool writeFile(const QString &path, const QString &text, QString *error)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        *error = QStringLiteral("%1: %2").arg(path, f.errorString());
        return false;
    }
    f.write(text.toUtf8());
    return true;
}

/** The one date in a generated guide that is not a fact about the guide.
 *
 *  `QPdfWriter` stamps the clock into a finished file in five places — the Info
 *  dictionary's `/CreationDate` and `/ModDate`, and `xmp:CreateDate`,
 *  `xmp:ModifyDate` and `xmp:MetadataDate` in the XMP packet — and offers no
 *  hook for any of them. A guide carrying the clock is a guide that is never
 *  byte-identical twice, which leaves `--check` nothing to compare and commits
 *  a fifth of a megabyte of binary on every regeneration for no change at all
 *  (JAN-213).
 *
 *  So it is pinned, and pinned to a constant here rather than to anything the
 *  environment offers: `SOURCE_DATE_EPOCH` is the convention for build output,
 *  but these two files are *committed*, and honouring it would make the
 *  committed bytes a function of whoever last exported them — the same session
 *  dependency JAN-211 took out of the HTML. The date a reader wants is the
 *  version, and that is on the guide's own title page.
 *
 *  Both forms are fixed-width, which is what lets them be rewritten in place:
 *  no `/Length` and no xref offset moves, so the file needs no reserialising. */
constexpr auto kPinnedInfoDate = "D:20260101000000Z";         // 17 bytes
constexpr auto kPinnedXmpDate = "2026-01-01T00:00:00+00:00";  // 25 bytes

/** The clock stamps in a finished PDF, replaced by the pinned date.
 *
 *  The patterns are anchored to the keys Qt writes them under, so no byte of a
 *  compressed stream that happens to read like a date is touched, and they
 *  match the UTC spelling only: `D:…+01'00'` is six bytes longer than `D:…Z`
 *  and would move every offset after it. `main()` pins `TZ` for that reason,
 *  and a pattern that then matches nothing is a failed build rather than a PDF
 *  whose xref table is a lie. */
bool pinDates(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadWrite)) {
        *error = QStringLiteral("%1: %2").arg(path, f.errorString());
        return false;
    }
    // Latin-1 round-trips every byte value, so this is exact on binary.
    QString pdf = QString::fromLatin1(f.readAll());
    const qsizetype size = pdf.size();

    struct Stamp
    {
        QRegularExpression pattern;
        QString pinned;
    };
    const Stamp stamps[] = {
        {QRegularExpression(QStringLiteral(R"(/(CreationDate|ModDate) \(D:\d{14}Z\))")),
         QStringLiteral("/\\1 (%1)").arg(QLatin1StringView(kPinnedInfoDate))},
        {QRegularExpression(QStringLiteral(
             R"((xmp:(?:Create|Modify|Metadata)Date=")\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}\+00:00)")),
         QStringLiteral("\\1%1").arg(QLatin1StringView(kPinnedXmpDate))},
    };
    for (const Stamp &stamp : stamps) {
        if (!stamp.pattern.match(pdf).hasMatch()) {
            *error = QStringLiteral(
                         "%1: no timestamp matching /%2/ to pin. Qt writes PDF dates in "
                         "local time, so this is what a session outside UTC looks like; "
                         "guidegen pins TZ=UTC in main() and something has got past it.")
                         .arg(path, stamp.pattern.pattern());
            return false;
        }
        pdf.replace(stamp.pattern, stamp.pinned);
    }
    // Fixed-width by construction; asserted because getting it wrong would
    // invalidate every xref offset past the Info dictionary, and a PDF reader
    // would be the first thing to notice.
    if (pdf.size() != size) {
        *error = QStringLiteral("%1: pinning the date changed its length by %2 bytes")
                     .arg(path)
                     .arg(pdf.size() - size);
        return false;
    }
    f.seek(0);
    f.write(pdf.toLatin1());
    return true;
}

/** The same HTML, printed. `QTextDocument` understands the subset this guide
 *  is written in, and `QPdfWriter` is the same Qt the application links — so
 *  the PDF needs nothing on the machine that the application does not already
 *  need.
 *
 *  A pure function of `html`, `title` and the fonts: see `pinDates()` for the
 *  clock, and the `setDocumentId()` call below for the other thing Qt would
 *  otherwise make up fresh each run. */
bool writePdf(const QString &path, const QString &html, const QString &title,
              QString *error)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    {
        QPdfWriter writer(path);
        writer.setPageSize(QPageSize(QPageSize::A4));
        writer.setPageMargins(QMarginsF(18, 18, 18, 18), QPageLayout::Millimeter);
        writer.setTitle(title);
        writer.setCreator(QStringLiteral("just a... PAGEdesigner %1 (tools/guidegen)")
                              .arg(QStringLiteral(PAGEDESIGNER_VERSION)));
        // Left to itself Qt mints a random UUID per run, for the XMP packet's
        // `xmpMM:DocumentID` and for the trailer's `/ID`. The identifier is
        // meant to say *which version of this document* this is, so it is the
        // document: an MD5 of the HTML, which is 16 bytes and so is a UUID
        // already. Same guide, same id; changed guide, changed id.
        writer.setDocumentId(QUuid::fromRfc4122(
            QCryptographicHash::hash(html.toUtf8(), QCryptographicHash::Md5)));
        // The pictures are written into the HTML as `data:` URLs, which a
        // browser shows and QTextDocument does not: each is handed to the
        // document as a resource under a name of its own instead.
        QTextDocument document;
        QString printed = html;
        static const QRegularExpression inlined(
            QStringLiteral("src=\"data:image/png;base64,([A-Za-z0-9+/=]+)\""));
        int n = 0;
        for (QRegularExpressionMatch m = inlined.match(printed); m.hasMatch();
             m = inlined.match(printed, m.capturedStart() + 1)) {
            const QString name = QStringLiteral("guide-picture-%1.png").arg(++n);
            document.addResource(QTextDocument::ImageResource, QUrl(name),
                                 QImage::fromData(QByteArray::fromBase64(m.captured(1).toLatin1()),
                                                  "PNG"));
            printed.replace(m.capturedStart(), m.capturedLength(),
                            QStringLiteral("src=\"%1\"").arg(name));
        }
        document.setHtml(printed);
        // Deliberately **not** setPageSize(): a QTextDocument that has been given
        // one is already paginated and print() lays it out as-is, at whatever that
        // size was — and the device's own width is in 1200-dpi units, so the guide
        // came out as three enormous pages. Left unset, print() paginates to the
        // writer's A4.
        document.print(&writer);
    }
    // Scoped, because the writer flushes the xref table and the trailer from
    // its destructor: there is no finished file to pin a date in until here.
    if (!QFileInfo(path).isFile() || QFileInfo(path).size() == 0) {
        *error = QStringLiteral("%1 came out empty").arg(path);
        return false;
    }
    return pinDates(path, error);
}

/** The bytes of a file, or nothing when it cannot be read. */
std::optional<QByteArray> contents(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return std::nullopt;
    return f.readAll();
}

} // namespace

int main(int argc, char *argv[])
{
    // QGuiApplication and not QCoreApplication: QTextDocument lays text out,
    // which needs a font database. Offscreen, so this runs with no display.
    qputenv("QT_QPA_PLATFORM", "offscreen");
    // UTC, before Qt can read the zone: `QPdfWriter` writes its dates in local
    // time, and `D:20260101000000+01'00'` is six bytes wider than the same
    // instant as `D:20260101000000Z`. Pinning the zone is what keeps the stamp
    // a fixed width, which is what lets `pinDates()` rewrite it in place. Here
    // and not in the `guides` target's environment because a guide regenerated
    // by hand has to come out the same as one regenerated by the build.
    qputenv("TZ", "UTC");
    // And no Serif asset packs, on whosever machine this is running. Where
    // Jan's archive is attached the Asset Browser also offers his own packs
    // (`asset/Packs.h`), so 646 of the graphics it lists are a fact about one
    // disk rather than about this repository — the same mistake as a path out
    // of one session's directories (`xdgForm()`), and the one that left
    // `guides-lint` failing on the only machine with the discs on it while it
    // passed everywhere else (JAN-540). Read no packs at all, rather than
    // discount them table by table: whatever a later chapter counts, lists or
    // names, it then cannot be the archive it counted.
    qputenv("PAGEDESIGNER_SERIF_PACKS", "/nonexistent/jan-540");
    // The font objects in a PDF are written in the order `QPdfEngine` walks its
    // own QHash of them, and Qt seeds every QHash from the OS at startup — so
    // the same guide printed twice came out with its font subsets numbered
    // differently, which moved 35039 of quickstart.pdf's 44901 bytes between
    // two runs of identical content. This is the larger half of JAN-213: the
    // date was never the only thing making the file unrepeatable.
    QHashSeed::setDeterministicGlobalSeed();
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator"));
    QCoreApplication::setApplicationName(QStringLiteral("PAGEdesigner"));

    const QStringList args = QCoreApplication::arguments();
    if (args.size() < 2) {
        QTextStream(stderr)
            << "usage: guidegen <repository root> [--check | --check-html]\n";
        return 2;
    }
    const QString root = args.at(1);
    g_root = root;
    // `--check-html` is `--check` without the two PDF comparisons, for a machine
    // that cannot answer them. The PDF is byte-compared, and `writePdf()` says
    // in its own doc comment that it is a pure function of the HTML, the title
    // *and the fonts* -- so the committed `manual.pdf`, whose subsets are
    // Arch's `noto-fonts 1:2026.10.01-1`, is not reproducible on a runner
    // carrying Ubuntu's build of the same families. Measured on JAN-888: three
    // guides tests red on a GitHub runner over `manual.pdf` alone, with
    // `manual.html`, `quickstart.html` and `quickstart.pdf` all matching, and
    // all four green on Jan's box at the same tip. Installing
    // `fonts-noto-core fonts-noto-mono` moved nine other cases to green and did
    // not move this one.
    //
    // The HTML is the half with no font in it, and it is the half that catches
    // what opened that card: a docs/UI-SPEC.md §2 edit committed without the
    // guide regenerated (JAN-804) changes `manual.html`. So CI asks this
    // question and Jan's box asks the whole one -- `guides-html` beside
    // `guides-lint` in app/tests/CMakeLists.txt. It says which half it checked
    // on the way out, because a lint that reports less than its name suggests
    // is how this repository gets gates that agree with it.
    const bool checkHtmlOnly = args.contains(QStringLiteral("--check-html"));
    const bool check = checkHtmlOnly || args.contains(QStringLiteral("--check"));

    QString error;
    if (!UiSpec::load(&error)) {
        QTextStream(stderr) << "guidegen: " << error << '\n';
        return 1;
    }
    App::Fonts::loadBundled();

    // --- the User Guide ---
    Guide manual(
        QStringLiteral("just a… PAGEdesigner — User Guide"),
        QStringLiteral(
            "Desktop publishing on Linux: lay a page out, flow text through linked "
            "frames, place and crop pictures, build tables and calendars, check the "
            "job, and publish a PDF a printer will accept."));
    manual.chapter(QStringLiteral("What this is"));
    manual.prose(QStringLiteral(
        "A page-layout application. You put <b>frames</b> on a <b>page</b>, fill them "
        "with text and pictures, and the result is a press sheet rather than a "
        "screen: it counts in points and millimetres, it holds CMYK and spot colour "
        "without converting either, and it knows about bleed, overprint and "
        "imposition."));
    manual.prose(QStringLiteral(
        "It is a rebuild of the working style of Serif PagePlus X9 — the same tools "
        "in the same places — carrying over everything the Python PAGEdesigner added "
        "on top of it. It opens the <code>.pagc</code> publications you have already "
        "saved, and it reads Serif <code>.ppp</code> publications without ever "
        "writing to one."));
    manual.chapter(QStringLiteral("Starting a publication"));
    manual.prose(QStringLiteral(
        "The <b>Startup Assistant</b> is what opens first, and <b>Help ▸ Welcome "
        "Screen</b> brings it back. Untick <i>Show this when PAGEdesigner opens</i> "
        "if you would rather it did not."));
    QStringList routes;
    for (const QString &route : QStringList{
             QStringLiteral("<b>Open</b> — what you were working on, and Browse for "
                            "anything else. A file that has moved is shown and greyed "
                            "rather than quietly dropped. <i>From Canva…</i> is here "
                            "too: it is the same import as <b>File ▸ Import ▸ From "
                            "Canva…</b>, offered where you arrive rather than only in "
                            "the menu."),
             QStringLiteral("<b>New Publication</b> — the page before the publication: "
                            "a type, a size from the stock table, and an orientation."),
             QStringLiteral("<b>Templates</b> — every template in one list, with a "
                            "pulldown for each kind of publication: Brochure, Business "
                            "Card, Greeting Card, Poster. The design templates and the "
                            "PagePlus pack (when its archive is on the machine) sit side "
                            "by side in the same pulldowns; the templates you have saved "
                            "from a publication come first, and the theme layouts last. "
                            "Each pulldown says how many it holds. The <i>Theme</i> list "
                            "beside the preview starts on your company's Theme Colours "
                            "when you have set them. The same list is the <b>Templates</b> "
                            "tab of the Studio's Library group, down the left edge, for when the Assistant "
                            "is closed or switched off."),
             QStringLiteral("<b>My Templates</b> — a folder of your own, wherever you "
                            "keep it. <i>Choose folder…</i> points at it, and every "
                            "<code>.ppp</code> and <code>.pagc</code> in that folder "
                            "and below it is listed, under the folders you filed them "
                            "in. Starting from one makes a new "
                            "publication; the file you started from is never written "
                            "to. If the folder is on a drive that is not plugged in "
                            "the route says so and keeps the folder — plug the drive "
                            "in and press <i>Look again</i>."),
             QStringLiteral("<b>Theme Colours</b> — your company's own five colours, "
                            "typed as hex codes or picked from a swatch, and saved once. "
                            "Every new publication then starts in them: a blank one, "
                            "and any template, whose Theme list has them selected. "
                            "<b>File ▸ Theme Colours…</b> is the same editor."),
             QStringLiteral("<b>Learn</b> — the How To topics, and this guide."),
             QStringLiteral("<b>News</b> — what this version brought.")})
        routes.append(route);
    manual.list(routes);
    manual.prose(QStringLiteral(
        "The <b>search box</b> reaches all of it at once: a publication's name, a page "
        "size — typing <code>210 297</code> finds the A4 layouts — or a template's "
        "name."));

    theWindow(manual);
    howDoI(manual);
    assetsAndTemplates(manual);
    theMenus(manual);
    shortcuts(manual);
    filesAndPreferences(manual);
    credits(manual);

    // --- the Quick Start ---
    Guide quick(QStringLiteral("just a… PAGEdesigner — Quick Start"),
                QStringLiteral("Six things, and you have made something."));
    quick.chapter(QStringLiteral("Six things first"));
    quick.list(
        {QStringLiteral("<b>Start from a template.</b> The Startup Assistant opens on "
                        "Templates; open the pulldown for what you are making, pick a "
                        "template, pick a theme in the preview pane, and click "
                        "<i>Start from this template</i>. Set your company's colours "
                        "once with <b>File ▸ Theme Colours…</b> and every new "
                        "publication starts in them."),
         QStringLiteral("<b>Type over the words.</b> Double-click any text to get a "
                        "caret. <kbd>F5</kbd> fills a frame with placeholder copy if "
                        "you would rather see the shape first."),
         QStringLiteral("<b>Drop your pictures in.</b> Drag a file onto one of the "
                        "grey placeholder frames, or <b>Insert ▸ Picture ▸ From "
                        "File</b>. Drag inside the frame to move the picture within "
                        "it."),
         QStringLiteral("<b>Change every colour at once.</b> The Schemes panel: one "
                        "click repaints the whole publication, because the objects "
                        "hold scheme <i>numbers</i> rather than colours."),
         QStringLiteral("<b>Check it.</b> <b>File ▸ Preflight Check</b>, or the dot in "
                        "the status bar. Every issue is clickable and turns to the "
                        "thing at fault."),
         QStringLiteral("<b>Publish it.</b> <b>File ▸ Export ▸ PDF</b>, or <b>Print/PDF "
                        "Preview</b> first to see the sheets exactly as they will come "
                        "out.")},
        /*numbered=*/true);
    quick.chapter(QStringLiteral("Where to look next"));
    QStringList next;
    for (const Asset::HowToTopic &topic : Asset::howToTopicsIn(QStringLiteral("Starting out")))
        next.append(QStringLiteral("<b>%1</b> — %2").arg(escape(topic.title),
                                                          escape(topic.steps.value(0))));
    quick.list(next);
    quick.prose(QStringLiteral(
        "The <b>How To</b> panel — <b>Help ▸ How To Panel</b> — has %1 of these, each "
        "with a <i>Do It</i> button that runs the command it is about. The full "
        "guide is <b>Help ▸ User Guide</b> or <kbd>F1</kbd>.")
                    .arg(Asset::howToTopics().size()));
    quick.chapter(QStringLiteral("Keyboard shortcuts"));
    quick.prose(QStringLiteral(
        "Every key, from the same register as the User Guide's — it is generated from "
        "the menus and the tool rail, so it is the keyboard this build answers to."));
    quick.table({QStringLiteral("Keys"), QStringLiteral("Command")}, shortcutRows());
    quick.prose(guideWindowKeys());

    if (!g_missingPictures.isEmpty()) {
        QTextStream(stderr) << "guidegen: missing " << g_missingPictures.join(QStringLiteral(", "))
                            << ". Run: tools/howto-shots.sh\n";
        return 1;
    }

    const QString directory = root + QStringLiteral("/docs/guide");
    const struct
    {
        QString stem;
        QString title;
        QString html;
    } documents[] = {
        {QStringLiteral("manual"), QStringLiteral("just a... PAGEdesigner User Guide"),
         manual.html()},
        {QStringLiteral("quickstart"),
         QStringLiteral("just a... PAGEdesigner Quick Start"), quick.html()},
    };

    // Before either writing or checking: a guide that names this session's own
    // directories is a guide that is wrong for everybody else, and a `--check`
    // that compares one is a test of the environment. See `xdgForm()`.
    for (const auto &document : documents) {
        const QString leak = sessionSpecificPath(document.html);
        if (!leak.isEmpty()) {
            QTextStream(stderr)
                << "guidegen: " << document.stem << " contains this session's own "
                << "directory " << leak << ". Print paths through xdgForm().\n";
            return 1;
        }
    }

    if (check) {
        // The lint: all four guides on disk are the guides this build would
        // write. The PDFs are in it because they are now a pure function of the
        // repository — see `pinDates()`. Before JAN-213 they were not, and so
        // the two files `install.sh` actually installs were the two nothing
        // checked: a stale or hand-edited PDF passed every test there was.
        const QString stale =
            QStringLiteral(" is not what this build would write. Run: cmake --build "
                           "build --target guides\n");
        const QString missing =
            QStringLiteral(" is missing. Run: cmake --build build --target guides\n");
        // The fresh PDFs go somewhere that is not the repository: a `--check`
        // that wrote to docs/guide/ would make the tree dirty to prove it was
        // clean.
        QTemporaryDir scratch;
        if (!scratch.isValid()) {
            QTextStream(stderr)
                << "guidegen --check: " << scratch.errorString() << '\n';
            return 1;
        }
        for (const auto &document : documents) {
            const QString html =
                QStringLiteral("%1/%2.html").arg(directory, document.stem);
            const std::optional<QByteArray> committedHtml = contents(html);
            if (!committedHtml) {
                QTextStream(stderr) << "guidegen --check: " << html << missing;
                return 1;
            }
            if (QString::fromUtf8(*committedHtml) != document.html) {
                QTextStream(stderr) << "guidegen --check: " << html << stale;
                return 1;
            }

            const QString pdf = QStringLiteral("%1/%2.pdf").arg(directory, document.stem);
            const std::optional<QByteArray> committedPdf = contents(pdf);
            // The PDF has to *be there* either way: the two files `install.sh`
            // installs are not optional, and a missing one needs no fonts to
            // notice.
            if (!committedPdf) {
                QTextStream(stderr) << "guidegen --check: " << pdf << missing;
                return 1;
            }
            if (checkHtmlOnly)
                continue;
            const QString fresh =
                scratch.filePath(QStringLiteral("%1.pdf").arg(document.stem));
            if (!writePdf(fresh, document.html, document.title, &error)) {
                QTextStream(stderr) << "guidegen --check: " << error << '\n';
                return 1;
            }
            if (contents(fresh) != committedPdf) {
                QTextStream(stderr) << "guidegen --check: " << pdf << stale;
                return 1;
            }
        }
        QTextStream(stdout)
            << (checkHtmlOnly
                    ? "guidegen: both guides' HTML is current, and both PDFs are "
                      "present; the PDFs were NOT compared (--check-html)\n"
                    : "guidegen: both guides are current, HTML and PDF\n");
        return 0;
    }

    for (const auto &document : documents) {
        const QString html = QStringLiteral("%1/%2.html").arg(directory, document.stem);
        const QString pdf = QStringLiteral("%1/%2.pdf").arg(directory, document.stem);
        if (!writeFile(html, document.html, &error)) {
            QTextStream(stderr) << "guidegen: " << error << '\n';
            return 1;
        }
        if (!writePdf(pdf, document.html, document.title, &error)) {
            QTextStream(stderr) << "guidegen: " << error << '\n';
            return 1;
        }
        QTextStream(stdout) << "guidegen: wrote " << html << " and " << pdf << '\n';
    }
    return 0;
}
