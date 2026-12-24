#include "entries.h"

#include "entry.h"
#include "errors.h"

#include <QLocale>

#include <algorithm>

using kladde::EntryKind;
using kladde::Reading;

namespace {

// HealthLog's most for one question over a time.
constexpr int WindowLimit = 5000;

const auto ValueField = QStringLiteral("value");
const auto Context = QStringLiteral("context");

QString mainField(EntryKind kind)
{
    const QList<kladde::StoredField> fields = kladde::storedFields(kind);
    return fields.isEmpty() ? ValueField : fields.constFirst().field;
}

// In the cache, under one name whatever time it spans: the next answer takes the last one's place.
QString restName(const kladde::RestQuery &query)
{
    return QStringLiteral("entries/") + query.field + QLatin1Char('/') + query.source;
}

QString sourceName(const Reading &reading)
{
    static const QHash<QString, QString> brands{
        {QStringLiteral("WITHINGS"), QStringLiteral("Withings")},   {QStringLiteral("WHOOP"), QStringLiteral("WHOOP")},
        {QStringLiteral("FITBIT"), QStringLiteral("Fitbit")},       {QStringLiteral("NIGHTSCOUT"), QStringLiteral("Nightscout")},
        {QStringLiteral("POLAR"), QStringLiteral("Polar")},         {QStringLiteral("OURA"), QStringLiteral("Oura")},
        {QStringLiteral("TELEGRAM"), QStringLiteral("Telegram")},   {QStringLiteral("HEALTH_CONNECT"), QStringLiteral("Health Connect")},
        {QStringLiteral("COMPUTED"), QStringLiteral("HealthLog")},
    };
    if (reading.source == QLatin1String("MANUAL")) {
        return Entries::tr("by hand");
    }
    if (reading.source == QLatin1String("APPLE_HEALTH")) {
        // Kladde's sync and the iPhone app write the same source.
        return Entries::tr("from the phone");
    }
    if (reading.source == QLatin1String("IMPORT")) {
        return Entries::tr("imported");
    }
    if (reading.source == QLatin1String("EXTERNAL")) {
        return Entries::tr("from another app");
    }
    return brands.value(reading.source, reading.source);
}

// What the form shows: no thousands mark, it would read back as a decimal one.
QVariantMap fieldTexts(const QHash<QString, double> &shown)
{
    QLocale locale;
    locale.setNumberOptions(QLocale::OmitGroupSeparator);
    QVariantMap out;
    for (auto it = shown.begin(); it != shown.end(); ++it) {
        out.insert(it.key(), locale.toString(it.value(), 'f', QLocale::FloatingPointShortest));
    }
    return out;
}

Reading readingOf(const Entered &entered)
{
    Reading r;
    r.kind = entered.kind;
    r.values = entered.values;
    r.at = entered.at;
    r.note = entered.note;
    r.source = QStringLiteral("MANUAL");
    return r;
}

} // namespace

Entries::Entries(kladde::Session *session, kladde::Cache *cache, const AccountUnits *units, kladde::Outbox *outbox, QObject *parent)
    : QObject(parent)
    , m_session(session)
    , m_cache(cache)
    , m_units(units)
    , m_outbox(outbox)
    , m_pending(outbox)
{
    // Another user or none.
    connect(session, &kladde::Session::generationChanged, this, [this] {
        m_pending.clear();
        clear();
        Q_EMIT changed();
    });
    connect(units, &AccountUnits::changed, this, &Entries::changed);
    connect(outbox, &kladde::Outbox::changed, this, &Entries::changed);
    connect(outbox, &kladde::Outbox::sent, this, &Entries::sent);
}

void Entries::clear()
{
    ++m_request;
    m_readings.clear();
    m_loaded = 0;
    m_total = 0;
    m_asked = 0;
    m_keptAt = {};
    m_loading = false;
    m_error.clear();
    m_deleted.reset();
}

