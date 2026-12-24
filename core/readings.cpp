#include "readings.h"

#include <QSet>
#include <QUrlQuery>

namespace kladde {

namespace {

const auto Value = QStringLiteral("value");
const auto Context = QStringLiteral("context");
const auto Measurements = QStringLiteral("/api/measurements");
const auto Pulse = QStringLiteral("pulse");
// HealthLog's ids of means over a time: never what a cuff measured.
const auto MeanMark = QLatin1String("stats:");
const auto Moods = QStringLiteral("/api/mood-entries");

const QString &base(EntryKind kind)
{
    return kind == EntryKind::Mood ? Moods : Measurements;
}

QString text(const QJsonObject &row, const char *key)
{
    return row.value(QLatin1String(key)).toString();
}

QDateTime moment(const QJsonObject &row)
{
    return QDateTime::fromString(text(row, "measuredAt"), Qt::ISODateWithMs);
}

// Kladde's sync and the iPhone app; HealthLog's import of a Health Connect file.
bool isPhone(const QString &source)
{
    return source == QLatin1String("APPLE_HEALTH") || source == QLatin1String("HEALTH_CONNECT");
}

Reading moodReading(const QJsonObject &row)
{
    Reading r;
    r.kind = EntryKind::Mood;
    r.ids.insert(Value, text(row, "id"));
    r.values.insert(Value, moodOf(text(row, "mood")));
    r.at = QDateTime::fromString(text(row, "moodLoggedAt"), Qt::ISODateWithMs);
    r.note = text(row, "note");
    r.source = text(row, "source");
    return r;
}

// Rows of one reading have the same.
QString readingKey(const QJsonObject &row)
{
    return text(row, "source") + QLatin1Char(' ') + QString::number(moment(row).toMSecsSinceEpoch());
}

void put(Reading &reading, const StoredField &field, const QJsonObject &row)
{
    reading.ids.insert(field.field, text(row, "id"));
    reading.values.insert(field.field, row.value(QLatin1String("value")).toDouble() / field.factor);
}

// Only what differs: HealthLog refuses a value of a connected service, also the same one again
// when it rounds it.
QJsonObject changed(const Reading &before, const Reading &after, const StoredField &field)
{
    QJsonObject body;
    if (before.values.value(field.field) != after.values.value(field.field)) {
        body.insert(QStringLiteral("value"), after.values.value(field.field) * field.factor);
    }
    if (before.at != after.at) {
        body.insert(QStringLiteral("measuredAt"), utc(after.at));
    }
    if (before.note != after.note) {
        body.insert(QStringLiteral("notes"), after.note.isEmpty() ? QJsonValue() : QJsonValue(after.note));
    }
    if (after.values.contains(Context) && before.values.value(Context, -1) != after.values.value(Context)) {
        body.insert(QStringLiteral("glucoseContext"), contextName(GlucoseContext(int(after.values.value(Context)))));
    }
    return body;
}

QList<OutboxCall> moodChange(const Reading &before, const Reading &after)
{
    QJsonObject body;
    if (before.values.value(Value) != after.values.value(Value)) {
        body.insert(QStringLiteral("mood"), moodName(qRound(after.values.value(Value))));
    }
    if (before.at != after.at) {
        body.insert(QStringLiteral("moodLoggedAt"), utc(after.at));
    }
    if (before.note != after.note) {
        body.insert(QStringLiteral("note"), after.note.isEmpty() ? QJsonValue() : QJsonValue(after.note));
    }
    if (body.isEmpty()) {
        return {};
    }
    return {{OutboxCall::Verb::Put, Moods + QLatin1Char('/') + before.id(), body}};
}

} // namespace

QString Reading::id() const
{
    const QList<StoredField> fields = storedFields(kind);
    return ids.value(fields.isEmpty() ? Value : fields.constFirst().field);
}

bool Reading::valueIsOurs() const
{
    static const QSet<QString> ours{QStringLiteral("MANUAL"), QStringLiteral("APPLE_HEALTH"), QStringLiteral("EXTERNAL")};
    return kind == EntryKind::Mood || ours.contains(source);
}

bool Reading::timeStays() const
{
    return kind == EntryKind::BloodPressure && isPhone(source);
}

bool isListed(EntryKind kind)
{
    return kind != EntryKind::Sleep;
}

QString listPath(EntryKind kind, const QString &field, const ListQuery &query)
{
    QUrlQuery q;
    const QList<StoredField> fields = storedFields(kind);
    for (const StoredField &f : fields) {
        if (f.field == field) {
            q.addQueryItem(QStringLiteral("type"), f.type);
        }
    }
    q.addQueryItem(QStringLiteral("limit"), QString::number(query.limit));
    q.addQueryItem(QStringLiteral("offset"), QString::number(query.offset));
    q.addQueryItem(QStringLiteral("sortDir"), QStringLiteral("desc"));
    if (query.from.isValid()) {
        q.addQueryItem(QStringLiteral("from"), utc(query.from));
        q.addQueryItem(QStringLiteral("to"), utc(query.to));
    }
    if (!query.source.isEmpty()) {
        q.addQueryItem(QStringLiteral("sourceEq"), query.source);
    }
    return base(kind) + QLatin1Char('?') + q.toString(QUrl::FullyEncoded);
}

QJsonArray listRows(EntryKind kind, const QJsonObject &data)
{
    return data.value(kind == EntryKind::Mood ? QLatin1String("entries") : QLatin1String("measurements")).toArray();
}

int listTotal(const QJsonObject &data)
{
    return data.value(QLatin1String("meta")).toObject().value(QLatin1String("total")).toInt();
}

QList<RestQuery> restQueries(EntryKind kind, const QJsonArray &main)
{
    if (kind != EntryKind::BloodPressure || main.isEmpty()) {
        return {};
    }
    QList<RestQuery> out{{QStringLiteral("diastolic"), {}}};
    QSet<QString> seen;
    for (const QJsonValue &row : main) {
        const QString source = text(row.toObject(), "source");
        if (!isPhone(source) && !seen.contains(source)) {
            seen.insert(source);
            out << RestQuery{Pulse, source};
        }
    }
    return out;
}

QList<Reading> parseReadings(EntryKind kind, const QHash<QString, QJsonArray> &rows)
{
    QList<Reading> out;
    const QList<StoredField> fields = storedFields(kind);
    if (fields.isEmpty()) {
        for (const QJsonValue &row : rows.value(Value)) {
            out << moodReading(row.toObject());
        }
        return out;
    }

    QHash<QString, QHash<QString, QJsonObject>> others; // field -> key -> row
    for (const StoredField &f : fields.mid(1)) {
        for (const QJsonValue &v : rows.value(f.field)) {
            const QJsonObject row = v.toObject();
            const bool cuffs = !isPhone(text(row, "source")) && !text(row, "externalId").startsWith(MeanMark);
            if (f.field != Pulse || cuffs) {
                others[f.field].insert(readingKey(row), row);
            }
        }
    }
    for (const QJsonValue &v : rows.value(fields.constFirst().field)) {
        const QJsonObject row = v.toObject();
        Reading r;
        r.kind = kind;
        r.at = moment(row);
        r.note = text(row, "notes");
        r.source = text(row, "source");
        put(r, fields.constFirst(), row);
        if (const auto context = contextOf(text(row, "glucoseContext"))) {
            r.values.insert(Context, double(*context));
        }
        for (const StoredField &f : fields.mid(1)) {
            const QJsonObject other = others.value(f.field).value(readingKey(row));
            if (!other.isEmpty()) {
                put(r, f, other);
            }
        }
        if (kind != EntryKind::BloodPressure || r.values.contains(QStringLiteral("diastolic"))) {
            out << r;
        }
    }
    return out;
}

QList<OutboxCall> changeCalls(const Reading &before, const Reading &after)
{
    if (before.kind == EntryKind::Mood) {
        return moodChange(before, after);
    }
    QList<OutboxCall> out;
    const QList<StoredField> fields = storedFields(before.kind);
    for (const StoredField &f : fields) {
        const QString path = Measurements + QLatin1Char('/') + before.ids.value(f.field);
        if (!before.ids.contains(f.field)) {
            continue;
        }
        if (!after.values.contains(f.field)) {
            if (!before.values.contains(f.field)) {
                continue; // emptied by a change that waits already
            }
            out << OutboxCall{OutboxCall::Verb::Delete, path, {}}; // the pulse emptied
            continue;
        }
        const QJsonObject body = changed(before, after, f);
        if (!body.isEmpty()) {
            out << OutboxCall{OutboxCall::Verb::Put, path, body};
        }
    }
    return out;
}

QString spotOf(EntryKind kind, const QDateTime &at)
{
    return (kind == EntryKind::Mood ? QStringLiteral("mood ") : QStringLiteral("measurement ")) + utc(at);
}

QList<OutboxCall> removeCalls(const Reading &reading)
{
    return {{OutboxCall::Verb::Delete, base(reading.kind) + QLatin1Char('/') + reading.id(), {}}};
}

QList<OutboxCall> restoreCalls(const Reading &reading)
{
    QJsonArray ids;
    const QList<StoredField> fields = storedFields(reading.kind);
    for (const StoredField &f : fields) {
        // A pulse taken out before was deleted on its own: it stays so.
        if (reading.ids.contains(f.field) && reading.values.contains(f.field)) {
            ids << reading.ids.value(f.field);
        }
    }
    return {{OutboxCall::Verb::Post, base(reading.kind) + QStringLiteral("/restore"), QJsonObject{{QStringLiteral("ids"), ids}}}};
}

} // namespace kladde
