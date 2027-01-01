#include "TestEnvironment.h"

#include "app/Fonts.h"
#include "doc/Publication.h"
#include "text/FindReplace.h"
#include "text/FontCatalogue.h"
#include "text/Hyphenator.h"
#include "text/OpenType.h"
#include "text/PathText.h"
#include "text/Placeholder.h"
#include "text/SpellChecker.h"
#include "text/Notes.h"
#include "text/Story.h"
#include "text/TextFormat.h"
#include "text/TextLayout.h"
#include "text/TextOutline.h"
#include "text/TextStyles.h"
#include "text/Translate.h"

#include <QElapsedTimer>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

using namespace Text;

/** The text module: the story, the styles, the hyphenator and the flow.
 *
 *  These drive the real model and the real layout engine. The engine is a
 *  pure function, so a test can assert the exact line breaks it produces —
 *  which is what makes "no reflow drift on reopen" an assertion rather than a
 *  hope.
 */
class TestText : public QObject
{
    Q_OBJECT

    PAGEDESIGNER_TEST_ENVIRONMENT

private Q_SLOTS:
    void initTestCase();

    // --- Text ▸ Translate Publication (JAN-1095) ---
    void translateKnowsItsModelsAndGoesThroughEnglish();
    void translateCutsParagraphsIntoSentencesAndKeepsTheRest();
    void translateKeepsStylesAndMarksTheLanguage();
    void translatePublicationReachesNotesCellsAndAltTextAndListsOverflow();
    void translateWithTheRealModel();

    // --- the story, held apart from its frames ---
    void aStoryIsParagraphsAndRuns();
    void typingKeepsTheFormattingItWasTypedIn();
    void splittingAndJoiningParagraphsKeepsTheRuns();
    void removingAcrossParagraphsJoinsThem();
    void formattingARangeSplitsOnlyThatRange();
    void clearFormattingLeavesAnAnchorAlone();
    void offsetsAndCaretsAreInverses();
    void theFrameChainIsOnTheStoryNotTheFrames();
    void anchoredObjectsAreCharactersInTheText();
    void aStoryRoundTripsThroughJson();
    void openTypeFeaturesAreDetectedAndChangeTheFont();
    void whichFeaturesAFontOffersDoesNotDependOnTheSizeThatAsked();

    // --- styles and inheritance ---
    void aStyleChainResolvesBaseFirst();
    void changingTheBaseStyleChangesEveryStyleBasedOnIt();
    void aCycleIsRefusedRatherThanLooped();
    void deletingAStyleRebasesItsChildren();
    void renamingAStyleFollowsEveryReference();
    void localFormattingBeatsTheStyle();
    void aCharacterStyleSitsBetweenTheTwo();

    // --- hyphenation ---
    void theHyphenatorReadsAPatternFile();
    void theHyphenatorHonoursTheMinimumPrefixAndSuffix();
    void anExceptionBeatsThePatterns();
    void noDictionaryMeansNoHyphenation();

    // --- the flow ---
    void textFlowsThroughAChainOfFrames();
    void aStoryThatDoesNotFitSaysSo();
    void columnsFillLeftToRight();
    void verticalAlignmentPushesTheLinesDownTheColumn();
    void verticalAlignmentIsPerColumn();
    void verticalAlignmentGivesWayToTheBaselineGrid();
    void verticalAlignmentIgnoresAGridNoLineIsLockedTo();
    void alignmentPlacesTheLine();
    void justifiedLinesFillTheColumnButTheLastDoesNot();
    void hyphenationChangesWhereLinesBreak();
    void theHyphenationZoneDecidesWhetherABreakIsWorthTaking();
    void aNoBreakRunMovesToTheNextLineWhole();
    void aNoBreakRunTooWideForAnyLineIsBrokenNotLost();
    void aLetterOutlineSurvivesTheFileAndResolves();
    void lockToBaselinePutsEveryBaselineOnTheGrid();
    void spaceBeforeIsSuppressedAtTheTopOfAFrame();
    void sameStyleSpacingCanBeSuppressed();
    void spacingCanBeCombinedRatherThanOverlapped();
    void keepTogetherMovesTheWholeParagraph();
    void listsGetMarkersAndNumberInOrder();
    void aTextWrapObstacleNarrowsTheLines();
    void aJumpWrapPushesTextBelowTheObject();
    void anExplicitFrameBreakMovesToTheNextFrame();
    void pageBreakBeforeStartsTheParagraphOnANewPage();
    void autofitShrinksUntilItFits();
    void theSameInputsGiveTheSameLineBreaks();
    void aHundredPageBookFlowsWithoutDriftOnReopen();

    // --- carets and geometry ---
    void theCaretRectFollowsTheText();
    void clickingInTheTextFindsThePosition();
    void theDownArrowCrossesAFrameBoundary();
    void selectionRectanglesCoverTheSelectedRange();

    // --- find, replace, placeholder, paths ---
    void findWalksTheStoryAndWraps();
    void wholeWordAndCaseAreHonoured();
    void replaceAllReplacesEveryMatch();
    void placeholderTextFillsAFrameAndVariesPerObject();
    void textOnAPathPlacesEveryCharacter();
    void theCurveSliderBendsTheTextRoundACircleSizedToIt();
    void fitToPathScalesTheTypeToTheCurve();

    // --- the glyph outline, and Convert to Curves on text ---
    void theGlyphOutlineIsTheLettersAndTheirCounters();
    void convertToCurvesOutlinesTheWordsAndTakesTheStoryWithThem();
    void convertToCurvesFollowsThePathTheTextIsSetOn();
    void convertArtisticTextToAFrameGivesItRoomForItsInset();
    void convertAFrameToArtisticTextKeepsEachLineWhereItWas();
    void convertToCurvesRefusesRatherThanLoseOrDoubleTheWords();

    // --- footnotes and endnotes (§14.43) ---
    void aFootnoteLandsAtTheFootOfThePageItsMarkIsOn();
    void aPageWithNoNotesGivesUpNoRoom();
    void theNoteMovesWithTheMarkWhenTheTextReflows();
    void aColumnGivesUpOnlyTheRoomItsOwnNotesNeed();
    void numberingRestartsPerPageWhenAskedAndIsContinuousOtherwise();
    void symbolSequencesAreAFormatAndNotADifferentCount();
    void endnotesCollectAfterTheStoryRatherThanOnThePage();
    void notesSurviveTheFileAndAnEditToTheTextAroundThem();
    void aThousandFootnotesLayOutWithoutAStall();

    void fontSubstitutionNamesSomethingInstalled();
    void favouriteFontsAreSavedAndAreOneListForEveryCatalogue();
    void theFontFilterMatchesAnywhereInTheNameInEitherCase();
    void aPublicationNamingOneOfJansOwnFacesIsSetInIt();
    void spellCheckSaysWhenItHasNoDictionary();
    void theWordCountCountsWords();

private:
    /** A frame of @a width × @a height at (@a x, @a y), one column. */
    static FrameBox box(const QString &id, double x, double y, double width, double height,
                        int columns = 1);
    /** A story of @a paragraphs paragraphs of placeholder copy, set in Body. */
    static Story bodyStory(int paragraphs, const QString &id = QStringLiteral("s1"));
    /** `bodyStory()` with a reference mark at each (paragraph, offset) in
     *  @a marks, each one note of @a kind with a sentence of text in it. The
     *  ids come back in flow order. */
    static Story storyWithNotes(int paragraphs, const QVector<QPair<int, int>> &marks,
                                NoteKind kind, QStringList *ids = nullptr);
    /** The options every flow test uses: the default styles and nothing else. */
    LayoutOptions plain() const;

    StyleSheet m_styles;
    /** A hyphenation table written here rather than taken off the system, so
     *  the expected break points are exact and the test does not depend on a
     *  dictionary being installed. */
    Hyphenator m_hyphenator;
    /** A crude syllable table, for the long-document test. */
    Hyphenator m_latin;
};

void TestText::initTestCase()
{
    m_styles = StyleSheet::withDefaults();

    // Liang patterns for the handful of words these tests hyphenate. `hy3ph`
    // means "a break after `hy` inside `…hyph…` scores 3", and an odd score
    // allows a break. Written by hand so the answers below are checkable
    // against the algorithm by eye.
    const QString patterns = QStringLiteral(
        "UTF-8\n"
        "% our own table, for the test only\n"
        "hy3ph\n"
        "he2n\n"
        "hena4\n"
        "hen5at\n"
        "1tion\n"
        "con3sid\n"
        "si1de\n"
        "ty1po\n"
        "1graph\n"
        "pa1ra\n"
        "de1scrip\n"
        "as-so-ciate\n");
    QVERIFY(m_hyphenator.loadPatterns(patterns));
    m_hyphenator.setLanguage(QStringLiteral("en_GB"));

    // A second, cruder table for the hundred-page book: "a break may go
    // before a consonant followed by a vowel". That is a real rule for Latin
    // and it is ours, and it is what makes the book test exercise hyphenation
    // on every page rather than on the handful of words above.
    QString latin = QStringLiteral("UTF-8\n% our own table, for the test only\n");
    for (const char consonant : {'b', 'c', 'd', 'f', 'g', 'l', 'm', 'n', 'p', 'q', 'r', 's', 't',
                                 'v'})
        for (const char vowel : {'a', 'e', 'i', 'o', 'u'})
            latin += QStringLiteral("1%1%2\n").arg(QChar(consonant)).arg(QChar(vowel));
    QVERIFY(m_latin.loadPatterns(latin));
    m_latin.setLanguage(QStringLiteral("en_GB"));
}

FrameBox TestText::box(const QString &id, double x, double y, double width, double height,
                       int columns)
{
    FrameBox frame;
    frame.id = id;
    frame.rect = QRectF(x, y, width, height);
    frame.columns = columns;
    return frame;
}

LayoutOptions TestText::plain() const
{
    LayoutOptions options;
    options.styles = &m_styles;
    return options;
}

Story TestText::bodyStory(int paragraphs, const QString &id)
{
    Story story = Story::fromPlainText(id, Placeholder::text(paragraphs, 4, 0));
    for (Paragraph &paragraph : story.paragraphs)
        paragraph.style = QStringLiteral("Body");
    return story;
}

// ---------------------------------------------------------------- the story ---

void TestText::aStoryIsParagraphsAndRuns()
{
    Story story = Story::fromPlainText(QStringLiteral("s1"),
                                       QStringLiteral("One line\nAnd another"));
    QCOMPARE(story.paragraphCount(), 2);
    QCOMPARE(story.paragraphs.at(0).text, QStringLiteral("One line"));
    QCOMPARE(story.paragraphs.at(1).text, QStringLiteral("And another"));
    QCOMPARE(story.plainText(), QStringLiteral("One line\nAnd another"));
    // One run per paragraph, covering it exactly.
    QCOMPARE(story.paragraphs.at(0).runs.size(), 1);
    QCOMPARE(story.paragraphs.at(0).runs.at(0).length, 8);
}

void TestText::typingKeepsTheFormattingItWasTypedIn()
{
    Story story = Story::fromPlainText(QStringLiteral("s1"), QStringLiteral("plain bold"));
    CharFormat bold;
    bold.bold = true;
    story.applyCharFormat(Range(Caret{0, 6}, Caret{0, 10}), bold);
    QCOMPARE(story.paragraphs.at(0).runs.size(), 2);

    // Typing on the end of a bold word stays bold; typing in the plain part
    // stays plain. That is the formatAt rule and it is what a person expects.
    story.insert(Caret{0, 10}, QStringLiteral("er"));
    QCOMPARE(story.paragraphs.at(0).text, QStringLiteral("plain bolder"));
    QVERIFY(story.paragraphs.at(0).formatAt(11).bold.value_or(false));
    story.insert(Caret{0, 3}, QStringLiteral("XX"));
    QVERIFY(!story.paragraphs.at(0).formatAt(3).bold.value_or(false));
    QCOMPARE(story.paragraphs.at(0).text, QStringLiteral("plaXXin bolder"));
}

void TestText::splittingAndJoiningParagraphsKeepsTheRuns()
{
    Story story = Story::fromPlainText(QStringLiteral("s1"), QStringLiteral("abcdefgh"));
    CharFormat italic;
    italic.italic = true;
    story.applyCharFormat(Range(Caret{0, 4}, Caret{0, 8}), italic);

    story.splitParagraph(Caret{0, 4});
    QCOMPARE(story.paragraphCount(), 2);
    QCOMPARE(story.paragraphs.at(0).text, QStringLiteral("abcd"));
    QCOMPARE(story.paragraphs.at(1).text, QStringLiteral("efgh"));
    QVERIFY(!story.paragraphs.at(0).formatAt(0).italic.value_or(false));
    QVERIFY(story.paragraphs.at(1).formatAt(0).italic.value_or(false));

    // And joining them again puts the two runs back side by side.
    story.remove(Range(Caret{0, 4}, Caret{1, 0}));
    QCOMPARE(story.paragraphCount(), 1);
    QCOMPARE(story.paragraphs.at(0).text, QStringLiteral("abcdefgh"));
    QCOMPARE(story.paragraphs.at(0).runs.size(), 2);
}

void TestText::removingAcrossParagraphsJoinsThem()
{
    Story story = Story::fromPlainText(QStringLiteral("s1"),
                                       QStringLiteral("first\nsecond\nthird"));
    const Caret at = story.remove(Range(Caret{0, 3}, Caret{2, 2}));
    QCOMPARE(story.paragraphCount(), 1);
    QCOMPARE(story.paragraphs.at(0).text, QStringLiteral("firird"));
    QCOMPARE(at.paragraph, 0);
    QCOMPARE(at.offset, 3);
}

void TestText::formattingARangeSplitsOnlyThatRange()
{
    Story story = Story::fromPlainText(QStringLiteral("s1"), QStringLiteral("one two three"));
    CharFormat red;
    red.colour = Ink::Colour::rgb8(255, 0, 0);
    story.applyCharFormat(Range(Caret{0, 4}, Caret{0, 7}), red);

    QCOMPARE(story.paragraphs.at(0).runs.size(), 3);
    QCOMPARE(story.paragraphs.at(0).runs.at(0).length, 4);
    QCOMPARE(story.paragraphs.at(0).runs.at(1).length, 3);
    QCOMPARE(story.paragraphs.at(0).runs.at(2).length, 6);
    QVERIFY(!story.paragraphs.at(0).formatAt(0).colour.has_value());
    QVERIFY(*story.paragraphs.at(0).formatAt(5).colour == Ink::Colour::rgb8(255, 0, 0));

    // What the Character panel shows for a selection spanning both: nothing,
    // because they do not agree.
    const CharFormat mixed = story.charFormatOf(Range(Caret{0, 0}, Caret{0, 13}));
    QVERIFY(!mixed.colour.has_value());
    // And for a selection inside the red run: the red.
    const CharFormat agreed = story.charFormatOf(Range(Caret{0, 4}, Caret{0, 7}));
    QVERIFY(*agreed.colour == Ink::Colour::rgb8(255, 0, 0));
}

void TestText::clearFormattingLeavesAnAnchorAlone()
{
    Story story = Story::fromPlainText(QStringLiteral("s1"), QStringLiteral("see  here"));
    story.anchorObject(Caret{0, 4}, QStringLiteral("pic1"));
    CharFormat bold;
    bold.bold = true;
    story.applyCharFormat(Range(Caret{0, 0}, story.end()), bold);
    QVERIFY(story.paragraphs.at(0).formatAt(0).bold.value_or(false));
    QCOMPARE(story.anchoredObjects(), QStringList{QStringLiteral("pic1")});

    story.clearCharFormat(Range(Caret{0, 0}, story.end()));
    QVERIFY(!story.paragraphs.at(0).formatAt(0).bold.value_or(false));
    // The anchor is the object's position in the text, not styling.
    QCOMPARE(story.anchoredObjects(), QStringList{QStringLiteral("pic1")});
}

void TestText::offsetsAndCaretsAreInverses()
{
    const Story story = Story::fromPlainText(QStringLiteral("s1"),
                                             QStringLiteral("aa\nbbbb\n\ncc"));
    for (int offset = 0; offset <= story.length(); ++offset) {
        const Caret caret = story.fromOffset(offset);
        QCOMPARE(story.toOffset(caret), offset);
    }
    QCOMPARE(story.length(), story.plainText().size());
}

void TestText::theFrameChainIsOnTheStoryNotTheFrames()
{
    Story story = bodyStory(6);
    story.addFrame(QStringLiteral("f1"));
    story.addFrame(QStringLiteral("f2"));
    story.addFrame(QStringLiteral("f3"));
    QCOMPARE(story.frames, QStringList({QStringLiteral("f1"), QStringLiteral("f2"),
                                        QStringLiteral("f3")}));
    const QString before = story.plainText();

    // Taking the middle frame out of the chain does not move a single
    // character: the words were never in the frame.
    story.removeFrame(QStringLiteral("f2"));
    QCOMPARE(story.frames, QStringList({QStringLiteral("f1"), QStringLiteral("f3")}));
    QCOMPARE(story.plainText(), before);

    story.addFrame(QStringLiteral("f2"), 1);
    QCOMPARE(story.frames.at(1), QStringLiteral("f2"));
    story.moveFrame(QStringLiteral("f2"), 2);
    QCOMPARE(story.frames.at(2), QStringLiteral("f2"));
}

void TestText::anchoredObjectsAreCharactersInTheText()
{
    Story story = Story::fromPlainText(QStringLiteral("s1"), QStringLiteral("before after"));
    const Caret after = story.anchorObject(Caret{0, 6}, QStringLiteral("obj"));
    QCOMPARE(after.offset, 7);
    QCOMPARE(story.paragraphs.at(0).text.at(6), objectReplacement());
    QCOMPARE(story.anchorOf(QStringLiteral("obj")).offset, 6);

    // Editing before it moves it, because it is a position in the text.
    story.insert(Caret{0, 0}, QStringLiteral("XY"));
    QCOMPARE(story.anchorOf(QStringLiteral("obj")).offset, 8);

    QVERIFY(story.removeAnchor(QStringLiteral("obj")));
    QVERIFY(story.anchoredObjects().isEmpty());
    QCOMPARE(story.anchorOf(QStringLiteral("obj")).paragraph, -1);
}

void TestText::aStoryRoundTripsThroughJson()
{
    Story story = bodyStory(3);
    story.addFrame(QStringLiteral("f1"));
    story.autofit = Autofit::ShrinkOnOverflow;
    story.fitScale = 82.5;
    CharFormat bold;
    bold.bold = true;
    bold.tracking = 20;
    story.applyCharFormat(Range(Caret{0, 0}, Caret{0, 5}), bold);
    ParaFormat centred;
    centred.align = Align::Centre;
    centred.lockToBaseline = true;
    story.applyParaFormat(Range(Caret{1, 0}, Caret{1, 0}), centred);
    story.anchorObject(Caret{2, 0}, QStringLiteral("pic"));

    const QJsonObject json = story.toJson();
    const Story back = Story::fromJson(json);

    QCOMPARE(back.plainText(), story.plainText());
    QCOMPARE(back.frames, story.frames);
    QCOMPARE(back.autofit, story.autofit);
    QCOMPARE(back.fitScale, story.fitScale);
    QVERIFY(back.paragraphs.at(0).formatAt(0).bold.value_or(false));
    QCOMPARE(*back.paragraphs.at(0).formatAt(0).tracking, 20.0);
    QCOMPARE(*back.paragraphs.at(1).format.align, Align::Centre);
    QVERIFY(back.paragraphs.at(1).format.lockToBaseline.value_or(false));
    QCOMPARE(back.anchoredObjects(), QStringList{QStringLiteral("pic")});
    // And the file is the same the second time: nothing in it depends on hash
    // iteration order.
    QCOMPARE(QJsonDocument(back.toJson()).toJson(), QJsonDocument(json).toJson());
}

// -------------------------------------------------------------- the styles ---

