#include "HowTo.h"

namespace Asset {

namespace {

struct Recipe
{
    const char *id;
    const char *group;
    const char *title;
    const char *action;
    const char *keywords;
    /** Up to five steps; a null ends the list. */
    const char *steps[5];
    /** The pictures, `;`-separated, each `<step> <target>` with the step
     *  counted from 1 as the panel numbers it. HowToShot says what a target
     *  can be. */
    const char *shots;
};

const Recipe kTopics[] = {
    // --- Starting out ---
    {"start-from-template", "Starting out", "Start from a design template",
     "file.startup-assistant", "template start new design layout",
     {"Open the Startup Assistant from the File menu.",
      "Choose Templates, then a family and a layout.",
      "Pick a theme in the preview pane to change its colours.",
      "Click Start from this template. Nothing is saved until you say where.",
      nullptr},
     "1 menu:file.startup-assistant;2 dialog:file.startup-assistant"},
    {"start-blank", "Starting out", "Set up a blank publication",
     "file.publication-setup", "page size margins bleed facing new blank",
     {"File ▸ New gives you an A4 page.",
      "Open Publication Setup to change the paper size, orientation, margins "
      "and bleed.",
      "Facing Pages makes it read as spreads; Dual Master Pages lets a "
      "background run across the fold.",
      nullptr},
     "1 menu:file.new;2 dialog:file.publication-setup"},
    {"open-pageplus", "Starting out", "Open a PagePlus publication",
     "file.import.pageplus-publication", "ppp pageplus serif import open",
     {"File ▸ Import ▸ PagePlus Publication.",
      "The `.ppp` is read without being changed, and what comes out is a new, "
      "unsaved publication.",
      "Anything PagePlus had that this application has no model for is listed "
      "when the import finishes.",
      nullptr},
     "1 menu:file.import.pageplus-publication"},
    {"save-template", "Starting out", "Save a publication as a template",
     "file.save-as-template", "template save reuse mine import download category",
     {"Get the publication looking the way you want every one to start.",
      "File ▸ Save as Template. Give it a name and, if you like, a category.",
      "File ▸ New from Template offers it under Saved from a Publication; "
      "starting from it makes a new publication and never changes the template.",
      "A template you downloaded or copied from elsewhere: File ▸ Import "
      "Templates, and pick the .pagc or .ppp files.",
      nullptr},
     "2 menu:file.save-as-template;3 menu:file.new-from-template;4 menu:file.import-templates"},

    // --- Text ---
    {"flow-text", "Text", "Flow text through several frames", "text.link-frames",
     "flow link frames chain story autoflow columns",
     {"Draw a text frame with the Frame Text tool, then another.",
      "Select both in the order you want them to read and use Text ▸ Link "
      "Frames.",
      "Text too long for the first frame appears in the second. The red "
      "overflow mark means it has run out of frames.",
      "Text ▸ AutoFlow makes as many frames and pages as the story needs.",
      nullptr},
     "1 tool:frame-text;2 menu:text.link-frames@texts;4 menu:text.autoflow@text"},
    {"placeholder-text", "Text", "Fill a frame with placeholder text",
     "insert.placeholder-text", "placeholder greeking lorem dummy f5",
     {"Select a text frame, or click into one.", "Press F5.", nullptr},
     "2 menu:insert.placeholder-text@text"},
    {"text-styles", "Text", "Use a paragraph style everywhere",
     "format.text-style-palette", "style paragraph heading body consistent",
     {"Format the paragraph the way you want it.",
      "In the Text Styles panel, choose Update from Selection on the style it "
      "uses — or New Style to make one.",
      "Every paragraph in that style changes with it.", nullptr},
     "2 panel:text-styles"},
    {"baseline-grid", "Text", "Line columns up across a spread",
     "view.baseline-grid", "baseline grid align columns register",
     {"Switch View ▸ Baseline Grid on to see it.",
      "Set its spacing in the Paragraph panel's Baseline Grid dialog.",
      "Switch Lock to Baseline on for the body paragraphs; their lines then "
      "sit on the grid whatever their frame does.",
      nullptr},
     "1 menu:view.baseline-grid;2 panel:paragraph"},
    {"spell-check", "Text", "Check the spelling", "text.spell-check",
     "spell check dictionary hunspell f7 language",
     {"Press F7, or Text ▸ Spell Check.",
      "The dictionaries are the system's. If none is installed the dialog says "
      "so and names the places it looked.",
      nullptr},
     "1 menu:text.spell-check"},

    // --- Pictures ---
    {"place-picture", "Pictures", "Place a picture", "insert.picture.from-file",
     "picture photo image place insert frame",
     {"Insert ▸ Picture ▸ From File, or drag a file onto the page.",
      "To put it in a shape, draw a Picture Frame first and then drop the "
      "picture into it.",
      "Drag inside the frame with the Picture tool to pan, and the slider on "
      "the context bar to zoom.",
      nullptr},
     "1 menu:insert.picture.from-file;2 tool:picture-frame;3 tool:picture"},
    {"crop-picture", "Pictures", "Crop a picture", "",
     "crop square irregular clip shape trim",
     {"Choose the Square Crop tool and drag the handles to take the edges in.",
      "The Irregular Crop tool crops to a path you draw.",
      "Cropping never changes the file: the whole picture is still there, and "
      "the crop can be dragged back out.",
      nullptr},
     "1 tool:square-crop;2 tool:square-crop/irregular-crop"},
    {"cutout", "Pictures", "Take the background out of a photograph",
     "edit.edit-in-cutout", "cutout background remove mask keep discard",
     {"Select the picture and choose Edit ▸ Cutout.",
      "Brush over what you want to keep, then over what you do not.",
      "Feather softens the edge; the matte colour shows what is being "
      "removed.",
      nullptr},
     "1 menu:edit.edit-in-cutout@picture"},
    {"photo-filters", "Pictures", "Adjust a photograph", "edit.edit-in-photo-filters",
     "filter photolab brightness contrast levels curves adjust",
     {"Select the picture and choose Edit ▸ Photo Filters.",
      "Add adjustments — brightness, contrast, levels, white balance — and "
      "effects, in a stack you can reorder.",
      "Nothing is applied to the file. Switch the stack off and the original "
      "is back.",
      nullptr},
     "1 menu:edit.edit-in-photo-filters@picture"},
    {"edit-in-paintcanvas", "Pictures", "Edit a picture in another application",
     "edit.edit-in-paintcanvas",
     "paintcanvas paint external editor round trip gimp krita imagepainter",
     {"Select the picture and choose Edit ▸ Edit in PAINTcanvas.",
      "Save there and the picture updates here, as one undo step.",
      "A linked picture is edited where it lives; an embedded one is sent out "
      "to a temporary file and comes back embedded.",
      "Tools ▸ Options ▸ General ▸ Edit pictures in names a different editor.",
      nullptr},
     "1 menu:edit.edit-in-paintcanvas@picture;4 dialog:tools.options"},

    // --- Layout ---
    {"master-pages", "Layout", "Put something on every page",
     "insert.master-page", "master page repeat header footer every",
     {"Insert ▸ Master Page, or pick an existing master in the Pages panel.",
      "Draw on the master; it shows through every page that uses it.",
      "Arrange ▸ Move Repeated Objects to Master Page finds things you have "
      "already drawn on several pages and offers to promote them.",
      nullptr},
     "1 menu:insert.master-page;1 panel:pages;3 menu:arrange.move-repeated-objects-to-master-page"},
    {"page-numbers", "Layout", "Number the pages", "insert.page-number",
     "page number folio section restart format",
     {"Edit the master page, draw a small text frame where the number goes.",
      "Insert ▸ Page Number puts the field in it.",
      "Format ▸ Page Number Format sets where a section's numbering starts and "
      "what style it is in.",
      nullptr},
     "2 menu:insert.page-number@text;3 menu:format.page-number-format"},
    {"guides", "Layout", "Line things up", "file.layout-guides",
     "guide margin column row snap align distribute",
     {"File ▸ Layout Guides sets the margins and the row and column guides.",
      "Drag from a ruler for a guide of your own; the Guide tool moves, "
      "duplicates and distributes several at once.",
      "The Align panel lines objects up with each other, with the page or with "
      "the margins.",
      nullptr},
     "1 menu:file.layout-guides;2 tool:guide;3 panel:align"},
    {"booklet", "Layout", "Make a booklet", "view.booklet-view",
     "booklet imposition fold saddle stitch spread",
     {"In Publication Setup, choose Folded Publication and a booklet type.",
      "View ▸ Booklet View shows the order the sheets will print in.",
      "The imposition is honoured when you print — it is not a separate "
      "step.",
      nullptr},
     "1 dialog:file.publication-setup;2 menu:view.booklet-view"},

    // --- Colour ---
    {"colour-scheme", "Colour", "Change every colour at once",
     "format.colour-schemes", "scheme colour theme recolour palette",
     {"Objects drawn in scheme colours hold the *number*, not the colour.",
      "Pick another scheme in the Schemes panel and everything using a number "
      "is repainted.",
      "Format ▸ Colour Schemes makes a new one from a colour you choose.",
      nullptr},
     "2 panel:schemes;3 menu:format.colour-schemes"},
    {"spot-colour", "Colour", "Print in a spot colour", "tools.colour-schemes",
     "spot pantone ink plate separation cmyk",
     {"In the Colour Selector, switch the model to Spot and name the ink.",
      "The ink's definition lives in the publication palette; an object holds "
      "its name and a tint, so 40% of it is still one plate.",
      "File ▸ Print ▸ Separations shows the plates the job will make.",
      nullptr},
     "1 panel:colour;2 panel:swatches"},
    {"replace-colour", "Colour", "Replace one colour with another",
     "tools.replace-colour", "replace colour swap recolour every",
     {"Tools ▸ Replace Colour.",
      "Choose the colour to find and the one to put in its place; it says how "
      "many uses will change.",
      "It walks every page, every master, every text run, the styles and the "
      "palette.",
      nullptr},
     "1 menu:tools.replace-colour;2 dialog:tools.replace-colour"},

    // --- Output ---
    {"preflight", "Output", "Check a publication before printing",
     "file.preflight-check", "preflight check errors overflow resolution bleed",
     {"File ▸ Preflight Check, or the dot in the status bar.",
      "Each issue is clickable: it turns to the page and selects the object it "
      "is about.",
      "Overflowing text, low-resolution pictures, objects in the bleed, RGB in "
      "a CMYK job and missing fonts are all reported.",
      nullptr},
     "1 menu:file.preflight-check;2 panel:preflight"},
    {"publish-pdf", "Output", "Make a PDF for a printer",
     "file.export.pdf", "pdf export publish pdfx press print",
     {"File ▸ Export ▸ PDF.",
      "Choose a PDF/X profile when the printer has asked for one — X-1a for "
      "flattened CMYK, X-4 when transparency should survive.",
      "Bleed and press marks come from the publication's own setup.", nullptr},
     "1 menu:file.export.pdf"},
    {"print-booklet", "Output", "Print it", "file.print",
     "print printer copies collate tile scale separations",
     {"File ▸ Print/PDF Preview first: it shows the sheets exactly as they "
      "will come out.",
      "Print from inside the preview, or close it and use File ▸ Print.",
      "Tiling prints something bigger than the paper across several sheets.",
      nullptr},
     "1 menu:file.print-pdf-preview;2 menu:file.print"},
    {"collect-output", "Output", "Send the job to someone else",
     "file.collect-for-output", "collect output gather fonts pictures handover",
     {"File ▸ Collect for Output.",
      "Every linked picture and every font the publication uses is gathered "
      "into one folder beside a copy of the publication.",
      nullptr},
     "1 menu:file.collect-for-output"},
};

const Recipe *recipeFor(const QString &id)
{
    for (const Recipe &recipe : kTopics) {
        if (id == QLatin1String(recipe.id))
            return &recipe;
    }
    return nullptr;
}

HowToTopic topicFrom(const Recipe &recipe)
{
    HowToTopic topic;
    topic.id = QString::fromLatin1(recipe.id);
    topic.group = QString::fromUtf8(recipe.group);
    topic.title = QString::fromUtf8(recipe.title);
    topic.action = QString::fromLatin1(recipe.action);
    topic.keywords = QString::fromUtf8(recipe.keywords).split(QLatin1Char(' '),
                                                                Qt::SkipEmptyParts);
    for (const char *step : recipe.steps) {
        if (!step)
            break;
        topic.steps.append(QString::fromUtf8(step));
    }
    const QStringList shots =
        QString::fromLatin1(recipe.shots).split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString &shot : shots) {
        HowToShot one;
        one.key = topic.id + QLatin1Char('-') + QString::number(topic.shots.size() + 1);
        one.step = shot.section(QLatin1Char(' '), 0, 0).toInt() - 1;
        one.target = shot.section(QLatin1Char(' '), 1);
        topic.shots.append(one);
    }
    return topic;
}

} // namespace

