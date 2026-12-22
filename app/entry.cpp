#include "entry.h"

#include "api.h"
#include "errors.h"
#include "modules.h"

#include <QJsonArray>
#include <QLocale>
#include <QMetaEnum>

#include <algorithm>

using kladde::EntryKind;
using kladde::OutboxItem;

namespace {

QHash<QString, double> numbers(const QVariantMap &values)
{
    QHash<QString, double> out;
    for (auto it = values.begin(); it != values.end(); ++it) {
        bool ok = false;
        // Typed text with either decimal mark (72,4 or 72.4).
        const double v = it.value().toString().trimmed().replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&ok);
        if (ok)
            out.insert(it.key(), v);
    }
    return out;
}

// What the queue keeps of an entry to show it: {"kind": "Weight", "values": {"value": 72.4}, "at": …}
const auto KindKey = QStringLiteral("kind");
const auto ValuesKey = QStringLiteral("values");
const auto AtKey = QStringLiteral("at");

QMetaEnum kindNames()
{
    return QMetaEnum::fromType<EntryKind>();
}

QHash<QString, double> numbersIn(const QJsonObject &values)
{
    QHash<QString, double> out;
    for (auto it = values.begin(); it != values.end(); ++it) {
        out.insert(it.key(), it.value().toDouble());
    }
    return out;
}

Entry::State shown(OutboxItem::State state)
{
    switch (state) {
    case OutboxItem::State::Sending:
        return Entry::Sending;
    case OutboxItem::State::Refused:
        return Entry::Refused;
    case OutboxItem::State::Foreign:
        return Entry::Foreign;
    case OutboxItem::State::Unassigned:
        return Entry::Unassigned;
    case OutboxItem::State::Waiting:
        break;
    }
    return Entry::Waiting;
}

} // namespace

Entry::Entry(kladde::Outbox *outbox, const Modules *modules, QObject *parent)
    : QObject(parent)
    , m_outbox(outbox)
    , m_modules(modules)
{
    connect(modules, &Modules::changed, this, &Entry::kindsChanged);
    connect(outbox, &kladde::Outbox::changed, this, &Entry::openChanged);
}

QVariantList Entry::open() const
{
    QVariantList out;
    const QList<OutboxItem> items = m_outbox->items();
    for (const OutboxItem &item : items) {
        const auto kind = EntryKind(kindNames().keyToValue(item.about.value(KindKey).toString().toLatin1().constData()));
        const State state = shown(item.state);
        out << QVariantMap{
            {QStringLiteral("id"), QString::fromLatin1(item.id)},
            {QStringLiteral("kind"), int(kind)},
            {QStringLiteral("value"), kladde::entryText(kind, numbersIn(item.about.value(ValuesKey).toObject()))},
            {QStringLiteral("at"), QDateTime::fromString(item.about.value(AtKey).toString(), Qt::ISODateWithMs)},
            {QStringLiteral("state"), int(state)},
            {QStringLiteral("note"), Errors::describe(item.problemStatus, item.problem)},
            {QStringLiteral("certain"), !item.uncertain},
        };
    }
    return out;
}

int Entry::count(QList<State> states) const
{
    const QList<OutboxItem> items = m_outbox->items();
    return int(std::count_if(items.begin(), items.end(), [&](const OutboxItem &i) { return states.contains(shown(i.state)); }));
}

int Entry::waiting() const
{
    return count({Waiting});
}

int Entry::refused() const
{
    return count({Refused});
}

int Entry::undecided() const
{
    return count({Foreign, Unassigned});
}

QString Entry::warning() const
{
    // What would be lost stands first and is never hidden by the rest.
    QStringList out;
    if (!m_outbox->kept() && !m_outbox->items().isEmpty()) {
        out << tr("What waits here is lost when Kladde closes: the system keychain or the storage did not answer, or Kladde runs twice.");
    }
    if (m_outbox->lost()) {
        out << tr("Entries of an earlier start cannot be read: the system keychain has no key for them. Kladde tries again at every start.");
    }
    if (m_outbox->locked() && m_outbox->silent()) {
        out << tr("Entries of an earlier start wait here, but the system keychain does not give their key right now. Kladde keeps asking.");
    }
    return out.join(QLatin1Char(' '));
}

QList<kladde::EntryKind> Entry::kinds() const
{
    QList<kladde::EntryKind> out = kladde::entryKinds();
    out.removeIf([this](kladde::EntryKind kind) { return !m_modules->shows(kind); });
    return out;
}

QStringList Entry::invalidFields(kladde::EntryKind kind, const QVariantMap &values) const
{
    return kladde::validateEntry(kind, numbers(values));
}

QString Entry::range(kladde::EntryKind kind, const QString &field) const
{
    const QLocale locale;
    for (const kladde::EntryField &f : kladde::entryFields(kind)) {
        if (f.name == field)
            return QStringLiteral("%1 – %2").arg(locale.toString(f.min), locale.toString(f.max));
    }
    return {};
}

void Entry::save(kladde::EntryKind kind, const QVariantMap &values, const QDateTime &at, const QString &note)
{
    const QHash<QString, double> v = numbers(values);
    if (!kladde::validateEntry(kind, v).isEmpty())
        return;

    QJsonObject shownValues;
    for (auto it = v.begin(); it != v.end(); ++it) {
        shownValues.insert(it.key(), it.value());
    }
    const QJsonObject about{{KindKey, QString::fromLatin1(kindNames().valueToKey(int(kind)))},
                            {ValuesKey, shownValues},
                            {AtKey, at.toUTC().toString(Qt::ISODateWithMs)}};

    if (kind == EntryKind::Mood) {
        m_outbox->add(QStringLiteral("/api/mood-entries"),
                      kladde::moodBody(qRound(v.value(QStringLiteral("value"))), at, note.trimmed()), about);
    } else {
        const QList<QJsonObject> bodies = kladde::measurementBodies(kind, v, at, note.trimmed());
        QJsonArray array;
        for (const QJsonObject &b : bodies)
            array << b;
        m_outbox->add(QStringLiteral("/api/measurements"), bodies.size() == 1 ? QJsonValue(bodies.first()) : QJsonValue(array), about);
    }
    Q_EMIT saved();
}

void Entry::discard(const QString &id)
{
    m_outbox->discard(id.toLatin1());
}

void Entry::retry(const QString &id)
{
    m_outbox->retry(id.toLatin1());
}