void TestText::aStyleChainResolvesBaseFirst()
{
    const StyleSheet sheet = StyleSheet::withDefaults();
    const QVector<const Style *> chain = sheet.chain(QStringLiteral("Bulleted List"));
    QCOMPARE(chain.size(), 3);
    QCOMPARE(chain.at(0)->name, QStringLiteral("Normal"));
    QCOMPARE(chain.at(1)->name, QStringLiteral("Body"));
    QCOMPARE(chain.at(2)->name, QStringLiteral("Bulleted List"));

    // Bulleted List says nothing about the face, so it gets Normal's; it says
    // nothing about the size, so it gets Body's.
    const ResolvedChar resolved = sheet.resolveStyleChar(QStringLiteral("Bulleted List"));
    QCOMPARE(resolved.family, QStringLiteral("Noto Serif"));
    QCOMPARE(resolved.size, 10.5);
    const ResolvedPara para = sheet.resolveStylePara(QStringLiteral("Bulleted List"));
    QCOMPARE(para.list.levels.size(), 3);
    QVERIFY(para.hyphenate); // inherited from Body
}

void TestText::changingTheBaseStyleChangesEveryStyleBasedOnIt()
{
    StyleSheet sheet = StyleSheet::withDefaults();
    Style normal = *sheet.style(QStringLiteral("Normal"));
    normal.character.family = QStringLiteral("Noto Sans Mono");
    QVERIFY(sheet.setStyle(normal));

    // Body names no face of its own, so it follows.
    QCOMPARE(sheet.resolveStyleChar(QStringLiteral("Body")).family,
             QStringLiteral("Noto Sans Mono"));
    // Heading 1 names one, so it does not.
    QCOMPARE(sheet.resolveStyleChar(QStringLiteral("Heading 1")).family,
             QStringLiteral("Noto Sans"));

    QVERIFY(sheet.descendants(QStringLiteral("Normal")).contains(QStringLiteral("Bulleted List")));
}

void TestText::aCycleIsRefusedRatherThanLooped()
{
    StyleSheet sheet = StyleSheet::withDefaults();
    Style normal = *sheet.style(QStringLiteral("Normal"));
    normal.basedOn = QStringLiteral("Body"); // Body is based on Normal
    QVERIFY(!sheet.setStyle(normal));
    QVERIFY(sheet.style(QStringLiteral("Normal"))->basedOn.isEmpty());

    Style self;
    self.name = QStringLiteral("Self");
    self.basedOn = QStringLiteral("Self");
    QVERIFY(!sheet.setStyle(self));
}

void TestText::deletingAStyleRebasesItsChildren()
{
    StyleSheet sheet = StyleSheet::withDefaults();
    Style middle;
    middle.name = QStringLiteral("Middle");
    middle.basedOn = QStringLiteral("Body");
    QVERIFY(sheet.setStyle(middle));
    Style leaf;
    leaf.name = QStringLiteral("Leaf");
    leaf.basedOn = QStringLiteral("Middle");
    QVERIFY(sheet.setStyle(leaf));

    // A built-in style is never deleted.
    QVERIFY(!sheet.remove(QStringLiteral("Body")));
    QVERIFY(sheet.remove(QStringLiteral("Middle")));
    QCOMPARE(sheet.style(QStringLiteral("Leaf"))->basedOn, QStringLiteral("Body"));
}

void TestText::renamingAStyleFollowsEveryReference()
{
    StyleSheet sheet = StyleSheet::withDefaults();
    QVERIFY(sheet.rename(QStringLiteral("Body"), QStringLiteral("Body Text")));
    QVERIFY(!sheet.contains(QStringLiteral("Body")));
    QCOMPARE(sheet.style(QStringLiteral("Bulleted List"))->basedOn,
             QStringLiteral("Body Text"));
    QCOMPARE(sheet.style(QStringLiteral("Heading 1"))->nextStyle, QStringLiteral("Body Text"));
    QVERIFY(!sheet.rename(QStringLiteral("Body Text"), QStringLiteral("Normal")));
}

void TestText::localFormattingBeatsTheStyle()
{
    Story story = Story::fromPlainText(QStringLiteral("s1"), QStringLiteral("words here"));
    story.paragraphs[0].style = QStringLiteral("Heading 1");
    const StyleSheet sheet = StyleSheet::withDefaults();

    QCOMPARE(sheet.resolve(story, story.paragraphs.at(0), {}).size, 19.5);
    CharFormat local;
    local.size = 42.0;
    story.applyCharFormat(Range(Caret{0, 0}, Caret{0, 5}), local);
    QCOMPARE(sheet.resolve(story, story.paragraphs.at(0),
                           story.paragraphs.at(0).formatAt(0)).size,
             42.0);
    QCOMPARE(sheet.resolve(story, story.paragraphs.at(0),
                           story.paragraphs.at(0).formatAt(8)).size,
             19.5);
}

void TestText::aCharacterStyleSitsBetweenTheTwo()
{
    Story story = Story::fromPlainText(QStringLiteral("s1"), QStringLiteral("plain strong here"));
    story.paragraphs[0].style = QStringLiteral("Body");
    const StyleSheet sheet = StyleSheet::withDefaults();

    CharFormat applied;
    applied.charStyle = QStringLiteral("Strong");
    story.applyCharFormat(Range(Caret{0, 6}, Caret{0, 12}), applied);
    const ResolvedChar strong =
        sheet.resolve(story, story.paragraphs.at(0), story.paragraphs.at(0).formatAt(7));
    QVERIFY(strong.bold);
    QCOMPARE(strong.size, 10.5); // the paragraph style still sets the size

    // A local override beats the character style it is on top of.
    CharFormat notBold;
    notBold.bold = false;
    story.applyCharFormat(Range(Caret{0, 6}, Caret{0, 12}), notBold);
    QVERIFY(!sheet.resolve(story, story.paragraphs.at(0),
                           story.paragraphs.at(0).formatAt(7)).bold);
}

// --------------------------------------------------------------- hyphenation ---

void TestText::theHyphenatorReadsAPatternFile()
{
    QVERIFY(!m_hyphenator.isEmpty());
    QCOMPARE(m_hyphenator.language(), QStringLiteral("en_GB"));

    // `hy3ph` puts an odd score in the gap after `hy`, so `hyphenation` may
    // break there; `hen5at` puts one after `hen`.
    const QVector<int> breaks = m_hyphenator.breaks(QStringLiteral("hyphenation"), 2, 3);
    QCOMPARE(breaks, QVector<int>({2, 6}));
    // `1tion` would allow a break before `tion`, at 7 — but `hena4` scores 4
    // in the same gap, and the highest score at each position wins whether it
    // is for a break or against one. An even score is against. That rule is
    // the whole of Liang's algorithm and this is the case that proves we
    // implement it rather than taking the first pattern that matches.
    QVERIFY(!breaks.contains(7));
    // `he2n` is likewise against a break after `he`.
    QVERIFY(!breaks.contains(2 + 3));

    // Through a file as well as through a string, which is how the
    // application actually loads one.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("hyph_xx_XX.dic"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("UTF-8\nhy3ph\n1tion\n");
    file.close();
    Hyphenator fromFile;
    QVERIFY(fromFile.loadFile(path));
    QCOMPARE(fromFile.language(), QStringLiteral("xx_XX"));
    QCOMPARE(fromFile.path(), path);
    QVERIFY(fromFile.breaks(QStringLiteral("hyphenation"), 2, 3).contains(2));
}

void TestText::theHyphenatorHonoursTheMinimumPrefixAndSuffix()
{
    // The same word with a five-letter minimum prefix loses the break after
    // `hy`, and with a five-letter suffix loses the one before `tion`.
    const QVector<int> strictPrefix = m_hyphenator.breaks(QStringLiteral("hyphenation"), 5, 3);
    QVERIFY(!strictPrefix.contains(2));
    const QVector<int> strictSuffix = m_hyphenator.breaks(QStringLiteral("hyphenation"), 2, 6);
    QVERIFY(!strictSuffix.contains(6));
    QVERIFY(strictSuffix.contains(2));
    // A word shorter than four letters is never hyphenated.
    QVERIFY(m_hyphenator.breaks(QStringLiteral("the"), 1, 1).isEmpty());
}

void TestText::anExceptionBeatsThePatterns()
{
    // `as-so-ciate` in the file names its own break points.
    const QVector<int> breaks = m_hyphenator.breaks(QStringLiteral("associate"), 2, 3);
    QCOMPARE(breaks, QVector<int>({2, 4}));
}

void TestText::noDictionaryMeansNoHyphenation()
{
    // The honest answer with no patterns loaded, rather than a guess at
    // English. docs/STACK.md: dictionaries are system files and are not
    // vendored, so this is the ordinary state on a fresh machine.
    const Hyphenator empty;
    QVERIFY(empty.isEmpty());
    QVERIFY(empty.breaks(QStringLiteral("hyphenation"), 2, 3).isEmpty());
}

// ----------------------------------------------------------------- the flow ---

void TestText::textFlowsThroughAChainOfFrames()
{
    const Story story = bodyStory(3);
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 50, 50, 200, 60),
                                      box(QStringLiteral("f2"), 300, 50, 200, 60),
                                      box(QStringLiteral("f3"), 50, 200, 200, 700)};
    const Result result = layout(story, frames, plain());

    QCOMPARE(result.frames.size(), 3);
    QVERIFY(!result.overflows);
    // Each frame picks up where the one before it left off, with no gap and
    // no repetition — which is the whole of "flowing text through frames".
    QCOMPARE(result.frames.at(0).from, story.begin());
    QCOMPARE(result.frames.at(0).to, result.frames.at(1).from);
    QCOMPARE(result.frames.at(1).to, result.frames.at(2).from);
    QCOMPARE(result.frames.at(2).to, story.end());
    QVERIFY(!result.frames.at(0).lines.isEmpty());
    QVERIFY(!result.frames.at(1).lines.isEmpty());

    // Every line sits inside the frame that holds it.
    for (int i = 0; i < 3; ++i) {
        const QRectF rect = frames.at(i).rect;
        for (const Line &line : result.frames.at(i).lines) {
            QVERIFY(line.baseline + line.descent <= rect.bottom() + 0.01);
            QVERIFY(line.top >= rect.top() - 0.01);
        }
    }
}

void TestText::aStoryThatDoesNotFitSaysSo()
{
    const Story story = bodyStory(8);
    const QVector<FrameBox> one = {box(QStringLiteral("f1"), 0, 0, 200, 50)};
    const Result tight = layout(story, one, plain());
    QVERIFY(tight.overflows);
    QVERIFY(tight.overflow < story.end());
    // The overflow position is where the next frame would start.
    QCOMPARE(tight.frames.at(0).to, tight.overflow);

    const QVector<FrameBox> roomy = {box(QStringLiteral("f1"), 0, 0, 400, 2000)};
    QVERIFY(!layout(story, roomy, plain()).overflows);
}

void TestText::columnsFillLeftToRight()
{
    const Story story = bodyStory(4);
    QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 400, 120, 3)};
    frames[0].columnGap = 10;
    const Result result = layout(story, frames, plain());

    const QVector<QRectF> columns = frames.at(0).columnRects();
    QCOMPARE(columns.size(), 3);
    QCOMPARE(columns.at(0).width(), (400.0 - 20.0) / 3.0);

    // The column index rises monotonically down the line list, and each
    // line's x is inside its own column.
    int column = 0;
    for (const Line &line : result.frames.at(0).lines) {
        QVERIFY(line.column >= column);
        column = line.column;
        const QRectF own = columns.at(line.column);
        QVERIFY(line.x >= own.left() - 0.01);
        QVERIFY(line.x + line.width <= own.right() + 0.01);
    }
    QCOMPARE(column, 2);
}

void TestText::verticalAlignmentPushesTheLinesDownTheColumn()
{
    // JAN-630, §9.11 control 6. A short story in a tall frame, so there is
    // room under the text for the alignment to move it into.
    const Story story = bodyStory(1);
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 300, 400)};
    const Result top = layout(story, frames, plain());
    QVERIFY(!top.overflows);
    const int lineCount = top.frames.at(0).lines.size();
    QVERIFY(lineCount >= 2);
    const double usedTop = top.frames.at(0).lines.first().top;
    const double usedBottom = top.frames.at(0).usedBottom;
    const double room = 400.0 - usedBottom;
    QVERIFY(room > 1.0);

    // Centre puts half the leftover above the text and half below, and moves
    // every line by the same amount — the set text is not re-broken.
    QVector<FrameBox> centred = frames;
    centred[0].verticalAlign = VerticalAlign::Centre;
    const Result middle = layout(story, centred, plain());
    QCOMPARE(middle.frames.at(0).lines.size(), lineCount);
    QVERIFY(qAbs(middle.frames.at(0).lines.first().top - (usedTop + room / 2.0)) < 0.01);
    for (int i = 0; i < lineCount; ++i) {
        const double moved = middle.frames.at(0).lines.at(i).top
            - top.frames.at(0).lines.at(i).top;
        QVERIFY(qAbs(moved - room / 2.0) < 0.01);
        // The baseline travels with the line, or the glyphs would stay put.
        QVERIFY(qAbs(middle.frames.at(0).lines.at(i).baseline
                     - top.frames.at(0).lines.at(i).baseline - room / 2.0)
                < 0.01);
    }

    // Bottom lands the last line on the column's bottom edge.
    QVector<FrameBox> bottom = frames;
    bottom[0].verticalAlign = VerticalAlign::Bottom;
    const Result low = layout(story, bottom, plain());
    QCOMPARE(low.frames.at(0).lines.size(), lineCount);
    QVERIFY(qAbs(low.frames.at(0).usedBottom - 400.0) < 0.01);
    QVERIFY(qAbs(low.frames.at(0).lines.first().top - (usedTop + room)) < 0.01);

    // Justify leaves the first line where it was and shares the room out
    // between the lines, so the gaps grow and the last line reaches the foot.
    QVector<FrameBox> spread = frames;
    spread[0].verticalAlign = VerticalAlign::Justify;
    const Result even = layout(story, spread, plain());
    QCOMPARE(even.frames.at(0).lines.size(), lineCount);
    QVERIFY(qAbs(even.frames.at(0).lines.first().top - usedTop) < 0.01);
    QVERIFY(qAbs(even.frames.at(0).usedBottom - 400.0) < 0.01);
    const double step = room / double(lineCount - 1);
    for (int i = 0; i < lineCount; ++i) {
        const double moved = even.frames.at(0).lines.at(i).top
            - top.frames.at(0).lines.at(i).top;
        QVERIFY(qAbs(moved - step * i) < 0.01);
    }

    // What fits is not the alignment's business: a frame the story overflows
    // has no leftover room, so all four settings break it in the same place.
    const Story longer = bodyStory(12);
    QVector<FrameBox> tight = {box(QStringLiteral("f1"), 0, 0, 300, 80)};
    const Result tightTop = layout(longer, tight, plain());
    QVERIFY(tightTop.overflows);
    for (VerticalAlign align : {VerticalAlign::Centre, VerticalAlign::Bottom,
                                VerticalAlign::Justify}) {
        tight[0].verticalAlign = align;
        const Result other = layout(longer, tight, plain());
        QVERIFY(other.overflows);
        QCOMPARE(other.frames.at(0).lines.size(), tightTop.frames.at(0).lines.size());
        QVERIFY(other.overflow == tightTop.overflow);
    }
}

void TestText::verticalAlignmentIsPerColumn()
{
    // Two columns, and the second holds fewer lines than the first because the
    // story runs out in it. Centring the frame as a whole would hang the short
    // column off the long one; each column is centred in its own right.
    const Story story = bodyStory(2);
    QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 400, 300, 2)};
    frames[0].columnGap = 20;
    const Result top = layout(story, frames, plain());
    QVERIFY(!top.overflows);

    const auto linesIn = [](const Result &result, int column) {
        QVector<Line> out;
        for (const Line &line : result.frames.at(0).lines)
            if (line.column == column)
                out.append(line);
        return out;
    };
    QVERIFY(!linesIn(top, 0).isEmpty());
    QVERIFY(!linesIn(top, 1).isEmpty());
    // The first column is the full one; the second is where the room is.
    QVERIFY(linesIn(top, 1).size() < linesIn(top, 0).size());

    frames[0].verticalAlign = VerticalAlign::Bottom;
    const Result low = layout(story, frames, plain());
    for (int column = 0; column < 2; ++column) {
        const QVector<Line> before = linesIn(top, column);
        const QVector<Line> after = linesIn(low, column);
        QCOMPARE(after.size(), before.size());
        // Each column's own last line is on the frame's foot, whichever
        // column it is and however many lines it holds.
        QVERIFY(qAbs(after.last().top + after.last().height - 300.0) < 0.01);
    }
}

void TestText::verticalAlignmentGivesWayToTheBaselineGrid()
{
    // JAN-656. With the lines locked to the grid, the alignment may only take
    // up slack in whole grid steps, so no line leaves its slot.
    const double spacing = 14.0;
    const double start = 30.0;
    Story story = bodyStory(1);
    ParaFormat lock;
    lock.lockToBaseline = true;
    story.applyParaFormat(Range(Caret{0, 0}, story.end()), lock);

    LayoutOptions options = plain();
    options.baselineSpacing = spacing;
    options.baselineStart = start;

    const auto onGrid = [&](const Result &result) {
        for (const Line *line : result.allLines()) {
            const double steps = (line->baseline - start) / spacing;
            if (qAbs(steps - qRound(steps)) > 1e-6)
                return false;
        }
        return true;
    };

    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 300, 400)};
    const Result top = layout(story, frames, options);
    QVERIFY(!top.overflows);
    const int lineCount = top.frames.at(0).lines.size();
    QVERIFY(lineCount >= 2);
    QVERIFY(onGrid(top));
    const double room = 400.0 - top.frames.at(0).usedBottom;
    QVERIFY(room > spacing); // there is at least one whole step to give

    // Centre and Bottom move the column by a whole number of steps — the
    // rounded-down share of the room, not the exact share.
    const auto wholeSteps = [&](double amount) {
        return std::floor(amount / spacing + 1e-9) * spacing;
    };
    const struct {
        VerticalAlign align;
        double ideal;
    } cases[] = {{VerticalAlign::Centre, room / 2.0}, {VerticalAlign::Bottom, room}};
    for (const auto &one : cases) {
        QVector<FrameBox> moved = frames;
        moved[0].verticalAlign = one.align;
        const Result result = layout(story, moved, options);
        QCOMPARE(result.frames.at(0).lines.size(), lineCount);
        QVERIFY2(onGrid(result), "a line left its grid slot");
        const double expected = wholeSteps(one.ideal);
        QVERIFY(expected > 0.0);
        for (int i = 0; i < lineCount; ++i) {
            const double shift = result.frames.at(0).lines.at(i).top
                - top.frames.at(0).lines.at(i).top;
            QVERIFY(qAbs(shift - expected) < 1e-6);
        }
        // Rounding down and never up: the text stays inside the column.
        QVERIFY(result.frames.at(0).usedBottom <= 400.0 + 0.01);
    }

    // Justify shares whole steps out between the lines and leaves the
    // remainder at the foot, so the shifts stay in order and on the grid.
    QVector<FrameBox> spread = frames;
    spread[0].verticalAlign = VerticalAlign::Justify;
    const Result even = layout(story, spread, options);
    QCOMPARE(even.frames.at(0).lines.size(), lineCount);
    QVERIFY2(onGrid(even), "a justified line left its grid slot");
    double previous = -1.0;
    for (int i = 0; i < lineCount; ++i) {
        const double shift =
            even.frames.at(0).lines.at(i).top - top.frames.at(0).lines.at(i).top;
        QVERIFY(qAbs(shift - wholeSteps(room * i / double(lineCount - 1))) < 1e-6);
        QVERIFY(shift >= previous - 1e-9); // never moves a line back up
        previous = shift;
    }
    QVERIFY(even.frames.at(0).usedBottom <= 400.0 + 0.01);

    // A column with less than one whole step of slack does not move at all:
    // the frame foot sits half a step under the last line, which is too close
    // for another line to have fitted, so the same lines are set either way.
    const double height = top.frames.at(0).usedBottom + spacing / 2.0;
    QVector<FrameBox> tight = {box(QStringLiteral("f1"), 0, 0, 300, height)};
    const Result tightTop = layout(story, tight, options);
    QCOMPARE(tightTop.frames.at(0).lines.size(), lineCount);
    for (VerticalAlign align :
         {VerticalAlign::Centre, VerticalAlign::Bottom, VerticalAlign::Justify}) {
        tight[0].verticalAlign = align;
        const Result result = layout(story, tight, options);
        QCOMPARE(result.frames.at(0).lines.size(), lineCount);
        for (int i = 0; i < lineCount; ++i)
            QVERIFY(qAbs(result.frames.at(0).lines.at(i).top
                         - tightTop.frames.at(0).lines.at(i).top)
                    < 1e-6);
    }

    // The overflow invariant still holds with the grid in force: what fits is
    // settled before the alignment runs, whatever the alignment then does.
    const Story longer = bodyStory(12);
    Story lockedLonger = longer;
    lockedLonger.applyParaFormat(Range(Caret{0, 0}, lockedLonger.end()), lock);
    QVector<FrameBox> small = {box(QStringLiteral("f1"), 0, 0, 300, 80)};
    const Result smallTop = layout(lockedLonger, small, options);
    QVERIFY(smallTop.overflows);
    for (VerticalAlign align :
         {VerticalAlign::Centre, VerticalAlign::Bottom, VerticalAlign::Justify}) {
        small[0].verticalAlign = align;
        const Result other = layout(lockedLonger, small, options);
        QVERIFY(other.overflows);
        QCOMPARE(other.frames.at(0).lines.size(), smallTop.frames.at(0).lines.size());
        QVERIFY(other.overflow == smallTop.overflow);
    }
}

