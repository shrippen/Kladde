#include "reminders.h"

#include "modules.h"
#include "moments.h"

#include <algorithm>

using kladde::Reminder;
using kladde::ReminderChange;

namespace {

// HealthLog waits five seconds for more values, then it matches them.
constexpr qint64 MatchSeconds = 60;

} // namespace

Reminders::Reminders(kladde::Session *session, kladde::Cache *cache, const Modules *modules, kladde::Outbox *outbox, QObject *parent)
    : QObject(parent)
    , m_cache(cache)
    , m_modules(modules)
    , m_outbox(outbox)
    , m_pending(outbox)
{
    using namespace std::chrono_literals;
    m_minute.setInterval(1min);
    connect(&m_minute, &QTimer::timeout, this, &Reminders::tick);

    connect(modules, &Modules::changed, this, &Reminders::changed);
    connect(outbox, &kladde::Outbox::changed, this, &Reminders::changed);
    connect(outbox, &kladde::Outbox::sent, this, [this](const kladde::OutboxItem &item) {
        const bool said = EnteredReminder::fromJson(item.about).has_value();
        const bool value = !item.takingBack && Entered::fromJson(item.about).has_value();
        if (said || value) {
            m_pending.sent(item);
        }
        if (value) {
            m_valueSent = m_clock();
        }
        if (said) {
            reload();
        }
    });
    connect(outbox, &kladde::Outbox::refused, this, [this](const kladde::OutboxItem &item) {
        if (EnteredReminder::fromJson(item.about)) {
            reload(); // it may be gone there
        }
    });
    connect(outbox, &kladde::Outbox::discarded, this, [this](const kladde::OutboxItem &item) {
        if (item.uncertain && EnteredReminder::fromJson(item.about)) {
            reload();
        }
    });
    // Another user or none.
    connect(session, &kladde::Session::generationChanged, this, &Reminders::clear);
    connect(session, &kladde::Session::opened, this, &Reminders::reload);
}

void Reminders::clear()
{
    ++m_request;
    m_pending.clear();
    m_all.clear();
    m_asked = 0;
    m_matched = 0;
    m_valueSent = {};
    m_loadedAt = {};
    m_failed = false;
    m_minute.stop();
    Q_EMIT changed();
}

void Reminders::reload()
{
    const bool matched = !m_valueSent.isValid() || m_valueSent.secsTo(m_clock()) > MatchSeconds;
    m_cache->get(kladde::remindersPath(), [this, matched, request = ++m_request](const kladde::Cache::Answer &answer) {
        if (request != m_request) {
            return;
        }
        // The kept one may be from the minute after the value.
        if (matched && answer.reply.ok() && !answer.keptAt.isValid()) {
            m_matched = answer.asked;
        }
        take(answer);
    });
}

void Reminders::take(const kladde::Cache::Answer &answer)
{
    // The kept one can come after a failure: that still holds.
    m_failed = answer.keptAt.isValid() ? m_failed : !answer.reply.ok();
    if (answer.reply.ok()) {
        m_loadedAt = answer.keptAt.isValid() ? answer.keptAt : m_clock();
        m_all = kladde::parseReminders(answer.reply.data().toArray());
        m_asked = answer.asked;
        m_minute.start();
    }
    Q_EMIT changed();
}

void Reminders::tick()
{
    // Only what reads differently now is told: a page redraws its rows with every change.
    const QVariantList now = due();
    if (now != m_lastTick) {
        m_lastTick = now;
        Q_EMIT changed();
    }
}

QList<Reminder> Reminders::current() const
{
    QList<Reminder> out = m_all;
    const QDateTime now = m_clock();
    out.removeIf([&](const Reminder &r) {
        const auto kind = r.kind();
        return r.dueAt > now || r.isQuestionnaire() || (kind && !m_modules->shows(*kind));
    });

    const QList<ReminderChange> said = m_pending.reminders(m_asked);
    for (const ReminderChange &change : said) {
        out.removeIf([&change](const Reminder &r) { return r.id == change.reminder; });
    }
    const QList<Pending::Value> entered = m_pending.values(m_matched);
    for (const Pending::Value &value : entered) {
        out.removeIf([&value](const Reminder &r) {
            const auto kind = r.kind();
            return kind && value.id.isEmpty() && kladde::metricOf(*kind) == value.metric.kind && (!r.doneAt.isValid() || value.at > r.doneAt);
        });
    }
    return out;
}

QString Reminders::asOf() const
{
    return m_failed && m_loadedAt.isValid() ? Moments::near(m_loadedAt, m_clock()) : QString();
}

QVariantList Reminders::due() const
{
    QVariantList out;
    const QDateTime now = m_clock();
    const QList<Reminder> all = current();
    for (const Reminder &r : all) {
        const auto kind = r.kind();
        out << QVariantMap{{QStringLiteral("id"), r.id},
                           {QStringLiteral("label"), r.label},
                           {QStringLiteral("when"), Moments::near(r.dueAt, now)},
                           {QStringLiteral("kind"), kind ? int(*kind) : -1}};
    }
    return out;
}

void Reminders::later(const QString &id, int days)
{
    say({id, ReminderChange::What::Later, m_clock().date().addDays(days)});
}

void Reminders::say(const ReminderChange &change)
{
    const QList<Reminder> all = current();
    const auto it = std::find_if(all.begin(), all.end(), [&change](const Reminder &r) { return r.id == change.reminder; });
    if (it == all.end()) {
        return;
    }
    // Said anew: what was said before and waits for the user's decision is void.
    const QList<kladde::OutboxItem> items = m_outbox->items();
    for (const kladde::OutboxItem &item : items) {
        const auto before = EnteredReminder::fromJson(item.about);
        const bool open = item.state == kladde::OutboxItem::State::Old || item.state == kladde::OutboxItem::State::Refused;
        if (before && before->change.reminder == change.reminder && item.ours && open) {
            m_outbox->discard(item.id);
        }
    }
    m_outbox->add({kladde::reminderCall(change)}, EnteredReminder{change, it->label, m_clock()}.toJson());
}
