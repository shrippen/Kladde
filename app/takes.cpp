#include "takes.h"

#include "errors.h"
#include "moments.h"

#include <algorithm>

using kladde::Intake;
using kladde::Take;

namespace {

// Where it stands in the list; one skipped has only the time planned.
QDateTime momentOf(const Take &take)
{
    return take.takenAt.isValid() ? take.takenAt : take.slot;
}

} // namespace

Takes::Takes(kladde::Session *session, kladde::Cache *cache, kladde::Outbox *outbox, QObject *parent)
    : QObject(parent)
    , m_session(session)
    , m_cache(cache)
    , m_outbox(outbox)
    , m_pending(outbox)
{
    // Another user or none.
    connect(session, &kladde::Session::generationChanged, this, [this] {
        m_pending.clear();
        m_lost.clear();
        clear();
        m_medication.clear();
        Q_EMIT changed();
    });
    connect(outbox, &kladde::Outbox::changed, this, &Takes::changed);
    const auto reload = [this](const kladde::OutboxItem &item) {
        const std::optional<EnteredDose> entered = EnteredDose::fromJson(item.about);
        if (entered && entered->intake.medication == m_medication) {
            fetch(m_loading ? m_wanted : m_limit);
        }
    };
    connect(outbox, &kladde::Outbox::sent, this, [this, reload](const kladde::OutboxItem &item) {
        m_pending.sent(item);
        reload(item);
    });
    // What HealthLog has is not what is shown here.
    const auto doubt = [this, reload](const kladde::OutboxItem &item) {
        const std::optional<EnteredDose> entered = EnteredDose::fromJson(item.about);
        if (entered && entered->unsure() && item.uncertain) {
            m_lost.insert(entered->intake.medication, kladde::Cache::moment());
        }
        reload(item);
    };
    connect(outbox, &kladde::Outbox::refused, this, doubt);
    connect(outbox, &kladde::Outbox::discarded, this, [doubt](const kladde::OutboxItem &item) {
        if (item.uncertain) {
            doubt(item);
        }
    });
}

void Takes::clear()
{
    ++m_request;
    m_takes.clear();
    m_limit = PageSize;
    m_total = 0;
    m_asked = 0;
    m_keptAt = {};
    m_loading = false;
    m_error.clear();
}

void Takes::open(const QString &medication, const QString &name)
{
    clear();
    m_medication = medication;
    m_name = name;
    Q_EMIT opened();
    fetch(PageSize);
}

void Takes::reload()
{
    m_outbox->flush();
    if (!m_loading) {
        fetch(m_limit);
    }
}

void Takes::loadMore()
{
    if (!m_loading && more()) {
        fetch(std::min(m_limit + PageSize, MostRows));
    }
}

void Takes::fetch(int limit)
{
    m_loading = true;
    m_wanted = limit;
    Q_EMIT changed();
    const auto done = [this, limit, request = ++m_request](const kladde::Cache::Answer &answer) {
        if (request == m_request) {
            take(answer, limit);
        }
    };
    const QString path = kladde::takesPath(m_medication, limit);
    // Without a connection there is the first page alone.
    if (limit == PageSize) {
        m_cache->get(path, done);
        return;
    }
    m_session->get(path, [done, asked = kladde::Cache::moment()](const kladde::ApiReply &r) { done({r.trusted(), {}, asked}); });
}

void Takes::take(const kladde::Cache::Answer &answer, int limit)
{
    const bool kept = answer.keptAt.isValid();
    if (!kept) {
        m_loading = false;
    }
    if (!answer.reply.ok()) {
        m_error = Errors::describe(answer.reply);
        Q_EMIT changed();
        return;
    }
    // On screen may be more than the first page.
    if (!kept || m_takes.isEmpty()) {
        const QJsonObject data = answer.reply.data().toObject();
        m_takes = kladde::parseTakes(data);
        m_total = kladde::takesTotal(data);
        m_limit = limit;
        m_asked = answer.asked;
        m_keptAt = answer.keptAt;
        m_error.clear();
    }
    Q_EMIT changed();
}

QString Takes::error() const
{
    return m_error.isEmpty() || !m_keptAt.isValid() ? m_error : Errors::describeKept(m_error, m_keptAt);
}

