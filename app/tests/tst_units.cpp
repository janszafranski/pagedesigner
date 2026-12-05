#include "doc/Units.h"

#include <QTest>

#include <cmath>

using Units::Unit;

/** The unit system (parity A, "Measurement units and publication scale, per
 *  publication"). Points are what the document stores; a unit is a lens. */
class TestUnits : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void conversionsAreExact();
    void everyUnitRoundTrips_data();
    void everyUnitRoundTrips();
    void a4IsA4();
    void formatReadsBack_data();
    void formatReadsBack();
    void picasAreWrittenAsPicasAndPoints();
    void parseTakesAnySuffix_data();
    void parseTakesAnySuffix();
    void parseRefusesRubbish_data();
    void parseRefusesRubbish();
    void tokensNameEveryUnit();
    void thePublicationScaleIsASecondLens();
};

void TestUnits::conversionsAreExact()
{
    QCOMPARE(Units::toPoints(Unit::Points), 1.0);
    QCOMPARE(Units::toPoints(Unit::Inches), 72.0);
    QCOMPARE(Units::toPoints(Unit::Picas), 12.0);
    // A CSS pixel is 1/96 inch, which is what the Python PAGEdesigner counted
    // in — so the conversion of its files is exact, not approximate.
    QCOMPARE(Units::toPoints(Unit::Pixels), 0.75);
    QVERIFY(qFuzzyCompare(Units::toPoints(Unit::Millimetres), 72.0 / 25.4));
    // Centimetres (G4): PagePlus's own default unit, and one of Python's five.
    // Ten millimetres, exactly — not a second approximation of the inch.
    QVERIFY(qFuzzyCompare(Units::toPoints(Unit::Centimetres), 72.0 / 2.54));
    QVERIFY(qFuzzyCompare(Units::toPoints(Unit::Centimetres),
                          10.0 * Units::toPoints(Unit::Millimetres)));
}

void TestUnits::everyUnitRoundTrips_data()
{
    QTest::addColumn<int>("unit_");
    for (Unit u : Units::all())
        QTest::newRow(qPrintable(Units::name(u))) << int(u);
}

void TestUnits::everyUnitRoundTrips()
{
    QFETCH(int, unit_);
    const Unit unit = Unit(unit_);
    for (double value : {0.0, 1.0, 12.5, -40.25, 1234.5}) {
        const double points = Units::pointsFrom(value, unit);
        QVERIFY2(qFuzzyCompare(Units::fromPoints(points, unit) + 1.0, value + 1.0),
                 qPrintable(QStringLiteral("%1 %2 did not round-trip")
                                .arg(value)
                                .arg(Units::suffix(unit))));
    }
}

void TestUnits::a4IsA4()
{
    // 210 × 297 mm is 595.28 × 841.89 points, which is what a PDF calls A4.
    QVERIFY(qAbs(Units::pointsFrom(210, Unit::Millimetres) - 595.276) < 0.01);
    QVERIFY(qAbs(Units::pointsFrom(297, Unit::Millimetres) - 841.89) < 0.01);
    // And 21 × 29.7 cm, which is the same sheet stated in PagePlus's unit.
    QVERIFY(qFuzzyCompare(Units::pointsFrom(21, Unit::Centimetres),
                          Units::pointsFrom(210, Unit::Millimetres)));
    QVERIFY(qFuzzyCompare(Units::pointsFrom(29.7, Unit::Centimetres),
                          Units::pointsFrom(297, Unit::Millimetres)));
    // And 794 × 1123 pixels, which is what the Python app stored for A4.
    QVERIFY(qAbs(Units::pointsFrom(794, Unit::Pixels) - 595.5) < 0.6);
    QVERIFY(qAbs(Units::pointsFrom(1123, Unit::Pixels) - 842.25) < 0.6);
}

void TestUnits::formatReadsBack_data()
{
    QTest::addColumn<int>("unit_");
    QTest::addColumn<double>("points");
    for (Unit u : Units::all()) {
        for (double points : {0.0, 72.0, 283.46, 1000.0}) {
            QTest::newRow(qPrintable(QStringLiteral("%1 @ %2pt").arg(Units::name(u)).arg(points)))
                << int(u) << points;
        }
    }
}

