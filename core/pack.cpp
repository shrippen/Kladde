#include "pack.h"

#include <QHash>
#include <QJsonArray>
#include <QLocale>

#include <algorithm>

namespace kladde {

namespace {

constexpr double FewestUnits = 1; // of a new pack
constexpr double MostUnits = 1000;

const QHash<PackKind, QString> &kindNames()
{
    static const QHash<PackKind, QString> names{
        {PackKind::Blister, QStringLiteral("BLISTER")}, {PackKind::Bottle, QStringLiteral("BOTTLE")}, {PackKind::Pen, QStringLiteral("PEN")},
        {PackKind::Ampoule, QStringLiteral("AMPOULE")}, {PackKind::Inhaler, QStringLiteral("INHALER")}, {PackKind::OtherPack, QStringLiteral("OTHER")}};
    return names;
}

PackState stateOf(const QString &name)
{
    static const QHash<QString, PackState> states{
        {QStringLiteral("IN_USE"), PackState::Opened}, {QStringLiteral("EXPIRED"), PackState::Expired}, {QStringLiteral("USED_UP"), PackState::UsedUp}};
    return states.value(name, PackState::Unopened);
}

std::optional<double> number(const QJsonValue &v)
{
    return v.isDouble() ? std::optional(v.toDouble()) : std::nullopt;
}

void byState(QList<Pack> &packs)
{
    std::stable_sort(packs.begin(), packs.end(), [](const Pack &a, const Pack &b) { return a.state < b.state; });
}

} // namespace

QString unitsText(double units)
{
    QLocale locale;
    locale.setNumberOptions(QLocale::OmitGroupSeparator); // "1.000" would be read as 1
    return locale.toString(units, 'f', QLocale::FloatingPointShortest);
}

QString nameOf(PackKind kind)
{
    return kindNames().value(kind);
}

PackKind packKind(const QString &name)
{
    return kindNames().key(name, PackKind::OtherPack);
}

QString packsPath(const QString &medication)
{
    return QStringLiteral("/api/medications/%1/inventory").arg(medication);
}

QList<Pack> parsePacks(const QJsonObject &data)
{
    QList<Pack> out;
    const QJsonArray items = data.value(QLatin1String("items")).toArray();
    for (const QJsonValue &item : items) {
        Pack p;
        p.id = item[QLatin1String("id")].toString();
        p.kind = packKind(item[QLatin1String("containerType")].toString());
        p.state = stateOf(item[QLatin1String("state")].toString());
        p.left = number(item[QLatin1String("unitsRemaining")]);
        p.size = number(item[QLatin1String("unitsTotal")]);
        // An opened pen expires before the day printed on it.
        p.until = QDateTime::fromString(item[QLatin1String("expiresAt")].toString(), Qt::ISODateWithMs).toLocalTime().date();
        out << p;
    }
    byState(out);
    return out;
}

PackChange::Fault PackChange::fault(const std::optional<double> &size) const
{
    if (what == What::Deletion) {
        return Fault::None;
    }
    if (units < (what == What::New ? FewestUnits : 0)) {
        return Fault::Count;
    }
    return units > size.value_or(MostUnits) ? Fault::TooMany : Fault::None;
}

OutboxCall packCall(const PackChange &change)
{
    const QString path = packsPath(change.medication);
    if (change.what == PackChange::What::Deletion) {
        return {OutboxCall::Verb::Delete, path + QLatin1Char('/') + change.pack, {}};
    }
    if (change.what == PackChange::What::Count) {
        return {OutboxCall::Verb::Patch, path + QLatin1Char('/') + change.pack, QJsonObject{{QStringLiteral("unitsRemaining"), change.units}}, OutboxCall::Known::Shortly};
    }

    QJsonObject body{{QStringLiteral("unitsTotal"), change.units}, {QStringLiteral("containerType"), nameOf(change.kind)}};
    if (change.until.isValid()) {
        // The start of the day here, as HealthLog's own pages send it.
        body.insert(QStringLiteral("printedExpiry"), utc(change.until.startOfDay()));
    }
    return {OutboxCall::Verb::Post, path, body, OutboxCall::Known::ForADay, OutboxCall::Undo::ById};
}

QList<Pack> withPackChange(QList<Pack> packs, const PackChange &change, bool waits)
{
    switch (change.what) {
    case PackChange::What::New:
        packs << Pack{{}, change.kind, PackState::Unopened, change.units, change.units, change.until, waits};
        break;
    case PackChange::What::Deletion:
        packs.removeIf([&change](const Pack &p) { return p.id == change.pack; });
        break;
    case PackChange::What::Count:
        for (Pack &p : packs) {
            if (p.id != change.pack) {
                continue;
            }
            // One used up that has some again was opened, else none would have gone.
            p.state = change.units == 0 ? PackState::UsedUp : p.state == PackState::UsedUp ? PackState::Opened : p.state;
            p.left = change.units;
            p.waits = waits;
        }
        break;
    }
    byState(packs);
    return packs;
}

std::optional<double> unitsLeft(const QList<Pack> &packs)
{
    double sum = 0;
    for (const Pack &p : packs) {
        if (p.state == PackState::Expired || p.state == PackState::UsedUp) {
            continue;
        }
        if (!p.left) {
            return std::nullopt;
        }
        sum += *p.left;
    }
    return sum;
}

} // namespace kladde
