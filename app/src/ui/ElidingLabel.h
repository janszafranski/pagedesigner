#pragma once

#include <QLabel>

/** A label that elides what will not fit instead of clipping it.
 *
 *  `QLabel` has no third option. Given less width than its text it paints as
 *  much as there is room for and stops mid-glyph: it does not elide, and it
 *  does not wrap unless asked. Nothing on screen says a word is unfinished, so
 *  a label whose column is narrower than its words reads as a shorter label —
 *  the Studio's "Widow/orphan" row was "Widow/orpha" in a 76px column, and the
 *  Paragraph panel looked like it had a field named after a widow (JAN-464).
 *
 *  That is worse than the visibly-clipped controls next door (JAN-450,
 *  JAN-463), because a clipped label *measures as fitting*. A label asks for
 *  the width of the text it was given; one that has been capped below that
 *  width hands the layout the cap, so the page's minimum comes out inside the
 *  viewport and `tst_window::noStudioPanelAsksForMoreWidthThanTheStudioHas`
 *  sees nothing wrong. Cutting words off is the one overflow in the Studio no
 *  measurement of the panel can catch, which is why it is fixed on the label.
 *
 *  So: an ellipsis, which is the standard way of saying "there is more of this
 *  word", and the whole text as the tooltip, so the words are still reachable
 *  rather than only hinted at. The fixed column every row is aligned to is
 *  kept — eliding is what lets it be kept honestly.
 *
 *  Where the text does fit this is a `QLabel` in every respect, including its
 *  own `paintEvent`. The size hints are deliberately *not* overridden: this
 *  label still asks for the width of its whole text, so a layout with room to
 *  give still gives it, and only a caller that caps the width — `TextPanel::row`
 *  does, at 76px — makes it elide at all. */
class ElidingLabel : public QLabel
{
public:
    explicit ElidingLabel(const QString &text, QWidget *parent = nullptr);

    /** What this label paints at the width it currently has: the whole text
     *  where that fits, and the text cut to an ellipsis where it does not.
     *
     *  Public because it is the only honest way to test the thing this class
     *  exists for. `text()` is the whole text whether it fits or not — which is
     *  what a caller looking a row up by its label needs — so it cannot answer
     *  "is anything being lost here", and the alternative is reading pixels. */
    QString displayedText() const;

    /** Whether the width in hand is short of the text. */
    bool isElided() const { return displayedText() != text(); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void refreshToolTip();
};