bool Entries::lists(const QString &metric) const
{
    const QList<EntryKind> kinds = kladde::entryKinds();
    return std::any_of(kinds.begin(), kinds.end(), [&metric](EntryKind k) { return kladde::metricOf(k) == metric && kladde::isListed(k); });
}

EntryKind Entries::kindOf(const QString &metric) const
{
    const QList<EntryKind> kinds = kladde::entryKinds();
    const auto it = std::find_if(kinds.begin(), kinds.end(), [&metric](EntryKind k) { return kladde::metricOf(k) == metric; });
    return it == kinds.end() ? EntryKind::Weight : *it;
}

// ── Asking ──

void Entries::open(EntryKind kind)
{
    clear();
    m_kind = kind;
    m_isOpen = true;
    Q_EMIT kindChanged();
    fetch(0);
}

void Entries::reload()
{
    if (m_isOpen) {
        // As many as are on screen.
        fetch(0, std::clamp(m_loaded, PageSize, MostRows));
    }
}

void Entries::loadMore()
{
    if (!m_loading && more()) {
        fetch(m_loaded);
    }
}

void Entries::fetch(int offset, int limit)
{
    m_loading = true;
    Q_EMIT changed();
    const auto pathOf = [this, offset](int rows) { return kladde::listPath(m_kind, mainField(m_kind), {rows, offset, {}, {}}); };
    const auto done = [this, offset, request = ++m_request](const kladde::Cache::Answer &answer) {
        if (request == m_request) {
            take({offset, {}, 0, answer.asked, answer.keptAt}, answer);
        }
    };
    // Without a connection there is the first page alone.
    if (offset == 0 && limit == PageSize) {
        m_cache->get(pathOf(limit), done);
        return;
    }
    // More than that asked for again: it takes the first page's place there.
    const QString kept = offset == 0 ? pathOf(PageSize) : QString();
    m_session->get(pathOf(limit), [this, done, kept, request = m_request, asked = kladde::Cache::moment()](const kladde::ApiReply &r) {
        const kladde::ApiReply reply = r.trusted();
        if (!kept.isEmpty() && request == m_request && reply.ok()) {
            m_cache->keep(kept, reply);
        }
        done({reply, {}, asked});
    });
}

void Entries::take(Page page, const kladde::Cache::Answer &answer)
{
    if (!answer.reply.ok()) {
        fail(answer.reply);
        return;
    }
    const QJsonObject data = answer.reply.data().toObject();
    page.rows.insert(mainField(m_kind), kladde::listRows(m_kind, data));
    page.total = kladde::listTotal(data);
    page.rest = kladde::restQueries(m_kind, page.rows.value(mainField(m_kind)));
    askRest(page);
}

// The other rows of the blood pressures on this page, over the time it spans.
void Entries::askRest(const Page &page)
{
    if (page.rest.isEmpty()) {
        finish(page);
        return;
    }
    const kladde::RestQuery query = page.rest.constFirst();
    if (page.keptAt.isValid()) {
        if (const auto kept = m_cache->kept(restName(query))) {
            takeRest(page, kept->reply);
        }
        return;
    }

    const auto moment = [](const QJsonValue &row) {
        return QDateTime::fromString(row[QLatin1String("measuredAt")].toString(), Qt::ISODateWithMs);
    };
    const QJsonArray main = page.rows.value(mainField(m_kind));
    const QString path = kladde::listPath(m_kind, query.field, {WindowLimit, int(page.part.size()), moment(main.last()), moment(main.first()), query.source});
    m_session->get(path, [this, page, request = m_request](const kladde::ApiReply &reply) {
        if (request == m_request) {
            takeRest(page, reply.trusted());
        }
    });
}