void TestText::verticalAlignmentIgnoresAGridNoLineIsLockedTo()
{
    // JAN-656. A publication carries a baseline spacing by default, so the
    // grid only constrains the shift where a line is actually locked to it.
    // Unlocked text is centred by the exact amount, grid or no grid.
    const Story story = bodyStory(1);
    QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 300, 400)};
    const Result top = layout(story, frames, plain());
    QVERIFY(!top.overflows);
    const double room = 400.0 - top.frames.at(0).usedBottom;
    QVERIFY(room > 1.0);

    LayoutOptions gridded = plain();
    gridded.baselineSpacing = 14.0;
    gridded.baselineStart = 30.0;
    frames[0].verticalAlign = VerticalAlign::Centre;
    const Result middle = layout(story, frames, gridded);
    QCOMPARE(middle.frames.at(0).lines.size(), top.frames.at(0).lines.size());
    for (int i = 0; i < middle.frames.at(0).lines.size(); ++i) {
        const double shift =
            middle.frames.at(0).lines.at(i).top - top.frames.at(0).lines.at(i).top;
        QVERIFY(qAbs(shift - room / 2.0) < 0.01);
    }
}

void TestText::alignmentPlacesTheLine()
{
    Story story = Story::fromPlainText(QStringLiteral("s1"), QStringLiteral("short"));
    story.paragraphs[0].style = QStringLiteral("Body");
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 300, 100)};

    const auto lineWith = [&](Align align) {
        Story copy = story;
        ParaFormat format;
        format.align = align;
        copy.applyParaFormat(Range(Caret{0, 0}, Caret{0, 0}), format);
        const Result result = layout(copy, frames, plain());
        return result.frames.at(0).lines.at(0);
    };

    const Line left = lineWith(Align::Left);
    const Line centre = lineWith(Align::Centre);
    const Line right = lineWith(Align::Right);
    QCOMPARE(left.x, 0.0);
    QVERIFY(centre.x > left.x);
    QVERIFY(right.x > centre.x);
    QVERIFY(qAbs((300.0 - left.width) - right.x) < 0.01);
    QVERIFY(qAbs((300.0 - left.width) / 2.0 - centre.x) < 0.01);
}

void TestText::justifiedLinesFillTheColumnButTheLastDoesNot()
{
    Story story = bodyStory(1);
    ParaFormat justify;
    justify.align = Align::Justify;
    story.applyParaFormat(Range(Caret{0, 0}, story.end()), justify);
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 220, 400)};
    const Result result = layout(story, frames, plain());

    const QVector<Line> &lines = result.frames.at(0).lines;
    QVERIFY(lines.size() > 2);
    for (int i = 0; i < lines.size() - 1; ++i) {
        // Every line but the last reaches the right-hand edge.
        const Line &line = lines.at(i);
        QVERIFY2(qAbs(line.x + line.width - 220.0) < 0.5,
                 qPrintable(QStringLiteral("line %1 ends at %2")
                                .arg(i)
                                .arg(line.x + line.width)));
    }
    const Line &last = lines.last();
    QVERIFY(last.x + last.width < 220.0 - 1.0);
}

void TestText::hyphenationChangesWhereLinesBreak()
{
    // A paragraph of one long word repeated, in a narrow column. With no
    // hyphenator the word cannot break; with one it can.
    Story story = Story::fromPlainText(
        QStringLiteral("s1"), QStringLiteral("consideration consideration consideration "
                                             "consideration consideration"));
    story.paragraphs[0].style = QStringLiteral("Body");
    ParaFormat on;
    on.hyphenate = true;
    on.hyphenMinWord = 5;
    story.applyParaFormat(Range(Caret{0, 0}, story.end()), on);

    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 55, 400)};
    const Result without = layout(story, frames, plain());

    LayoutOptions options = plain();
    options.hyphenators.insert(QStringLiteral("en_GB"), &m_hyphenator);
    const Result with = layout(story, frames, options);

    int hyphens = 0;
    for (const Line &line : with.frames.at(0).lines)
        if (line.hyphenated)
            ++hyphens;
    QVERIFY2(hyphens > 0, "the hyphenator should have broken a word");
    for (const Line &line : without.frames.at(0).lines)
        QVERIFY(!line.hyphenated);
    // Without a hyphenator a word wider than the column has nowhere to break,
    // so it is set anyway and hangs over the edge — which is the right answer
    // to an impossible request, and visibly not typesetting. With one, every
    // line fits.
    bool overhangs = false;
    for (const Line &line : without.frames.at(0).lines)
        if (line.x + line.width > 55.0 + 0.01)
            overhangs = true;
    QVERIFY(overhangs);
    for (const Line &line : with.frames.at(0).lines)
        QVERIFY2(line.x + line.width <= 55.0 + 0.01,
                 qPrintable(QStringLiteral("a hyphenated line reaches %1")
                                .arg(line.x + line.width)));

    // A hyphenated line's last item really does end in a hyphen.
    for (const Line &line : with.frames.at(0).lines) {
        if (!line.hyphenated)
            continue;
        QVERIFY(!line.items.isEmpty());
        QVERIFY(line.items.last().text.endsWith(QLatin1Char('-')));
    }
}

void TestText::theHyphenationZoneDecidesWhetherABreakIsWorthTaking()
{
    // §11.3's Hyphenation Zone (JAN-970). The zone is a distance from the right
    // margin inside which a line counts as tight enough already: a word that
    // would leave a gap *smaller* than the zone is set whole and moved down,
    // because the hyphen would buy almost no raggedness back, and one that
    // would leave a bigger gap is broken.
    //
    // Measured here rather than only in the panel, because the panel half
    // cannot reach it: a spin box can be proved to write the field while the
    // field does nothing at all, which is precisely the state this control was
    // in before this card — `ParaFormat` had four hyphenation numbers and not
    // one of them was a zone.
    //
    // Five different words rather than one repeated, so the gap a break would
    // leave differs from line to line. One word repeated makes every line the
    // same shape, and the zone then reads as a flag with a single threshold
    // instead of the distance it is.
    const Story base = Story::fromPlainText(
        QStringLiteral("s1"), QStringLiteral("hyphenation consideration typography paragraph "
                                             "description hyphenation consideration typography "
                                             "paragraph description hyphenation consideration"));

    LayoutOptions options = plain();
    options.hyphenators.insert(QStringLiteral("en_GB"), &m_hyphenator);
    const double width = 120;
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, width, 600)};

    const auto layWithZone = [&](double zone) {
        Story story = base;
        story.paragraphs[0].style = QStringLiteral("Body");
        ParaFormat on;
        on.hyphenate = true;
        on.hyphenMinWord = 5;
        on.hyphenZone = zone;
        story.applyParaFormat(Range(Caret{0, 0}, story.end()), on);
        return layout(story, frames, options);
    };
    const auto hyphensIn = [](const Result &result) {
        int found = 0;
        for (const Line &line : result.frames.at(0).lines)
            if (line.hyphenated)
                ++found;
        return found;
    };

    // No zone is the default, and it is the behaviour the layout had before the
    // field existed: every break the dictionary offers is taken.
    const int withoutZone = hyphensIn(layWithZone(0));
    QVERIFY2(withoutZone > 0, "with no zone the hyphenator should have broken a word");

    // A zone wider than the column forbids every break, because no gap can be
    // as big as it. The paragraph still sets — it goes ragged instead, which is
    // the whole point of the trade.
    const Result refused = layWithZone(width + 10);
    QCOMPARE(hyphensIn(refused), 0);
    QVERIFY(refused.frames.at(0).lines.size() > 1);

    // In between it behaves as a distance and not as a switch: widening the
    // zone never adds a hyphen, and somewhere in the middle the count is
    // strictly between the two ends, which a single threshold could not give.
    int previous = withoutZone;
    bool graded = false;
    for (const double zone : {4.0, 8.0, 16.0, 32.0, 64.0}) {
        const int now = hyphensIn(layWithZone(zone));
        QVERIFY2(now <= previous,
                 qPrintable(QStringLiteral("a wider zone hyphenated more: %1 pt gave %2 against "
                                           "the narrower zone's %3")
                                .arg(zone)
                                .arg(now)
                                .arg(previous)));
        if (now > 0 && now < withoutZone)
            graded = true;
        previous = now;
    }
    QVERIFY2(graded,
             qPrintable(QStringLiteral("the zone read as a switch, not a distance: every width "
                                       "gave either %1 hyphens or none")
                            .arg(withoutZone)));

    // And the rule itself, as the layout states it. Every word in this
    // paragraph has a break point the dictionary offers, so a line that ends
    // short without a hyphen ended short because of the zone — and the gap it
    // left is what the zone said was close enough to the margin.
    const double zone = 32;
    const QVector<Line> &lines = layWithZone(zone).frames.at(0).lines;
    QVERIFY(lines.size() > 2);
    for (int i = 0; i < lines.size() - 1; ++i) {
        const Line &line = lines.at(i);
        if (line.hyphenated)
            continue;
        const double gap = width - (line.x + line.width);
        QVERIFY2(gap < zone,
                 qPrintable(QStringLiteral("line %1 was left %2 pt short of the margin with no "
                                           "hyphen, and the zone is only %3 pt")
                                .arg(i)
                                .arg(gap)
                                .arg(zone)));
    }
}

void TestText::aNoBreakRunMovesToTheNextLineWhole()
{
    // §11.3's No Break (JAN-972), measured on a real paragraph: the panel half
    // can prove the box writes `CharFormat::noBreak` while the layout ignores
    // it, which is the state the field would be in without this case.
    //
    // A sweep of column widths rather than one, so the run lands at every
    // position on a line — near the start, across the margin, at the end —
    // instead of at the one place a hand-picked width happens to put it.
    const QString text = QStringLiteral(
        "Our office moved last spring from the old mill to Upper Lower Wallop "
        "on the Test, where the river is wide and the trains are few.");
    const QString phrase = QStringLiteral("Upper Lower Wallop on the Test");
    const int runStart = text.indexOf(phrase);
    const int runEnd = runStart + phrase.size();
    QVERIFY(runStart > 0);

    const auto lay = [&](bool marked, double width) {
        Story story = Story::fromPlainText(QStringLiteral("s1"), text);
        story.paragraphs[0].style = QStringLiteral("Body");
        if (marked) {
            CharFormat keep;
            keep.noBreak = true;
            story.applyCharFormat(Range(Caret{0, runStart}, Caret{0, runEnd}), keep);
        }
        return layout(story, {box(QStringLiteral("f1"), 0, 0, width, 800)}, plain());
    };
    /** The line the run starts on and the line it ends on. */
    const auto linesOfRun = [&](const Result &result) {
        int first = -1;
        int last = -1;
        const QVector<Line> &lines = result.frames.at(0).lines;
        for (int i = 0; i < lines.size(); ++i) {
            const Line &line = lines.at(i);
            if (line.start <= runStart && runStart < line.start + line.length)
                first = i;
            if (line.start < runEnd && runEnd <= line.start + line.length)
                last = i;
        }
        return qMakePair(first, last);
    };

    int splitUnmarked = 0;
    for (double width = 200; width <= 420; width += 6) {
        const Result plainResult = lay(false, width);
        const Result kept = lay(true, width);
        const QVector<Line> &lines = kept.frames.at(0).lines;
        QVERIFY(!lines.isEmpty());
        const auto [first, last] = linesOfRun(kept);
        QVERIFY2(first >= 0 && first == last,
                 qPrintable(QStringLiteral("at %1 pt the No Break run spans lines %2 to %3")
                                .arg(width)
                                .arg(first)
                                .arg(last)));

        // Every character is still set, once: the run moved, nothing vanished.
        int covered = 0;
        for (const Line &line : lines)
            covered += line.length;
        QCOMPARE(covered, text.size());

        const auto [plainFirst, plainLast] = linesOfRun(plainResult);
        if (plainFirst == plainLast)
            continue;
        ++splitUnmarked;
        // Where the unmarked paragraph split the run, the marked one broke
        // *before* it instead: the line ahead of the run ends at the space in
        // front of it, so the text either side still breaks where it would.
        QVERIFY(first > 0);
        const Line &before = lines.at(first - 1);
        QCOMPARE(before.start + before.length, runStart);
        QCOMPARE(lines.at(first).start, runStart);
        // And the line it moved to holds it inside the column.
        QVERIFY(lines.at(first).x + lines.at(first).width <= width + 0.01);
    }
    // Without this the loop above could pass by never once having a run to
    // keep together, which is a test of nothing.
    QVERIFY2(splitUnmarked > 3,
             qPrintable(QStringLiteral("the unmarked run split at only %1 widths")
                            .arg(splitUnmarked)));

    // A No Break word is not hyphenated either. The same paragraph as
    // `hyphenationChangesWhereLinesBreak`, which proves the hyphenator breaks
    // it — so the hyphens disappearing here is the mark and nothing else.
    Story words = Story::fromPlainText(
        QStringLiteral("s2"), QStringLiteral("consideration consideration consideration"));
    words.paragraphs[0].style = QStringLiteral("Body");
    ParaFormat hyphenate;
    hyphenate.hyphenate = true;
    hyphenate.hyphenMinWord = 5;
    words.applyParaFormat(Range(Caret{0, 0}, words.end()), hyphenate);
    CharFormat keep;
    keep.noBreak = true;
    words.applyCharFormat(Range(Caret{0, 0}, Caret{0, 13}), keep);
    LayoutOptions options = plain();
    options.hyphenators.insert(QStringLiteral("en_GB"), &m_hyphenator);
    const Result laid = layout(words, {box(QStringLiteral("f1"), 0, 0, 55, 400)}, options);
    const QVector<Line> &narrow = laid.frames.at(0).lines;
    QVERIFY(narrow.size() > 1);
    QVERIFY2(!narrow.first().hyphenated, "the marked word was hyphenated");
    // The whole word, unbroken. Its space starts the next line, which is what
    // the breaker has always done after a word too wide for the column.
    QCOMPARE(narrow.first().start, 0);
    QCOMPARE(narrow.first().length, 13);
    bool otherHyphenated = false;
    for (int i = 1; i < narrow.size(); ++i)
        otherHyphenated = otherHyphenated || narrow.at(i).hyphenated;
    QVERIFY2(otherHyphenated, "the unmarked words should still hyphenate");

    // The property itself: it survives the file, and a run that says nothing
    // about it says nothing rather than "false".
    CharFormat on;
    on.noBreak = true;
    QCOMPARE(CharFormat::fromJson(on.toJson()).noBreak, std::optional<bool>(true));
    CharFormat off;
    off.noBreak = false;
    QCOMPARE(CharFormat::fromJson(off.toJson()).noBreak, std::optional<bool>(false));
    QVERIFY(!CharFormat::fromJson(CharFormat().toJson()).noBreak.has_value());
    QVERIFY(!CharFormat::common(on, off).noBreak.has_value());
}

void TestText::aLetterOutlineSurvivesTheFileAndResolves()
{
    // JAN-1106: Text Properties' outline round the letters is a character
    // property like the colour: it goes through the file, and a run that says
    // nothing about it inherits no outline.
    CharFormat outlined;
    outlined.outline = Ink::Colour::fromQColor(QColor(200, 0, 0));
    outlined.outlineWidth = 2.5;
    const CharFormat back = CharFormat::fromJson(outlined.toJson());
    QCOMPARE(back, outlined);
    QVERIFY(!CharFormat::fromJson(CharFormat().toJson()).outline.has_value());

    ResolvedChar resolved;
    QVERIFY(!resolved.hasOutline());
    resolved.apply(back);
    QVERIFY(resolved.hasOutline());
    QCOMPARE(resolved.outlineWidth, 2.5);
    // A colour with no width is no outline.
    CharFormat thin;
    thin.outlineWidth = 0.0;
    resolved.apply(thin);
    QVERIFY(!resolved.hasOutline());
}

void TestText::aNoBreakRunTooWideForAnyLineIsBrokenNotLost()
{
    // The judgement JAN-972 carried: a No Break run wider than the column has
    // no line that can hold it. The layout breaks it at its ordinary break
    // points — spaces, hyphens, slashes — rather than overhanging several words
    // past the frame edge, and rather than looping or dropping text, both of
    // which a "never break here" rule taken literally would do. It is still
    // not hyphenated, and whatever is left of it is tried whole on the next
    // line.
    const QString text = QStringLiteral(
        "See the Upper Lower Wallop and District Amateur Dramatic Society tonight.");
    const QString phrase =
        QStringLiteral("Upper Lower Wallop and District Amateur Dramatic Society");
    const int runStart = text.indexOf(phrase);
    const int runEnd = runStart + phrase.size();

    Story story = Story::fromPlainText(QStringLiteral("s1"), text);
    story.paragraphs[0].style = QStringLiteral("Body");
    ParaFormat hyphenate;
    hyphenate.hyphenate = true;
    hyphenate.hyphenMinWord = 5;
    story.applyParaFormat(Range(Caret{0, 0}, story.end()), hyphenate);
    CharFormat keep;
    keep.noBreak = true;
    story.applyCharFormat(Range(Caret{0, runStart}, Caret{0, runEnd}), keep);
    LayoutOptions options = plain();
    options.hyphenators.insert(QStringLiteral("en_GB"), &m_hyphenator);

    const double width = 150;
    const Result result = layout(story, {box(QStringLiteral("f1"), 0, 0, width, 800)}, options);
    const QVector<Line> &lines = result.frames.at(0).lines;
    QVERIFY(!result.overflows);

    // Nothing lost and nothing doubled.
    int covered = 0;
    for (const Line &line : lines)
        covered += line.length;
    QCOMPARE(covered, text.size());

    // It did have to break, and it broke inside the column: no line overhangs.
    int linesInRun = 0;
    for (const Line &line : lines) {
        QVERIFY2(line.x + line.width <= width + 0.01,
                 qPrintable(QStringLiteral("a line reaches %1 in a %2 pt column")
                                .arg(line.x + line.width)
                                .arg(width)));
        QVERIFY(!line.hyphenated);
        if (line.start < runEnd && line.start + line.length > runStart)
            ++linesInRun;
    }
    QVERIFY2(linesInRun > 1, "the run fitted, so this case tested nothing");

    // The run still starts a line, as a run that fits would: the breaker
    // cannot know the next line will be no wider — an obstacle or an indent
    // can change it — so it does what No Break says first, and breaks the run
    // only once it is at the start of a line and still does not fit there.
    QCOMPARE(lines.first().start + lines.first().length, runStart);
}

