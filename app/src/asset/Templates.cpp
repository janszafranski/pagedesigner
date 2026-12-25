#include "Templates.h"

#include "../doc/PagcFile.h"
#include "../doc/PppImport.h"
#include "../pic/ImageStore.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>

namespace Asset {

namespace {

/** The Python templates are laid out in CSS pixels at 96 dpi; a publication
 *  counts in points. 72/96 is exact, so an A4 template is still exactly A4
 *  (docs/FORMATS.md §1). */
constexpr double kPx = 72.0 / 96.0;

/** What an element is. One token rather than an enum because the table below
 *  is read far more often than it is extended, and "artistic" says more at the
 *  point of use than `Kind::ArtisticText` does. A `shape:` prefix names a
 *  Smart Shape. */
struct Elem
{
    const char *kind;
    /** In 96-dpi pixels, as `page_templates.py` has them. */
    double x;
    double y;
    double w;
    double h;
    /** Scheme slot for the fill: -1 none, 0 paper white, 1…5 the scheme. */
    int fill;
    double fillTint;
    /** Scheme slot and width, in pixels, for the line. */
    int line;
    double lineWidth;
    /** Type size in pixels, the text's scheme slot, and how it is set. */
    double size;
    int ink;
    bool bold;
    /** 0 left, 1 centre, 2 right. */
    int align;
    /** Paragraphs separated by `\n`; for a table, rows by `;` and cells by
     *  `|`; for a QR code, what it says. */
    const char *text;
};

struct Recipe
{
    const char *id;
    const char *name;
    const char *family;
    const char *kind;
    const char *keywords;
    /** The page, in pixels. */
    double w;
    double h;
    /** The hue its five colours are built from — `Ink::schemeFromHue()`. */
    double hue;
    QVector<Elem> elements;
};

// --- the elements, said shorter ------------------------------------------
// Six helpers rather than eighteen rows of fourteen fields each. The table is
// meant to be read as a layout, and a layout is mostly "a panel here, a
// headline there".

Elem panel(double x, double y, double w, double h, int fill, double tint = 0)
{
    return {"rect", x, y, w, h, fill, tint, -1, 0, 0, 0, false, 0, nullptr};
}

Elem outlined(double x, double y, double w, double h, int line, double width, int fill = -1)
{
    return {"rect", x, y, w, h, fill, 0, line, width, 0, 0, false, 0, nullptr};
}

Elem rule(double x, double y, double w, int line, double width)
{
    return {"line", x, y, w, 0, -1, 0, line, width, 0, 0, false, 0, nullptr};
}

Elem picture(double x, double y, double w, double h)
{
    return {"pic", x, y, w, h, 3, 0.45, 3, 1, 0, 0, false, 0, nullptr};
}

Elem words(double x, double y, double w, double h, double size, int ink, int align,
           const char *text)
{
    return {"text", x, y, w, h, -1, 0, -1, 0, size, ink, false, align, text};
}

Elem heading(double x, double y, double w, double h, double size, int ink, int align,
             const char *text)
{
    return {"artistic", x, y, w, h, -1, 0, -1, 0, size, ink, true, align, text};
}

Elem shape(const char *shapeId, double x, double y, double w, double h, int fill)
{
    return {shapeId, x, y, w, h, fill, 0, -1, 0, 0, 0, false, 0, nullptr};
}

Elem grid(double x, double y, double w, double h, const char *cells)
{
    return {"table", x, y, w, h, 3, 0.6, 2, 0.5, 11, 1, false, 0, cells};
}

Elem qr(double x, double y, double side, const char *content)
{
    return {"qr", x, y, side, side, -1, 0, -1, 0, 0, 0, false, 0, content};
}

// --- the eighteen --------------------------------------------------------
// Ported from `apps/pagecreator/page_templates.py`, layout for layout, with
// its own `#rrggbb` palette turned into scheme slots. The words are kept: they
// are placeholder copy a person edits, and copy that reads like a real poster
// is far easier to edit than "Lorem ipsum".

const QVector<Recipe> &recipes()
{
    static const QVector<Recipe> table = {
        {"poster-event", "Event poster", "Promotion", "Poster",
         "poster event festival music gig a4", 794, 1123, 205,
         {panel(0, 0, 794, 470, 1),
          panel(0, 440, 794, 60, 4),
          words(60, 60, 674, 30, 16, 4, 0, "SATURDAY 14 JUNE · 7PM"),
          heading(60, 110, 674, 180, 92, 0, 0, "Summer\nFestival"),
          words(60, 330, 620, 90, 22, 2, 0,
                "Live music, street food and a makers’ market down on the harbour."),
          picture(60, 540, 674, 380),
          heading(60, 950, 500, 44, 30, 1, 0, "Quay Street Green"),
          words(60, 1000, 500, 60, 16, 5, 0,
                "Free entry · all welcome · quaysidefestival.example"),
          qr(600, 960, 134, "https://quaysidefestival.example")}},

        {"flyer-sale", "Sale flyer", "Promotion", "Flyer",
         "flyer sale promotion discount offer a4", 794, 1123, 18,
         {panel(0, 0, 794, 1123, 3, 0.55),
          panel(40, 40, 714, 300, 2),
          heading(70, 70, 400, 120, 120, 0, 0, "SALE"),
          heading(70, 210, 640, 70, 54, 3, 0, "Up to 50% off"),
          picture(40, 380, 340, 300),
          picture(414, 380, 340, 300),
          heading(40, 720, 714, 50, 34, 1, 0, "This weekend only"),
          words(40, 790, 714, 160, 19, 5, 0,
                "Everything must go — kitchens, timber, tools and offcuts. Doors open "
                "9am Saturday and Sunday.\nHarbour & Co., Unit 4, Quay Street."),
          rule(40, 970, 714, 2, 3),
          words(40, 990, 714, 40, 16, 5, 0, "01234 567890 · harbourandco.example")}},

        {"poster-gig", "Gig poster", "Promotion", "Poster",
         "poster gig band concert music dark a4", 794, 1123, 320,
         {panel(0, 0, 794, 1123, 1),
          panel(0, 150, 794, 6, 4),
          words(60, 70, 674, 30, 18, 4, 0, "THE OLD BOATHOUSE · FRI 20 SEPT"),
          heading(50, 190, 694, 330, 110, 0, 0, "THE\nHARBOUR\nLIGHTS"),
          words(60, 560, 674, 40, 24, 2, 0, "with The Quaysiders · Low Tide · Marram"),
          picture(60, 640, 674, 300),
          heading(60, 970, 400, 48, 34, 4, 0, "Doors 8pm"),
          words(60, 1030, 674, 60, 16, 5, 0,
                "£8 adv / £10 door · 18+ · tickets at harbourlights.example")}},

        {"newsletter-community", "Community newsletter", "Publications", "Newsletter",
         "newsletter community gazette news a4", 794, 1123, 160,
         {panel(0, 0, 794, 120, 2),
          heading(40, 28, 500, 60, 40, 0, 0, "The Quayside Gazette"),
          words(44, 88, 600, 26, 14, 3, 0, "Spring issue · news from the harbour community"),
          heading(40, 150, 500, 40, 26, 1, 0, "New boardwalk opens"),
          words(40, 200, 360, 460, 14, 1, 0,
                "After a winter of work, the restored boardwalk is open again. "
                "Volunteers rebuilt every plank by hand.\n“It is the best it has looked "
                "in thirty years,” said one resident.\nA ceremony is planned for the May "
                "bank holiday, with tea, cake and a brass band."),
          picture(420, 150, 334, 220),
          words(420, 378, 334, 26, 12, 5, 0, "The new boardwalk at first light."),
          heading(420, 420, 320, 34, 20, 1, 0, "Dates for the diary"),
          grid(420, 462, 334, 160,
               "Event|When;Boardwalk opening|3 May;Harbour market|17 May;Regatta|31 May"),
          rule(40, 1040, 714, 2, 2),
          words(40, 1055, 714, 28, 11, 5, 0,
                "The Quayside Gazette · delivered free to every home on the harbour · "
                "issue 42")}},

        {"menu-cafe", "Café menu", "Publications", "Menu",
         "menu cafe restaurant food coffee a4", 794, 1123, 32,
         {panel(0, 0, 794, 1123, 3, 0.65),
          rule(80, 110, 634, 2, 2),
          heading(80, 56, 634, 60, 52, 1, 1, "The Boathouse"),
          words(80, 124, 634, 26, 16, 5, 1, "— coffee · brunch · cake —"),
          heading(80, 200, 300, 34, 24, 1, 0, "Breakfast"),
          words(80, 244, 634, 200, 16, 1, 0,
                "Bacon bap · 4.50\nEggs on toast · 4.00\nPorridge & honey · 3.50\n"
                "Full harbour breakfast · 8.50"),
          heading(80, 470, 300, 34, 24, 1, 0, "Cake & pastries"),
          words(80, 514, 634, 160, 16, 1, 0,
                "Victoria sponge · 3.00\nLemon drizzle · 3.00\nScone, jam & cream · 3.50"),
          heading(80, 700, 300, 34, 24, 1, 0, "Drinks"),
          words(80, 744, 634, 160, 16, 1, 0,
                "Flat white · 2.80\nPot of tea · 2.40\nHot chocolate · 3.20"),
          rule(80, 1010, 634, 2, 2),
          words(80, 1030, 634, 30, 13, 5, 1, "Quay Street · open 8–4 daily")}},

        {"stationery-letterhead", "Letterhead", "Stationery", "Letterhead",
         "letterhead stationery business letter a4", 794, 1123, 212,
         {panel(0, 0, 794, 10, 2),
          heading(60, 54, 420, 40, 30, 1, 0, "Harbour & Co."),
          words(60, 100, 420, 24, 13, 5, 0, "Joinery & restoration"),
          words(500, 54, 234, 90, 12, 5, 2,
                "Unit 4, Quay Street\n01234 567890\nhello@harbourandco.example"),
          rule(60, 150, 674, 3, 1),
          words(60, 200, 674, 760, 15, 1, 0,
                "Dear …,\n \nStart your letter here. This frame flows as you type, so "
                "just write."),
          rule(60, 1000, 674, 3, 1),
          words(60, 1016, 674, 30, 11, 5, 1,
                "Harbour & Co. · registered in England · harbourandco.example")}},

        {"certificate-award", "Certificate", "Personal", "Certificate",
         "certificate award achievement landscape a4", 1123, 794, 45,
         {panel(0, 0, 1123, 794, 0),
          outlined(30, 30, 1063, 734, 2, 3),
          outlined(44, 44, 1035, 706, 2, 1),
          heading(100, 110, 923, 50, 24, 2, 1, "CERTIFICATE OF ACHIEVEMENT"),
          words(100, 210, 923, 30, 18, 5, 1, "This is proudly presented to"),
          heading(100, 250, 923, 80, 58, 1, 1, "Your Name Here"),
          rule(360, 350, 403, 2, 2),
          words(160, 400, 803, 90, 18, 1, 1,
                "in recognition of outstanding work and dedication throughout the year."),
          rule(150, 630, 300, 5, 1),
          words(150, 640, 300, 26, 15, 1, 1, "Date"),
          rule(673, 630, 300, 5, 1),
          words(673, 640, 300, 26, 15, 1, 1, "Signature")}},

        {"invitation-party", "Party invitation", "Personal", "Invitation",
         "invitation party birthday celebration a5", 559, 794, 275,
         {panel(0, 0, 559, 794, 1),
          outlined(30, 30, 499, 734, 4, 1.5),
          words(60, 90, 439, 30, 18, 4, 1, "PLEASE JOIN US"),
          heading(50, 150, 459, 150, 66, 0, 1, "You’re\nInvited"),
          rule(200, 330, 159, 4, 1),
          words(60, 380, 439, 200, 20, 2, 1,
                "to celebrate\nSam’s 30th\nSaturday 12 July · 7pm\nThe Old Boathouse"),
          words(60, 660, 439, 60, 15, 5, 1, "RSVP by 1 July · 01234 567890")}},

        {"card-classic", "Business card — classic", "Stationery", "Business Card",
         "business card classic contact details", 334, 213, 160,
         {outlined(0, 0, 334, 213, 3, 1, 0),
          panel(0, 0, 10, 213, 2),
          heading(34, 34, 266, 34, 22, 1, 0, "Alex Harbour"),
          words(34, 72, 266, 22, 12, 2, 0, "Master Joiner"),
          rule(34, 104, 150, 3, 1),
          words(34, 122, 266, 70, 11, 5, 0,
                "01234 567890\nalex@harbourandco.example\nUnit 4, Quay Street")}},

        {"card-bold", "Business card — bold", "Stationery", "Business Card",
         "business card bold dark contact", 334, 213, 205,
         {panel(0, 0, 334, 213, 1),
          panel(0, 150, 334, 63, 4),
          heading(24, 40, 286, 40, 26, 0, 0, "Alex Harbour"),
          words(24, 88, 286, 22, 12, 4, 0, "JOINERY & RESTORATION"),
          words(24, 162, 286, 44, 11, 1, 0, "01234 567890 · harbourandco.example")}},

        {"social-quote", "Social — quote", "Social", "Social Post",
         "social instagram square quote post", 800, 800, 190,
         {panel(0, 0, 800, 800, 1),
          outlined(60, 60, 680, 680, 4, 2),
          heading(110, 180, 580, 360, 56, 0, 1, "“Measure twice,\ncut once.”"),
          rule(350, 560, 100, 4, 3),
          words(110, 600, 580, 40, 22, 4, 1, "Harbour & Co.")}},

        {"social-promo", "Social — promo", "Social", "Social Post",
         "social instagram square promotion offer", 800, 800, 25,
         {panel(0, 0, 800, 800, 3, 0.6),
          picture(60, 60, 680, 420),
          shape("shape:starburst", 520, 420, 220, 220, 4),
          words(540, 500, 180, 70, 30, 0, 1, "20%\nOFF"),
          heading(60, 520, 460, 50, 40, 1, 0, "New this week"),
          words(60, 580, 460, 120, 20, 5, 0,
                "Handmade oak chopping boards, finished in our workshop. While they "
                "last."),
          words(60, 720, 680, 30, 16, 5, 0, "@harbourandco · link in bio")}},

        {"poster-workshop", "Workshop poster", "Promotion", "Poster",
         "poster workshop class course evening a4", 794, 1123, 28,
         {panel(0, 0, 794, 1123, 3, 0.6),
          panel(0, 0, 794, 14, 2),
          words(60, 70, 674, 30, 18, 2, 0, "A HANDS-ON EVENING CLASS"),
          heading(56, 120, 682, 180, 76, 1, 0, "Learn to\nwhittle"),
          picture(60, 340, 674, 360),
          heading(60, 740, 500, 44, 30, 1, 0, "Thursdays · 7–9pm"),
          words(60, 800, 500, 120, 18, 5, 0,
                "Six weeks, all tools and timber supplied. No experience needed — just "
                "bring an apron.\n£90 for the course."),
          shape("shape:seal", 600, 740, 150, 150, 2),
          words(614, 790, 122, 54, 18, 0, 1, "6 weeks"),
          words(60, 1050, 674, 30, 15, 5, 0,
                "Book at harbourandco.example · limited places")}},

        {"flyer-property", "Property for sale", "Promotion", "Flyer",
         "property estate agent house for sale a4", 794, 1123, 212,
         {panel(0, 0, 794, 90, 1),
          heading(40, 26, 420, 40, 26, 0, 0, "Quayside Homes"),
          words(500, 34, 254, 26, 15, 3, 2, "FOR SALE"),
          picture(0, 90, 794, 440),
          heading(40, 560, 500, 44, 34, 1, 0, "3 Quay Cottages"),
          words(40, 616, 460, 30, 18, 5, 0, "A restored fisherman’s cottage by the water."),
          heading(540, 556, 214, 50, 40, 2, 2, "£285,000"),
          grid(40, 680, 714, 180,
               "Bedrooms|3|Reception|2;Bathrooms|2|Garden|Yes;EPC|C|Council tax|D"),
          words(40, 900, 714, 120, 16, 5, 0,
                "Viewings by appointment. Call Quayside Homes on 01234 567890 or email "
                "sales@quaysidehomes.example.")}},

        {"voucher-gift", "Gift voucher", "Personal", "Voucher",
         "voucher gift card present landscape", 794, 380, 45,
         {panel(0, 0, 794, 380, 1),
          outlined(24, 24, 746, 332, 2, 1.5),
          words(60, 60, 400, 28, 18, 2, 0, "HARBOUR & CO."),
          heading(56, 110, 500, 90, 66, 0, 0, "Gift Voucher"),
          heading(540, 110, 214, 90, 76, 2, 2, "£25"),
          rule(60, 270, 420, 5, 1),
          words(60, 280, 420, 26, 14, 3, 0, "To"),
          rule(60, 330, 420, 5, 1),
          words(60, 340, 420, 26, 14, 3, 0, "From"),
          panel(600, 250, 120, 100, 0),
          qr(612, 258, 90, "https://harbourandco.example/voucher")}},

        {"card-appointment", "Appointment card", "Stationery", "Business Card",
         "appointment card reminder clinic", 334, 213, 275,
         {outlined(0, 0, 334, 213, 3, 1, 0),
          panel(0, 0, 334, 46, 2),
          words(16, 13, 302, 24, 16, 0, 0, "Your next appointment"),
          words(20, 70, 294, 26, 13, 5, 0, "Date"),
          rule(90, 90, 224, 3, 1),
          words(20, 110, 294, 26, 13, 5, 0, "Time"),
          rule(90, 130, 224, 3, 1),
          words(20, 160, 294, 40, 11, 5, 0, "Riverside Clinic · 01234 567890")}},

        {"list-prices", "Price list", "Publications", "Price List",
         "price list services rates a4", 794, 1123, 160,
         {panel(0, 0, 794, 1123, 0),
          panel(0, 0, 794, 150, 2),
          heading(50, 40, 694, 54, 44, 0, 0, "Our prices"),
          words(52, 104, 694, 28, 16, 3, 0, "Simple, honest pricing — no surprises."),
          heading(50, 200, 400, 34, 22, 1, 0, "Repairs"),
          grid(50, 246, 694, 170,
               "Service|From;Door rehang|£45;Window repair|£60;Furniture repair|£40"),
          heading(50, 450, 400, 34, 22, 1, 0, "Fitted work"),
          grid(50, 496, 694, 170,
               "Service|From;Fitted shelving|£180;Staircase repair|£250;"
               "Kitchen (per unit)|£120"),
          words(50, 1050, 694, 30, 14, 5, 0,
                "Prices are a guide — every job gets a free written quote.")}},

        {"card-thankyou", "Thank-you card", "Personal", "Greetings Card",
         "thank you card greetings a5", 559, 794, 45,
         {panel(0, 0, 559, 794, 3, 0.6),
          panel(0, 0, 559, 10, 2),
          shape("shape:heart", 190, 150, 179, 160, 4),
          heading(40, 360, 479, 90, 66, 1, 1, "Thank you"),
          words(60, 470, 439, 150, 19, 5, 1,
                "For your custom, your kindness and your support this year. It means "
                "the world to our small workshop."),
          words(60, 700, 439, 40, 17, 2, 1, "— everyone at Harbour & Co.")}},
    };
    return table;
}

Ink::Colour slotColour(int slot, double tint)
{
    if (slot < 0)
        return Ink::Colour::none();
    if (slot == 0)
        return Ink::Colour::rgb8(255, 255, 255);
    return Ink::Colour::schemeSlot(slot, tint);
}

/** The table the `grid` element describes: rows by `;`, cells by `|`, the
 *  first row a heading. */
Content::Table tableFrom(const QString &spec, const QSizeF &box, const Elem &elem)
{
    const QStringList rows = spec.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    int columns = 1;
    for (const QString &row : rows)
        columns = qMax(columns, row.count(QLatin1Char('|')) + 1);
    Content::Table table = Content::Table::plain(qMax(1, rows.size()), columns);
    for (int r = 0; r < rows.size(); ++r) {
        const QStringList cells = rows.at(r).split(QLatin1Char('|'));
        for (int c = 0; c < columns; ++c) {
            Content::Cell *cell = table.mutableCell(r, c);
            if (!cell)
                continue;
            cell->setText(c < cells.size() ? cells.at(c) : QString());
            if (r == 0)
                cell->fill = Ink::Fill::solid(slotColour(elem.fill, elem.fillTint));
        }
    }
    if (box.width() > 1 && box.height() > 1)
        table.scaleTo(box);
    return table;
}

Doc::PageObject objectFor(const Elem &elem, Words *words)
{
    Doc::PageObject o;
    const QRectF box(elem.x * kPx, elem.y * kPx, elem.w * kPx, elem.h * kPx);
    o.box = box;
    o.fill = elem.fill < 0 ? Ink::Fill::none()
                           : Ink::Fill::solid(slotColour(elem.fill, elem.fillTint));
    o.line = elem.line < 0 || elem.lineWidth <= 0
        ? Ink::Stroke::none()
        : Ink::Stroke::solid(slotColour(elem.line, 0), elem.lineWidth * kPx);

    const QString kind = QString::fromLatin1(elem.kind);
    if (kind == QLatin1String("rect")) {
        o.type = Doc::ObjectType::Rectangle;
    } else if (kind == QLatin1String("line")) {
        o.type = Doc::ObjectType::Line;
        o.box = QRectF(box.topLeft(), QSizeF(box.width(), 0));
        o.fill = Ink::Fill::none();
    } else if (kind == QLatin1String("pic")) {
        o.type = Doc::ObjectType::Picture;
    } else if (kind == QLatin1String("qr")) {
        o.type = Doc::ObjectType::QrCode;
        o.qr.content.type = Pic::QrType::InternetPage;
        o.qr.content.fields.insert(QStringLiteral("Address"),
                                   QString::fromUtf8(elem.text));
        o.fill = Ink::Fill::none();
        o.line = Ink::Stroke::none();
    } else if (kind == QLatin1String("table")) {
        o.type = Doc::ObjectType::Table;
        o.table = tableFrom(QString::fromUtf8(elem.text), box.size(), elem);
        o.box = QRectF(box.topLeft(), o.table.size());
        // A table's cells carry its own borders and fills, so the object has
        // neither — the same rule Publication::addTable() follows.
        o.fill = Ink::Fill::none();
        o.line = Ink::Stroke::none();
    } else if (kind.startsWith(QLatin1String("shape:"))) {
        o.type = Doc::ObjectType::SmartShape;
        o.shapeId = kind.mid(6);
        o.shapeParameters = Doc::Shapes::defaults(o.shapeId);
    } else {
        o.type = kind == QLatin1String("artistic") ? Doc::ObjectType::ArtisticText
                                                   : Doc::ObjectType::TextFrame;
        o.style.inset = 0;
        o.style.size = elem.size * kPx;
        o.style.family = QStringLiteral("Noto Sans");
        if (words) {
            words->text = QString::fromUtf8(elem.text);
            words->character.size = elem.size * kPx;
            words->character.bold = elem.bold;
            words->character.colour = slotColour(elem.ink, 0);
            words->paragraph.align = elem.align == 1 ? Text::Align::Centre
                : elem.align == 2 ? Text::Align::Right
                                  : Text::Align::Left;
        }
    }
    return o;
}

Design designFrom(const Recipe &recipe)
{
    Design design;
    design.box = QSizeF(recipe.w * kPx, recipe.h * kPx);
    for (const Elem &elem : recipe.elements) {
        Words words;
        const Doc::PageObject o = objectFor(elem, &words);
        design.add(o, words);
    }
    return design;
}

Template templateFrom(const Recipe &recipe)
{
    Template t;
    t.id = QString::fromUtf8(recipe.id);
    t.name = QString::fromUtf8(recipe.name);
    t.family = QString::fromUtf8(recipe.family);
    t.kind = QString::fromUtf8(recipe.kind);
    t.keywords = QString::fromUtf8(recipe.keywords).split(QLatin1Char(' '),
                                                            Qt::SkipEmptyParts);
    t.page = QSizeF(recipe.w * kPx, recipe.h * kPx);
    t.scheme = Ink::schemeFromHue(t.id, t.name, recipe.hue);
    return t;
}

const Recipe *recipeFor(const QString &id)
{
    for (const Recipe &recipe : recipes()) {
        if (id == QLatin1String(recipe.id))
            return &recipe;
    }
    return nullptr;
}

/** A page setup for @a size with sensible margins: 15mm, or a tenth of the
 *  shorter side on something small enough that 15mm would swallow it. */
Doc::PageSetup setupFor(const QSizeF &size)
{
    Doc::PageSetup setup;
    setup.width = size.width();
    setup.height = size.height();
    const double fifteenMillimetres = 15.0 * 72.0 / 25.4;
    const double margin = qMin(fifteenMillimetres, qMin(size.width(), size.height()) / 10.0);
    setup.marginLeft = setup.marginRight = setup.marginTop = setup.marginBottom = margin;
    return setup;
}

/** `user:` and the file's path under the template directory, less its
 *  extension: `user:House Letterhead`, `user:Church/Harvest Supper`. */
QString userTemplateId(const QString &relativePath)
{
    const QFileInfo file(relativePath);
    const QString dir = file.path();
    return QStringLiteral("user:")
        + (dir == QLatin1String(".") ? QString() : dir + QLatin1Char('/'))
        + file.completeBaseName();
}

/** What may go in a template's file or folder name: letters, digits, spaces,
 *  hyphens and underscores, so a name can never climb out of the template
 *  directory or trip over a file system that refuses a colon. */
QString safeName(const QString &name)
{
    QString out;
    for (const QChar c : name) {
        if (c.isLetterOrNumber() || c == QLatin1Char(' ') || c == QLatin1Char('-')
            || c == QLatin1Char('_'))
            out.append(c);
    }
    return out.simplified();
}

/** The folder @a category is kept in; the template directory itself for the
 *  default one, which is where every template before JAN-993 already is. */
QString categoryDirectory(const QString &category)
{
    const QString safe = safeName(category);
    if (safe.isEmpty() || safe == defaultTemplateCategory())
        return userTemplateDirectory();
    return userTemplateDirectory() + QLatin1Char('/') + safe;
}

} // namespace

const QVector<Template> &templates()
{
    static const QVector<Template> table = [] {
        QVector<Template> out;
        for (const Recipe &recipe : recipes())
            out.append(templateFrom(recipe));
        return out;
    }();
    return table;
}

Template templateFor(const QString &id)
{
    if (isUserTemplate(id)) {
        for (const Template &one : userTemplates()) {
            if (one.id == id)
                return one;
        }
        return {};
    }
    for (const Template &one : templates()) {
        if (one.id == id)
            return one;
    }
    return {};
}

QStringList templateFamilies()
{
    QStringList out;
    for (const Template &one : templates()) {
        if (!out.contains(one.family))
            out.append(one.family);
    }
    return out;
}

QStringList templateKinds(const QString &family)
{
    QStringList out;
    for (const Template &one : templates()) {
        if (!family.isEmpty() && one.family != family)
            continue;
        if (!out.contains(one.kind))
            out.append(one.kind);
    }
    return out;
}

QVector<Template> searchTemplates(const QString &query)
{
    QVector<Template> out;
    const QStringList terms = query.simplified().toLower().split(QLatin1Char(' '),
                                                                 Qt::SkipEmptyParts);
    if (terms.isEmpty())
        return out;

    QVector<Template> all = templates();
    all += userTemplates();
    for (const Template &one : all) {
        // The page size is searchable too, both in millimetres and by the
        // stock name a person would type: parity K's "filters across
        // publication names, page sizes and template names".
        const QString haystack =
            (one.name + QLatin1Char(' ') + one.family + QLatin1Char(' ') + one.kind
             + QLatin1Char(' ') + one.keywords.join(QLatin1Char(' ')) + QLatin1Char(' ')
             + QStringLiteral("%1 x %2 mm")
                   .arg(qRound(one.page.width() * 25.4 / 72.0))
                   .arg(qRound(one.page.height() * 25.4 / 72.0))
             + QLatin1Char(' ') + (one.isLandscape() ? QStringLiteral("landscape")
                                                     : QStringLiteral("portrait")))
                .toLower();
        bool all = true;
        for (const QString &term : terms) {
            if (!haystack.contains(term)) {
                all = false;
                break;
            }
        }
        if (all)
            out.append(one);
    }
    return out;
}

Design templateDesign(const QString &id)
{
    if (isUserTemplate(id)) {
        Doc::Publication publication;
        const Doc::PagcFile::ReadResult r =
            Doc::PagcFile::read(userTemplatePath(id), &publication);
        if (!r.ok)
            return {};
        return fromPage(&publication, 0);
    }
    if (const Recipe *recipe = recipeFor(id))
        return designFrom(*recipe);
    return {};
}

Doc::Publication *createFromTemplate(const QString &id, const QString &schemeId,
                                     QObject *parent)
{
    return createFromTemplateIn(
        id, schemeId.isEmpty() ? Ink::Scheme() : Ink::presetScheme(schemeId), parent);
}

Doc::Publication *createFromTemplateIn(const QString &id, const Ink::Scheme &scheme,
                                       QObject *parent)
{
    const Template t = templateFor(id);
    if (t.isNull())
        return nullptr;

    if (isUserTemplate(id)) {
        // A user template *is* a publication, so it is loaded rather than
        // rebuilt — and then forgotten where it came from, so the first save
        // asks where to put the new one and cannot overwrite the template.
        auto *publication = new Doc::Publication(parent);
        const Doc::PagcFile::ReadResult r =
            Doc::PagcFile::read(userTemplatePath(id), publication);
        if (!r.ok) {
            delete publication;
            return nullptr;
        }
        publication->setName(t.name);
        publication->setModified(true);
        return publication;
    }

    Doc::Publication *publication =
        publicationFrom(templateDesign(id), setupFor(t.page), parent);
    publication->setName(t.name);
    publication->setScheme(scheme.isEmpty() ? t.scheme : scheme);
    return publication;
}

// ------------------------------------------------------------------ themes

const QVector<Theme> &themes()
{
    static const QVector<Theme> table = [] {
        // Five type pairings, dealt out across the schemes so that each theme
        // is a distinct look rather than one of seventy combinations.
        struct Pairing
        {
            const char *heading;
            const char *body;
        };
        static const Pairing pairings[] = {
            {"Noto Sans", "Noto Sans"},
            {"Noto Serif", "Noto Sans"},
            {"Noto Sans", "Noto Serif"},
            {"DejaVu Serif", "DejaVu Sans"},
            {"DejaVu Sans", "DejaVu Sans"},
        };
        QVector<Theme> out;
        const QVector<Ink::Scheme> schemes = Ink::presetSchemes();
        for (int i = 0; i < schemes.size(); ++i) {
            const Pairing &pairing = pairings[i % int(std::size(pairings))];
            Theme theme;
            theme.id = schemes.at(i).id;
            theme.name = schemes.at(i).name;
            theme.scheme = schemes.at(i);
            theme.headingFamily = QString::fromUtf8(pairing.heading);
            theme.bodyFamily = QString::fromUtf8(pairing.body);
            out.append(theme);
        }
        return out;
    }();
    return table;
}

Theme themeFor(const QString &id)
{
    for (const Theme &theme : themes()) {
        if (theme.id == id)
            return theme;
    }
    return {};
}

QVector<Template> layoutsFor(const Theme &theme, const QStringList &kinds)
{
    QVector<Template> out;
    for (const Template &one : templates()) {
        if (!kinds.isEmpty() && !kinds.contains(one.kind))
            continue;
        Template themed = one;
        themed.scheme = theme.scheme;
        out.append(themed);
    }
    return out;
}

Doc::Publication *createFromTheme(const Theme &theme, const QStringList &templateIds,
                                  QObject *parent)
{
    QStringList ids = templateIds;
    ids.removeAll(QString());
    if (ids.isEmpty())
        return nullptr;

    const Template first = templateFor(ids.first());
    if (first.isNull())
        return nullptr;

    auto *publication = new Doc::Publication(parent);
    publication->setSetup(setupFor(first.page));
    publication->setScheme(theme.scheme);
    publication->setName(theme.name);

    for (int i = 0; i < ids.size(); ++i) {
        if (i > 0)
            publication->setCurrentPageIndex(publication->addPage());
        const Design layout = templateDesign(ids.at(i));
        if (layout.isEmpty())
            continue;
        // Every layout is fitted to the publication's page: a theme is one
        // document of several layouts, and a card layout dropped into an A4
        // theme should be the card layout bigger, not the card layout in the
        // top corner.
        place(publication, layout, QPointF(0, 0), publication->setup().size(), false);
    }
    publication->setCurrentPageIndex(0);
    publication->setModified(true);
    return publication;
}

int fillPicturePlaceholders(Doc::Publication *publication, const QStringList &paths)
{
    if (!publication || paths.isEmpty())
        return 0;
    int filled = 0;
    const int pages = publication->pageCount();
    for (int page = 0; page < pages && filled < paths.size(); ++page) {
        // A copy, because placing a picture changes the page's objects and the
        // loop must not walk a vector that is moving underneath it.
        const QVector<Doc::PageObject> objects = publication->page(page).objects;
        for (const Doc::PageObject &object : objects) {
            if (filled >= paths.size())
                break;
            if (!object.isEmptyPictureFrame())
                continue;
            if (publication->setPictureSource(object.id, paths.at(filled), false))
                ++filled;
        }
    }
    return filled;
}

// ------------------------------------------------------- user templates

QString userTemplateDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/templates");
}

