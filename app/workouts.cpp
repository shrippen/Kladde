#include "workouts.h"

#include "accountunits.h"
#include "errors.h"
#include "modules.h"
#include "moments.h"

#include <QLocale>

#include <algorithm>
#include <cmath>

using kladde::Workout;

namespace {

constexpr int PageSize = 50;
constexpr int MinuteSecs = 60;
constexpr int HourSecs = 3600;
constexpr double KmMetres = 1000;
constexpr double Tens = 10;

// "45 min", "1 h 5 min"; what is shorter than a minute counts as one.
QString lasting(int seconds)
{
    const int minutes = seconds > 0 ? std::max(1, qRound(double(seconds) / MinuteSecs)) : 0;
    const int hours = minutes / MinuteSecs;
    if (hours == 0) {
        return Workouts::tr("%1 min").arg(minutes);
    }
    return Workouts::tr("%1 h %2 min").arg(hours).arg(minutes % MinuteSecs);
}

// "12:30" since the start, "1:02:30" after an hour.
QString elapsed(int seconds)
{
    const QTime time = QTime(0, 0).addSecs(seconds);
    return time.toString(seconds >= HourSecs ? QStringLiteral("H:mm:ss") : QStringLiteral("m:ss"));
}

QString bpm(int value)
{
    return Workouts::tr("%1 bpm").arg(value);
}

QString kcal(double value)
{
    return Workouts::tr("%1 kcal").arg(qRound(value));
}

QVariantMap figure(const QString &label, const QString &value)
{
    return {{QStringLiteral("label"), label}, {QStringLiteral("value"), value}};
}

} // namespace

Workouts::Workouts(kladde::Session *session, kladde::Cache *cache, const Modules *modules, const AccountUnits *units, QObject *parent)
    : QObject(parent)
    , m_session(session)
    , m_cache(cache)
    , m_modules(modules)
    , m_units(units)
{
    connect(modules, &Modules::changed, this, &Workouts::availableChanged);
    connect(units, &AccountUnits::changed, this, [this] {
        Q_EMIT changed();
        Q_EMIT chosenChanged();
    });
    // Another user or none.
    connect(session, &kladde::Session::generationChanged, this, &Workouts::clear);
}

bool Workouts::available() const
{
    return m_modules->isOn(kladde::Module::Workouts);
}

void Workouts::clear()
{
    ++m_request;
    m_all.clear();
    m_next = 0;
    m_total = 0;
    m_keptAt = {};
    m_loading = false;
    m_error.clear();
    Q_EMIT changed();
    close();
}

void Workouts::reload()
{
    m_loading = true;
    Q_EMIT changed();
    m_cache->get(kladde::workoutsPath(PageSize, 0), [this, request = ++m_request](const kladde::Cache::Answer &answer) {
        if (request == m_request) {
            takeFirst(answer);
        }
    });
}

void Workouts::takeFirst(const kladde::Cache::Answer &answer)
{
    const bool kept = answer.keptAt.isValid();
    if (!kept) {
        m_loading = false;
        m_error = answer.reply.ok() ? QString() : Errors::describe(answer.reply);
    }
    // On screen may be more than the first page.
    if (answer.reply.ok() && (!kept || m_all.isEmpty())) {
        const QJsonObject data = answer.reply.data().toObject();
        m_all = kladde::parseWorkouts(data);
        m_total = kladde::workoutsTotal(data);
        m_next = PageSize;
        m_keptAt = answer.keptAt;
    }
    Q_EMIT changed();
}

void Workouts::loadMore()
{
    if (m_loading || !more()) {
        return;
    }
    m_loading = true;
    Q_EMIT changed();
    m_session->get(kladde::workoutsPath(PageSize, m_next), [this, request = ++m_request](const kladde::ApiReply &reply) {
        if (request == m_request) {
            takeMore(reply.trusted());
        }
    });
}

void Workouts::takeMore(const kladde::ApiReply &reply)
{
    m_loading = false;
    m_error = reply.ok() ? QString() : Errors::describe(reply);
    if (reply.ok()) {
        const QJsonObject data = reply.data().toObject();
        const QList<Workout> older = kladde::parseWorkouts(data);
        for (const Workout &w : older) {
            // A new one meanwhile moves the pages on.
            const bool there = std::any_of(m_all.begin(), m_all.end(), [&w](const Workout &other) { return other.id == w.id; });
            if (!there) {
                m_all << w;
            }
        }
        m_total = kladde::workoutsTotal(data);
        m_next += PageSize;
    }
    Q_EMIT changed();
}

QString Workouts::error() const
{
    return m_error.isEmpty() || !m_keptAt.isValid() ? m_error : Errors::describeKept(m_error, m_keptAt);
}

QString Workouts::distance(double metres) const
{
    const kladde::Scale scale = kladde::scaleOf(QStringLiteral("km"), m_units->current());
    return QStringLiteral("%1 %2").arg(QLocale().toString(scale.shown(metres / KmMetres), 'f', 1), scale.unit);
}