bool Takes::unsure() const
{
    if (m_lost.value(m_medication) > m_asked) {
        return true;
    }
    const QList<Pending::Dose> pending = m_pending.doses(m_asked);
    return std::any_of(pending.begin(), pending.end(), [this](const Pending::Dose &p) { return p.entered.unsure() && p.entered.intake.medication == m_medication; });
}

QList<Takes::Row> Takes::current() const
{
    QList<Row> out;
    for (const Take &t : m_takes) {
        out << Row{t};
    }

    const QList<Pending::Dose> pending = m_pending.doses(m_asked);
    for (const Pending::Dose &p : pending) {
        const EnteredDose &e = p.entered;
        if (e.intake.medication != m_medication) {
            continue;
        }
        const auto same = [&e](const Row &row) { return !e.id.isEmpty() && row.take.id == e.id; };
        if (e.what != Entered::What::New) {
            out.removeIf(same);
        }
        if (e.what != Entered::What::Deletion) {
            const bool taken = e.intake.what == Intake::What::Taken;
            // For which dose of the plan a corrected one counts, HealthLog has yet to say.
            out << Row{{e.id, e.unsure() ? e.intake.at : e.intake.slot, taken ? e.intake.at : QDateTime()}, p.state == Pending::State::Waits, false};
        }
    }
    // It can come to another one's dose and replace it: what is said of that one then would hit it.
    if (unsure()) {
        for (Row &row : out) {
            row.settled = false;
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Row &a, const Row &b) { return momentOf(a.take) > momentOf(b.take); });
    return out;
}

QVariantList Takes::rows() const
{
    const QDateTime now = m_clock();
    QVariantList out;
    const QList<Row> all = current();
    for (const Row &row : all) {
        const Take &t = row.take;
        // One as needed has its own time there.
        const bool planned = t.slot.isValid() && t.slot != t.takenAt;
        out << QVariantMap{
            {QStringLiteral("id"), row.settled ? t.id : QString()},
            {QStringLiteral("when"), Moments::full(momentOf(t), now)},
            {QStringLiteral("at"), momentOf(t)},
            {QStringLiteral("planned"), planned ? Moments::full(t.slot, now) : QString()},
            {QStringLiteral("skipped"), !t.takenAt.isValid()},
            {QStringLiteral("amount"), t.amount},
            {QStringLiteral("automatic"), t.automatic},
            {QStringLiteral("waits"), row.waits},
        };
    }
    return out;
}

std::optional<Take> Takes::find(const QString &id) const
{
    const QList<Row> all = current();
    // A correction can give the dose another id in HealthLog: the next one waits for its answer.
    const auto it = std::find_if(all.begin(), all.end(), [&id](const Row &row) { return row.settled && row.take.id == id; });
    return it == all.end() ? std::nullopt : std::optional(it->take);
}

bool Takes::isPast(const QDateTime &at) const
{
    return at.isValid() && at <= m_clock();
}

bool Takes::keepsDose(const QString &id, const QDateTime &at) const
{
    const std::optional<Take> take = find(id);
    return take && kladde::keepsDose(*take, at);
}

bool Takes::change(const QString &id, const QDateTime &at)
{
    const std::optional<Take> before = find(id);
    if (!before || !isPast(at)) {
        return false;
    }
    queue(Entered::What::Change, *before, {m_medication, before->slot, {}, at, Intake::What::Taken, kladde::keepsDose(*before, at)},
          kladde::changeTakeCall(m_medication, *before, at));
    return true;
}

bool Takes::remove(const QString &id)
{
    const std::optional<Take> before = find(id);
    if (!before) {
        return false;
    }
    const Intake::What what = before->takenAt.isValid() ? Intake::What::Taken : Intake::What::Skipped;
    queue(Entered::What::Deletion, *before, {m_medication, before->slot, {}, momentOf(*before), what}, kladde::removeTakeCall(m_medication, id));
    return true;
}

void Takes::queue(Entered::What what, const Take &before, const Intake &after, const kladde::OutboxCall &call)
{
    m_outbox->add({call}, EnteredDose{after, m_name, what, before.id, before.takenAt}.toJson());
}