bool isUserTemplate(const QString &id)
{
    return id.startsWith(QLatin1String("user:"));
}

QString userTemplatePath(const QString &id)
{
    if (!isUserTemplate(id))
        return {};
    return userTemplateDirectory() + QLatin1Char('/') + id.mid(5)
        + Doc::PagcFile::extension();
}

QString defaultTemplateCategory()
{
    return QStringLiteral("General");
}

QVector<Template> userTemplates()
{
    QVector<Template> out;
    const QDir root(userTemplateDirectory());
    if (!root.exists())
        return out;
    // The directory itself, then one level of category folders. One level is
    // all Save as Template ever writes, so anything deeper is not ours.
    QStringList files;
    const QString pattern = QStringLiteral("*%1").arg(Doc::PagcFile::extension());
    for (const QString &file : root.entryList({pattern}, QDir::Files, QDir::Name))
        files.append(file);
    for (const QString &sub : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        for (const QString &file : QDir(root.filePath(sub)).entryList({pattern}, QDir::Files,
                                                                      QDir::Name))
            files.append(sub + QLatin1Char('/') + file);
    }
    for (const QString &file : files) {
        Doc::Publication publication;
        const Doc::PagcFile::ReadResult r =
            Doc::PagcFile::read(root.filePath(file), &publication);
        if (!r.ok)
            continue;
        const QFileInfo info(file);
        Template t;
        t.id = userTemplateId(file);
        t.name = info.completeBaseName();
        t.family = QStringLiteral("My Templates");
        t.kind = info.path() == QLatin1String(".") ? defaultTemplateCategory() : info.path();
        t.keywords = {QStringLiteral("mine"), QStringLiteral("saved"), t.kind};
        t.page = publication.setup().size();
        t.scheme = publication.scheme();
        out.append(t);
    }
    // General first, as the one every older template is in; then the rest by
    // name, which is the order the dialog offers them.
    std::stable_sort(out.begin(), out.end(), [](const Template &a, const Template &b) {
        const bool ag = a.kind == defaultTemplateCategory();
        const bool bg = b.kind == defaultTemplateCategory();
        if (ag != bg)
            return ag;
        return a.kind.compare(b.kind, Qt::CaseInsensitive) < 0;
    });
    return out;
}

