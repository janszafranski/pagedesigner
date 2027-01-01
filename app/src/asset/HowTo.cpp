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
    /** Up to five steps, and a null to end the list. */
    const char *steps[6];
    /** The pictures, `;`-separated, each `<step> <target>` with the step
     *  counted from 1 as the panel numbers it. HowToShot says what a target
     *  can be. */
    const char *shots;
};

const Recipe kTopics[] = {
    // --- Starting out ---
    {"start-from-template", "Starting out", "Start from a design template",
     "file.new-from-template", "template start new design layout pageplus brochure card",
     {"File ▸ New from Template opens the Startup Assistant on its templates. With "
      "the Assistant closed or switched off, the Templates tab in the Studio's "
      "Library group, down the left edge, has the same list.",
      "Every template is in one list, with a pulldown for each kind of "
      "publication — Brochure, Business Card, Poster. Open one and pick a template.",
      "The Theme list starts on your company's Theme Colours when you have set "
      "them. Pick another to see the template in other colours.",
      "Click Start from this template. Nothing is saved until you say where.",
      nullptr},
     "1 menu:file.new-from-template;2 dialog:file.new-from-template;2 panel:templates"},
    {"theme-colours", "Starting out", "Set your company's Theme Colours",
     "file.theme-colours", "theme colours company brand house style default colour scheme hex",
     {"File ▸ Theme Colours…, or Theme Colours on the Startup Assistant.",
      "Type your company's name, then each colour as a hex code from your brand "
      "sheet — #C8102E — or click its swatch to pick it. Start from fills all five "
      "from a ready-made scheme first.",
      "Save Theme Colours. Every new publication now starts in them: a blank one "
      "from File ▸ New, and any template, whose Theme list has them selected.",
      "Remove forgets them. Format ▸ Colour Schemes still changes one "
      "publication on its own.",
      nullptr},
     "1 menu:file.theme-colours;2 dialog:file.theme-colours"},
    {"start-blank", "Starting out", "Set up a blank publication",
     "file.publication-setup", "page size margins bleed facing new blank",
     {"File ▸ New gives you an A4 page.",
      "Open Publication Setup to change the paper size, orientation, margins "
      "and bleed.",
      "Facing Pages makes it read as spreads; Dual Master Pages lets a "
      "background run across the fold.",
      nullptr},
     "1 menu:file.new;2 dialog:file.publication-setup"},
    {"resize-publication", "Starting out", "Put the design on another size of page",
     "file.resize-publication", "resize publication page size scale refit landscape portrait copy",
     {"File ▸ Resize Publication… and pick the new paper size and orientation.",
      "Make a resized copy opens the copy in a new window and leaves this one as "
      "it was; Resize this publication changes it, as one undo step.",
      "Everything is scaled by one amount and centred, so nothing is distorted; "
      "text frames are refitted so the words fall on the same lines.",
      nullptr},
     "1 dialog:file.resize-publication"},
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
    {"artistic-text", "Text", "Make a headline with artistic text", "",
     "artistic text headline title heading font size path curve bend arc effects "
     "echo hollow neon glitch outline properties",
     {"Choose the Artistic Text tool. Drag a box and the capitals fill its height, "
      "or click and type at the caret; the box shows when you click away, and "
      "stays while the tool is in your hand: drag its outline to move it, its "
      "handles to size it, and the round knob above it to turn it. With the "
      "Pointer, a click on the text goes back to the Text tool. Artistic text "
      "scales as artwork.",
      "Right-click the text and choose Properties… for its font, size, fill, "
      "outline colour and width; the Character panel and Swatches colour it too.",
      "On the Artistic Text bar, Text Effects gives one-click looks — Echo, "
      "Hollow, Splice, Neon, Glitch, Background Box — and Curve bends the line "
      "from straight to a full circle.",
      "The path text tools in the same flyout run text along a line, a curve or "
      "a freehand path.",
      "Tools ▸ Convert to ▸ Text Frame lets it wrap in a frame; ▸ Artistic Text "
      "turns a frame back, each line where it was.",
      nullptr},
     "1 tool:artistic-text;2 panel:character;2 panel:fonts;3 tool:artistic-text/curved-path-text"},
    {"text-bar", "Text", "Format highlighted text from the bar above it", "",
     "text bar floating toolbar highlight selection bold italic underline strikethrough "
     "heading code callout quote colour highlight align indent list paste unformatted "
     "select all double-click triple-click shift backspace hover",
     {"Highlight some words while you are typing: drag over them and they turn "
      "blue as you go, double-click a word, triple-click for the whole text, "
      "press Shift+Backspace or Ctrl+A for all of it, or hold Shift and press "
      "the arrow keys. A small bar comes up just above them straight away. It "
      "works the same in a text frame and in artistic text.",
      "B, I, U and S make the letters bold, italic, underlined or struck "
      "through. Rest the pointer on a pulldown and it opens — move along the "
      "bar and the next one opens instead; move away and it closes. The first "
      "sets the paragraph's style: Normal, Heading 1 to 4, Code, Callout or "
      "Quote.",
      "The A pulldown says what each row changes. Text colour colours the "
      "letters and shows each colour as an A over a bar; Highlight puts a "
      "colour behind them and shows it as a filled box; Both sets the two "
      "together, an A on its box. The A button itself shows the letters' "
      "colour in the bar under it and their highlight behind it. The next "
      "pulldown aligns and indents the paragraph.",
      "⋯ has Lists, Mark as Code, Clear Formatting, a new paragraph above or "
      "below, Copy and Delete. Each change is one Ctrl+Z.",
      "Right-click the highlighted words for Cut, Copy, Paste, Paste Unformatted "
      "Text and Delete. Paste keeps the formatting you copied; Paste Unformatted "
      "Text leaves it behind.",
      nullptr},
     "1 textbar:bar;2 textbar:style;3 textbar:colour;3 textbar:align;4 textbar:more;"
     "5 textbar:menu"},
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
    {"insert-asset", "Pictures", "Add clip art, frames and backgrounds", "insert.asset",
     "asset assets clip art clipart graphic background frame gallery logo insert design",
     {"The Assets tab on the left holds Pictures, Graphics, Backgrounds, Picture "
      "Frames, Styles and Pages.",
      "Double-click one, or pick it and click Insert, to put it in the middle of "
      "the page — or drag it onto the page to put it where you let go.",
      "The Gallery tab beside it holds ready-made designs such as logos, banners "
      "and flashes: double-click, Insert and drag work there the same way.",
      nullptr},
     "1 panel:assets;3 panel:gallery"},
    {"crop-picture", "Pictures", "Crop a picture", "",
     "crop square irregular clip shape trim shift handle marching ants selection",
     {"Select the picture with the Pointer, hold Shift and drag one of its handles: "
      "that edge moves in or out and the picture stays put. While Shift is held "
      "the handles show as crop marks. A drag without Shift resizes.",
      "Or choose the Square Crop tool and drag the handles to take the edges in. "
      "The Irregular Crop tool crops to a path you draw.",
      "To crop to an area, select it with Rectangle Select or the Lasso, then "
      "choose Arrange ▸ Crop to Selection.",
      "Cropping never changes the file: what is cut off is hidden, not deleted, "
      "and the crop can be dragged back out.",
      nullptr},
     "2 tool:square-crop;2 tool:square-crop/irregular-crop;3 menu:arrange.crop-to-selection@picture"},
    {"edit-pixels", "Pictures", "Select, paint or erase part of a picture", "",
     "select selection area marching ants magic wand lasso polygonal rectangle ellipse "
     "feather modify brush eraser pencil eyedropper pick colour pixels paint erase",
     {"Choose Rectangle Select, Ellipse Select, the Lasso, the Polygonal Lasso or the "
      "Magic Wand from the Pointer's flyout and drag, click or loop on the picture. "
      "Marching ants show the area; Shift adds to it and Alt takes away.",
      "Feather on the bar softens the edge of the next area, and Edit ▸ Modify "
      "Selection expands, contracts, feathers or smooths the one you have.",
      "A colour from the Colour panel or a click with the Fill tool fills the area, "
      "Delete clears it to transparent, and a Photo Filter changes only that area. "
      "Drag the knob above the ants to turn the pixels.",
      "The Brush, on the Pencil's flyout, paints the picture's pixels in the "
      "foreground colour; the Eraser beside it rubs them out. With ants on show "
      "both stay inside them.",
      "The Eyedropper, beside the Fill tool, picks a colour from the picture's "
      "own pixels.",
      nullptr},
     "1 tool:pointer/magic-wand;2 menu:edit.modify-selection.feather;4 tool:pencil/brush;"
     "4 tool:pencil/eraser;5 tool:fill/eyedropper"},
    {"picture-grid", "Pictures", "Make a picture grid or collage", "insert.picture-grid",
     "grid collage cells gallery photos pictures layout gap margin",
     {"Insert ▸ Picture Grid… and pick a plain grid or one of the collages. Set "
      "the gap between the cells and the margin round them.",
      "Each cell is an empty picture frame. Drag pictures in from the file "
      "manager, or press Fill Cells on the grid's bar to fill the empty cells in "
      "reading order.",
      "Gap and Margin on the grid's bar reflow the cells, as one undo step.",
      nullptr},
     "1 dialog:insert.picture-grid"},
    {"cutout", "Pictures", "Take the background out of a photograph",
     "edit.edit-in-cutout", "cutout background remove mask keep discard",
     {"Select the picture and choose Edit ▸ Cutout.",
      "Brush over what you want to keep, then over what you do not.",
      "Feather softens the edge; the matte colour shows what is being "
      "removed.",
      nullptr},
     "1 menu:edit.edit-in-cutout@picture"},
    {"photo-filters", "Pictures", "Adjust a photograph", "edit.edit-in-photo-filters",
     "filter photolab brightness contrast levels curves hue saturation colourise adjust",
     {"Select the picture and choose Edit ▸ Photo Filters.",
      "Add adjustments — brightness, contrast, levels, hue/saturation, white "
      "balance — and effects, in a stack you can reorder. Hue/Saturation's "
      "Colourise tints the whole picture one hue.",
      "Nothing is applied to the file. Switch the stack off and the original "
      "is back.",
      "To change only part of it, select that part first: a filter added "
      "with marching ants on the picture applies inside them.",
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
    {"layers", "Layout", "Work with layers", "",
     "layer layers above below hide lock print select flatten merge combine reorder "
     "drag move to",
     {"The Layers panel, open in the right-hand column, lists the layers with "
      "each object under its layer. The eye, lock and printer columns show, lock "
      "and print each one; the current layer is in bold.",
      "Drag a layer up or down to restack it. Move to puts the selected objects "
      "on another layer, and Edit ▸ Select ▸ Objects on Layer selects everything "
      "on the current one.",
      "To merge layers, Ctrl-click or Shift-click them and press Flatten Layers, "
      "or right-click: they become the top one, every object kept where it was. "
      "Flatten All does the whole page.",
      nullptr},
     "1 panel:layers;2 menu:edit.select.objects-on-layer"},

    // --- Objects ---
    {"draw-shapes", "Objects", "Draw a shape or a line", "",
     "shape shapes draw line pencil pen curve rectangle ellipse star arrow smart",
     {"Pick a shape from the Smart Shapes flyout on the Tools rail and drag on "
      "the page. Drag the diamond handles to change the shape.",
      "For a line, choose the Pencil to draw freehand, the Pen for corners and "
      "curves, or Straight Line.",
      "The Pointer selects it again: drag a handle to resize it, and Shift keeps "
      "its proportions.",
      "A new shape is drawn in the last fill colour you picked, or pale blue with "
      "a dark outline until you pick one. Its bar has Fill and Line Colour, and "
      "Format ▸ Fill has a Colour row with No Fill and Choose….",
      nullptr},
     "1 tool:smart-shapes;2 tool:pencil;3 tool:pointer"},
    {"fill-and-line", "Objects", "Colour, outline, transparency and shadow", "",
     "fill colour color gradient outline line border transparency fade shadow warp mesh",
     {"Select the object and pick a colour in the Colour or Swatches panel. "
      "Fill, Line and Text at the top say where it goes; with text selected it "
      "goes to the letters, and Fill colours the box behind them. Swatches "
      "opens on Standard RGB until the publication has colours of its own; "
      "Palette at the top switches. A selected shape has Fill and Line Colour "
      "on its bar, and Format ▸ Fill has the colours, No Fill and Choose… at the "
      "top. With nothing selected, the colour you pick is what the next shape is "
      "drawn with.",
      "The Line panel sets the outline's width and style.",
      "With the Fill tool, click a letter, an outline, the inside of a shape or a "
      "patch of a picture to recolour just that with the foreground colour, or "
      "right-click for the background colour; click the empty page for the page's "
      "background. Pick both colours, and how far a picture fill spreads, on the "
      "Fill bar. "
      "Drag across the object instead for a gradient, and the Transparency tool "
      "fades it the same way.",
      "The Shadow tool's nodes set blur, opacity and offset. Mesh Warp bends the "
      "object by dragging its mesh nodes.",
      nullptr},
     "1 panel:colour;2 panel:line;3 tool:fill;4 tool:shadow"},
    {"arrange-objects", "Objects", "Move, align and group objects",
     "arrange.align-and-distribute",
     "move align distribute group ungroup rotate transform arrange select lasso marquee "
     "rectangle polygonal position turn angle knob snap tidy lock",
     {"Select with the Pointer, or drag a loop round several objects with the Lasso, "
      "click corner to corner round them with the Polygonal Lasso, or drag a box "
      "across them with Rectangle Select.",
      "The Transform panel sets position, size and angle exactly. To turn an object "
      "by hand, drag the round knob on the line above it: it catches on 0°, 90°, "
      "180° and 270°, and Shift turns it in 15° steps.",
      "The Align panel, or Arrange ▸ Align, lines several objects up; Arrange ▸ "
      "Tidy Up snaps a loose row, column or grid into line with even gaps.",
      "Arrange ▸ Group keeps them together as one.",
      "Arrange ▸ Lock Position fixes where an object sits, its size and angle, "
      "and leaves it editable; Lock Object fixes everything.",
      nullptr},
     "1 tool:pointer/lasso;2 panel:transform;3 panel:align;3 menu:arrange.tidy-up;"
     "4 menu:arrange.group;5 menu:arrange.lock-position"},
    {"add-banner", "Objects", "Add a banner to your page", "insert.banner",
     "banner just a creator suite creative heading header title strip logo app name "
     "pagedesigner graphicartist paintcanvas movieeditor webcreator digitalartist",
     {"Insert ▸ Banner… and pick a banner — CREATORsuite is first, then each of the "
      "suite's apps in its own colours.",
      "Type your own words in the three boxes if you want them: the small words "
      "above, the bold word and the light word. CREATIVE and suite, say. The "
      "preview shows the result.",
      "Press Insert. The banner goes across the top of the page as one object. "
      "Double-click a word on the page to retype it later; enter the group and "
      "select the background to change its colours in the Fill panel.",
      "Drag a corner to make it bigger or smaller: it keeps its shape. Hold Shift "
      "to stretch it. Insert as Picture puts in one flat picture instead, and the "
      "Gallery's Banners has the same banners to drag in.",
      nullptr},
     "1 dialog:insert.banner"},
    {"tables-charts", "Objects", "Add a table, chart or calendar", "insert.table",
     "table tables chart graph calendar data rows columns cells",
     {"Choose the Table tool and drag to place a table, then pick a format.",
      "The Chart tool in the same flyout places a chart; edit its numbers in the "
      "Chart Data panel.",
      "The Calendar tool places a calendar; then choose its month and year.",
      "The Table menu adds and removes rows and columns, merges cells and sorts.",
      nullptr},
     "1 tool:table;2 tool:table/chart;3 tool:table/calendar;4 menu:table.insert.rows-below"},
    {"qr-and-links", "Objects", "Add a QR code or a link", "insert.qr-code",
     "qr code link hyperlink url web address email",
     {"Choose the QR Code tool and click the page, then choose what it encodes.",
      "To make an object a link, choose the Hyperlink tool and click the object, "
      "or use Insert ▸ Hyperlink.",
      nullptr},
     "1 tool:qr-code;2 tool:hyperlink;2 menu:insert.hyperlink"},
    {"connectors", "Objects", "Join shapes with connectors", "",
     "connector connectors join elbow diagram flowchart point",
     {"Choose the Connector tool and drag from one shape to another. The link "
      "survives moving them.",
      "The Elbow Connector routes the line in right angles.",
      "Connection Point adds a point on a shape for a connector to attach to.",
      nullptr},
     "1 tool:connector;2 tool:connector/elbow-connector;3 tool:connector/connection-point"},

    // --- Colour ---
    {"colour-scheme", "Colour", "Change every colour at once",
     "format.colour-schemes", "scheme colour theme recolour palette",
     {"Objects drawn in scheme colours hold the *number*, not the colour.",
      "Pick another scheme in the Schemes panel and everything using a number "
      "is repainted.",
      "Format ▸ Colour Schemes makes a new one from a colour you choose.",
      nullptr},
     "2 panel:schemes;3 menu:format.colour-schemes"},
    {"spot-colour", "Colour", "Print in a spot colour", "panel:colour:Spot Colour",
     "spot pantone ink plate separation cmyk",
     {"Select the object and tick Spot Colour in the Colour panel. To name the "
      "ink — a Pantone number — open the Colour Selector from Fill or Line "
      "Colour on the context toolbar, tick Spot Colour and type it in Ink.",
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
     "file.preflight-check", "preflight check errors overflow resolution bleed accessibility alt contrast",
     {"File ▸ Preflight Check, or the dot in the status bar.",
      "Each issue is clickable: it turns to the page and selects the object it "
      "is about.",
      "Overflowing text, low-resolution pictures, objects in the bleed, RGB in "
      "a CMYK job and missing fonts are all reported, and under Accessibility "
      "pictures with no alt text, pale text and body text too small to read.",
      nullptr},
     "1 menu:file.preflight-check;2 panel:preflight"},
    {"publish-pdf", "Output", "Make a PDF for a printer",
     "file.export.pdf", "pdf export publish pdfx press print",
     {"File ▸ Export ▸ PDF.",
      "Choose a PDF/X profile when the printer has asked for one — X-1a for "
      "flattened CMYK, X-4 when transparency should survive.",
      "Bleed and press marks come from the publication's own setup.",
      "To protect the file, set a password on the Security tab. The PDF/X profiles "
      "cannot have one.", nullptr},
     "1 menu:file.export.pdf"},
    {"publish-social", "Output", "Post a page to social media",
     "file.publish.publish-to-social-media",
     "publish social media post share mastodon bluesky facebook instagram schedule scheduler",
     {"File ▸ Publish ▸ Publish to Social Media… sizes the page for the network you "
      "post to.",
      "Write the caption, hashtags and alt text, and tick the accounts to post to.",
      "Post Now sends it; Send to Scheduler… opens it in SOCIALscheduler to pick a "
      "time.",
      "File ▸ Publish ▸ Open Social Scheduler is where accounts are connected.",
      nullptr},
     "1 menu:file.publish.publish-to-social-media;4 menu:file.publish.open-social-scheduler"},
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

    // --- The window ---
    {"move-around", "The window", "Move around the page", "view.zoom-in",
     "zoom pan scroll magnify view fit page closer",
     {"The Zoom tool: click to zoom in, Shift-click to zoom out, or drag a region.",
      "The Pan tool drags the page around.",
      "View ▸ Zoom In and Zoom Out do the same from the menu.",
      nullptr},
     "1 tool:zoom;2 tool:pan;3 menu:view.zoom-in"},
    {"panels-and-windows", "The window", "Show, hide and move panels", "",
     "panel panels studio tab tabs window hide show dock float side move",
     {"View ▸ Studio shows or hides each panel.",
      "Each section's title bar has buttons to move it to the other side of the "
      "window, float it over the page, or close it.",
      "The Window menu arranges the publications you have open.",
      nullptr},
     "1 menu:view.studio;3 menu:window.cascade"},
    {"getting-help", "The window", "Get help", "help.user-guide",
     "help guide manual how to follow settings about",
     {"Help ▸ User Guide opens the full guide.",
      "This panel follows what you click: choose a tool, a menu or a panel and "
      "the topic about it opens here. Untick Follow to keep a topic in view.",
      "Help ▸ Settings changes how the application behaves.",
      nullptr},
     "1 menu:help.user-guide;3 menu:help.settings"},
};

/** What the hint bar says when Do It is pressed and its command cannot run
 *  yet — nearly always because the selection is not what it works on
 *  (JAN-1032) — or, for a topic whose Do It opens a panel, what to do there.
 *  A topic not listed gets a general sentence from the window. */
struct Prompt
{
    const char *topic;
    const char *text;
};

const Prompt kPrompts[] = {
    {"flow-text", "Select two or more text frames first, in the order the text should "
                  "read, then press Do It again."},
    {"placeholder-text", "Select a text frame, or click into one, first — then press "
                         "Do It again."},
    {"cutout", "Select a picture first, then press Do It again."},
    {"photo-filters", "Select a picture first, then press Do It again."},
    {"arrange-objects", "Select two or more objects first — Shift-click them, or drag a "
                        "loop round them with the Lasso — then press Do It again."},
    {"spot-colour", "Tick Spot Colour to print the selected object's colour from its own "
                    "plate. To name the ink, use Ink in the Colour Selector (Fill on the "
                    "context toolbar)."},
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
    for (const Prompt &prompt : kPrompts) {
        if (qstrcmp(prompt.topic, recipe.id) == 0)
            topic.prompt = QString::fromUtf8(prompt.text);
    }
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

// ------------------------------------------------------------ in context

namespace {

/** What a click on a tool, a Studio panel or a menu-bar title is about
 *  (JAN-1003 e). Every slot and flyout member of the Tools rail, every panel
 *  and every menu is here; `tst_assets` fails on one that is not. A flyout
 *  member not listed takes its slot's topic. */
struct Context
{
    const char *key;
    const char *topic;
};

const Context kContexts[] = {
    // The Tools rail.
    {"tool:pointer", "arrange-objects"},
    {"tool:lasso", "arrange-objects"},
    {"tool:polygonal-lasso", "edit-pixels"},
    {"tool:rectangle-select", "edit-pixels"},
    {"tool:ellipse-select", "edit-pixels"},
    {"tool:magic-wand", "edit-pixels"},
    {"tool:brush", "edit-pixels"},
    {"tool:eraser", "edit-pixels"},
    {"tool:eyedropper", "edit-pixels"},
    {"tool:rotate", "arrange-objects"},
    {"tool:pan", "move-around"},
    {"tool:zoom", "move-around"},
    {"tool:guide", "guides"},
    {"tool:artistic-text", "artistic-text"},
    {"tool:frame-text", "flow-text"},
    {"tool:table", "tables-charts"},
    {"tool:picture-frame", "place-picture"},
    {"tool:picture", "place-picture"},
    {"tool:square-crop", "crop-picture"},
    {"tool:qr-code", "qr-and-links"},
    {"tool:pencil", "draw-shapes"},
    {"tool:smart-shapes", "draw-shapes"},
    {"tool:fill", "fill-and-line"},
    {"tool:transparency", "fill-and-line"},
    {"tool:shadow", "fill-and-line"},
    {"tool:mesh-warp", "fill-and-line"},
    {"tool:connector", "connectors"},
    {"tool:hyperlink", "qr-and-links"},
    // The Studio, both columns, and the bottom dock.
    {"panel:pages", "master-pages"},
    {"panel:layers", "layers"},
    {"panel:preflight", "preflight"},
    {"panel:character", "artistic-text"},
    {"panel:paragraph", "text-styles"},
    {"panel:text-styles", "text-styles"},
    {"panel:fonts", "artistic-text"},
    {"panel:transform", "arrange-objects"},
    {"panel:align", "arrange-objects"},
    {"panel:colour", "fill-and-line"},
    {"panel:swatches", "fill-and-line"},
    {"panel:line", "fill-and-line"},
    {"panel:transparency", "fill-and-line"},
    {"panel:styles", "fill-and-line"},
    {"panel:schemes", "colour-scheme"},
    {"panel:chart-data", "tables-charts"},
    {"panel:charts", "tables-charts"},
    {"panel:images", "place-picture"},
    {"panel:story", "flow-text"},
    {"panel:assets", "insert-asset"},
    {"panel:gallery", "insert-asset"},
    {"panel:how-to", "getting-help"},
    {"panel:templates", "start-from-template"},
    // The menu bar's titles. An item on a menu finds its own topic first —
    // `howToPlaceForAction` — and only falls back to its menu's.
    {"menu:file", "start-from-template"},
    {"menu:edit", "arrange-objects"},
    {"menu:view", "move-around"},
    {"menu:insert", "insert-asset"},
    {"menu:format", "text-styles"},
    {"menu:table", "tables-charts"},
    {"menu:text", "flow-text"},
    {"menu:tools", "colour-scheme"},
    {"menu:arrange", "arrange-objects"},
    {"menu:window", "panels-and-windows"},
    {"menu:help", "getting-help"},
};

QString contextTopic(const QString &key)
{
    for (const Context &c : kContexts) {
        if (key == QLatin1String(c.key))
            return QString::fromLatin1(c.topic);
    }
    return {};
}

} // namespace

QString howToTopicForTool(const QString &tool, const QString &slot)
{
    const QString own = contextTopic(QStringLiteral("tool:") + tool);
    if (!own.isEmpty() || slot.isEmpty())
        return own;
    return contextTopic(QStringLiteral("tool:") + slot);
}

QString howToTopicForPanel(const QString &panelId)
{
    return contextTopic(QStringLiteral("panel:") + panelId);
}

QString howToTopicForMenu(const QString &menuId)
{
    return contextTopic(QStringLiteral("menu:") + menuId);
}

HowToPlace howToPlaceForAction(const QString &actionId)
{
    if (actionId.isEmpty())
        return {};
    // A topic whose picture shows this very item, at that step — the closest
    // fit there is, because the step is the sentence about it.
    for (const HowToTopic &topic : howToTopics()) {
        for (const HowToShot &shot : topic.shots) {
            const QString target = shot.target.section(QLatin1Char('@'), 0, 0);
            if (target == QLatin1String("menu:") + actionId
                || target == QLatin1String("dialog:") + actionId)
                return {topic.id, shot.step};
        }
    }
    // Then a topic whose Do It runs it.
    for (const HowToTopic &topic : howToTopics()) {
        if (topic.action == actionId)
            return {topic.id, -1};
    }
    // Then the menu it is on.
    return {howToTopicForMenu(actionId.section(QLatin1Char('.'), 0, 0)), -1};
}

const QVector<WindowPart> &windowParts()
{
    static const QVector<WindowPart> parts = {
        {QStringLiteral("menu-bar"), QStringLiteral("Menu bar"),
         QStringLiteral("every command, under File, Edit, View and the rest")},
        {QStringLiteral("standard-toolbar"), QStringLiteral("Standard toolbar"),
         QStringLiteral("New, Open, Save, Print, Undo, Zoom and the like")},
        {QStringLiteral("attributes-toolbar"), QStringLiteral("Attributes toolbar"),
         QStringLiteral("fill, line, transparency and effects — off until View ▸ Toolbars turns it on")},
        {QStringLiteral("arrange-toolbar"), QStringLiteral("Arrange toolbar"),
         QStringLiteral("order, align, group, lock, turn and flip — off until View ▸ Toolbars turns it on")},
        {QStringLiteral("context-toolbar"), QStringLiteral("Context toolbar"),
         QStringLiteral("changes with the tool you hold and what is selected")},
        {QStringLiteral("tools-rail"), QStringLiteral("Tools rail"),
         QStringLiteral("the tools, down the left")},
        {QStringLiteral("horizontal-ruler"), QStringLiteral("Horizontal ruler"),
         QStringLiteral("drag down from it for a guide")},
        {QStringLiteral("vertical-ruler"), QStringLiteral("Vertical ruler"),
         QStringLiteral("drag across from it for a guide")},
        {QStringLiteral("canvas"), QStringLiteral("Canvas"),
         QStringLiteral("the page, and the pasteboard round it")},
        {QStringLiteral("library"), QStringLiteral("Library group"),
         QStringLiteral("Assets, Gallery, How To and Templates, down the left")},
        {QStringLiteral("studio"), QStringLiteral("Studio"),
         QStringLiteral("the property panels, in groups down the right")},
        {QStringLiteral("studio-tabs"), QStringLiteral("Studio tabs"),
         QStringLiteral("one tab for each panel in a group; click one to show it")},
        {QStringLiteral("page-navigation"), QStringLiteral("Page navigation"),
         QStringLiteral("which page you are on, and the way to the others")},
        {QStringLiteral("status-bar"), QStringLiteral("Status bar"),
         QStringLiteral("the tool, the pointer, the selection, the zoom and the preflight dot")},
        {QStringLiteral("hint-bar"), QStringLiteral("Hint bar"),
         QStringLiteral("what the thing under the pointer does")},
    };
    return parts;
}

QStringList windowCloseUps()
{
    return {QStringLiteral("tools-rail"), QStringLiteral("standard-toolbar"),
            QStringLiteral("context-toolbar"), QStringLiteral("studio"),
            QStringLiteral("status-bar")};
}

QString windowShotFile(const QString &id)
{
    return id.isEmpty() ? QStringLiteral("window.png") : QStringLiteral("window-%1.png").arg(id);
}

QString howToShotPath(const QString &key, bool dark)
{
    return QStringLiteral(":/assets/howto/%1-%2.png")
            .arg(key, dark ? QStringLiteral("dark") : QStringLiteral("light"));
}

} // namespace Asset