void TestUnits::formatReadsBack()
{
    QFETCH(int, unit_);
    QFETCH(double, points);
    const Unit unit = Unit(unit_);

    bool ok = false;
    const double back = Units::parse(Units::format(points, unit), unit, &ok);
    QVERIFY2(ok, qPrintable(QStringLiteral("could not parse \"%1\"")
                                .arg(Units::format(points, unit))));
    // The string is rounded to the unit's own precision, so the tolerance is
    // one of those last digits expressed back in points.
    const double tolerance = Units::pointsFrom(
        1.0 / std::pow(10.0, qMax(0, Units::decimals(unit))), unit);
    QVERIFY2(qAbs(back - points) <= tolerance + 0.051,
             qPrintable(QStringLiteral("%1 came back as %2 (%3)")
                            .arg(points)
                            .arg(back)
                            .arg(Units::format(points, unit))));
}

void TestUnits::picasAreWrittenAsPicasAndPoints()
{
    // 11 picas and 3 points is 135pt, and it is written "11p3" — which is how
    // typesetters write it, and not "11.25p".
    QCOMPARE(Units::format(135.0, Unit::Picas), QStringLiteral("11p3.0"));
    bool ok = false;
    QCOMPARE(Units::parse(QStringLiteral("11p3"), Unit::Picas, &ok), 135.0);
    QVERIFY(ok);
    QCOMPARE(Units::parse(QStringLiteral("-11p3"), Unit::Picas, &ok), -135.0);
    QCOMPARE(Units::format(-135.0, Unit::Picas), QStringLiteral("-11p3.0"));
}

void TestUnits::parseTakesAnySuffix_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<double>("points");

    QTest::newRow("bare number in mm") << QStringLiteral("10") << Units::pointsFrom(10, Unit::Millimetres);
    QTest::newRow("millimetres") << QStringLiteral("10mm") << Units::pointsFrom(10, Unit::Millimetres);
    QTest::newRow("centimetres") << QStringLiteral("10cm") << Units::pointsFrom(10, Unit::Centimetres);
    QTest::newRow("centimetre is ten millimetres") << QStringLiteral("2.54cm") << 72.0;
    QTest::newRow("points override") << QStringLiteral("36pt") << 36.0;
    QTest::newRow("inches") << QStringLiteral("1in") << 72.0;
    QTest::newRow("inch mark") << QStringLiteral("2\"") << 144.0;
    QTest::newRow("pixels") << QStringLiteral("96px") << 72.0;
    QTest::newRow("spaced") << QStringLiteral("  36 pt ") << 36.0;
    QTest::newRow("negative") << QStringLiteral("-18pt") << -18.0;
    QTest::newRow("decimal") << QStringLiteral("0.5in") << 36.0;
}

void TestUnits::parseTakesAnySuffix()
{
    // A field reads in the publication's unit, but a typed suffix wins — so
    // "36pt" in a millimetre publication is 36 points, not 36 millimetres.
    QFETCH(QString, text);
    QFETCH(double, points);
    bool ok = false;
    const double got = Units::parse(text, Unit::Millimetres, &ok);
    QVERIFY2(ok, qPrintable(QStringLiteral("\"%1\" was refused").arg(text)));
    QVERIFY2(qAbs(got - points) < 0.001,
             qPrintable(QStringLiteral("\"%1\" became %2pt").arg(text).arg(got)));
}

void TestUnits::parseRefusesRubbish_data()
{
    QTest::addColumn<QString>("text");
    QTest::newRow("empty") << QString();
    QTest::newRow("letters") << QStringLiteral("wide");
    QTest::newRow("unknown unit") << QStringLiteral("10furlongs");
    QTest::newRow("sign only") << QStringLiteral("-");
    QTest::newRow("two numbers") << QStringLiteral("10 20");
}

