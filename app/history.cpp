#include "history.h"

#include "api.h"
#include "errors.h"
#include "modules.h"

#include <QJsonObject>
#include <QLocale>
#include <QSet>
#include <QUrlQuery>

#include <algorithm>

namespace {

constexpr int AllDays = 3650; // the most HealthLog gives
constexpr int MostPoints = 366; // a year of days; more are no line on a phone

// The point a change or deletion replaces: over a long time HealthLog gives the mean of each
// day, which stays until its next answer. `means`: what of the line are such days.
enum class Old { None, Taken, InMean };

Old takeOld(QList<kladde::SeriesPoint> &points, const QList<kladde::SeriesPoint> &means, const Entered &e, const QDateTime &from)
{
    if (e.what == Entered::What::New || e.was < from) {
        return Old::None;
    }
    const auto same = [&e](const kladde::SeriesPoint &p) { return p.at == e.was; };
    if (std::any_of(means.begin(), means.end(), same)) {
        return Old::InMean;
    }
    return points.removeIf(same) > 0 ? Old::Taken : Old::InMean;
}

} // namespace

History::History(kladde::Session *session, kladde::Cache *cache, const Modules *modules, const AccountUnits *units, const kladde::Outbox *outbox, QObject *parent)
    : QObject(parent)
    , m_cache(cache)
    , m_modules(modules)
    , m_units(units)
    , m_pending(outbox)
{
    connect(modules, &Modules::changed, this, [this] {
        Q_EMIT kindsChanged();
        // The metric shown went with its module: on to the first one left.
        if (!m_modules->shows(m_kind))
            setKind(kinds().constFirst());
    });

    connect(outbox, &kladde::Outbox::sent, this, &History::sent);
    const auto showAgain = [this] {
        if (m_loadedAt.isValid()) {
            show();
            Q_EMIT changed();
        }
    };
    connect(outbox, &kladde::Outbox::changed, this, showAgain);
    connect(units, &AccountUnits::changed, this, showAgain);

    // Signed out or in again: the last user's series goes, an answer under way for them
    // is dropped (a new request number).
    connect(session, &kladde::Session::generationChanged, this, [this] {
        ++m_request;
        m_pending.clear();
        m_loading = false;
        m_loadedAt = {};
        m_error.clear();
        clear();
    });
}

QStringList History::kinds() const
{
    QStringList out = kladde::seriesKinds();
    out.removeIf([this](const QString &kind) { return !m_modules->shows(kind); });
    return out;
}

void History::setKind(const QString &kind)
{
    if (kind == m_kind || !kinds().contains(kind))
        return;
    m_kind = kind;
    m_days = std::max(m_days, ranges().constFirst());
    Q_EMIT kindChanged();
    reload();
}

void History::setDays(int days)
{
    days = std::clamp(days, ranges().constFirst(), AllDays);
    if (days == m_days)
        return;
    m_days = days;
    Q_EMIT kindChanged();
    reload();
}

QList<int> History::ranges() const
{
    // A day of steps, sleep or mood is one point.
    const bool byTheDay = kladde::isDayValue(m_kind) || m_kind == QLatin1String("sleep");
    QList<int> out{7, 30, 182, 365, AllDays};
    if (!byTheDay) {
        out.prepend(1);
    }
    return out;
}

void History::clear()
{
    m_series.clear();
    m_labels.clear();
    m_monthly = false;
    m_limits.clear();
    m_unit.clear();
    m_min = 0;
    m_mean.clear();
    m_low.clear();
    m_high.clear();
    m_change.clear();
    m_changeTrend = 0;
    m_changeGood = 0;
    m_count = 0;
    m_waiting = 0;
    Q_EMIT changed();
}

void History::reload()
{
    // A newer request wins: switching kinds quickly must not show an older answer.
    const int request = ++m_request;
    m_loading = true;
    Q_EMIT changed();

    // The mood has a path of its own with every day of five years: the range is cut here.
    const bool mood = m_kind == QLatin1String("mood");
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("kind"), m_kind);
    query.addQueryItem(QStringLiteral("days"), QString::number(m_days));
    const QString path = mood ? QStringLiteral("/api/mood/analytics")
                              : QStringLiteral("/api/measurements/series?") + query.toString(QUrl::FullyEncoded);
    m_loadedAt = {};
    m_cache->get(path, [this, request, mood](const kladde::Cache::Answer &a) {
        if (request != m_request) {
            return;
        }
        const bool kept = a.keptAt.isValid();
        if (!kept) {
            m_loading = false;
            m_error = a.reply.ok() ? QString() : Errors::describe(a.reply);
        }
        if (a.reply.ok()) {
            m_asked = a.asked;
            m_kept = kept;
            m_loadedAt = kept ? a.keptAt : QDateTime::currentDateTimeUtc();
            const QJsonObject data = a.reply.data().toObject();
            m_answer = mood ? kladde::parseMoodDays(data, QDate::currentDate().addDays(1 - m_days)) : kladde::parseSeries(data);
            show();
        } else if (!m_loadedAt.isValid()) {
            // What is on screen belongs to another range or metric.
            clear();
        }
        Q_EMIT changed();
    });
}