const QVector<HowToTopic> &howToTopics()
{
    static const QVector<HowToTopic> table = [] {
        QVector<HowToTopic> out;
        for (const Recipe &recipe : kTopics)
            out.append(topicFrom(recipe));
        return out;
    }();
    return table;
}

QStringList howToGroups()
{
    QStringList out;
    for (const HowToTopic &topic : howToTopics()) {
        if (!out.contains(topic.group))
            out.append(topic.group);
    }
    return out;
}

QVector<HowToTopic> howToTopicsIn(const QString &group)
{
    QVector<HowToTopic> out;
    for (const HowToTopic &topic : howToTopics()) {
        if (topic.group == group)
            out.append(topic);
    }
    return out;
}

HowToTopic howToTopic(const QString &id)
{
    if (const Recipe *recipe = recipeFor(id))
        return topicFrom(*recipe);
    return {};
}

QVector<HowToTopic> searchHowTo(const QString &query)
{
    QVector<HowToTopic> out;
    const QStringList terms = query.simplified().toLower().split(QLatin1Char(' '),
                                                                 Qt::SkipEmptyParts);
    if (terms.isEmpty())
        return out;
    for (const HowToTopic &topic : howToTopics()) {
        const QString haystack = (topic.title + QLatin1Char(' ') + topic.group
                                  + QLatin1Char(' ') + topic.keywords.join(QLatin1Char(' '))
                                  + QLatin1Char(' ') + topic.steps.join(QLatin1Char(' ')))
                                     .toLower();
        bool all = true;
        for (const QString &term : terms) {
            if (!haystack.contains(term)) {
                all = false;
                break;
            }
        }
        if (all)
            out.append(topic);
    }
    return out;
}

QString howToShotPath(const QString &key, bool dark)
{
    return QStringLiteral(":/assets/howto/%1-%2.png")
            .arg(key, dark ? QStringLiteral("dark") : QStringLiteral("light"));
}

} // namespace Asset
