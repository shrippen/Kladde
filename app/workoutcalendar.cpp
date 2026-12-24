#include "workoutcalendar.h"

#include "errors.h"
#include "workouts.h"

#include <algorithm>

using kladde::Workout;

WorkoutCalendar::WorkoutCalendar(kladde::Session *session, kladde::Cache *cache, Workouts *workouts, QObject *parent)
    : QObject(parent)
    , m_cache(cache)
    , m_workouts(workouts)
{
    // Another user or none.
    connect(session, &kladde::Session::generationChanged, this, [this] {
        clear();
        Q_EMIT changed();
    });
    // The units of the rows.
    connect(workouts, &Workouts::changed, this, &WorkoutCalendar::changed);
}

void WorkoutCalendar::clear()
{
    ++m_request;
    m_all.clear();
    m_keptAt = {};
    m_loading = false;
    m_error.clear();
}

void WorkoutCalendar::open()
{
    turnTo(MonthPage(m_clock().date()));
}

void WorkoutCalendar::turnTo(const MonthPage &page)
{
    clear();
    m_page = page;
    m_day = today();
    m_loading = true;
    Q_EMIT changed();
    m_cache->get(kladde::workoutMonthPath(m_page.first()), [this, request = ++m_request](const kladde::Cache::Answer &answer) {
        if (request == m_request) {
            take(answer);
        }
    });
}

void WorkoutCalendar::take(const kladde::Cache::Answer &answer)
{
    if (!answer.keptAt.isValid()) {
        m_loading = false;
        m_error = answer.reply.ok() ? QString() : Errors::describe(answer.reply);
    }
    if (answer.reply.ok()) {
        m_all = kladde::parseWorkouts(answer.reply.data().toObject());
        m_keptAt = answer.keptAt;
    }
    Q_EMIT changed();
}

void WorkoutCalendar::choose(int day)
{
    m_day = day;
    Q_EMIT changed();
}

void WorkoutCalendar::previous()
{
    turnTo(m_page.previous());
}

void WorkoutCalendar::next()
{
    if (hasNext()) {
        turnTo(m_page.next());
    }
}

void WorkoutCalendar::show(const QString &id)
{
    const auto it = std::find_if(m_all.begin(), m_all.end(), [&id](const Workout &w) { return w.id == id; });
    if (it != m_all.end()) {
        m_workouts->show(*it);
    }
}

QString WorkoutCalendar::error() const
{
    return m_error.isEmpty() || !m_keptAt.isValid() ? m_error : Errors::describeKept(m_error, m_keptAt);
}

QVariantMap WorkoutCalendar::counts() const
{
    QVariantMap out;
    for (const Workout &w : m_all) {
        const QDate day = w.at.toLocalTime().date();
        if (m_page.holds(day)) {
            const QString key = QString::number(day.day());
            out.insert(key, out.value(key).toInt() + 1);
        }
    }
    return out;
}

QVariantList WorkoutCalendar::rows() const
{
    QVariantList out;
    for (const Workout &w : m_all) {
        const QDate day = w.at.toLocalTime().date();
        if (m_page.holds(day) && day.day() == m_day) {
            out.prepend(m_workouts->row(w));
        }
    }
    return out;
}