void TestText::lockToBaselinePutsEveryBaselineOnTheGrid()
{
    Story story = bodyStory(3);
    ParaFormat lock;
    lock.lockToBaseline = true;
    story.applyParaFormat(Range(Caret{0, 0}, story.end()), lock);
    // Two frames of different heights, started at different y positions: the
    // point of a baseline grid is that the two still line up.
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 37, 200, 300),
                                      box(QStringLiteral("f2"), 250, 61, 200, 300)};
    LayoutOptions options = plain();
    options.baselineSpacing = 14.0;
    options.baselineStart = 30.0;
    const Result result = layout(story, frames, options);

    QVERIFY(result.lineCount > 4);
    for (const Line *line : result.allLines()) {
        const double steps = (line->baseline - 30.0) / 14.0;
        QVERIFY2(qAbs(steps - qRound(steps)) < 1e-6,
                 qPrintable(QStringLiteral("baseline %1 is off the grid").arg(line->baseline)));
    }
}

void TestText::spaceBeforeIsSuppressedAtTheTopOfAFrame()
{
    Story story = Story::fromPlainText(QStringLiteral("s1"), QStringLiteral("A heading"));
    story.paragraphs[0].style = QStringLiteral("Heading 1"); // 14pt of space before
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 100, 300, 200)};

    const Result suppressed = layout(story, frames, plain());
    const double top = suppressed.frames.at(0).lines.at(0).top;
    QVERIFY2(qAbs(top - 100.0) < 0.01, qPrintable(QString::number(top)));

    // X9's option to stop suppressing it.
    ParaFormat keep;
    keep.spaceBeforeAtFrameStart = true;
    story.applyParaFormat(Range(Caret{0, 0}, Caret{0, 0}), keep);
    const Result kept = layout(story, frames, plain());
    QVERIFY(qAbs(kept.frames.at(0).lines.at(0).top - 114.0) < 0.01);
}

void TestText::sameStyleSpacingCanBeSuppressed()
{
    // Two Heading 2 paragraphs in a row. The style sets 12pt before and 5pt
    // after, and X9's first spacing option drops the gap between two of the
    // same style.
    Story story = Story::fromPlainText(QStringLiteral("s1"), QStringLiteral("One\nTwo"));
    for (Paragraph &paragraph : story.paragraphs)
        paragraph.style = QStringLiteral("Heading 2");
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 300, 300)};

    const Result tight = layout(story, frames, plain());
    QCOMPARE(tight.frames.at(0).lines.size(), 2);
    const double gap = tight.frames.at(0).lines.at(1).top
        - (tight.frames.at(0).lines.at(0).top + tight.frames.at(0).lines.at(0).height);

    // Switch the suppression off and the gap appears.
    ParaFormat allow;
    allow.suppressSpaceSameStyle = false;
    story.applyParaFormat(Range(Caret{0, 0}, story.end()), allow);
    const Result loose = layout(story, frames, plain());
    const double loosened = loose.frames.at(0).lines.at(1).top
        - (loose.frames.at(0).lines.at(0).top + loose.frames.at(0).lines.at(0).height);
    QVERIFY2(loosened > gap + 5.0,
             qPrintable(QStringLiteral("gap %1 should grow past %2").arg(loosened).arg(gap)));
}

void TestText::spacingCanBeCombinedRatherThanOverlapped()
{
    // Body has 6pt after; Heading 3 has 10pt before. By default the larger of
    // the two wins; X9's third spacing option adds them instead.
    Story story = Story::fromPlainText(QStringLiteral("s1"), QStringLiteral("Body text\nHeading"));
    story.paragraphs[0].style = QStringLiteral("Body");
    story.paragraphs[1].style = QStringLiteral("Heading 3");
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 300, 300)};

    const Result larger = layout(story, frames, plain());
    const double overlapped = larger.frames.at(0).lines.at(1).top
        - larger.frames.at(0).lines.at(0).top;

    ParaFormat combine;
    combine.combineSpacing = true;
    story.applyParaFormat(Range(Caret{1, 0}, Caret{1, 0}), combine);
    const Result added = layout(story, frames, plain());
    const double combined = added.frames.at(0).lines.at(1).top
        - added.frames.at(0).lines.at(0).top;
    QVERIFY2(qAbs(combined - overlapped - 6.0) < 0.01,
             qPrintable(QStringLiteral("%1 vs %2").arg(combined).arg(overlapped)));
}

void TestText::keepTogetherMovesTheWholeParagraph()
{
    // A short paragraph followed by one marked keep-together, in a frame with
    // room for the first and only part of the second.
    Story story = Story::fromPlainText(QStringLiteral("s1"),
                                       QStringLiteral("First paragraph.\n")
                                           + Placeholder::text(1, 4, 3));
    for (Paragraph &paragraph : story.paragraphs)
        paragraph.style = QStringLiteral("Body");

    QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 200, 60),
                                box(QStringLiteral("f2"), 300, 0, 200, 400)};
    const Result spilled = layout(story, frames, plain());
    QVERIFY(spilled.frames.at(0).lines.size() > 1);

    ParaFormat keep;
    keep.keepTogether = true;
    story.applyParaFormat(Range(Caret{1, 0}, Caret{1, 0}), keep);
    const Result kept = layout(story, frames, plain());
    // The whole of the second paragraph went to the second frame, so the first
    // frame holds the first paragraph alone.
    for (const Line &line : kept.frames.at(0).lines)
        QCOMPARE(line.paragraph, 0);
    QCOMPARE(kept.frames.at(1).lines.at(0).paragraph, 1);
    QCOMPARE(kept.frames.at(1).lines.at(0).start, 0);
}

void TestText::listsGetMarkersAndNumberInOrder()
{
    Story story = Story::fromPlainText(QStringLiteral("s1"),
                                       QStringLiteral("One\nTwo\nThree\nFour"));
    for (Paragraph &paragraph : story.paragraphs)
        paragraph.style = QStringLiteral("Numbered List");
    // Two frames, so the numbering has to carry across the break.
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 200, 40),
                                      box(QStringLiteral("f2"), 300, 0, 200, 200)};
    const Result result = layout(story, frames, plain());

    QStringList markers;
    for (const Line *line : result.allLines())
        if (!line->marker.isEmpty())
            markers << line->marker;
    QCOMPARE(markers, QStringList({QStringLiteral("1."), QStringLiteral("2."),
                                   QStringLiteral("3."), QStringLiteral("4.")}));

    // And a bulleted list gets the bullet, at the level's own indent.
    Story bullets = story;
    for (Paragraph &paragraph : bullets.paragraphs)
        paragraph.style = QStringLiteral("Bulleted List");
    const Result dotted = layout(bullets, frames, plain());
    const Line *firstLine = dotted.allLines().first();
    QCOMPARE(firstLine->marker, QString(QChar(0x2022)));
    QCOMPARE(firstLine->markerX, 0.0);
    QCOMPARE(firstLine->x, 18.0); // the level's text indent
}

void TestText::aTextWrapObstacleNarrowsTheLines()
{
    const Story story = bodyStory(2);
    // Tall enough that both layouts fit, so the line count is a fact about
    // the wrap and not about where the frame ran out.
    QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 300, 460)};
    const Result clear = layout(story, frames, plain());
    QVERIFY(!clear.overflows);

    // A square wrap over the right-hand half of the top of the frame.
    Obstacle obstacle;
    QPainterPath path;
    path.addRect(QRectF(150, 0, 150, 60));
    obstacle.outline = path;
    obstacle.mode = WrapMode::Square;
    obstacle.insetLeft = 6;
    frames[0].obstacles.append(obstacle);
    const Result wrapped = layout(story, frames, plain());

    QVERIFY(!wrapped.overflows);
    QVERIFY(wrapped.lineCount > clear.lineCount); // the same words need more lines
    for (const Line &line : wrapped.frames.at(0).lines) {
        if (line.top >= 60)
            continue;
        QVERIFY2(line.x + line.width <= 144.0 + 0.01,
                 qPrintable(QStringLiteral("line at %1 reaches %2")
                                .arg(line.top)
                                .arg(line.x + line.width)));
    }
    // Below the obstacle the full width is available again.
    bool fullWidthBelow = false;
    for (const Line &line : wrapped.frames.at(0).lines)
        if (line.top >= 60 && line.x + line.width > 200)
            fullWidthBelow = true;
    QVERIFY(fullWidthBelow);
}

void TestText::aJumpWrapPushesTextBelowTheObject()
{
    const Story story = bodyStory(1);
    QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 300, 400)};
    Obstacle obstacle;
    QPainterPath path;
    path.addRect(QRectF(100, 0, 100, 80));
    obstacle.outline = path;
    obstacle.mode = WrapMode::Jump;
    frames[0].obstacles.append(obstacle);

    const Result result = layout(story, frames, plain());
    QVERIFY(!result.frames.at(0).lines.isEmpty());
    for (const Line &line : result.frames.at(0).lines)
        QVERIFY2(line.top >= 80.0 - 0.01,
                 qPrintable(QStringLiteral("a line sits at %1, inside the jump")
                                .arg(line.top)));
}

void TestText::anExplicitFrameBreakMovesToTheNextFrame()
{
    Story story = Story::fromPlainText(QStringLiteral("s1"),
                                       QStringLiteral("before") + QString(frameBreak())
                                           + QStringLiteral("after"));
    story.paragraphs[0].style = QStringLiteral("Body");
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 300, 300),
                                      box(QStringLiteral("f2"), 400, 0, 300, 300)};
    const Result result = layout(story, frames, plain());

    QCOMPARE(result.frames.at(0).lines.size(), 1);
    QCOMPARE(result.frames.at(0).lines.at(0).items.first().text, QStringLiteral("before"));
    QCOMPARE(result.frames.at(1).lines.size(), 1);
    QCOMPARE(result.frames.at(1).lines.at(0).items.first().text, QStringLiteral("after"));
    QVERIFY(!result.overflows);
}

void TestText::pageBreakBeforeStartsTheParagraphOnANewPage()
{
    // §11.3's paragraph property, and not the story's break character: nothing
    // is inserted into the text, and what breaks is "before this paragraph"
    // wherever the text around it has since moved to (JAN-969).
    Story story = Story::fromPlainText(QStringLiteral("s1"), QStringLiteral("before\nafter"));
    for (Paragraph &paragraph : story.paragraphs)
        paragraph.style = QStringLiteral("Body");
    // Two frames on page 0 and one on page 1. The second frame is what tells a
    // page break from a frame break: a page break is satisfied only by a frame
    // on another page, so f2 has to be skipped rather than filled.
    QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 300, 300),
                                box(QStringLiteral("f2"), 400, 0, 300, 300),
                                box(QStringLiteral("f3"), 0, 400, 300, 300)};
    frames[2].page = 1;

    // Both paragraphs sit in the first frame until the property is set.
    QCOMPARE(layout(story, frames, plain()).frames.at(0).lines.size(), 2);

    ParaFormat breakBefore;
    breakBefore.pageBreakBefore = true;
    story.applyParaFormat(Range(Caret{1, 0}, Caret{1, 0}), breakBefore);

    const Result split = layout(story, frames, plain());
    QCOMPARE(split.frames.at(0).lines.size(), 1);
    QCOMPARE(split.frames.at(0).lines.at(0).items.first().text, QStringLiteral("before"));
    QVERIFY(split.frames.at(1).lines.isEmpty());
    QCOMPARE(split.frames.at(2).lines.size(), 1);
    QCOMPARE(split.frames.at(2).lines.at(0).items.first().text, QStringLiteral("after"));
    QVERIFY(!split.overflows);

    // A paragraph that already starts a page does not break again. Without
    // that, the first paragraph of a story would skip the page it was asked to
    // begin, and then every page after it, and the story would lay nowhere.
    story.applyParaFormat(Range(Caret{0, 0}, Caret{0, 0}), breakBefore);
    const Result both = layout(story, frames, plain());
    QCOMPARE(both.frames.at(0).lines.size(), 1);
    QCOMPARE(both.frames.at(0).lines.at(0).items.first().text, QStringLiteral("before"));
    QCOMPARE(both.frames.at(2).lines.size(), 1);
    QVERIFY(!both.overflows);
}

void TestText::autofitShrinksUntilItFits()
{
    const Story story = bodyStory(6);
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 200, 120)};
    QVERIFY(layout(story, frames, plain()).overflows);

    const double scale = fitScale(story, frames, plain(), Autofit::ShrinkOnOverflow);
    QVERIFY2(scale < 1.0, qPrintable(QString::number(scale)));
    QVERIFY(scale >= 0.25);
    LayoutOptions fitted = plain();
    fitted.scale = scale;
    QVERIFY(!layout(story, frames, fitted).overflows);

    // Shrink-on-overflow never grows text that already fits.
    const QVector<FrameBox> roomy = {box(QStringLiteral("f1"), 0, 0, 400, 2000)};
    QCOMPARE(fitScale(story, roomy, plain(), Autofit::ShrinkOnOverflow), 1.0);
    // Autofit does.
    QVERIFY(fitScale(story, roomy, plain(), Autofit::Autofit) > 1.0);
}

void TestText::theSameInputsGiveTheSameLineBreaks()
{
    const Story story = bodyStory(5);
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 220, 200),
                                      box(QStringLiteral("f2"), 300, 0, 180, 200, 2)};
    LayoutOptions options = plain();
    options.hyphenators.insert(QStringLiteral("en_GB"), &m_hyphenator);

    const Result first = layout(story, frames, options);
    const Result second = layout(story, frames, options);
    QCOMPARE(first.lineCount, second.lineCount);
    const QVector<const Line *> a = first.allLines();
    const QVector<const Line *> b = second.allLines();
    for (int i = 0; i < a.size(); ++i) {
        QCOMPARE(a.at(i)->paragraph, b.at(i)->paragraph);
        QCOMPARE(a.at(i)->start, b.at(i)->start);
        QCOMPARE(a.at(i)->length, b.at(i)->length);
        QCOMPARE(a.at(i)->baseline, b.at(i)->baseline);
    }
}

void TestText::aHundredPageBookFlowsWithoutDriftOnReopen()
{
    // The phase's own acceptance test, at the model level: a long story, a
    // frame on every page of a hundred-page book, hyphenation on, and the
    // same line breaks after a save and a load.
    Story story = Story::fromPlainText(QStringLiteral("book"), Placeholder::text(220, 5, 0));
    for (Paragraph &paragraph : story.paragraphs)
        paragraph.style = QStringLiteral("Body");
    ParaFormat body;
    body.hyphenate = true;
    body.align = Align::Justify;
    story.applyParaFormat(Range(story.begin(), story.end()), body);

    QVector<FrameBox> frames;
    for (int page = 0; page < 100; ++page) {
        FrameBox frame = box(QStringLiteral("f%1").arg(page), 56, 56, 483, 729);
        frame.page = page;
        story.addFrame(frame.id);
        frames.append(frame);
    }

    LayoutOptions options = plain();
    options.hyphenators.insert(QStringLiteral("en_GB"), &m_latin);

    QElapsedTimer timer;
    timer.start();
    const Result before = layout(story, frames, options);
    const qint64 elapsed = timer.elapsed();

    QVERIFY(!before.overflows);
    QVERIFY(before.lineCount > 1000);
    // It has to run across pages, not sit in the first few.
    int used = 0;
    for (const FrameResult &frame : before.frames)
        if (!frame.lines.isEmpty())
            ++used;
    QVERIFY2(used > 20, qPrintable(QStringLiteral("only %1 frames used").arg(used)));
    int hyphenated = 0;
    for (const Line *line : before.allLines())
        if (line->hyphenated)
            ++hyphenated;
    QVERIFY2(hyphenated > 20, qPrintable(QStringLiteral("%1 hyphens").arg(hyphenated)));
    QVERIFY2(elapsed < 20000, qPrintable(QStringLiteral("%1 ms").arg(elapsed)));

    // Save, load, lay out again: not one line may move.
    const Story reopened = Story::fromJson(story.toJson());
    const Result after = layout(reopened, frames, options);
    QCOMPARE(after.lineCount, before.lineCount);
    QCOMPARE(after.frames.size(), before.frames.size());
    const QVector<const Line *> a = before.allLines();
    const QVector<const Line *> b = after.allLines();
    for (int i = 0; i < a.size(); ++i) {
        QCOMPARE(b.at(i)->paragraph, a.at(i)->paragraph);
        QCOMPARE(b.at(i)->start, a.at(i)->start);
        QCOMPARE(b.at(i)->length, a.at(i)->length);
        QCOMPARE(b.at(i)->baseline, a.at(i)->baseline);
        QCOMPARE(b.at(i)->hyphenated, a.at(i)->hyphenated);
    }
    for (int i = 0; i < before.frames.size(); ++i) {
        QCOMPARE(after.frames.at(i).from, before.frames.at(i).from);
        QCOMPARE(after.frames.at(i).to, before.frames.at(i).to);
    }
}

// ----------------------------------------------------- carets and geometry ---

void TestText::theCaretRectFollowsTheText()
{
    const Story story = Story::fromPlainText(QStringLiteral("s1"),
                                             QStringLiteral("one two three four"));
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 10, 20, 300, 100)};
    const Result result = layout(story, frames, plain());

    QString frameId;
    const QRectF atStart = caretRect(result, Caret{0, 0}, &frameId);
    QCOMPARE(frameId, QStringLiteral("f1"));
    QCOMPARE(atStart.left(), 10.0);
    const QRectF midway = caretRect(result, Caret{0, 8}, nullptr);
    QVERIFY(midway.left() > atStart.left());
    const QRectF atEnd = caretRect(result, story.end(), nullptr);
    QVERIFY(atEnd.left() > midway.left());
    QVERIFY(atStart.height() > 1.0);
}

void TestText::clickingInTheTextFindsThePosition()
{
    const Story story = Story::fromPlainText(QStringLiteral("s1"),
                                             QStringLiteral("one two three four five"));
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 45, 200)};
    const Result result = layout(story, frames, plain());
    QVERIFY(result.frames.at(0).lines.size() > 2);

    // Clicking where the caret is drawn gives the position back.
    for (int offset : {0, 4, 8, 14}) {
        const QRectF rect = caretRect(result, Caret{0, offset});
        if (rect.isEmpty())
            continue;
        const Caret back = caretAt(result, QStringLiteral("f1"),
                                   QPointF(rect.left() + 0.1, rect.center().y()));
        QCOMPARE(back.paragraph, 0);
        QVERIFY2(qAbs(back.offset - offset) <= 1,
                 qPrintable(QStringLiteral("clicked %1, got %2").arg(offset).arg(back.offset)));
    }

    // Far to the left of the first line is the start; far below is the end.
    QCOMPARE(caretAt(result, QStringLiteral("f1"), QPointF(-50, 1)), (Caret{0, 0}));
    const Caret bottom = caretAt(result, QStringLiteral("f1"), QPointF(500, 500));
    QCOMPARE(bottom.offset, story.paragraphs.at(0).length());
}

