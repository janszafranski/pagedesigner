#include "Units.h"

#include <QRegularExpression>
#include <QtMath>

namespace Units {

double toPoints(Unit unit)
{
    switch (unit) {
    case Unit::Millimetres:
        return 72.0 / 25.4;
    case Unit::Centimetres:
        return 72.0 / 2.54;
    case Unit::Points:
        return 1.0;
    case Unit::Inches:
        return 72.0;
    case Unit::Picas:
        return 12.0;
    case Unit::Pixels:
        return 72.0 / 96.0;
    }
    return 1.0;
}

namespace {

/** A scale that cannot divide by zero and cannot turn a measurement inside
 *  out. A file saying 0 or -3 is a file whose scale is not usable, and full
 *  size is the only safe reading of one. */
double usable(double scale)
{
    return scale > 0 ? scale : 1.0;
}

} // namespace

double fromPoints(double points, Unit unit, double scale)
{
    return points / toPoints(unit) / usable(scale);
}

double pointsFrom(double value, Unit unit, double scale)
{
    return value * toPoints(unit) * usable(scale);
}

QString suffix(Unit unit)
{
    switch (unit) {
    case Unit::Millimetres:
        return QStringLiteral("mm");
    case Unit::Centimetres:
        return QStringLiteral("cm");
    case Unit::Points:
        return QStringLiteral("pt");
    case Unit::Inches:
        return QStringLiteral("in");
    case Unit::Picas:
        return QStringLiteral("p");
    case Unit::Pixels:
        return QStringLiteral("px");
    }
    return {};
}

QString name(Unit unit)
{
    switch (unit) {
    case Unit::Millimetres:
        return QStringLiteral("Millimetres");
    case Unit::Centimetres:
        return QStringLiteral("Centimetres");
    case Unit::Points:
        return QStringLiteral("Points");
    case Unit::Inches:
        return QStringLiteral("Inches");
    case Unit::Picas:
        return QStringLiteral("Picas");
    case Unit::Pixels:
        return QStringLiteral("Pixels");
    }
    return {};
}

QString token(Unit unit)
{
    return suffix(unit);
}

Unit fromToken(const QString &t, bool *ok)
{
    const QString key = t.trimmed().toLower();
    for (Unit u : all()) {
        if (token(u) == key) {
            if (ok)
                *ok = true;
            return u;
        }
    }
    // The long names, so a hand-edited file saying "millimetres" still loads.
    for (Unit u : all()) {
        if (name(u).toLower() == key) {
            if (ok)
                *ok = true;
            return u;
        }
    }
    if (ok)
        *ok = false;
    return Unit::Millimetres;
}

QList<Unit> all()
{
    return {Unit::Millimetres, Unit::Centimetres, Unit::Points,
            Unit::Inches, Unit::Picas, Unit::Pixels};
}

int decimals(Unit unit)
{
    switch (unit) {
    case Unit::Millimetres:
        return 2;
    case Unit::Centimetres:
        return 3; // the same hundredth of a millimetre a mm field carries
    case Unit::Points:
        return 1;
    case Unit::Inches:
        return 3;
    case Unit::Picas:
        return 0; // picas carry their remainder as points, not as a fraction
    case Unit::Pixels:
        return 0;
    }
    return 2;
}

QString format(double points, Unit unit, bool withSuffix, double scale)
{
    if (unit == Unit::Picas) {
        points /= usable(scale);
        // 11p3 — eleven picas and three points. The sign belongs to the whole
        // measurement, so it is taken off, applied once, and put back.
        const bool negative = points < 0;
        const double abs = qAbs(points);
        int picas = int(abs / 12.0);
        double rest = abs - picas * 12.0;
        // 11.9999pt of remainder is twelve points, which is one more pica.
        if (qRound(rest * 10.0) >= 120) {
            ++picas;
            rest = 0;
        }
        const QString body = QStringLiteral("%1p%2").arg(picas).arg(rest, 0, 'f', 1);
        return (negative ? QStringLiteral("-") : QString()) + body;
    }

    const QString body =
        QString::number(fromPoints(points, unit, scale), 'f', decimals(unit));
    return withSuffix ? body + QStringLiteral(" ") + suffix(unit) : body;
}

double parse(const QString &text, Unit unit, bool *ok, double scale)
{
    const QString s = text.trimmed().toLower();
    if (s.isEmpty()) {
        if (ok)
            *ok = false;
        return 0;
    }

    // Picas first: "11p3" would otherwise parse as 11 with a "p3" suffix.
    static const QRegularExpression picaRe(
        QStringLiteral("^([+-]?)(\\d*(?:\\.\\d+)?)p(\\d*(?:\\.\\d+)?)$"));
    const auto pica = picaRe.match(s);
    if (pica.hasMatch() && !(pica.captured(2).isEmpty() && pica.captured(3).isEmpty())) {
        const double picas = pica.captured(2).isEmpty() ? 0.0 : pica.captured(2).toDouble();
        const double pts = pica.captured(3).isEmpty() ? 0.0 : pica.captured(3).toDouble();
        const double value = (picas * 12.0 + pts) * usable(scale);
        if (ok)
            *ok = true;
        return pica.captured(1) == QLatin1String("-") ? -value : value;
    }

    static const QRegularExpression numRe(
        QStringLiteral("^([+-]?\\d*(?:\\.\\d+)?)\\s*([a-z\"']*)$"));
    const auto m = numRe.match(s);
    if (!m.hasMatch() || m.captured(1).isEmpty() || m.captured(1) == QLatin1String("+")
        || m.captured(1) == QLatin1String("-")) {
        if (ok)
            *ok = false;
        return 0;
    }

    const double value = m.captured(1).toDouble();
    QString unitText = m.captured(2);
    if (unitText == QLatin1String("\"") || unitText == QLatin1String("in")
        || unitText == QLatin1String("inch") || unitText == QLatin1String("inches"))
        unitText = QStringLiteral("in");
    else if (unitText == QLatin1String("'"))
        unitText = QStringLiteral("p"); // a foot mark is a pica mark in typesetting

    Unit read = unit;
    if (!unitText.isEmpty()) {
        bool known = false;
        const Unit named = fromToken(unitText, &known);
        if (!known) {
            if (ok)
                *ok = false;
            return 0;
        }
        read = named;
    }

    if (ok)
        *ok = true;
    return pointsFrom(value, read, scale);
}

QString scaleText(double scale)
{
    const double s = usable(scale);
    if (qFuzzyCompare(s, 1.0))
        return QStringLiteral("1:1");
    // A reduction is written 1:n and an enlargement n:1, which is how a
    // drawing's title block writes them. The rounding is deliberate: 0.02 is
    // 1:50 and not 1:50.0000001.
    if (s < 1.0)
        return QStringLiteral("1:%1").arg(QString::number(1.0 / s, 'g', 6));
    return QStringLiteral("%1:1").arg(QString::number(s, 'g', 6));
}

double parseScale(const QString &text, bool *ok)
{
    const QString s = text.trimmed();
    static const QRegularExpression ratio(
        QStringLiteral("^(\\d*(?:\\.\\d+)?)\\s*[:/]\\s*(\\d*(?:\\.\\d+)?)$"));
    const auto m = ratio.match(s);
    if (m.hasMatch()) {
        const double left = m.captured(1).toDouble();
        const double right = m.captured(2).toDouble();
        if (left > 0 && right > 0) {
            if (ok)
                *ok = true;
            return left / right;
        }
        if (ok)
            *ok = false;
        return 1.0;
    }
    bool number = false;
    const double bare = s.toDouble(&number);
    if (number && bare > 0) {
        if (ok)
            *ok = true;
        return bare > 1.0 ? 1.0 / bare : bare;
    }
    if (ok)
        *ok = false;
    return 1.0;
}

QList<double> commonScales()
{
    return {1.0,      1.0 / 2,   1.0 / 5,   1.0 / 10, 1.0 / 20,
            1.0 / 25, 1.0 / 50,  1.0 / 100, 1.0 / 200, 1.0 / 500,
            1.0 / 1000, 2.0,     5.0,       10.0};
}

} // namespace Units