QStringList userTemplateCategories()
{
    QStringList out{defaultTemplateCategory()};
    const QDir root(userTemplateDirectory());
    for (const QString &sub : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (!out.contains(sub))
            out.append(sub);
    }
    return out;
}

QString userTemplateFile(const QString &name, const QString &category)
{
    QString base = safeName(name);
    if (base.isEmpty())
        base = QStringLiteral("Template");
    return categoryDirectory(category) + QLatin1Char('/') + base + Doc::PagcFile::extension();
}

QString saveAsTemplate(const Doc::Publication *publication, const QString &name,
                       QString *error, const QString &category)
{
    if (!publication) {
        if (error)
            *error = QStringLiteral("There is no publication to save.");
        return {};
    }
    const QString path = userTemplateFile(name, category);
    const QString directory = QFileInfo(path).path();
    if (!QDir().mkpath(directory)) {
        if (error)
            *error = QStringLiteral("%1 could not be created.").arg(directory);
        return {};
    }
    if (!Doc::PagcFile::write(path, publication, error))
        return {};
    return path;
}

QStringList importTemplates(const QStringList &paths, const QString &category,
                            QStringList *problems)
{
    QStringList written;
    const auto problem = [problems](const QString &file, const QString &why) {
        if (problems)
            problems->append(QStringLiteral("%1: %2").arg(file, why));
    };
    for (const QString &source : paths) {
        const QFileInfo in(source);
        const QString shown = in.fileName();
        if (!in.isFile()) {
            problem(shown, QStringLiteral("not there"));
            continue;
        }

        // Read either way, so a file that is not a template is refused here
        // rather than copied in and then silently left off the list.
        Doc::Publication publication;
        if (in.suffix().compare(QLatin1String("ppp"), Qt::CaseInsensitive) == 0) {
            const Doc::PppImport::Result r = Doc::PppImport::read(source, &publication);
            if (!r.ok) {
                problem(shown, r.error);
                continue;
            }
        } else {
            const Doc::PagcFile::ReadResult r = Doc::PagcFile::read(source, &publication);
            if (!r.ok) {
                problem(shown, r.error);
                continue;
            }
        }

        // Never over one already there: an import is adding, not replacing.
        const QString base = safeName(in.completeBaseName()).isEmpty()
                                 ? QStringLiteral("Template")
                                 : safeName(in.completeBaseName());
        QString target = userTemplateFile(base, category);
        for (int n = 2; QFileInfo::exists(target); ++n)
            target = userTemplateFile(QStringLiteral("%1 %2").arg(base).arg(n), category);

        if (!QDir().mkpath(QFileInfo(target).path())) {
            problem(shown, QStringLiteral("%1 could not be created.")
                               .arg(QFileInfo(target).path()));
            continue;
        }
        // Written through the same writer Save as Template uses, so an
        // older-format `.pagc` arrives in the current one and a `.ppp` is
        // imported once rather than every time it is offered.
        QString error;
        if (!Doc::PagcFile::write(target, &publication, &error)) {
            problem(shown, error);
            continue;
        }
        written.append(target);
    }
    return written;
}