QString Workouts::climb(double metres) const
{
    const kladde::Scale scale = kladde::scaleOf(QStringLiteral("m"), m_units->current());
    return QStringLiteral("%1 %2").arg(qRound(scale.shown(metres))).arg(scale.unit);
}

QVariantList Workouts::rows() const
{
    QVariantList out;
    const QDateTime now = m_clock();
    for (const Workout &w : m_all) {
        QStringList about{lasting(w.seconds)};
        if (w.metres) {
            about << distance(*w.metres);
        }
        if (w.kcal) {
            about << kcal(*w.kcal);
        }
        out << QVariantMap{{QStringLiteral("id"), w.id},
                           {QStringLiteral("sport"), w.sport},
                           {QStringLiteral("when"), Moments::full(w.at, now)},
                           {QStringLiteral("about"), about.join(QStringLiteral(" · "))}};
    }
    return out;
}

void Workouts::choose(const QString &id)
{
    const auto it = std::find_if(m_all.begin(), m_all.end(), [&id](const Workout &w) { return w.id == id; });
    if (it == m_all.end()) {
        return;
    }
    m_chosen = kladde::WorkoutDetail{};
    m_chosen->workout = *it;
    m_chosenLoading = true;
    m_chosenError.clear();
    Q_EMIT chosenChanged();
    // Not kept: there can be thousands. Without a connection the figures of the list stay.
    m_session->get(kladde::workoutPath(id), [this, request = ++m_chosenRequest](const kladde::ApiReply &reply) {
        if (request == m_chosenRequest) {
            takeChosen(reply.trusted());
        }
    });
}

void Workouts::takeChosen(const kladde::ApiReply &reply)
{
    m_chosenLoading = false;
    m_chosenError = reply.ok() ? QString() : Errors::describe(reply);
    if (reply.ok()) {
        m_chosen = kladde::parseWorkoutDetail(reply.data().toObject());
    }
    Q_EMIT chosenChanged();
}

void Workouts::close()
{
    ++m_chosenRequest;
    m_chosen.reset();
    m_chosenLoading = false;
    m_chosenError.clear();
    Q_EMIT chosenChanged();
}

QVariantMap Workouts::chosen() const
{
    if (!m_chosen) {
        return {{QStringLiteral("id"), QString()}, {QStringLiteral("sport"), QString()}, {QStringLiteral("when"), QString()}};
    }
    const Workout &w = m_chosen->workout;
    return {{QStringLiteral("id"), w.id}, {QStringLiteral("sport"), w.sport}, {QStringLiteral("when"), Moments::full(w.at, m_clock())}};
}

QVariantList Workouts::figures() const
{
    QVariantList out;
    if (!m_chosen) {
        return out;
    }
    const Workout &w = m_chosen->workout;
    out << figure(tr("Duration"), lasting(w.seconds));
    if (m_chosen->pause.value_or(0) > 0) {
        out << figure(tr("Pause"), lasting(*m_chosen->pause));
    }
    if (w.metres) {
        out << figure(tr("Distance"), distance(*w.metres));
    }
    if (m_chosen->climb) {
        out << figure(tr("Climb"), climb(*m_chosen->climb));
    }
    if (m_chosen->steps) {
        out << figure(tr("Steps"), QLocale().toString(*m_chosen->steps));
    }
    if (w.kcal) {
        out << figure(tr("Active energy"), kcal(*w.kcal));
    }
    if (w.meanPulse) {
        out << figure(tr("Mean pulse"), bpm(*w.meanPulse));
    }
    if (w.highPulse) {
        out << figure(tr("Highest pulse"), bpm(*w.highPulse));
    }
    return out;
}

QVariantList Workouts::pulse() const
{
    QVariantList out;
    if (m_chosen) {
        for (const double value : m_chosen->pulse) {
            out << value;
        }
    }
    return out;
}

double Workouts::pulseFloor() const
{
    if (!m_chosen || m_chosen->pulse.isEmpty()) {
        return 0;
    }
    // A step of the axis below the lowest.
    return std::floor(*std::min_element(m_chosen->pulse.begin(), m_chosen->pulse.end()) / Tens - 1) * Tens;
}

QStringList Workouts::times() const
{
    QStringList out;
    for (int i = 0; m_chosen && i < m_chosen->pulse.size(); ++i) {
        out << elapsed(i * m_chosen->step);
    }
    return out;
}

QVariantList Workouts::zones() const
{
    QVariantList out;
    if (!m_chosen) {
        return out;
    }
    for (const kladde::PulseZone &z : m_chosen->zones) {
        QString range;
        if (z.low && z.high) {
            range = tr("%1 – %2 bpm").arg(*z.low).arg(*z.high);
        } else if (z.low) {
            range = tr("from %1 bpm").arg(*z.low);
        } else if (z.high) {
            range = tr("up to %1 bpm").arg(*z.high);
        }
        out << QVariantMap{{QStringLiteral("zone"), z.zone}, {QStringLiteral("range"), range}, {QStringLiteral("time"), lasting(z.seconds)}};
    }
    return out;
}
