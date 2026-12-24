#include "reminders.h"

#include "modules.h"
#include "moments.h"

#include <algorithm>

using kladde::Reminder;
using kladde::ReminderChange;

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
        // HealthLog takes a moment to match a value: that answer waits for the next round.
        if (said || Entered::fromJson(item.about)) {
            m_pending.sent(item);
        }
        if (said) {
            reload();
        }
    });
    const auto look = [this](const kladde::OutboxItem &item) {
        if (item.uncertain && EnteredReminder::fromJson(item.about)) {
            reload();
        }
    };
    connect(outbox, &kladde::Outbox::refused, this, look);
    connect(outbox, &kladde::Outbox::discarded, this, look);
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
    m_known = true;
    m_minute.stop();
    Q_EMIT changed();
}

void Reminders::reload()
{
    m_cache->get(kladde::remindersPath(), [this, request = ++m_request](const kladde::Cache::Answer &answer) {
        if (request == m_request) {
            take(answer);
        }
    });
}

void Reminders::take(const kladde::Cache::Answer &answer)
{
    m_known = answer.reply.ok() || !m_all.isEmpty();
    if (answer.reply.ok()) {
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
    const QList<Pending::Item> entered = m_pending.items(m_asked);
    for (const Pending::Item &item : entered) {
        const Entered &e = item.entered;
        out.removeIf([&e](const Reminder &r) { return e.what == Entered::What::New && r.kind() == e.kind && (!r.doneAt.isValid() || e.at > r.doneAt); });
    }
    return out;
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
    m_outbox->add({kladde::reminderCall(change)}, EnteredReminder{change, it->label, m_clock()}.toJson());
}