void TestText::theDownArrowCrossesAFrameBoundary()
{
    const Story story = bodyStory(3);
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 200, 40),
                                      box(QStringLiteral("f2"), 300, 0, 200, 200)};
    const Result result = layout(story, frames, plain());
    QVERIFY(!result.frames.at(0).lines.isEmpty());
    QVERIFY(!result.frames.at(1).lines.isEmpty());

    const Line &lastOfFirst = result.frames.at(0).lines.last();
    const Caret from{lastOfFirst.paragraph, lastOfFirst.start};
    const Caret down = caretLineStep(result, from, 1);
    QString frameId;
    QVERIFY(lineFor(result, down, &frameId) != nullptr);
    QCOMPARE(frameId, QStringLiteral("f2"));

    // And back up again lands in the first frame. The step starts from the
    // middle of the second frame's first line rather than from its very
    // start: the caret at a soft line break is one position that belongs to
    // the end of one line and the start of the next, and which of the two it
    // is drawn on is not something this function decides.
    const Line &firstOfSecond = result.frames.at(1).lines.at(0);
    QVERIFY(firstOfSecond.length > 2);
    const Caret inside{firstOfSecond.paragraph, firstOfSecond.start + firstOfSecond.length / 2};
    QString upFrame;
    const Caret up = caretLineStep(result, inside, -1);
    QVERIFY(lineFor(result, up, &upFrame) != nullptr);
    QCOMPARE(upFrame, QStringLiteral("f1"));
}

void TestText::selectionRectanglesCoverTheSelectedRange()
{
    const Story story = bodyStory(1);
    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 150, 300)};
    const Result result = layout(story, frames, plain());
    QVERIFY(result.lineCount > 2);

    QVERIFY(selectionRects(result, Range(Caret{0, 0}, Caret{0, 0})).isEmpty());
    const QVector<QRectF> few = selectionRects(result, Range(Caret{0, 0}, Caret{0, 10}));
    QCOMPARE(few.size(), 1);
    QVERIFY(few.first().width() > 1.0);

    const QVector<QRectF> whole = selectionRects(result, Range(story.begin(), story.end()));
    QCOMPARE(whole.size(), result.lineCount);
}

// ------------------------------------------- find, placeholder, paths, fonts ---

void TestText::findWalksTheStoryAndWraps()
{
    const Story story = Story::fromPlainText(QStringLiteral("s1"),
                                             QStringLiteral("alpha beta\ngamma beta delta"));
    Find::Options options;
    options.what = QStringLiteral("beta");

    const Find::Match first = Find::find(story, options, story.begin());
    QVERIFY(first.found);
    QCOMPARE(first.range.from, (Caret{0, 6}));
    QCOMPARE(first.text, QStringLiteral("beta"));

    const Find::Match second = Find::find(story, options, first.range.to);
    QVERIFY(second.found);
    QCOMPARE(second.range.from, (Caret{1, 6}));

    // Past the last one it wraps round to the first.
    const Find::Match wrapped = Find::find(story, options, story.end());
    QVERIFY(wrapped.found);
    QCOMPARE(wrapped.range.from, (Caret{0, 6}));

    options.wrap = false;
    QVERIFY(!Find::find(story, options, story.end()).found);

    options.wrap = true;
    options.backwards = true;
    const Find::Match back = Find::find(story, options, story.end());
    QVERIFY(back.found);
    QCOMPARE(back.range.from, (Caret{1, 6}));
}

void TestText::wholeWordAndCaseAreHonoured()
{
    const Story story = Story::fromPlainText(QStringLiteral("s1"),
                                             QStringLiteral("Cat cats CAT concatenate"));
    Find::Options options;
    options.what = QStringLiteral("cat");
    QCOMPARE(Find::all(story, options).size(), 4);

    options.matchCase = true;
    QCOMPARE(Find::all(story, options).size(), 2); // "cats" and "concatenate"

    options.matchCase = false;
    options.wholeWord = true;
    QCOMPARE(Find::all(story, options).size(), 2); // "Cat" and "CAT"

    options.wholeWord = false;
    options.regularExpression = true;
    options.what = QStringLiteral("c[aA]ts?");
    // "Cat", "cats", "CAT" and the "cat" inside "concatenate".
    QCOMPARE(Find::all(story, options).size(), 4);
    options.matchCase = true;
    QCOMPARE(Find::all(story, options).size(), 2); // "cats" and "concatenate"
}

void TestText::replaceAllReplacesEveryMatch()
{
    Story story = Story::fromPlainText(QStringLiteral("s1"),
                                       QStringLiteral("red car, red bus\nred bike"));
    // Formatting on one of the words, to prove the replacement inherits it.
    CharFormat bold;
    bold.bold = true;
    story.applyCharFormat(Range(Caret{0, 0}, Caret{0, 3}), bold);

    Find::Options options;
    options.what = QStringLiteral("red");
    QCOMPARE(Find::replaceAll(story, options, QStringLiteral("blue")), 3);
    QCOMPARE(story.plainText(), QStringLiteral("blue car, blue bus\nblue bike"));
    QVERIFY(story.paragraphs.at(0).formatAt(0).bold.value_or(false));
    QVERIFY(!story.paragraphs.at(0).formatAt(12).bold.value_or(false));
    QCOMPARE(Find::all(story, options).size(), 0);
}

void TestText::placeholderTextFillsAFrameAndVariesPerObject()
{
    QCOMPARE(Placeholder::sentences().size(), 10);
    const QString three = Placeholder::text(3, 4, 0);
    QCOMPARE(three.count(QLatin1Char('\n')), 2);

    // A taller frame gets more copy.
    const QString shortFrame = Placeholder::forFrame(100, 11, 1.2, 1, QStringLiteral("a1"));
    const QString tallFrame = Placeholder::forFrame(700, 11, 1.2, 1, QStringLiteral("a1"));
    QVERIFY(tallFrame.size() > shortFrame.size());

    // Two frames on a page read differently, which is the salt's whole job.
    const QString other = Placeholder::forFrame(700, 11, 1.2, 1, QStringLiteral("b2"));
    QVERIFY(other != tallFrame);

    // And it flows: the generated text is paragraphs, not one blob.
    const Story story = Story::fromPlainText(QStringLiteral("s1"), tallFrame);
    QVERIFY(story.paragraphCount() > 3);
}

void TestText::theCurveSliderBendsTheTextRoundACircleSizedToIt()
{
    // JAN-1081. The arc is as long as the text, whatever the bend, and its
    // middle is the top of the circle going up and the bottom going down.
    const double length = 2 * M_PI * 50; // a radius of 50 at full bend
    for (int curve : {1, 25, 50, 100, -1, -25, -50, -100}) {
        QRectF ink;
        const QPainterPath arc = arcPath(curve, length, 10, 3, QPointF(0, 0), &ink);
        QVERIFY2(qAbs(arc.length() - length) < length * 0.005, qPrintable(QString::number(curve)));
        const QPointF start = arc.pointAtPercent(0), middle = arc.pointAtPercent(0.5);
        if (curve > 0)
            QVERIFY(middle.y() < start.y() - 1e-6);
        else
            QVERIFY(middle.y() > start.y() + 1e-6);
        // The room is centred where it was asked to be, and holds the line.
        QVERIFY(qAbs(ink.center().x()) < 1e-6 && qAbs(ink.center().y()) < 1e-6);
        QVERIFY(ink.contains(arc.boundingRect()));
    }
    // All the way round, the ends meet and the circle is the text's.
    const QPainterPath full = arcPath(100, length, 10, 3, QPointF(0, 0));
    QVERIFY(QLineF(full.pointAtPercent(0), full.pointAtPercent(1)).length() < 0.5);
    QVERIFY(qAbs(full.boundingRect().width() - 100) < 0.5);
    // Half way, a semicircle: as wide as the circle and half as tall.
    const QRectF half = arcPath(50, length, 10, 3, QPointF(0, 0)).boundingRect();
    QVERIFY(qAbs(half.width() - 200) < 0.5 && qAbs(half.height() - 100) < 0.5);
    // A little bend is nearly flat, so the slider leaves 0 without a jump.
    const QRectF slight = arcPath(1, length, 10, 3, QPointF(0, 0)).boundingRect();
    QVERIFY(qAbs(slight.width() - length) < 1.0 && slight.height() < 5.0);

    // On an artistic text object: the type keeps its size, the text is
    // centred on the arc whatever its alignment, and the box hugs the bend
    // about the same middle.
    QScopedPointer<Doc::Publication> p(Doc::Publication::createDefault());
    const QString id = p->addTextFrame(QRectF(100, 100, 300, 60), Doc::ObjectType::ArtisticText);
    Story words = *p->storyForFrame(id);
    words.insert(words.begin(), QStringLiteral("BENT ROUND"));
    CharFormat size;
    size.size = 30.0;
    words.applyCharFormat(Range(words.begin(), words.end()), size);
    p->setStory(words);
    const QString storyId = p->object(id)->storyId;
    p->hugArtisticText(storyId);
    const QPointF centre = p->object(id)->box.center();

    for (int curve : {40, -40, 100, -100}) {
        Doc::PageObject bent = *p->object(id);
        bent.path.kind = PathKind::Arc;
        bent.path.curve = curve;
        p->updateObject(bent);
        p->hugArtisticText(storyId);
        const Doc::PageObject *o = p->object(id);
        QVERIFY(qAbs(o->box.center().x() - centre.x()) < 0.01);
        const PathLayout laid = p->pathTextLayout(*o);
        QCOMPARE(laid.glyphs.size(), 10);
        QVERIFY(!laid.overflows);
        // As long as the text, to Qt's measure of a curve's length.
        QVERIFY(qAbs(laid.usedLength - laid.pathLength) < laid.pathLength * 0.005);
        for (const PlacedGlyph &glyph : laid.glyphs)
            QCOMPARE(glyph.format.size, 30.0);
        // The box is the bent text's room.
        QVERIFY(qAbs(laid.ink.width() - o->box.width()) < 0.01);
        QVERIFY(qAbs(laid.ink.height() - o->box.height()) < 0.01);
        // The middle of the text is at the top of the arch, or the foot of
        // the dip: "BENT ROUND"'s space, turned least.
        const PlacedGlyph &first = laid.glyphs.first();
        const PlacedGlyph &mid = laid.glyphs.at(4);
        if (curve > 0)
            QVERIFY(mid.position.y() < first.position.y());
        else
            QVERIFY(mid.position.y() > first.position.y());
        QVERIFY2(qAbs(std::remainder(mid.angle, 360.0)) < 30.0, qPrintable(QString::number(mid.angle)));
    }
    // Full circle: as tall as it is wide.
    QVERIFY(qAbs(p->object(id)->box.width() - p->object(id)->box.height()) < 1.0);

    // Saved, it is the same arc.
    const Doc::PathSettings back = Doc::PathSettings::fromJson(p->object(id)->path.toJson());
    QCOMPARE(back.kind, PathKind::Arc);
    QCOMPARE(back.curve, -100);
    QCOMPARE(Doc::PathSettings::fromJson(QJsonObject{{QStringLiteral("kind"), QStringLiteral("arc")},
                                                     {QStringLiteral("curve"), 250}})
                 .curve,
             100);
}

void TestText::textOnAPathPlacesEveryCharacter()
{
    const QPainterPath path = pathFor(PathKind::TopCircle, QRectF(0, 0, 200, 200));
    QVERIFY(!path.isEmpty());
    QVERIFY(path.length() > 200);

    const QString text = QStringLiteral("CURVED");
    QVector<double> widths;
    QVector<ResolvedChar> formats;
    for (int i = 0; i < text.size(); ++i) {
        widths.append(12.0);
        formats.append(ResolvedChar());
    }

    const PathLayout layout = layoutOnPath(path, text, widths, formats, Align::Left, PathFit::None);
    QCOMPARE(layout.glyphs.size(), text.size());
    for (int i = 0; i < layout.glyphs.size(); ++i)
        QCOMPARE(layout.glyphs.at(i).text, text.mid(i, 1));
    // Round the top of a circle read left to right, x rises and the turn
    // changes from one letter to the next.
    QVERIFY(layout.glyphs.last().position.x() > layout.glyphs.first().position.x());
    QVERIFY(qAbs(layout.glyphs.first().angle - layout.glyphs.last().angle) > 20.0);
    QVERIFY(!layout.overflows);

    // A straight path is the flat case, and the None kind gives one too so
    // that taking the path off keeps the text (`X5` p. 118).
    const QPainterPath straight = pathFor(PathKind::Straight, QRectF(0, 0, 300, 40));
    const PathLayout flat =
        layoutOnPath(straight, text, widths, formats, Align::Left, PathFit::None);
    for (const PlacedGlyph &glyph : flat.glyphs)
        QCOMPARE(glyph.angle, 0.0);
}

void TestText::fitToPathScalesTheTypeToTheCurve()
{
    const QPainterPath path = pathFor(PathKind::Straight, QRectF(0, 0, 240, 20));
    const QString text = QStringLiteral("ABCD");
    const QVector<double> widths = {20, 20, 20, 20}; // 80 points of text on 240 of path
    QVector<ResolvedChar> formats;
    for (int i = 0; i < text.size(); ++i)
        formats.append(ResolvedChar());

    const PathLayout fitted =
        layoutOnPath(path, text, widths, formats, Align::Left, PathFit::FitToPath);
    QVERIFY(qAbs(fitted.scale - 3.0) < 0.01);
    QVERIFY(qAbs(fitted.usedLength - 240.0) < 0.01);
    QCOMPARE(fitted.glyphs.first().format.size, 12.0 * 3.0);

    const PathLayout stretched =
        layoutOnPath(path, text, widths, formats, Align::Left, PathFit::StretchToPath);
    QCOMPARE(stretched.scale, 1.0);
    QVERIFY(stretched.extraSpacing > 0);
    QVERIFY(qAbs(stretched.usedLength - 240.0) < 0.01);
}

// ------------------------------------------------ the glyph outline (§9.9) ---
// Convert to Curves on text is the one conversion that has to *make* an
// outline rather than find one, so these drive the real font: what they assert
// is what any reasonable typeface has to be true of — a letter has ink in it, a
// closed letter has a hole, and the outline sits where the laid-out word did —
// and not a node count that would change with the font the box has installed.

void TestText::theGlyphOutlineIsTheLettersAndTheirCounters()
{
    Story story = Story::fromPlainText(QStringLiteral("s1"), QStringLiteral("o"));
    CharFormat big;
    big.size = 96.0;
    story.applyCharFormat(Range(story.begin(), story.end()), big);
    story.addFrame(QStringLiteral("f1"));

    const Result flow = layout(story, {box(QStringLiteral("f1"), 10, 20, 300, 160)}, plain());
    QCOMPARE(flow.lineCount, 1);
    const Line &line = flow.frames.first().lines.first();
    const QPainterPath glyphs = glyphOutline(flow);
    QVERIFY(!glyphs.isEmpty());

    // The letter is ink where the line said the word was: inside the line's own
    // box, with its baseline where the line's baseline is. A quarter of a point
    // of slack, not none — the outline is the font's own curve and its extremes
    // are not on a round number.
    const QRectF ink = glyphs.boundingRect();
    QVERIFY2(line.rect().adjusted(-0.25, -0.25, 0.25, 0.25).contains(ink),
             qPrintable(QStringLiteral("outline %1,%2 %3×%4 is not inside line %5,%6 %7×%8")
                            .arg(ink.x()).arg(ink.y()).arg(ink.width()).arg(ink.height())
                            .arg(line.rect().x()).arg(line.rect().y())
                            .arg(line.rect().width()).arg(line.rect().height())));
    QVERIFY(qAbs(ink.bottom() - line.baseline) < 2.0);
    // An `o` is as wide as it is told to be, give or take the side bearings,
    // and never wider than the advance the layout measured.
    QVERIFY(ink.width() > 20.0);
    QVERIFY(ink.width() <= line.items.first().width + 0.25);

    // And it is a letter rather than a blob: the counter is a hole, which is
    // what the winding fill rule is set for.
    QCOMPARE(glyphs.fillRule(), Qt::WindingFill);
    QVERIFY(glyphs.contains(QPointF(ink.left() + 2, ink.center().y())));
    QVERIFY2(!glyphs.contains(ink.center()),
             "the middle of an `o` is a hole, not ink");

    // A space has no outline, so a line of them has none either — nothing to
    // convert, rather than an empty rectangle where the words were.
    Story spaces = Story::fromPlainText(QStringLiteral("s2"), QStringLiteral("   "));
    spaces.addFrame(QStringLiteral("f1"));
    const Result blank = layout(spaces, {box(QStringLiteral("f1"), 0, 0, 300, 60)}, plain());
    QVERIFY(glyphOutline(blank).isEmpty());
}

void TestText::convertToCurvesOutlinesTheWordsAndTakesTheStoryWithThem()
{
    QScopedPointer<Doc::Publication> p(Doc::Publication::createDefault());
    const QString id =
        p->addTextFrame(QRectF(40, 60, 240, 90), Doc::ObjectType::ArtisticText);
    const QString storyId = p->storyIdForFrame(id);
    QVERIFY(!storyId.isEmpty());

    Story words = *p->storyForFrame(id);
    words.insert(words.begin(), QStringLiteral("Bob"));
    CharFormat red;
    red.size = 48.0;
    red.colour = Ink::Colour::rgb8(200, 30, 30);
    words.applyCharFormat(Range(words.begin(), words.end()), red);
    p->setStory(words);

    // Where the ink is before the conversion, in page coordinates, so that
    // "the words did not move" is an assertion and not a hope.
    const QRectF before = glyphOutline(p->layoutFor(storyId), id).boundingRect();
    QVERIFY(!before.isNull());

    QVERIFY(p->convertTextToCurves(id));
    const Doc::PageObject *o = p->object(id);
    QVERIFY(o);
    QCOMPARE(o->type, Doc::ObjectType::Curves);
    QVERIFY(o->storyId.isEmpty());
    QVERIFY(o->curve.nodeCount() > 12); // three letters' worth of nodes, at least
    QCOMPARE(o->curve.fillRule, Qt::WindingFill);
    // The letters are what was kept, so the curve is filled in their colour and
    // not in the frame's background.
    QCOMPARE(o->fill.type, Ink::FillType::Solid);
    QCOMPARE(o->fill.colour(), Ink::Colour::rgb8(200, 30, 30));

    const QRectF after = o->outline().boundingRect();
    QVERIFY2(qAbs(after.x() - before.x()) < 0.6 && qAbs(after.y() - before.y()) < 0.6
                 && qAbs(after.width() - before.width()) < 0.6
                 && qAbs(after.height() - before.height()) < 0.6,
             qPrintable(QStringLiteral("was %1,%2 %3×%4, now %5,%6 %7×%8")
                            .arg(before.x()).arg(before.y())
                            .arg(before.width()).arg(before.height())
                            .arg(after.x()).arg(after.y())
                            .arg(after.width()).arg(after.height())));
    // The counters came through as subpaths of their own, which is what makes
    // the curve a word rather than three blobs: `Bob` is three closed letters
    // with four holes between them in any ordinary face — `B` has two bowls —
    // and six is the floor that does not depend on which face that is.
    QVERIFY2(o->curve.subpaths.size() >= 6,
             qPrintable(QStringLiteral("only %1 subpaths").arg(o->curve.subpaths.size())));
    for (const Doc::Subpath &s : o->curve.subpaths)
        QVERIFY(s.closed);

    // The story went with the words: nothing is left holding a piece of
    // writing no frame shows.
    QVERIFY(!p->story(storyId));
    QVERIFY(!p->storyIds().contains(storyId));

    // Converting twice is not a thing, and neither is converting an empty
    // frame — there is no outline of no words.
    QVERIFY(!p->convertTextToCurves(id));
    const QString empty = p->addTextFrame(QRectF(0, 200, 120, 40));
    QString why;
    QVERIFY(!p->convertTextToCurves(empty, &why));
    QVERIFY(why.contains(QStringLiteral("no text")));
    // Nor is it the shape conversion wearing a different hat: that one still
    // refuses text on purpose, which is what JAN-663 is about.
    QVERIFY(!p->convertToCurves(empty));
}