void Entries::takeRest(Page page, const kladde::ApiReply &reply)
{
    if (!reply.ok()) {
        fail(reply);
        return;
    }
    const QJsonObject data = reply.data().toObject();
    const QJsonArray rows = kladde::listRows(m_kind, data);
    for (const QJsonValue &row : rows) {
        page.part << row;
    }
    // More than one answer holds: the next part.
    if (!rows.isEmpty() && page.part.size() < kladde::listTotal(data)) {
        askRest(page);
        return;
    }

    const kladde::RestQuery query = page.rest.takeFirst();
    if (page.offset == 0 && !page.keptAt.isValid()) {
        m_cache->put(restName(query), {{QStringLiteral("measurements"), page.part}});
    }
    QJsonArray &all = page.rows[query.field];
    for (const QJsonValue &row : std::as_const(page.part)) {
        all << row;
    }
    page.part = {};
    askRest(page);
}

void Entries::finish(const Page &page)
{
    const QList<Reading> readings = kladde::parseReadings(m_kind, page.rows);
    if (page.offset == 0) {
        m_readings = readings;
        m_asked = page.asked;
        m_keptAt = page.keptAt;
    } else {
        m_readings += readings;
    }
    m_loaded = page.offset + int(page.rows.value(mainField(m_kind)).size());
    m_total = page.total;
    if (!page.keptAt.isValid()) {
        m_loading = false;
        m_error.clear();
    }
    Q_EMIT changed();
}

void Entries::fail(const kladde::ApiReply &reply)
{
    m_loading = false;
    m_error = Errors::describe(reply);
    Q_EMIT changed();
}

QString Entries::error() const
{
    return m_error.isEmpty() || !m_keptAt.isValid() ? m_error : Errors::describeKept(m_error, m_keptAt);
}

// ── What is shown ──

QList<Entries::Row> Entries::current() const
{
    QList<Row> out;
    for (const Reading &r : m_readings) {
        out << Row{r, false};
    }

    const QList<Pending::Item> items = m_pending.items(m_asked);
    for (const Pending::Item &item : items) {
        const Entered &e = item.entered;
        if (e.kind != m_kind) {
            continue;
        }
        const bool waits = item.state == Pending::State::Waits;
        const auto same = [&e](const Row &row) { return row.reading.id() == e.id; };
        switch (e.what) {
        case Entered::What::New:
            out << Row{readingOf(e), waits};
            break;
        case Entered::What::Deletion:
            out.removeIf(same);
            break;
        case Entered::What::Change:
            for (Row &row : out) {
                if (same(row)) {
                    row.reading.values = e.values;
                    row.reading.at = e.at;
                    row.reading.note = e.note;
                    row.waits = waits;
                }
            }
            break;
        case Entered::What::Restoration:
            // Still there if its deletion never went out; else HealthLog's next answer brings it.
            for (const Reading &r : m_readings) {
                if (r.id() == e.id && std::none_of(out.begin(), out.end(), same)) {
                    out << Row{r, waits};
                }
            }
            break;
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Row &a, const Row &b) { return a.reading.at > b.reading.at; });
    return out;
}

QVariantList Entries::rows() const
{
    QVariantList out;
    const QList<Row> all = current();
    for (const Row &row : all) {
        const QHash<QString, double> shown = kladde::shownValues(m_kind, row.reading.values, m_units->current());
        out << QVariantMap{
            {QStringLiteral("id"), row.reading.id()},
            {QStringLiteral("text"), kladde::entryText(m_kind, shown)},
            {QStringLiteral("at"), row.reading.at},
            {QStringLiteral("note"), row.reading.note},
            {QStringLiteral("source"), sourceName(row.reading)},
            {QStringLiteral("waits"), row.waits},
            {QStringLiteral("fields"), fieldTexts(shown)},
            {QStringLiteral("ours"), row.reading.valueIsOurs()},
            {QStringLiteral("timeStays"), row.reading.timeStays()},
        };
    }
    return out;
}