void TestUnits::parseRefusesRubbish()
{
    QFETCH(QString, text);
    bool ok = true;
    Units::parse(text, Unit::Millimetres, &ok);
    QVERIFY(!ok);
}

void TestUnits::tokensNameEveryUnit()
{
    for (Unit u : Units::all()) {
        bool ok = false;
        QCOMPARE(Units::fromToken(Units::token(u), &ok), u);
        QVERIFY(ok);
        QVERIFY(!Units::name(u).isEmpty());
    }
    // Every token the Python PAGEdesigner could have written into `units`
    // (`pagecreator.py:8668`) names a unit here, so the preference carried over
    // by `App::Migrate` reads as the unit Jan chose rather than falling back to
    // millimetres. `cm` was the one that fell back before G4.
    for (const char *token : {"px", "cm", "mm", "in", "pt"}) {
        bool known = false;
        Units::fromToken(QLatin1String(token), &known);
        QVERIFY2(known, token);
    }
    bool ok = true;
    Units::fromToken(QStringLiteral("cubits"), &ok);
    QVERIFY(!ok);
}

void TestUnits::thePublicationScaleIsASecondLens()
{
    // Parity A's publication scale. It is a *display* factor in front of the
    // unit: 1.0 is full size, 0.02 is 1:50, and a measurement read at 1:50
    // is fifty times the paper's.
    const double tenMillimetres = Units::pointsFrom(10, Unit::Millimetres);
    QCOMPARE(qRound(Units::fromPoints(tenMillimetres, Unit::Millimetres, 1.0 / 50)), 500);
    QCOMPARE(qRound(Units::fromPoints(tenMillimetres, Unit::Millimetres, 2.0)), 5);
    // And it reads back: what is typed at a scale is the inverse of what is
    // shown at it, which is what makes a field editable without drift.
    QCOMPARE(qRound(Units::pointsFrom(500, Unit::Millimetres, 1.0 / 50)), qRound(tenMillimetres));
    // A file with a nonsensical scale reads as full size rather than dividing
    // by zero.
    QCOMPARE(Units::fromPoints(tenMillimetres, Unit::Millimetres, 0.0),
             Units::fromPoints(tenMillimetres, Unit::Millimetres));
    QCOMPARE(Units::fromPoints(tenMillimetres, Unit::Millimetres, -4.0),
             Units::fromPoints(tenMillimetres, Unit::Millimetres));

    // Picas carry the scale too, which they would not if the pica branch
    // returned before applying it.
    QCOMPARE(Units::format(Units::pointsFrom(1, Unit::Picas), Unit::Picas, true, 1.0 / 2),
             QStringLiteral("2p0.0"));

    // A ratio a person writes, both ways round.
    QCOMPARE(Units::scaleText(1.0), QStringLiteral("1:1"));
    QCOMPARE(Units::scaleText(1.0 / 50), QStringLiteral("1:50"));
    QCOMPARE(Units::scaleText(2.0), QStringLiteral("2:1"));
    bool ok = false;
    QCOMPARE(Units::scaleText(Units::parseScale(QStringLiteral("1:50"), &ok)),
             QStringLiteral("1:50"));
    QVERIFY(ok);
    QCOMPARE(Units::scaleText(Units::parseScale(QStringLiteral("2:1"))), QStringLiteral("2:1"));
    QCOMPARE(Units::scaleText(Units::parseScale(QStringLiteral("1/25"))), QStringLiteral("1:25"));
    // A bare number in a scale box means a reduction: "50" is 1:50, because
    // nobody writing 50 there means a fifty-fold enlargement.
    QCOMPARE(Units::scaleText(Units::parseScale(QStringLiteral("50"))), QStringLiteral("1:50"));
    ok = true;
    Units::parseScale(QStringLiteral("half size"), &ok);
    QVERIFY(!ok);
    ok = true;
    Units::parseScale(QStringLiteral("1:0"), &ok);
    QVERIFY(!ok);
}

QTEST_APPLESS_MAIN(TestUnits)
#include "tst_units.moc"