void TestText::convertToCurvesRefusesRatherThanLoseOrDoubleTheWords()
{
    // More words than the frame shows. The overflow has no outline, and a
    // conversion that threw it away would be the overflow indicator switched
    // off — so it is a refusal with a sentence attached.
    QScopedPointer<Doc::Publication> p(Doc::Publication::createDefault());
    const QString small = p->addTextFrame(QRectF(10, 10, 60, 20));
    Story tooMuch = *p->storyForFrame(small);
    tooMuch.insert(tooMuch.begin(), Placeholder::text(2, 4, 0));
    p->setStory(tooMuch);
    QVERIFY(p->storyOverflows(p->storyIdForFrame(small)));

    QString why;
    QVERIFY(!p->convertTextToCurves(small, &why));
    QVERIFY2(why.contains(QStringLiteral("more text")), qPrintable(why));
    QCOMPARE(p->object(small)->type, Doc::ObjectType::TextFrame);
    // Nothing was touched on the way to saying no.
    QVERIFY(p->story(p->storyIdForFrame(small)));

    // One frame of a chain. Both frames show one piece of writing, and this
    // operation has one object to put the result in: outlining this frame's
    // share would leave its words on the page twice, as curves here and as
    // text reflowed into the frame that is left.
    const QString first = p->addTextFrame(QRectF(10, 60, 200, 40));
    const QString second = p->addTextFrame(QRectF(10, 120, 200, 40));
    QVERIFY(p->linkFrames(first, second));
    Story chained = *p->storyForFrame(first);
    chained.insert(chained.begin(), Placeholder::text(3, 5, 1));
    p->setStory(chained);
    QCOMPARE(p->storyForFrame(first)->frames.size(), 2);

    why.clear();
    QVERIFY(!p->convertTextToCurves(first, &why));
    QVERIFY2(why.contains(QStringLiteral("linked")), qPrintable(why));
    QCOMPARE(p->object(first)->type, Doc::ObjectType::TextFrame);
    QCOMPARE(p->storyForFrame(first)->frames.size(), 2);
}