// -------------------------------------------- a folder of the user's own

bool FolderTemplate::isPagePlus() const
{
    return QFileInfo(path).suffix().compare(QLatin1String("ppp"), Qt::CaseInsensitive) == 0;
}

QString FolderTemplate::groupLabel() const
{
    return groups.join(QStringLiteral(" ▸ "));
}

int maxFolderTemplates()
{
    return 2000;
}

FolderState folderState(const QString &folder)
{
    if (folder.trimmed().isEmpty())
        return FolderState::Unset;
    if (!QFileInfo(folder).isDir())
        return FolderState::Missing;
    return folderTemplates(folder).isEmpty() ? FolderState::Empty : FolderState::Ready;
}

QVector<FolderTemplate> folderTemplates(const QString &folder, bool *capped)
{
    if (capped)
        *capped = false;
    QVector<FolderTemplate> out;
    if (folder.trimmed().isEmpty() || !QFileInfo(folder).isDir())
        return out;

    // The suffix is matched here rather than by a name filter, because a name
    // filter is as case-sensitive as the file system under it and a bought
    // library is as likely to hold `.PPP` as `.ppp`. Symbolic links to folders
    // are not followed, which is what `os.walk` does in the application this
    // carries over from.
    const QString pagc = Doc::PagcFile::extension().mid(1); // ".pagc" -> "pagc"
    const QDir root(folder);
    int seen = 0;
    QDirIterator walk(folder, QDir::Files, QDirIterator::Subdirectories);
    while (walk.hasNext()) {
        const QFileInfo file(walk.next());
        // Two limits, not one: the files worth offering, and the files looked
        // at to find them. A folder on a 5.5 TB drive can hold a million of
        // the second sort and none of the first.
        if (out.size() >= maxFolderTemplates() || ++seen > 200 * maxFolderTemplates()) {
            if (capped)
                *capped = true;
            break;
        }
        const QString suffix = file.suffix();
        if (suffix.compare(QLatin1String("ppp"), Qt::CaseInsensitive) != 0
            && suffix.compare(pagc, Qt::CaseInsensitive) != 0)
            continue;
        FolderTemplate one;
        one.path = file.absoluteFilePath();

        // The chain is the folders he filed it under, from the one he chose
        // down. `relativeFilePath` of the holding folder gives exactly that,
        // and "." for a file sitting at the top of the chosen folder.
        const QString under = root.relativeFilePath(file.absolutePath());
        QStringList chain = under == QLatin1String(".")
            ? QStringList()
            : under.split(QLatin1Char('/'), Qt::SkipEmptyParts);

        // `Business Packs__Alpine__Alpine_Brochure.ppp` is the other
        // convention, and the same library uses both: Serif's packs ship in
        // folders, and the flat copy of them on this machine
        // (`pageplus-templates/samples/`) encodes those same folders into the
        // file name with `__`. So the segments before the last `__` join the
        // chain, and the last one is the template. All of it, not just the
        // first: splitting at the *first* `__` left that file reading
        // "Alpine  Alpine Brochure" — two spaces and the pack said twice.
        QStringList parts = file.completeBaseName().split(QLatin1String("__"),
                                                          Qt::SkipEmptyParts);
        if (parts.isEmpty()) // a file called `__.ppp`, and nothing else
            parts = QStringList{file.completeBaseName()};
        one.name = parts.takeLast();
        chain += parts;

        if (chain.isEmpty())
            chain = QStringList{QStringLiteral("Templates")};
        one.groups = chain;

        // `Alpine/Alpine_Brochure` is "Brochure" under "Alpine", not "Alpine
        // Brochure" under "Alpine". The packs repeat the pack name in every
        // file name because a file name has no folder to lean on; a tree does,
        // so the repetition is noise here. Serif's own catalogue calls that
        // file "Alpine — Brochure" for the same reason
        // (`pageplus-templates.json`).
        const QString &holding = one.groups.last();
        if (one.name.size() > holding.size()
            && one.name.startsWith(holding, Qt::CaseInsensitive)) {
            const QChar join = one.name.at(holding.size());
            if (join == QLatin1Char('_') || join == QLatin1Char('-')
                || join == QLatin1Char(' '))
                one.name = one.name.mid(holding.size() + 1);
        }
        one.name.replace(QLatin1Char('_'), QLatin1Char(' '));
        if (one.name.trimmed().isEmpty())
            one.name = file.completeBaseName();
        out.append(one);
    }

    // Chain first, segment by segment, so a parent sorts above its children
    // and the tree the route builds out of this comes out in one pass.
    std::sort(out.begin(), out.end(), [](const FolderTemplate &a, const FolderTemplate &b) {
        for (int i = 0; i < a.groups.size() && i < b.groups.size(); ++i) {
            const int segment = a.groups.at(i).compare(b.groups.at(i), Qt::CaseInsensitive);
            if (segment != 0)
                return segment < 0;
        }
        if (a.groups.size() != b.groups.size())
            return a.groups.size() < b.groups.size();
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return out;
}

namespace {

/** Where a `.ppp`'s own preview image might be, most likely first and without
 *  its suffix.
 *
 *  Beside the file is the obvious place, and it is not where Jan's library
 *  keeps them: his 698 are `pageplus-templates/Templates/<family>/<pack>/<n>.ppp`
 *  with every preview in a *parallel* `pageplus-templates/gallery/` tree of the
 *  same shape — which is how Serif shipped them, and how
 *  `tools/pageplus-catalogue.py` records them (`preview` beside `ppp` in
 *  `pageplus-templates.json`). Looking only beside the file would mean no
 *  preview for any of the 698 if he pointed this route at them, while the
 *  Templates route next door shows all of them. So each ancestor folder is
 *  asked whether it has a sibling called `gallery`, and if it does the file's
 *  path under that ancestor is tried inside it. Six levels is more than any
 *  real library is deep and keeps this to a handful of stats. */
QStringList pagePlusPreviewStems(const QString &path)
{
    const QFileInfo file(path);
    QStringList stems{file.dir().filePath(file.completeBaseName())};

    QDir walk = file.dir();
    QString under = file.completeBaseName();
    for (int up = 0; up < 6; ++up) {
        const QString branch = walk.dirName();
        if (!walk.cdUp() || branch.isEmpty())
            break;
        // Matched by listing rather than by name, because `gallery` and
        // `Gallery` are the same folder on one file system and two on another.
        for (const QString &sibling :
             walk.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
            if (sibling.compare(QLatin1String("gallery"), Qt::CaseInsensitive) == 0)
                stems.append(walk.filePath(sibling) + QLatin1Char('/') + under);
        }
        under = branch + QLatin1Char('/') + under;
    }
    return stems;
}

} // namespace

QImage folderTemplatePreview(const FolderTemplate &one, const QSize &box)
{
    if (box.isEmpty())
        return {};

    if (one.isPagePlus()) {
        // Only a preview the library already carries. See the header: an
        // import costs seconds per file and the dialog has none to spend.
        for (const QString &stem : pagePlusPreviewStems(one.path)) {
            for (const QLatin1String suffix :
                 {QLatin1String(".jpg"), QLatin1String(".jpeg"), QLatin1String(".png")}) {
                const QImage image(stem + suffix);
                if (!image.isNull())
                    return image.scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
        }
        return {};
    }

    Doc::Publication publication;
    if (!Doc::PagcFile::read(one.path, &publication).ok)
        return {};
    return preview(fromPage(&publication, 0), box, true);
}

} // namespace Asset