QString History::error() const
{
    return m_error.isEmpty() || !m_loadedAt.isValid() ? m_error : Errors::describeKept(m_error, m_loadedAt);
}

void History::sent(const kladde::OutboxItem &item)
{
    m_pending.sent(item);
    const std::optional<Entered> entered = Entered::fromJson(item.about);
    if (!entered) {
        return;
    }
    const QList<kladde::MetricValue> metrics = kladde::metricValues(entered->kind, entered->values);
    if (std::any_of(metrics.begin(), metrics.end(), [this](const kladde::MetricValue &m) { return m.kind == m_kind; })) {
        reload();
    }
}

History::Line History::line() const
{
    const QDateTime from = QDateTime::currentDateTime().addDays(-m_days);
    Line out{m_answer.points, 0};
    const QList<kladde::SeriesPoint> means = kladde::isDayValue(m_kind) ? m_answer.points : QList<kladde::SeriesPoint>();
    QSet<QDateTime> changed;
    const QList<Pending::Item> pending = m_pending.items(m_asked);
    for (const Pending::Item &item : pending) {
        const Entered &e = item.entered;
        for (const kladde::MetricValue &metric : kladde::metricValues(e.kind, e.values)) {
            if (metric.kind != m_kind || e.what == Entered::What::Restoration) {
                continue;
            }
            const Old old = takeOld(out.points, means, e, from);
            const double value = kladde::inUnit(m_kind, metric.value, m_answer.unit);
            // Its yes got lost: it waits and is in the answer all the same.
            const bool known = std::any_of(out.points.begin(), out.points.end(), [&](const kladde::SeriesPoint &p) {
                return p.at == e.at && p.value == value;
            });
            if (old == Old::Taken || (old == Old::InMean && !known)) {
                changed.insert(e.was);
            }
            if (e.what == Entered::What::Deletion || old == Old::InMean || e.at < from || known) {
                continue;
            }
            kladde::SeriesPoint p;
            p.at = e.at;
            p.value = value;
            p.secondary = metric.secondary;
            out.points << p;
            if (e.what == Entered::What::New) {
                changed.insert(e.at);
            }
        }
    }
    out.waiting = int(changed.size());
    std::stable_sort(out.points.begin(), out.points.end(),
                     [](const kladde::SeriesPoint &a, const kladde::SeriesPoint &b) { return a.at < b.at; });
    return out;
}

// The line with what waits, the figures as HealthLog's answer gives them.
void History::show()
{
    const kladde::Series s = kladde::shownSeries(m_answer, m_units->current());
    const QLocale locale;
    const QString dateFormat = m_days == 1 ? QStringLiteral("d.M. ") + locale.timeFormat(QLocale::ShortFormat)
                             : m_days <= 31 ? QStringLiteral("d.M.") : QStringLiteral("d.M.yy");

    const kladde::SeriesSummary sum = kladde::summarize(m_kind, s);
    // Blood pressure is drawn as a pair of lines.
    const bool pairs = m_kind == QLatin1String("bloodPressure");
    Line shown = this->line();
    if (pairs) {
        shown.points.removeIf([](const kladde::SeriesPoint &p) { return !p.secondary; });
    }
    kladde::Series all = m_answer;
    m_monthly = m_days == AllDays && shown.points.size() > MostPoints;
    all.points = m_monthly ? kladde::monthMeans(shown.points) : shown.points;
    const kladde::SeriesSummary line = kladde::summarize(m_kind, kladde::shownSeries(all, m_units->current()));

    QVariantList first;
    QVariantList second;
    m_labels.clear();
    for (const kladde::SeriesPoint &p : line.points) {
        first << p.value;
        if (pairs) {
            second << *p.secondary;
        }
        m_labels << locale.toString(p.at.toLocalTime(), dateFormat);
    }
    m_series = pairs ? QVariantList{QVariant(first), QVariant(second)} : QVariantList{QVariant(first)};
    m_limits.clear();
    for (const kladde::ReferenceLine &limit : s.referenceLines) {
        m_limits << QVariantMap{{QStringLiteral("value"), limit.value}, {QStringLiteral("label"), limit.label},
                                {QStringLiteral("series"), limit.appliesToSecondary ? 1 : 0}};
    }
    m_unit = s.unit;
    m_min = line.scaleMin;
    m_waiting = shown.waiting;
    m_count = int(line.points.size());
    m_mean = sum.mean;
    m_low = sum.low;
    m_high = sum.high;
    if (s.change && *s.change != 0) {
        m_change = (*s.change > 0 ? QStringLiteral("+") : QString()) + kladde::formatValue(m_kind, *s.change);
        m_changeTrend = *s.change > 0 ? 1 : -1;
        m_changeGood = kladde::goodDirection(m_kind, m_changeTrend, s.changeSentiment);
    } else {
        m_change.clear();
        m_changeTrend = 0;
        m_changeGood = kladde::goodDirection(m_kind, 0, {});
    }
}

QString History::asOf() const
{
    if (!m_kept || !m_error.isEmpty() || !m_loadedAt.isValid()) {
        return {};
    }
    return tr("As of %1").arg(QLocale().toString(m_loadedAt.toLocalTime(), QLocale::ShortFormat));
}