namespace {
/** The ink of @a id's text in page coordinates. */
QRectF inkOf(Doc::Publication *p, const QString &id)
{
    return glyphOutline(p->layoutFor(p->object(id)->storyId), id).boundingRect();
}
bool sameRect(const QRectF &a, const QRectF &b, double within)
{
    return qAbs(a.x() - b.x()) < within && qAbs(a.y() - b.y()) < within
        && qAbs(a.width() - b.width()) < within && qAbs(a.height() - b.height()) < within;
}
QString rectText(const QRectF &r)
{
    return QStringLiteral("%1,%2 %3×%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
}
} // namespace

void TestText::convertArtisticTextToAFrameGivesItRoomForItsInset()
{
    // JAN-1070. Artistic text's box is exactly its text, so a frame made of it
    // without room for the frame's inset wrapped the line it had just shown.
    QScopedPointer<Doc::Publication> p(Doc::Publication::createDefault());
    const QString id = p->addTextFrame(QRectF(40, 60, 50, 20), Doc::ObjectType::ArtisticText);
    const QString storyId = p->storyIdForFrame(id);
    Story words = *p->storyForFrame(id);
    words.insert(words.begin(), QStringLiteral("A headline that fits on one line"));
    p->setStory(words);
    p->applyAutofit(storyId);
    QCOMPARE(p->layoutFor(storyId).frame(id)->lines.size(), 1);
    const QRectF box = p->object(id)->box;
    const QRectF ink = inkOf(p.data(), id);

    QVERIFY(p->convertTextObject(id, Doc::ObjectType::TextFrame));
    const Doc::PageObject *o = p->object(id);
    QCOMPARE(o->type, Doc::ObjectType::TextFrame);
    QCOMPARE(o->storyId, storyId);
    QCOMPARE(o->style.inset, 2.0);
    QVERIFY2(sameRect(o->box, box.adjusted(-2, -2, 2, 2), 0.01), qPrintable(rectText(o->box)));
    QCOMPARE(p->layoutFor(storyId).frame(id)->lines.size(), 1);
    QVERIFY(!p->storyOverflows(storyId));
    QVERIFY2(sameRect(inkOf(p.data(), id), ink, 0.6), qPrintable(rectText(inkOf(p.data(), id))));
    QCOMPARE(p->story(storyId)->plainText(), QStringLiteral("A headline that fits on one line"));

    QString why;
    QVERIFY(!p->convertTextObject(id, Doc::ObjectType::TextFrame, &why));
    QVERIFY2(why.contains(QStringLiteral("already")), qPrintable(why));
}

void TestText::convertAFrameToArtisticTextKeepsEachLineWhereItWas()
{
    // PhotoCraft's Convert to Point Text (`type_extra_cmds.rs` `to_point`):
    // artistic text does not wrap, so each wrap becomes a return in place of
    // the space it broke at, and what the frame could not show is dropped.
    QScopedPointer<Doc::Publication> p(Doc::Publication::createDefault());
    const QString id = p->addTextFrame(QRectF(40, 60, 160, 200));
    const QString storyId = p->storyIdForFrame(id);
    const QString sentence =
        QStringLiteral("The quick brown fox jumps over the lazy dog and keeps on running");
    Story words = *p->storyForFrame(id);
    words.insert(words.begin(), sentence + QStringLiteral("\nA second paragraph"));
    p->setStory(words);
    const QVector<Line> before = p->layoutFor(storyId).frame(id)->lines;
    QVERIFY2(before.size() >= 4, qPrintable(QString::number(before.size())));
    const QRectF ink = inkOf(p.data(), id);
    int wraps = 0;
    for (int i = 1; i < before.size(); ++i)
        wraps += before.at(i).paragraph == before.at(i - 1).paragraph ? 1 : 0;

    int dropped = -1;
    QVERIFY(p->convertTextObject(id, Doc::ObjectType::ArtisticText, nullptr, &dropped));
    QCOMPARE(dropped, 0);
    const Doc::PageObject *o = p->object(id);
    QCOMPARE(o->type, Doc::ObjectType::ArtisticText);
    QCOMPARE(o->storyId, storyId);
    QCOMPARE(o->style.inset, 0.0);
    const Story *after = p->story(storyId);
    QCOMPARE(after->paragraphCount(), 2);
    QCOMPARE(after->paragraphs.first().text.count(lineBreak()), wraps);
    // The words are the same words: each soft return stands where a space was.
    QString joined = after->plainText();
    joined.replace(lineBreak(), QLatin1Char(' '));
    QCOMPARE(joined, sentence + QStringLiteral("\nA second paragraph"));
    // Same lines, in the same places, in a box the size of the text.
    const QVector<Line> now = p->layoutFor(storyId).frame(id)->lines;
    QCOMPARE(now.size(), before.size());
    for (int i = 0; i < now.size(); ++i)
        QVERIFY2(qAbs(now.at(i).baseline - before.at(i).baseline) < 0.6,
                 qPrintable(QStringLiteral("line %1: %2 -> %3")
                                .arg(i).arg(before.at(i).baseline).arg(now.at(i).baseline)));
    QVERIFY2(sameRect(inkOf(p.data(), id), ink, 0.6),
             qPrintable(rectText(ink) + QStringLiteral(" -> ") + rectText(inkOf(p.data(), id))));
    QVERIFY(o->box.width() < 160 && o->box.height() < 200);

    // And back: the frame it becomes holds the same lines without wrapping
    // any of them again.
    QVERIFY(p->convertTextObject(id, Doc::ObjectType::TextFrame));
    QCOMPARE(p->layoutFor(storyId).frame(id)->lines.size(), before.size());
    QVERIFY(!p->storyOverflows(storyId));

    // Overflow is dropped, and counted.
    const QString small = p->addTextFrame(QRectF(300, 60, 120, 40));
    Story tooMuch = *p->storyForFrame(small);
    tooMuch.insert(tooMuch.begin(), Placeholder::text(2, 4, 0));
    p->setStory(tooMuch);
    QVERIFY(p->storyOverflows(p->storyIdForFrame(small)));
    const int shown = p->layoutFor(p->storyIdForFrame(small)).frame(small)->lines.size();
    QVERIFY(p->convertTextObject(small, Doc::ObjectType::ArtisticText, nullptr, &dropped));
    QVERIFY2(dropped > 0, qPrintable(QString::number(dropped)));
    QVERIFY(!p->storyOverflows(p->storyIdForFrame(small)));
    QCOMPARE(p->layoutFor(p->storyIdForFrame(small)).frame(small)->lines.size(), shown);

    // One frame of a chain is refused, and nothing changes.
    const QString first = p->addTextFrame(QRectF(10, 300, 200, 40));
    const QString second = p->addTextFrame(QRectF(10, 360, 200, 40));
    QVERIFY(p->linkFrames(first, second));
    QString why;
    QVERIFY(!p->convertTextObject(first, Doc::ObjectType::ArtisticText, &why));
    QVERIFY2(why.contains(QStringLiteral("linked")), qPrintable(why));
    QCOMPARE(p->object(first)->type, Doc::ObjectType::TextFrame);
}

void TestText::convertToCurvesFollowsThePathTheTextIsSetOn()
{
    QScopedPointer<Doc::Publication> p(Doc::Publication::createDefault());
    const QString id =
        p->addTextFrame(QRectF(0, 0, 200, 200), Doc::ObjectType::ArtisticText);
    Story words = *p->storyForFrame(id);
    words.insert(words.begin(), QStringLiteral("CURVED"));
    p->setStory(words);

    Doc::PageObject arched = *p->object(id);
    arched.path.kind = PathKind::TopCircle;
    // Fitted to the path, so the six letters run the whole way over the top of
    // the circle rather than clustering at its left-hand end.
    arched.path.fit = PathFit::FitToPath;
    p->updateObject(arched);
    const PathLayout laid = p->pathTextLayout(*p->object(id));
    QCOMPARE(laid.glyphs.size(), 6);

    QVERIFY(p->convertTextToCurves(id));
    const Doc::PageObject *o = p->object(id);
    QCOMPARE(o->type, Doc::ObjectType::Curves);
    QVERIFY(!o->path.isOn());

    // Round the top of a circle the letters are turned, so the outline fills
    // the box in both directions instead of being one 12pt line of type. That
    // is the difference between converting the text *on its path* and
    // converting the flow underneath it, which is what the object would look
    // like if this had gone through Text::layout() by mistake.
    const QRectF ink = o->outline().boundingRect();
    QVERIFY2(ink.width() > 150.0 && ink.height() > 60.0,
             qPrintable(QStringLiteral("outline is %1×%2").arg(ink.width()).arg(ink.height())));
}

// ------------------------------------------------ footnotes and endnotes ---

Story TestText::storyWithNotes(int paragraphs, const QVector<QPair<int, int>> &marks,
                               NoteKind kind, QStringList *ids)
{
    Story story = bodyStory(paragraphs, QStringLiteral("notes"));
    // Back to front, so that inserting a mark does not move the ones after it.
    for (int i = marks.size() - 1; i >= 0; --i) {
        Note note;
        note.kind = kind;
        Paragraph text;
        text.text = QStringLiteral("A note on the passage above, long enough to take a line.");
        note.paragraphs = {text};
        const Caret at = story.clamp({marks.at(i).first, marks.at(i).second});
        story.insertNote(at, note);
    }
    if (ids)
        *ids = story.noteIdsInFlowOrder();
    return story;
}

void TestText::aFootnoteLandsAtTheFootOfThePageItsMarkIsOn()
{
    QStringList ids;
    Story story = storyWithNotes(6, {{1, 10}}, NoteKind::Footnote, &ids);
    QCOMPARE(ids.size(), 1);

    FrameBox frame = box(QStringLiteral("f0"), 50, 50, 360, 420);
    frame.page = 3;
    story.addFrame(frame.id);
    const Result result = layout(story, {frame}, plain());

    QCOMPARE(result.notes.size(), 1);
    const NotePlacement &note = result.notes.first();
    QCOMPARE(note.noteId, ids.first());
    QCOMPARE(note.kind, NoteKind::Footnote);
    QCOMPARE(note.number, QStringLiteral("1"));
    QCOMPARE(note.frameId, frame.id);
    QCOMPARE(note.page, 3);
    QVERIFY(!note.lines.isEmpty());

    // At the foot: below every line of body text, and inside the frame.
    const FrameResult *laid = result.frame(frame.id);
    QVERIFY(laid);
    double bodyBottom = 0;
    for (const Line &line : laid->lines)
        bodyBottom = qMax(bodyBottom, line.top + line.height);
    QVERIFY2(note.bounds().top() >= bodyBottom,
             qPrintable(QStringLiteral("note top %1, body bottom %2")
                            .arg(note.bounds().top())
                            .arg(bodyBottom)));
    QVERIFY(note.bounds().bottom() <= frame.rect.bottom() + 0.5);

    // And the mark in the text draws the number, not the mark character.
    bool sawMark = false;
    for (const Line &line : laid->lines)
        for (const Item &item : line.items)
            if (item.noteId == ids.first()) {
                sawMark = true;
                QCOMPARE(item.text, QStringLiteral("1"));
                QVERIFY(item.width > 0);
            }
    QVERIFY(sawMark);

    // The strip, with its rule, is a layout decision and is reported as one.
    QCOMPARE(result.noteColumns.size(), 1);
    QVERIFY(result.noteColumns.first().reserved > 0);
    QVERIFY(!result.noteColumns.first().separator.isNull());
}

void TestText::aPageWithNoNotesGivesUpNoRoom()
{
    // The thing not to do is reserve a fixed slab: a page with no notes on it
    // has to be laid out exactly as it would be with the feature switched off.
    Story bare = bodyStory(8, QStringLiteral("bare"));
    QStringList ids;
    Story noted = storyWithNotes(8, {{7, 0}}, NoteKind::Footnote, &ids);

    QVector<FrameBox> frames;
    for (int page = 0; page < 4; ++page) {
        FrameBox frame = box(QStringLiteral("f%1").arg(page), 50, 50, 360, 300);
        frame.page = page;
        frames.append(frame);
        bare.addFrame(frame.id);
        noted.addFrame(frame.id);
    }

    const Result plainResult = layout(bare, frames, plain());
    const Result notedResult = layout(noted, frames, plain());
    QCOMPARE(notedResult.notes.size(), 1);

    // Every column before the one the mark landed in is identical.
    const int markedPage = notedResult.notes.first().page;
    QVERIFY(markedPage > 0);
    for (int page = 0; page < markedPage; ++page) {
        const FrameResult *a = plainResult.frame(frames.at(page).id);
        const FrameResult *b = notedResult.frame(frames.at(page).id);
        QVERIFY(a && b);
        QCOMPARE(b->lines.size(), a->lines.size());
    }
    for (const NoteColumn &strip : notedResult.noteColumns)
        QCOMPARE(strip.page, markedPage);
}

void TestText::theNoteMovesWithTheMarkWhenTheTextReflows()
{
    // The acceptance test of the whole card: edit a paragraph *above* the mark
    // and the note changes page with it. Nothing about the note was touched.
    QStringList ids;
    Story story = storyWithNotes(10, {{9, 0}}, NoteKind::Footnote, &ids);
    const QString noteId = ids.first();

    QVector<FrameBox> frames;
    for (int page = 0; page < 24; ++page) {
        FrameBox frame = box(QStringLiteral("f%1").arg(page), 50, 50, 300, 200);
        frame.page = page;
        frames.append(frame);
        story.addFrame(frame.id);
    }

    const auto pageOfMark = [&](const Result &result) {
        for (const FrameResult &frame : result.frames)
            for (const Line &line : frame.lines)
                for (const Item &item : line.items)
                    if (item.noteId == noteId)
                        return frame.page;
        return -1;
    };

    const Result before = layout(story, frames, plain());
    QCOMPARE(before.notes.size(), 1);
    const int firstPage = before.notes.first().page;
    QCOMPARE(firstPage, pageOfMark(before));

    // Three more paragraphs at the top. The mark is nine paragraphs below them
    // and has not been edited.
    story.insert(story.begin(), Placeholder::text(3, 4, 2) + QStringLiteral("\n"));
    const Result after = layout(story, frames, plain());
    QCOMPARE(after.notes.size(), 1);
    const int secondPage = after.notes.first().page;

    QCOMPARE(secondPage, pageOfMark(after));
    QVERIFY2(secondPage > firstPage,
             qPrintable(QStringLiteral("the note did not move: page %1 then %2")
                            .arg(firstPage)
                            .arg(secondPage)));
    // And it is still at the foot of that page rather than wherever it was.
    const FrameResult *laid = after.frame(frames.at(secondPage).id);
    QVERIFY(laid);
    double bodyBottom = 0;
    for (const Line &line : laid->lines)
        bodyBottom = qMax(bodyBottom, line.top + line.height);
    QVERIFY(after.notes.first().bounds().top() >= bodyBottom);
}

void TestText::aColumnGivesUpOnlyTheRoomItsOwnNotesNeed()
{
    // The fixpoint: two notes on one page take more room off the text than one
    // does, and the text that no longer fits goes on to the next page rather
    // than printing over the notes.
    QStringList one;
    QStringList two;
    Story withOne = storyWithNotes(6, {{0, 5}}, NoteKind::Footnote, &one);
    Story withTwo = storyWithNotes(6, {{0, 5}, {1, 5}}, NoteKind::Footnote, &two);
    QCOMPARE(two.size(), 2);

    QVector<FrameBox> frames;
    for (int page = 0; page < 6; ++page) {
        FrameBox frame = box(QStringLiteral("f%1").arg(page), 50, 50, 300, 260);
        frame.page = page;
        frames.append(frame);
        withOne.addFrame(frame.id);
        withTwo.addFrame(frame.id);
    }

    const Result a = layout(withOne, frames, plain());
    const Result b = layout(withTwo, frames, plain());
    QCOMPARE(a.notes.size(), 1);
    QCOMPARE(b.notes.size(), 2);

    const NoteColumn *stripA = nullptr;
    const NoteColumn *stripB = nullptr;
    for (const NoteColumn &strip : a.noteColumns)
        if (strip.page == 0)
            stripA = &strip;
    for (const NoteColumn &strip : b.noteColumns)
        if (strip.page == 0)
            stripB = &strip;
    QVERIFY(stripA && stripB);
    QVERIFY2(stripB->reserved > stripA->reserved,
             qPrintable(QStringLiteral("one note %1, two notes %2")
                            .arg(stripA->reserved)
                            .arg(stripB->reserved)));

    // Two notes, less text on the page.
    const FrameResult *textA = a.frame(frames.first().id);
    const FrameResult *textB = b.frame(frames.first().id);
    QVERIFY(textA && textB);
    QVERIFY(textB->lines.size() <= textA->lines.size());

    // And no body line reaches into the strip.
    for (const Line &line : textB->lines)
        QVERIFY2(line.top + line.height
                     <= stripB->columnRect.bottom() - stripB->reserved + 0.5,
                 "a body line ran into the note strip");
    // The notes are in flow order and numbered in it.
    QCOMPARE(b.notes.at(0).number, QStringLiteral("1"));
    QCOMPARE(b.notes.at(1).number, QStringLiteral("2"));
    QVERIFY(b.notes.at(0).bounds().top() <= b.notes.at(1).bounds().top());
}

void TestText::numberingRestartsPerPageWhenAskedAndIsContinuousOtherwise()
{
    QStringList ids;
    Story story = storyWithNotes(12, {{1, 0}, {3, 0}, {5, 0}, {7, 0}, {9, 0}},
                                NoteKind::Footnote, &ids);
    QCOMPARE(ids.size(), 5);

    QVector<FrameBox> frames;
    for (int page = 0; page < 10; ++page) {
        FrameBox frame = box(QStringLiteral("f%1").arg(page), 50, 50, 300, 190);
        frame.page = page;
        frames.append(frame);
        story.addFrame(frame.id);
    }

    LayoutOptions options = plain();
    const Result continuous = layout(story, frames, options);
    QCOMPARE(continuous.notes.size(), 5);
    for (int i = 0; i < 5; ++i)
        QCOMPARE(continuous.notes.at(i).number, QString::number(i + 1));

    // Per page: the number is the note's index among the notes on its own page,
    // which is only knowable once the flow has put the mark somewhere.
    options.notes.footnoteScope = NoteScope::PerPage;
    const Result perPage = layout(story, frames, options);
    QCOMPARE(perPage.notes.size(), 5);
    QHash<int, int> seen;
    for (const NotePlacement &note : perPage.notes)
        QCOMPARE(note.number, QString::number(++seen[note.page]));
    // The marks really did spread over more than one page, or this proves
    // nothing.
    QVERIFY2(seen.size() > 1, "every note landed on one page");

    // Per section, with every page in one section, counts like continuous —
    // and the point is that adding per-chapter later is one more case in
    // noteScopeKey() and not a change to any of this.
    options.notes.footnoteScope = NoteScope::PerSection;
    for (int page = 0; page < frames.size(); ++page)
        options.notes.sectionOfPage.insert(page, 0);
    const Result oneSection = layout(story, frames, options);
    for (int i = 0; i < 5; ++i)
        QCOMPARE(oneSection.notes.at(i).number, QString::number(i + 1));

    // Two sections, and the second restarts.
    for (int page = 0; page < frames.size(); ++page)
        options.notes.sectionOfPage.insert(page, page < 3 ? 0 : 3);
    const Result twoSections = layout(story, frames, options);
    QHash<int, int> perSection;
    for (const NotePlacement &note : twoSections.notes) {
        const int section = note.page < 3 ? 0 : 3;
        QCOMPARE(note.number, QString::number(++perSection[section]));
    }
    QVERIFY(perSection.size() > 1);
}

void TestText::symbolSequencesAreAFormatAndNotADifferentCount()
{
    QCOMPARE(formatNoteNumber(1, NoteFormat::Symbols), QStringLiteral("*"));
    QCOMPARE(formatNoteNumber(2, NoteFormat::Symbols), QString(QChar(0x2020)));
    QCOMPARE(formatNoteNumber(5, NoteFormat::Symbols), QString(QChar(0x00B6)));
    QCOMPARE(formatNoteNumber(6, NoteFormat::Symbols), QStringLiteral("**"));
    QCOMPARE(formatNoteNumber(7, NoteFormat::Symbols), QString(2, QChar(0x2020)));
    QCOMPARE(formatNoteNumber(4, NoteFormat::LowerRoman), QStringLiteral("iv"));
    QCOMPARE(formatNoteNumber(9, NoteFormat::UpperRoman), QStringLiteral("IX"));
    QCOMPARE(formatNoteNumber(27, NoteFormat::LowerAlpha), QStringLiteral("aa"));
    QCOMPARE(formatNoteNumber(2, NoteFormat::UpperAlpha), QStringLiteral("B"));

    // The same flow, written two ways. The notes land in the same places; only
    // what the mark says changes.
    QStringList ids;
    Story story = storyWithNotes(6, {{0, 5}, {1, 5}}, NoteKind::Footnote, &ids);
    FrameBox frame = box(QStringLiteral("f0"), 50, 50, 320, 500);
    story.addFrame(frame.id);

    LayoutOptions options = plain();
    options.notes.footnoteFormat = NoteFormat::Symbols;
    const Result result = layout(story, {frame}, options);
    QCOMPARE(result.notes.size(), 2);
    QCOMPARE(result.notes.at(0).number, QStringLiteral("*"));
    QCOMPARE(result.notes.at(1).number, QString(QChar(0x2020)));

    // The reference mark in the text says the same thing as the note does.
    const FrameResult *laid = result.frame(frame.id);
    QVERIFY(laid);
    QStringList drawn;
    for (const Line &line : laid->lines)
        for (const Item &item : line.items)
            if (!item.noteId.isEmpty())
                drawn << item.text;
    QCOMPARE(drawn, QStringList({QStringLiteral("*"), QString(QChar(0x2020))}));
}

void TestText::endnotesCollectAfterTheStoryRatherThanOnThePage()
{
    QStringList ids;
    Story story = storyWithNotes(8, {{0, 5}, {4, 5}}, NoteKind::Endnote, &ids);

    QVector<FrameBox> frames;
    for (int page = 0; page < 6; ++page) {
        FrameBox frame = box(QStringLiteral("f%1").arg(page), 50, 50, 300, 240);
        frame.page = page;
        frames.append(frame);
        story.addFrame(frame.id);
    }

    const Result result = layout(story, frames, plain());
    QVERIFY(!result.overflows);
    QVERIFY2(result.notes.size() >= 2,
             qPrintable(QStringLiteral("%1 endnote placements").arg(result.notes.size())));

    // The last page the story itself reaches.
    int lastTextPage = 0;
    for (const FrameResult &frame : result.frames)
        if (!frame.lines.isEmpty())
            lastTextPage = qMax(lastTextPage, frame.page);

    for (const NotePlacement &note : result.notes) {
        QCOMPARE(note.kind, NoteKind::Endnote);
        QVERIFY2(note.page >= lastTextPage, "an endnote landed before the story ended");
    }
    // Endnotes take what is left; they do not reserve room off the body.
    for (const NoteColumn &strip : result.noteColumns)
        QCOMPARE(strip.reserved, 0.0);

    // Numbered in flow order, like footnotes, by the same pass.
    QCOMPARE(result.notes.at(0).number, QStringLiteral("1"));
    const NotePlacement *second = nullptr;
    for (const NotePlacement &note : result.notes)
        if (note.noteId == ids.at(1))
            second = &note;
    QVERIFY(second);
    QCOMPARE(second->number, QStringLiteral("2"));
}

void TestText::notesSurviveTheFileAndAnEditToTheTextAroundThem()
{
    QStringList ids;
    Story story = storyWithNotes(4, {{1, 4}}, NoteKind::Footnote, &ids);
    QCOMPARE(story.notes.size(), 1);

    const Story reopened = Story::fromJson(story.toJson());
    QCOMPARE(reopened.notes.size(), 1);
    QCOMPARE(reopened.notes.first().id, story.notes.first().id);
    QCOMPARE(reopened.notes.first().kind, NoteKind::Footnote);
    QCOMPARE(reopened.notes.first().paragraphs.size(), 1);
    QCOMPARE(reopened.notes.first().paragraphs.first().text,
             story.notes.first().paragraphs.first().text);
    QCOMPARE(reopened.noteMarkOf(ids.first()), story.noteMarkOf(ids.first()));

    // Typing beside a mark does not make a second mark for the same note —
    // and is not superscript either. A mark is raised by the act of inserting
    // one, so the sentence that carries on after it is ordinary text; a word
    // the *author* set superscript still carries on superscript, which is the
    // distinction the two halves below are.
    Story edited = story;
    const Caret mark = edited.noteMarkOf(ids.first());
    edited.insert({mark.paragraph, mark.offset + 1}, QStringLiteral("xyz"));
    QCOMPARE(edited.noteIdsInFlowOrder().size(), 1);
    const CharFormat after =
        edited.paragraphs.at(mark.paragraph).formatAt(mark.offset + 1);
    QVERIFY(!after.noteId);
    QVERIFY(!after.position || *after.position == Position::Normal);

    Story raised = Story::fromPlainText(QStringLiteral("raised"), QStringLiteral("up"));
    CharFormat superscript;
    superscript.position = Position::Superscript;
    raised.applyCharFormat(Range(raised.begin(), raised.end()), superscript);
    const Caret typed = raised.insert(raised.end(), QStringLiteral("x"));
    QCOMPARE(raised.paragraphs.at(0).formatAt(typed.offset - 1)
                 .position.value_or(Position::Normal),
             Position::Superscript);

    // Clear Formatting leaves the mark alone: it is a position, not styling.
    Story cleared = story;
    cleared.clearCharFormat(Range(cleared.begin(), cleared.end()));
    QCOMPARE(cleared.noteIdsInFlowOrder().size(), 1);

    // Deleting the mark leaves the note orphaned, and pruning takes it out.
    Story deleted = story;
    const Caret at = deleted.noteMarkOf(ids.first());
    deleted.remove(Range(at, Caret{at.paragraph, at.offset + 1}));
    QCOMPARE(deleted.noteIdsInFlowOrder().size(), 0);
    QCOMPARE(deleted.pruneNotes(), 1);
    QCOMPARE(deleted.notes.size(), 0);
}

void TestText::aThousandFootnotesLayOutWithoutAStall()
{
    // The register's own number (§X-9): one forum user has run 1,000+ real
    // footnotes through a single project, so that is what is measured rather
    // than a document with three.
    Story story = bodyStory(1000, QStringLiteral("long"));
    for (int i = story.paragraphs.size() - 1; i >= 0; --i) {
        Note note;
        note.kind = NoteKind::Footnote;
        Paragraph text;
        text.text = QStringLiteral("Note %1, with a sentence of real text in it.").arg(i + 1);
        note.paragraphs = {text};
        story.insertNote(story.clamp({i, 12}), note);
    }
    QCOMPARE(story.notes.size(), 1000);

    QVector<FrameBox> frames;
    for (int page = 0; page < 400; ++page) {
        FrameBox frame = box(QStringLiteral("f%1").arg(page), 56, 56, 483, 729);
        frame.page = page;
        story.addFrame(frame.id);
        frames.append(frame);
    }

    QElapsedTimer timer;
    timer.start();
    const Result result = layout(story, frames, plain());
    const qint64 elapsed = timer.elapsed();

    QVERIFY2(!result.overflows, "the thousand-note story did not fit");
    QCOMPARE(result.notes.size(), 1000);
    // Numbered 1 to 1,000 in flow order, with no gap and no repeat.
    for (int i = 0; i < result.notes.size(); ++i)
        QCOMPARE(result.notes.at(i).number, QString::number(i + 1));
    // Every note on the page its own mark is on.
    QHash<QString, int> markPage;
    for (const FrameResult &frame : result.frames)
        for (const Line &line : frame.lines)
            for (const Item &item : line.items)
                if (!item.noteId.isEmpty())
                    markPage.insert(item.noteId, frame.page);
    for (const NotePlacement &note : result.notes)
        QCOMPARE(markPage.value(note.noteId, -1), note.page);
    // No body line in the strip its own notes asked for.
    for (const NoteColumn &strip : result.noteColumns) {
        const FrameResult *laid = result.frame(strip.frameId);
        QVERIFY(laid);
        for (const Line &line : laid->lines) {
            if (line.column != strip.column)
                continue;
            QVERIFY2(line.top + line.height
                         <= strip.columnRect.bottom() - strip.reserved + 0.5,
                     qPrintable(QStringLiteral("page %1: a body line ran into the notes")
                                    .arg(strip.page)));
        }
    }

    // The engine is a pure function measured at a fixed oversample, so this is
    // a number and not a feeling. The bound is generous — the machine this runs
    // on is shared — and it is there to catch an order of magnitude, which is
    // what "a visible stall" is.
    QVERIFY2(elapsed < 30000, qPrintable(QStringLiteral("%1 ms for 1,000 footnotes")
                                             .arg(elapsed)));
    qInfo("1,000 footnotes over %lld pages in %lld ms", qint64(frames.size()), elapsed);
}

void TestText::fontSubstitutionNamesSomethingInstalled()
{
    QVERIFY(!FontCatalogue::installed().isEmpty());
    // A font nobody has.
    const QString missing = QStringLiteral("Definitely Not Installed Serif 9000");
    QVERIFY(!FontCatalogue::isInstalled(missing));
    const QString substitute = FontCatalogue::substituteFor(missing);
    QVERIFY(!substitute.isEmpty());
    QVERIFY(FontCatalogue::isInstalled(substitute));

    // An installed font is not substituted at all.
    const QString installed = FontCatalogue::installed().first();
    QCOMPARE(FontCatalogue::substituteFor(installed), installed);

    const QHash<QString, QString> report =
        FontCatalogue::substitutions({installed, missing});
    QCOMPARE(report.size(), 1);
    QVERIFY(report.contains(missing));

    QVERIFY(!FontCatalogue::matching(installed.left(2)).isEmpty());
}

void TestText::favouriteFontsAreSavedAndAreOneListForEveryCatalogue()
{
    // JAN-1155: the Fonts panel and the text bar each keep a catalogue, and a
    // favourite added through one must be one in the other and after a
    // restart. Settings of the case's own, so nobody's real favourites move.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QSettings::Format was = QSettings::defaultFormat();
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    QSettings().clear();

    QSignalSpy changed(&FontFavourites::instance(), &FontFavourites::changed);
    FontCatalogue panel;
    FontCatalogue bar;
    QVERIFY(FontCatalogue::favourites().isEmpty());
    FontCatalogue::setFavourite(QStringLiteral("Zilla Slab"), true);
    FontCatalogue::setFavourite(QStringLiteral("alegreya"), true);
    FontCatalogue::setFavourite(QStringLiteral("EB Garamond"), true);
    QCOMPARE(changed.count(), 3);
    // Sorted as a person reads, not as the bytes sort.
    const QStringList three{QStringLiteral("alegreya"), QStringLiteral("EB Garamond"),
                            QStringLiteral("Zilla Slab")};
    QCOMPARE(panel.favourites(), three);
    QCOMPARE(bar.favourites(), three);
    QVERIFY(bar.isFavourite(QStringLiteral("EB Garamond")));

    // Saying it again changes nothing and so says nothing.
    FontCatalogue::setFavourite(QStringLiteral("EB Garamond"), true);
    FontCatalogue::setFavourite(QStringLiteral("Not A Favourite"), false);
    FontCatalogue::setFavourite(QString(), true);
    QCOMPARE(changed.count(), 3);

    // On the disk, where the next start reads it.
    QSettings().sync();
    QCOMPARE(QSettings().value(QStringLiteral("fonts/favourites")).toStringList(), three);
    FontCatalogue restarted;
    QCOMPARE(restarted.favourites(), three);

    // Taken off through one, gone from the other.
    FontCatalogue::setFavourite(QStringLiteral("alegreya"), false);
    QCOMPARE(changed.count(), 4);
    QCOMPARE(panel.favourites(),
             (QStringList{QStringLiteral("EB Garamond"), QStringLiteral("Zilla Slab")}));
    QVERIFY(!bar.isFavourite(QStringLiteral("alegreya")));

    // And the recently-used list still keeps itself beside them.
    panel.noteUsed(QStringLiteral("Noto Sans"));
    QCOMPARE(FontCatalogue().recent(), QStringList{QStringLiteral("Noto Sans")});
    QCOMPARE(FontCatalogue::favourites().size(), 2);

    QSettings().clear();
    QSettings::setDefaultFormat(was);
}

void TestText::theFontFilterMatchesAnywhereInTheNameInEitherCase()
{
    // "gar" is Jan's example; it has to find a Garamond by its middle.
    const QStringList all = FontCatalogue::installed();
    QVERIFY(!all.isEmpty());
    QCOMPARE(FontCatalogue::matching(QString()), all);
    const QString family = all.at(all.size() / 2);
    const QString middle = family.mid(family.size() / 3, 3).toUpper();
    const QStringList found = FontCatalogue::matching(middle);
    QVERIFY(found.contains(family));
    for (const QString &each : found)
        QVERIFY2(each.contains(middle, Qt::CaseInsensitive), qPrintable(each));
    int expected = 0;
    for (const QString &each : all)
        expected += each.contains(middle, Qt::CaseInsensitive) ? 1 : 0;
    QCOMPARE(found.size(), expected);
    for (const QString &each : FontCatalogue::matching(QStringLiteral("gar")))
        QVERIFY2(each.contains(QStringLiteral("gar"), Qt::CaseInsensitive), qPrintable(each));
    QVERIFY(FontCatalogue::matching(QStringLiteral("\u2603 no such face")).isEmpty());
}

void TestText::aPublicationNamingOneOfJansOwnFacesIsSetInIt()
{
    // The other half of the case above. That one proves a face nobody has is
    // substituted; this proves a face Jan *does* have is not — which is the
    // half JAN-245 asks for and the half that had no guard: "a publication
    // that names one of Jan's fonts must set that font."
    //
    // These three are his own, recovered off his Drive archive and his Windows
    // notebook backup (JAN-111, and the two PaintShop vector faces of JAN-77).
    // None of them is in `assets/fonts/` and none of them can be — that set is
    // OFL-1.1 and Apache-2.0 only, and these are Microsoft's. So the only way
    // one of them can be set is through the session font directory the
    // installer copies into, which makes this the test for *that* path and not
    // for the bundle.
    const QStringList his = {QStringLiteral("Verdana"), QStringLiteral("Arial"),
                             QStringLiteral("Wingdings")};
    QString face;
    for (const QString &candidate : his) {
        if (FontCatalogue::isInstalled(candidate)) {
            face = candidate;
            break;
        }
    }
    if (face.isEmpty()) {
        // Skipped rather than passed, so a host without his archive cannot
        // claim a success it did not earn — the same reasoning as tst_theme
        // skipping when `darkly6.so` is not on the machine.
        QSKIP(qPrintable(QStringLiteral("none of %1 is installed in this session")
                             .arg(his.join(QStringLiteral(", ")))));
    }

    // Registering the bundle is what makes the next line an assertion rather
    // than a tautology: `isBundled` answers against the last `loadBundled()`,
    // so without this it reports false for every family in the world.
    QVERIFY(App::Fonts::loadBundled() > 0);
    QVERIFY2(!App::Fonts::isBundled(face),
             qPrintable(face + QStringLiteral(" is ours, so this proves nothing about his")));

    // Not substituted — the publication keeps the name it was saved with.
    QCOMPARE(FontCatalogue::substituteFor(face), face);

    // Now through the model, the way a `.pagc` actually carries a face: a run
    // naming it, resolved against the style sheet.
    Story story = Story::fromPlainText(QStringLiteral("s1"),
                                       QStringLiteral("Hamburgefonstiv"));
    story.paragraphs[0].style = QStringLiteral("Body");
    CharFormat named;
    named.family = face;
    story.applyCharFormat(Range(Caret{0, 0}, Caret{0, int(story.paragraphs.at(0).text.size())}),
                          named);

    const ResolvedChar resolved =
        m_styles.resolve(story, story.paragraphs.at(0), story.paragraphs.at(0).formatAt(0));
    QCOMPARE(resolved.family, face);

    // The assertion that bites. `resolved.family` is the number; QFontInfo is
    // the face Qt actually matched, and a missing one differs there while
    // agreeing above — which is precisely how a poster set in Verdana comes
    // back set in something else with nothing saying so.
    const QFont font = resolved.font();
    QCOMPARE(QFontInfo(font).family(), face);

    // And it reached the shaper, not only the struct: the same string measured
    // in his face and in the base face is not the same width. Wingdings makes
    // this one emphatic and Verdana makes it true; what would fail it is a
    // layout that dropped the family on the way through.
    const ResolvedChar base = m_styles.baseChar();
    QVERIFY2(base.family != face, qPrintable(QStringLiteral("base face is %1").arg(base.family)));
    const double hers = QFontMetricsF(font).horizontalAdvance(story.plainText());
    const double ours = QFontMetricsF(base.font()).horizontalAdvance(story.plainText());
    QVERIFY2(!qFuzzyCompare(hers, ours),
             qPrintable(QStringLiteral("%1 and %2 both measure %3pt")
                            .arg(face, base.family)
                            .arg(hers)));

    // Finally the real engine, so this is the width a page would be set at and
    // not a metrics call beside it.
    const Result flowed =
        layout(story, {box(QStringLiteral("f1"), 0, 0, 400, 200)}, plain());
    QVERIFY(!flowed.frames.isEmpty());
    QVERIFY(!flowed.frames.at(0).lines.isEmpty());
}

void TestText::spellCheckSaysWhenItHasNoDictionary()
{
    SpellChecker checker;
    // Whether Hunspell is linked is a build fact; what matters is that the
    // application can ask, and that a build without it finds nothing rather
    // than crashing.
    if (!SpellChecker::isSupported() || !checker.setLanguage(QStringLiteral("en_GB"))) {
        QVERIFY(!checker.isAvailable());
        QVERIFY(checker.check(QStringLiteral("deliberite mispelling")).isEmpty());
    } else {
        QVERIFY(checker.isAvailable());
        QVERIFY(checker.isCorrect(QStringLiteral("the")));
        const QList<Misspelling> found = checker.check(QStringLiteral("the deliberite word"));
        QCOMPARE(found.size(), 1);
        QCOMPARE(found.first().word, QStringLiteral("deliberite"));
        QCOMPARE(found.first().offset, 4);
        // Ignore All stops it being reported again.
        checker.ignore(QStringLiteral("deliberite"));
        QVERIFY(checker.check(QStringLiteral("the deliberite word")).isEmpty());
    }

    // AutoCorrect is ours and does not need a dictionary.
    QCOMPARE(SpellChecker::autoCorrect(QStringLiteral("--")), QString(QChar(0x2013)));
    QCOMPARE(SpellChecker::autoCorrect(QStringLiteral("teh")), QStringLiteral("the"));
    QCOMPARE(SpellChecker::autoCorrect(QStringLiteral("Teh")), QStringLiteral("The"));
    QVERIFY(SpellChecker::autoCorrect(QStringLiteral("ordinary")).isEmpty());
}

void TestText::theWordCountCountsWords()
{
    const Story story = Story::fromPlainText(QStringLiteral("s1"),
                                             QStringLiteral("One two three.\nFour five"));
    const Counts counts = count(story);
    QCOMPARE(counts.paragraphs, 2);
    QCOMPARE(counts.words, 5);
    QCOMPARE(counts.characters, 14 + 9);
    QVERIFY(counts.charactersNoSpaces < counts.characters);

    const QVector<FrameBox> frames = {box(QStringLiteral("f1"), 0, 0, 300, 200)};
    const Result result = layout(story, frames, plain());
    QCOMPARE(count(story, &result).lines, result.lineCount);
}

void TestText::openTypeFeaturesAreDetectedAndChangeTheFont()
{
    // Format ▸ OpenType Features (§3, §11.3's Character panel). Two halves:
    // which features a font *offers*, which Qt does not answer and
    // `Text::featuresOffered()` answers by sampling; and applying one, which
    // is `QFont::setFeature` through `ResolvedChar::font()` — the one place a
    // font is built for story text, so the layout measures what it draws.
    QVERIFY(!openTypeFeatures().isEmpty());
    QVERIFY(openTypeFeature(QStringLiteral("liga")) != nullptr);
    QVERIFY(openTypeFeature(QStringLiteral("nope")) == nullptr);

    // `kern` is deliberately not in the table: GPOS kerning has a control of
    // its own, and one property set from two places disagrees with itself.
    QVERIFY(openTypeFeature(QStringLiteral("kern")) == nullptr);

    // The default set is the features a font applies unasked, and a run with
    // no list of its own means exactly that.
    QVERIFY(defaultFeatures().contains(QStringLiteral("liga")));
    QCOMPARE(ResolvedChar().features, defaultFeatures());

    // The toggle keeps the table's order whichever way round it is built, so
    // a saved run's list is stable.
    const QStringList on =
        toggleFeature(QStringList{QStringLiteral("onum")}, QStringLiteral("liga"), true);
    QCOMPARE(on, (QStringList{QStringLiteral("liga"), QStringLiteral("onum")}));
    QCOMPARE(toggleFeature(on, QStringLiteral("liga"), false),
             QStringList{QStringLiteral("onum")});
    // Turning on what is already on does not list it twice.
    QCOMPARE(toggleFeature(on, QStringLiteral("liga"), true), on);

    if (!featuresAvailable())
        QSKIP("this build has no QFont::setFeature — Qt 6.7");

    // A face that offers something. Which faces are installed is not this
    // test's business, so it looks for one rather than naming one.
    QString family;
    QStringList offered;
    for (const QString &candidate : QFontDatabase::families()) {
        QFont probe(candidate);
        probe.setPixelSize(32);
        const QStringList has = featuresOffered(probe);
        if (has.isEmpty())
            continue;
        family = candidate;
        offered = has;
        break;
    }
    if (family.isEmpty())
        QSKIP("no installed face offers an OpenType feature this table knows");

    // Asking the same font twice is the cached answer and the same answer.
    QFont again(family);
    again.setPixelSize(32);
    QCOMPARE(featuresOffered(again), offered);
    // And every tag reported is one of ours rather than something invented.
    for (const QString &tag : offered)
        QVERIFY2(openTypeFeature(tag) != nullptr, qPrintable(tag));

    // Applying it reaches the font, which is what makes the layout and the
    // renderer agree: both go through ResolvedChar::font().
    //
    // Flipped rather than turned on: which face comes first depends on which
    // fonts are installed, and the first one's first feature may well be
    // `liga`, which `defaultFeatures()` already has on. Turning on what is on
    // is the identity (asserted above), so a test that only ever turned it on
    // passed or failed by the font list (JAN-261). Turning the tag the other
    // way round always says something — and for a default-on feature it says
    // the thing that matters, because "no ligatures" has to be said out loud
    // (`Text::applyFeatures()`).
    const QString tag = offered.first();
    ResolvedChar plain;
    plain.family = family;
    plain.size = 32;
    const bool wasOn = plain.features.contains(tag);
    ResolvedChar flipped = plain;
    flipped.features = toggleFeature(plain.features, tag, !wasOn);
    QVERIFY2(flipped != plain, qPrintable(tag));
    // And back again is where it started, list and all.
    ResolvedChar returned = flipped;
    returned.features = toggleFeature(flipped.features, tag, wasOn);
    QCOMPARE(returned.features, plain.features);
    QVERIFY(returned == plain);
    // The flip reaches the QFont itself, and not by way of the family or the
    // size: these two differ in that one feature and nothing else.
    QVERIFY2(flipped.font() != plain.font(), qPrintable(tag));

    // A run's feature list survives a save and a reopen.
    CharFormat format;
    format.features = QStringList{QStringLiteral("onum")};
    const CharFormat back = CharFormat::fromJson(format.toJson());
    QVERIFY(back.features.has_value());
    QCOMPARE(*back.features, QStringList{QStringLiteral("onum")});
    // And an unset list stays unset, which is "the font's own defaults".
    QVERIFY(!CharFormat::fromJson(CharFormat().toJson()).features.has_value());
}

void TestText::whichFeaturesAFontOffersDoesNotDependOnTheSizeThatAsked()
{
    // JAN-811. `featuresOffered()` caches under family, weight and slant and
    // nothing else, so what it measures has to be about the face and not about
    // whoever asked. It did not used to be: the width check ran over copies of
    // the *caller's* font, at the caller's size.
    //
    // Be clear about what this test is and is not. It is the specification —
    // "which features does this font offer" is a question about the font, so
    // asking one face at the two ends of the size range has to give one list.
    // It is **not** a reproduction: swept over all 711 families installed on
    // the build box, the pre-fix code gave the same answer at 6 pt and 72 pt
    // for every one of the 663 that offer anything. The size-dependent width
    // check could only ever *add* a tag, and underneath it sat an image
    // comparison that normalised to 28 px and so was already size-independent;
    // for the menu to actually change you need a face whose advance differs
    // measurably while its raster does not, and no installed face is one.
    // So this guards a property, against a bug that was latent rather than
    // biting. Do not read a pass here as proof the old code was broken.
    if (!featuresAvailable())
        QSKIP("this build has no QFont::setFeature — Qt 6.7");

    // Each measurement needs the cache empty, because the cache is precisely
    // what used to carry one size's answer to another — left in place, the
    // second call reads back the first's list and the comparison proves
    // nothing. A face that offers something, because comparing empty with
    // empty would also pass and would also prove nothing.
    QString family;
    QStringList atLarge;
    for (const QString &candidate : QFontDatabase::families()) {
        forgetFeaturesOffered();
        QFont large(candidate);
        large.setPointSizeF(72);
        const QStringList has = featuresOffered(large);
        if (has.isEmpty())
            continue;
        family = candidate;
        atLarge = has;
        break;
    }
    if (family.isEmpty()) {
        forgetFeaturesOffered();
        QSKIP("no installed face offers an OpenType feature this table knows");
    }

    forgetFeaturesOffered();
    QFont small(family);
    small.setPointSizeF(6);
    const QStringList atSmall = featuresOffered(small);
    QVERIFY2(atSmall == atLarge,
             qPrintable(QStringLiteral("%1: 6 pt says [%2], 72 pt says [%3]")
                            .arg(family,
                                 atSmall.join(QLatin1Char(' ')),
                                 atLarge.join(QLatin1Char(' ')))));

    // Tracking is the other half of the same argument, and the weaker half:
    // an absolute offset lands on the on and the off advance equally, so it is
    // not expected to move this answer on its own. It is normalised — and
    // asserted here — because it is caller state, and the one thing this
    // function promises is that nothing of the caller but family, weight and
    // slant reaches the measurement. Percentage tracking is the case with
    // teeth, because it scales the advances and so scales the difference the
    // width check is looking for.
    forgetFeaturesOffered();
    QFont tracked(family);
    tracked.setPointSizeF(72);
    tracked.setLetterSpacing(QFont::AbsoluteSpacing, 12);
    QCOMPARE(featuresOffered(tracked), atLarge);

    forgetFeaturesOffered();
    QFont loose(family);
    loose.setPointSizeF(6);
    loose.setLetterSpacing(QFont::PercentageSpacing, 260.0);
    QCOMPARE(featuresOffered(loose), atLarge);

    // Left as the rest of the suite found it, rather than holding answers this
    // test measured mid-sweep.
    forgetFeaturesOffered();
}


// ------------------------------------------------ Translate Publication

void TestText::translateKnowsItsModelsAndGoesThroughEnglish()
{
    namespace Tr = Text::Translate;
    const Tr::Pair *ende = Tr::pair(QStringLiteral("en"), QStringLiteral("de"));
    QVERIFY(ende);
    QCOMPARE(ende->repository(), QStringLiteral("Xenova/opus-mt-en-de"));
    QCOMPARE(ende->files.size(), 5);
    // About 107 MB a pair, as the dialog says.
    QVERIFY(ende->bytes() > 100'000'000 && ende->bytes() < 140'000'000);
    QVERIFY(ende->licence.contains(QStringLiteral("Apache-2.0")));
    QVERIFY(ende->licenceUrl().contains(ende->originalCommit));

    // Every file of every pair is pinned by a whole SHA-256 and a size.
    const QRegularExpression hex(QStringLiteral("^[0-9a-f]{64}$"));
    for (const Tr::Language &l : Tr::languages())
        for (const QString &to : Tr::targets(l.code))
            for (const Tr::Pair *p : Tr::route(l.code, to))
                for (const Tr::File &f : p->files) {
                    QVERIFY2(hex.match(f.sha256).hasMatch(), qPrintable(p->repository()));
                    QVERIFY(f.bytes > 0);
                }

    // Direct where there is a model, through English where there is not, and
    // not at all from a language into itself.
    QCOMPARE(Tr::route(QStringLiteral("de"), QStringLiteral("fr")).size(), 1);
    const auto viaEnglish = Tr::route(QStringLiteral("pl"), QStringLiteral("de"));
    QCOMPARE(viaEnglish.size(), 2);
    QCOMPARE(viaEnglish.at(0)->to, QStringLiteral("en"));
    QCOMPARE(viaEnglish.at(1)->from, QStringLiteral("en"));
    QVERIFY(Tr::route(QStringLiteral("en"), QStringLiteral("en")).isEmpty());
    QVERIFY(Tr::targets(QStringLiteral("pl")).contains(QStringLiteral("fr")));
    // English is offered first.
    QCOMPARE(Tr::languages().first().code, QStringLiteral("en"));
    QCOMPARE(Tr::languageName(QStringLiteral("de")), QStringLiteral("German"));
    QCOMPARE(Tr::codeOf(QStringLiteral("en_GB")), QStringLiteral("en"));
    QCOMPARE(Tr::localeFor(QStringLiteral("de")), QStringLiteral("de_DE"));
    // A many-language model is told which one to write.
    QCOMPARE(Tr::pair(QStringLiteral("en"), QStringLiteral("zh"))->prefix,
             QStringLiteral(">>cmn_Hans<<"));
}

void TestText::translateCutsParagraphsIntoSentencesAndKeepsTheRest()
{
    namespace Tr = Text::Translate;
    Paragraph p;
    p.text = QStringLiteral("Hello there. How are you?\tPrice: £25") + objectReplacement()
        + QStringLiteral("Good bye") + lineBreak() + QStringLiteral("2026") + softHyphen();
    p.runs.append(Run{int(p.text.size()), CharFormat()});
    Paragraph again;
    again.text = QStringLiteral("Hello there.");
    again.runs.append(Run{int(again.text.size()), CharFormat()});
    const QStringList s = Tr::sentencesOf({p, again});
    // Each sentence once, the space round it left out, and nothing with no
    // letters in it — a year is the same year in German.
    QCOMPARE(s, (QStringList{QStringLiteral("Hello there."), QStringLiteral("How are you?"),
                             QStringLiteral("Price: £25"), QStringLiteral("Good bye")}));
}

void TestText::translateKeepsStylesAndMarksTheLanguage()
{
    namespace Tr = Text::Translate;
    CharFormat bold;
    bold.bold = true;
    CharFormat anchor;
    anchor.anchoredObject = QStringLiteral("pic");

    Paragraph p;
    p.style = QStringLiteral("Heading 1");
    p.format.spaceBefore = 12;
    // "Big sale" bold over most of the first sentence, then a picture
    // anchored between the two sentences.
    p.text = QStringLiteral("Big sale now. ") + objectReplacement() + QStringLiteral("Come in.");
    p.runs = {Run{8, bold}, Run{6, CharFormat()}, Run{1, anchor}, Run{8, CharFormat()}};
    p.normalise();

    const QHash<QString, QString> done{
        {QStringLiteral("Big sale now."), QStringLiteral("Großer Ausverkauf jetzt.")},
        {QStringLiteral("Come in."), QStringLiteral("Komm herein.")}};
    int mixed = 0;
    const QVector<Paragraph> out =
        Tr::translated({p}, done, QStringLiteral("de_DE"), &mixed);
    QCOMPARE(out.size(), 1);
    const Paragraph &q = out.first();
    QCOMPARE(q.text, QStringLiteral("Großer Ausverkauf jetzt. ") + objectReplacement()
                         + QStringLiteral("Komm herein."));
    QCOMPARE(q.style, p.style);
    QVERIFY(q.format == p.format);
    // The first sentence was mostly bold, so all of its translation is; the
    // anchor keeps its own run, and the words are marked German.
    const CharFormat first = q.formatAt(0);
    QCOMPARE(first.bold, std::optional<bool>(true));
    QCOMPARE(first.language, std::optional<QString>(QStringLiteral("de_DE")));
    const int at = q.text.indexOf(objectReplacement());
    QCOMPARE(q.formatAt(at).anchoredObject, anchor.anchoredObject);
    QVERIFY(!q.formatAt(at + 1).bold.value_or(false));
    QCOMPARE(q.formatAt(at + 1).language, std::optional<QString>(QStringLiteral("de_DE")));
    QCOMPARE(mixed, 1);

    // A sentence with no translation is left exactly as it was.
    const QVector<Paragraph> kept = Tr::translated({p}, {}, QStringLiteral("de_DE"));
    QCOMPARE(kept.first().text, p.text);
    QCOMPARE(kept.first().formatAt(0).bold, std::optional<bool>(true));
    QVERIFY(!kept.first().formatAt(0).language.has_value());
}

void TestText::translatePublicationReachesNotesCellsAndAltTextAndListsOverflow()
{
    QScopedPointer<Doc::Publication> p(Doc::Publication::createDefault());
    // One frame that fits its words with room to spare, and one that only
    // just fits: the translation is longer, so only the second overflows.
    const QString roomy = p->addTextFrame(QRectF(10, 10, 300, 200));
    const QString tight = p->addTextFrame(QRectF(10, 300, 60, 20));
    for (const QString &frame : {roomy, tight}) {
        Story s = *p->storyForFrame(frame);
        s.insert(s.begin(), QStringLiteral("Hi."));
        p->setStory(s);
    }
    QVERIFY(!p->storyOverflows(p->storyIdForFrame(tight)));
    {
        Story s = *p->storyForFrame(roomy);
        Note note;
        note.paragraphs.append(Paragraph());
        note.paragraphs.first().text = QStringLiteral("See below.");
        note.paragraphs.first().runs.append(Run{10, CharFormat()});
        s.insertNote(s.end(), note);
        p->setStory(s);
    }
    Doc::PageObject table;
    table.type = Doc::ObjectType::Table;
    table.box = QRectF(10, 400, 200, 40);
    table.table = Content::Table::plain(1, 2);
    table.table.mutableCell(0, 0)->setText(QStringLiteral("Name"));
    table.table.mutableCell(0, 1)->setText(QStringLiteral("12"));
    table.altText = QStringLiteral("A list of names.");
    const QString tableId = p->addObject(table);

    const QStringList sentences = p->sentencesToTranslate();
    for (const char *s : {"Hi.", "See below.", "Name", "A list of names."})
        QVERIFY2(sentences.contains(QString::fromLatin1(s)), s);
    QVERIFY(!sentences.contains(QStringLiteral("12")));

    const QHash<QString, QString> done{
        {QStringLiteral("Hi."), QStringLiteral("Guten Tag, meine Damen und Herren.")},
        {QStringLiteral("See below."), QStringLiteral("Siehe unten.")},
        {QStringLiteral("Name"), QStringLiteral("Vorname")},
        {QStringLiteral("A list of names."), QStringLiteral("Eine Namensliste.")}};
    const Doc::Publication::TranslateResult r = p->translateText(done, QStringLiteral("de_DE"));
    QCOMPARE(r.stories, 2);
    QCOMPARE(r.cells, 1);
    QCOMPARE(r.altTexts, 1);
    QVERIFY(p->storyForFrame(roomy)->plainText().startsWith(QStringLiteral("Guten Tag")));
    QCOMPARE(p->storyForFrame(roomy)->notes.first().paragraphs.first().text,
             QStringLiteral("Siehe unten."));
    QCOMPARE(p->object(tableId)->table.cell(0, 0).text(), QStringLiteral("Vorname"));
    QCOMPARE(p->object(tableId)->table.cell(0, 1).text(), QStringLiteral("12"));
    QCOMPARE(p->object(tableId)->altText, QStringLiteral("Eine Namensliste."));
    QCOMPARE(r.overflowing.size(), 1);
    QCOMPARE(r.overflowing.first().objectId, tight);
    QCOMPARE(r.overflowing.first().page, 0);
}

void TestText::translateWithTheRealModel()
{
    namespace Tr = Text::Translate;
    QString why;
    const Tr::Pair *ende = Tr::pair(QStringLiteral("en"), QStringLiteral("de"));
    if (!Tr::isInstalled(*ende))
        QSKIP("the English-German model is not downloaded; point PAGEDESIGNER_TRANSLATE_MODELS "
              "at a folder holding en-de/ to run this");

    // SentencePiece's cut, as the Python library makes it for this model.
    Tr::Tokeniser t;
    QVERIFY2(t.load(Tr::modelDirectory(*ende) + QStringLiteral("/source.spm"),
                    Tr::modelDirectory(*ende) + QStringLiteral("/vocab.json"), &why),
             qPrintable(why));
    QCOMPARE(t.encode(QStringLiteral("Hello world")).last(), 0);  // </s>
    QCOMPARE(t.decode(t.encode(QStringLiteral("Hello,  world!"))), QStringLiteral("Hello, world!"));

    Tr::Engine engine;
    QVERIFY2(engine.load(*ende, &why), qPrintable(why));
    const QString out = engine.translate(QStringLiteral("The house is small."), &why);
    QVERIFY2(!out.isNull(), qPrintable(why));
    QCOMPARE(out, QStringLiteral("Das Haus ist klein."));
}

QTEST_MAIN(TestText)
#include "tst_text.moc"
