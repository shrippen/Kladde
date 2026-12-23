#include "pending.h"

#include <QMetaEnum>

#include <algorithm>

using kladde::EntryKind;
using kladde::OutboxItem;

namespace {

const auto KindKey = QStringLiteral("kind");
const auto ValuesKey = QStringLiteral("values");
const auto AtKey = QStringLiteral("at");

QMetaEnum kindNames()
{
    return QMetaEnum::fromType<EntryKind>();
}

} // namespace

QString Entered::nameOf(EntryKind kind)
{
    return QString::fromLatin1(kindNames().valueToKey(int(kind)));
}

Entered Entered::fromJson(const QJsonObject &about)
{
    Entered out;
    out.kind = EntryKind(kindNames().keyToValue(about.value(KindKey).toString().toLatin1().constData()));
    out.at = QDateTime::fromString(about.value(AtKey).toString(), Qt::ISODateWithMs);
    const QJsonObject values = about.value(ValuesKey).toObject();
    for (auto it = values.begin(); it != values.end(); ++it) {
        out.values.insert(it.key(), it.value().toDouble());
    }
    return out;
}

QJsonObject Entered::toJson() const
{
    QJsonObject shown;
    for (auto it = values.begin(); it != values.end(); ++it) {
        shown.insert(it.key(), it.value());
    }
    return {{KindKey, nameOf(kind)},
            {ValuesKey, shown},
            {AtKey, at.toUTC().toString(Qt::ISODateWithMs)}};
}

QList<Pending::Value> Pending::values(quint64 asked) const
{
    QList<Value> out;
    const auto take = [&out](const OutboxItem &item, State state) {
        const Entered entered = Entered::fromJson(item.about);
        for (const kladde::MetricValue &metric : kladde::metricValues(entered.kind, entered.values)) {
            out << Value{metric, entered.at, state};
        }
    };

    for (const Sent &sent : m_sent) {
        if (sent.at > asked) {
            take(sent.item, State::Sent);
        }
    }
    const QList<OutboxItem> items = m_outbox->items();
    for (const OutboxItem &item : items) {
        const bool goes = item.state == OutboxItem::State::Waiting || item.state == OutboxItem::State::Sending;
        if (goes && item.ours) {
            take(item, State::Waits);
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Value &a, const Value &b) { return a.at < b.at; });
    return out;
}