std::optional<Reading> Entries::find(const QString &id) const
{
    const QList<Row> all = current();
    const auto it = std::find_if(all.begin(), all.end(), [&id](const Row &row) { return !id.isEmpty() && row.reading.id() == id; });
    return it == all.end() ? std::nullopt : std::optional<Reading>(it->reading);
}

QString Entries::deleted() const
{
    return m_deleted ? kladde::entryText(m_deleted->kind, kladde::shownValues(m_deleted->kind, m_deleted->values, m_units->current())) : QString();
}

// ── Doing ──

// A value left as it was shown is the one HealthLog has: 82.4 kg reads 181.7 lb, which would
// come back as 82.42.
QHash<QString, double> Entries::typedValues(const Reading &before, const QVariantMap &values) const
{
    const kladde::Units &units = m_units->current();
    const QHash<QString, double> shown = Entry::numbers(values);
    if (shown.contains(ValueField) && shown.value(ValueField) == kladde::shownValues(m_kind, before.values, units).value(ValueField)) {
        QHash<QString, double> out = shown;
        out.insert(ValueField, before.values.value(ValueField));
        return out;
    }
    return kladde::storedValues(m_kind, shown, units);
}

QStringList Entries::invalidFields(const QString &id, const QVariantMap &values) const
{
    const std::optional<Reading> before = find(id);
    if (!before) {
        return {};
    }
    QStringList invalid = kladde::validateEntry(m_kind, typedValues(*before, values));
    // Glucose HealthLog has without a context stays without.
    if (!before->values.contains(Context) && !values.contains(Context)) {
        invalid.removeAll(Context);
    }
    return invalid;
}

bool Entries::change(const QString &id, const QVariantMap &values, const QDateTime &at, const QString &note)
{
    const std::optional<Reading> before = find(id);
    if (!before) {
        return false;
    }
    const QHash<QString, double> typed = typedValues(*before, values);
    if (before->valueIsOurs() && !invalidFields(id, values).isEmpty()) {
        return false;
    }
    Reading after = *before;
    if (before->valueIsOurs()) {
        after.values = typed;
    }
    if (at.isValid() && !before->timeStays()) {
        after.at = at;
    }
    after.note = note.trimmed();
    queue(Entered::What::Change, after, before->at, kladde::changeCalls(*before, after));
    return true;
}

bool Entries::remove(const QString &id)
{
    const std::optional<Reading> reading = find(id);
    if (!reading) {
        return false;
    }
    m_deleted = reading;
    queue(Entered::What::Deletion, *reading, reading->at, kladde::removeCalls(*reading));
    return true;
}

void Entries::restore()
{
    if (!m_deleted) {
        return;
    }
    const Reading reading = *m_deleted;
    m_deleted.reset();
    // Not gone out: as if it had never been.
    const QList<kladde::OutboxItem> items = m_outbox->items();
    for (const kladde::OutboxItem &item : items) {
        const std::optional<Entered> e = Entered::fromJson(item.about);
        const bool deletion = e && e->what == Entered::What::Deletion && e->id == reading.id();
        if (deletion && item.state == kladde::OutboxItem::State::Waiting && !item.uncertain) {
            m_outbox->discard(item.id);
            Q_EMIT changed();
            return;
        }
    }
    queue(Entered::What::Restoration, reading, reading.at, kladde::restoreCalls(reading));
}

void Entries::queue(Entered::What what, const Reading &reading, const QDateTime &was, const QList<kladde::OutboxCall> &calls)
{
    if (!calls.isEmpty()) {
        m_outbox->add(calls, Entered{reading.kind, reading.values, reading.at, what, reading.id(), was, reading.note}.toJson(), kladde::spotOf(reading.kind, was));
    }
    Q_EMIT changed();
}

void Entries::sent(const kladde::OutboxItem &item)
{
    m_pending.sent(item);
    const std::optional<Entered> entered = Entered::fromJson(item.about);
    if (m_isOpen && entered && entered->kind == m_kind) {
        reload();
    }
}
