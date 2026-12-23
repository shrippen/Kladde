#include "medications.h"

#include "errors.h"
#include "modules.h"
#include "moments.h"

#include <QJsonValue>
#include <QLocale>
#include <QSet>
#include <QUuid>

#include <algorithm>

using kladde::DoseState;
using kladde::Intake;
using kladde::Module;

// It changes what stands on this page.
static bool concerns(const kladde::OutboxItem &item)
{
    return EnteredDose::fromJson(item.about) || EnteredMedication::fromJson(item.about) || EnteredPack::fromJson(item.about);
}

Medications::Medications(kladde::Session *session, kladde::Cache *cache, const Modules *modules, kladde::Outbox *outbox, QObject *parent)
    : QObject(parent)
    , m_cache(cache)
    , m_modules(modules)
    , m_outbox(outbox)
    , m_pending(outbox)
{
    using namespace std::chrono_literals;
    m_minute.setInterval(1min);
    connect(&m_minute, &QTimer::timeout, this, &Medications::tick);

    connect(modules, &Modules::changed, this, &Medications::changed);
    connect(modules, &Modules::turnedOn, this, &Medications::reload);
    connect(outbox, &kladde::Outbox::changed, this, &Medications::settle);
    connect(outbox, &kladde::Outbox::sent, this, [this](const kladde::OutboxItem &item) {
        if (concerns(item)) {
            m_pending.sent(item);
            reload();
        }
    });
    // Refused, or taken back when it may have arrived: what HealthLog has is not what is shown here.
    connect(outbox, &kladde::Outbox::refused, this, [this](const kladde::OutboxItem &item) {
        if (concerns(item)) {
            reload();
        }
    });
    connect(outbox, &kladde::Outbox::discarded, this, [this](const kladde::OutboxItem &item) {
        if (item.uncertain && concerns(item)) {
            reload();
        }
    });
    // Nothing of the last user stays on screen.
    connect(session, &kladde::Session::generationChanged, this, [this] {
        ++m_request;
        m_pending.clear();
        m_answered.clear();
        m_list.clear();
        m_plan = {};
        m_adherence.clear();
        m_loadedAt = {};
        m_error.clear();
        m_open = 0;
        m_minute.stop();
        Q_EMIT changed();
    });
    connect(session, &kladde::Session::opened, this, &Medications::reload);
}

// Only what reads differently now is told: a page redraws its rows with every change.
void Medications::tick()
{
    Q_EMIT ticked();
    applyChanges();
    const QVariantList now{today(), list(), known()};
    if (now != m_lastTick) {
        m_lastTick = now;
        Q_EMIT changed();
    }
}

void Medications::applyChanges()
{
    QList<kladde::MedicationChange> changes;
    const QList<Pending::Medication> pending = m_pending.medications(m_listAsked);
    for (const Pending::Medication &p : pending) {
        changes << p.entered.change;
    }
    m_list = kladde::withChanges(m_answered, changes, m_clock().date());
}

void Medications::settle()
{
    applyChanges();
    Q_EMIT changed();
}

bool Medications::available() const
{
    return m_modules->isOn(Module::Medications);
}

bool Medications::known() const
{
    const QDateTime now = m_clock();
    const QList<kladde::Dose> all = doses();
    const bool named = std::all_of(all.begin(), all.end(), [&](const kladde::Dose &d) { return !kladde::standsToday(d, now) || find(d.medication); });
    const bool settled = std::none_of(m_list.begin(), m_list.end(), [this](const kladde::Medication &m) { return m.active && replannedAt(m.id).isValid(); });
    return m_plan.covers(now.date()) && named && settled;
}

const kladde::Medication *Medications::find(const QString &id) const
{
    const auto m = std::find_if(m_list.begin(), m_list.end(), [&id](const kladde::Medication &m) { return m.id == id; });
    return m == m_list.end() ? nullptr : &*m;
}

void Medications::reload()
{
    if (!available()) {
        return;
    }
    ++m_request;
    m_open = 0;
    m_error.clear();
    m_loadedAt = {};
    ask(QStringLiteral("/api/medications"), [this](const kladde::Cache::Answer &a) {
        m_answered = kladde::parseMedications(a.reply.data().toArray());
        m_listAsked = a.asked;
    });
    ask(QStringLiteral("/api/medications/resolved-slots"), [this](const kladde::Cache::Answer &a) {
        m_plan = kladde::parseDoses(a.reply.data().toObject());
        m_dosesAsked = a.asked;
    });
    ask(QStringLiteral("/api/medications/compliance"), [this](const kladde::Cache::Answer &a) {
        m_adherence = kladde::parseAdherence(a.reply.data().toArray());
    });
    m_minute.start();
    Q_EMIT changed();
}

void Medications::ask(const QString &path, const Take &take)
{
    ++m_open;
    m_cache->get(path, [this, take, request = m_request](const kladde::Cache::Answer &a) {
        if (request != m_request) {
            return;
        }
        const bool kept = a.keptAt.isValid();
        if (kept) {
            m_loadedAt = m_loadedAt.isValid() ? std::min(m_loadedAt, a.keptAt) : a.keptAt;
        } else {
            --m_open;
        }
        if (a.reply.ok()) {
            take(a);
        } else {
            m_error = Errors::describe(a.reply);
        }
        settle();
    });
}

QString Medications::error() const
{
    return m_error.isEmpty() || !m_loadedAt.isValid() ? m_error : Errors::describeKept(m_error, m_loadedAt);
}

void Medications::take(const QString &id, const QString &slot)
{
    record(intakeOf(id, slot, Intake::What::Taken, m_clock()));
}

void Medications::takeAt(const QString &id, const QString &slot, int hour, int minute)
{
    record(intakeOf(id, slot, Intake::What::Taken, kladde::lastTimeAt(QTime(hour, minute), m_clock())));
}

QString Medications::takenAs(const QString &id, const QString &slot, int hour, int minute) const
{
    const auto intake = intakeOf(id, slot, Intake::What::Taken, kladde::lastTimeAt(QTime(hour, minute), m_clock()));
    return intake ? Moments::near(intake->at, m_clock()) : QString();
}

void Medications::skip(const QString &id, const QString &slot)
{
    record(intakeOf(id, slot, Intake::What::Skipped, m_clock()));
}

std::optional<Intake> Medications::intakeOf(const QString &id, const QString &slot, Intake::What what, const QDateTime &at) const
{
    if (!find(id) || !at.isValid()) {
        return std::nullopt;
    }
    if (slot.isEmpty()) {
        return Intake{id, {}, {}, at, what};
    }
    const QList<kladde::Dose> all = doses();
    const auto d = std::find_if(all.begin(), all.end(), [&](const kladde::Dose &d) { return d.medication == id && kladde::utc(d.at) == slot; });
    // Tapped twice, or taken elsewhere in between.
    if (d == all.end() || !kladde::canRecord(*d, m_clock()) || !kladde::belongsTo(*d, at)) {
        return std::nullopt;
    }
    return Intake{id, d->at, d->dueAt, at, what};
}

void Medications::record(const std::optional<Intake> &intake)
{
    if (!intake) {
        return;
    }
    const kladde::Medication *m = find(intake->medication);
    const QString key = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_outbox->add({kladde::intakeCall(*intake, key)}, EnteredDose{*intake, (m->name + QLatin1Char(' ') + m->dose).trimmed()}.toJson());
}

// A plan as the form holds it.
static kladde::Plan planOf(const QVariantMap &entered)
{
    const auto number = [&entered](const char *key) { return entered.value(QLatin1String(key)).toInt(); };
    kladde::Plan out;
    out.rhythm = kladde::Rhythm(number("rhythm"));
    const QVariantList days = entered.value(QStringLiteral("days")).toList();
    for (const QVariant &day : days) {
        out.days << day.toInt();
    }
    out.everyWeeks = number("everyWeeks");
    out.spacing = number("spacing");
    out.weeksOn = number("weeksOn");
    out.weeksOff = number("weeksOff");
    const QStringList times = entered.value(QStringLiteral("times")).toStringList();
    for (const QString &time : times) {
        out.times << QTime::fromString(time, QStringLiteral("HH:mm"));
    }
    return out;
}

static QVariant shown(const std::optional<kladde::Plan> &plan)
{
    if (!plan) {
        return {};
    }
    QVariantList days;
    for (const int day : plan->days) {
        days << day;
    }
    QStringList times;
    for (const QTime &time : plan->times) {
        times << time.toString(QStringLiteral("HH:mm"));
    }
    return QVariantMap{{QStringLiteral("rhythm"), int(plan->rhythm)}, {QStringLiteral("days"), days}, {QStringLiteral("everyWeeks"), plan->everyWeeks},
                       {QStringLiteral("spacing"), plan->spacing}, {QStringLiteral("weeksOn"), plan->weeksOn}, {QStringLiteral("weeksOff"), plan->weeksOff},
                       {QStringLiteral("times"), times}};
}

static QString planFault(const kladde::Plan &plan)
{
    using Fault = kladde::Plan::Fault;
    switch (plan.fault()) {
    case Fault::NoDay:
        return Medications::tr("Choose at least one weekday.");
    case Fault::NoTime:
        return Medications::tr("A time is missing.");
    case Fault::TimeTwice:
        return Medications::tr("A time is there twice.");
    case Fault::None:
        break;
    }
    return {};
}

kladde::MedicationChange Medications::wanted(const QString &id, const QVariantMap &edits) const
{
    kladde::MedicationChange out;
    out.medication = id;
    const auto name = edits.constFind(QStringLiteral("name"));
    if (name != edits.cend()) {
        out.name = name->toString().trimmed();
    }
    const auto amount = edits.constFind(QStringLiteral("amount"));
    if (amount != edits.cend()) {
        out.dose = amount->toString().trimmed();
    }
    const auto lastDay = edits.constFind(QStringLiteral("lastDay"));
    if (lastDay != edits.cend()) {
        out.lastDay = lastDay->toDateTime().date();
    }
    const auto plan = edits.constFind(QStringLiteral("plan"));
    const kladde::Medication *m = find(id);
    if (plan != edits.cend() && m && m->plan) {
        out.plan = planOf(plan->toMap());
        out.plan->kept = m->plan->kept;
    }
    return out;
}

bool Medications::edit(const QString &id, const QVariantMap &edits)
{
    if (!find(id) || !editFault(id, edits).isEmpty()) {
        return false;
    }
    change(wanted(id, edits));
    return true;
}

QString Medications::replanFault(const kladde::Medication &medication, const QVariantMap &edits) const
{
    const auto plan = edits.constFind(QStringLiteral("plan"));
    if (plan == edits.cend()) {
        return {};
    }
    // As JSON: a page gives lists and numbers back as other types.
    if (QJsonValue::fromVariant(edits.value(QStringLiteral("planWas"))) != QJsonValue::fromVariant(shown(medication.plan))) {
        return tr("The plan was changed elsewhere in the meantime. Go back and open this form again.");
    }
    // With these today's doses are without the medication, also without one of the plan before:
    // HealthLog leaves them out as needed, and of a spaced one does not say which they are.
    const auto hasDoses = [](kladde::Rhythm rhythm) { return rhythm != kladde::Rhythm::Spaced && rhythm != kladde::Rhythm::AsNeeded; };
    if (!medication.plan || !hasDoses(medication.plan->rhythm) || hasDoses(planOf(plan->toMap()).rhythm)) {
        return {};
    }
    const QDateTime now = m_clock();
    if (!m_plan.covers(now.date())) {
        return tr("Kladde does not have today's doses, one may be open. Try again once they are there.");
    }
    const QList<kladde::Dose> all = doses();
    const auto open = std::find_if(all.begin(), all.end(), [&](const kladde::Dose &d) {
        return d.medication == medication.id && kladde::stateAt(d, now) != DoseState::Upcoming && kladde::standsToday(d, now) && kladde::canRecord(d, now);
    });
    return open == all.end() ? QString() : tr("The dose of %1 is still open. Record or skip it first: with this plan Kladde no longer shows it.").arg(Moments::near(open->at, now));
}

QString Medications::editFault(const QString &id, const QVariantMap &edits) const
{
    using Fault = kladde::MedicationChange::Fault;
    const kladde::Medication *m = find(id);
    if (!m) {
        return {};
    }
    const QString replan = replanFault(*m, edits);
    if (!replan.isEmpty()) {
        return replan;
    }
    const kladde::MedicationChange change = wanted(id, edits);
    switch (change.fault(*m)) {
    case Fault::NameMissing:
        return tr("The name is missing.");
    case Fault::DoseMissing:
        return tr("The dose is missing.");
    case Fault::Plan:
        return planFault(*change.plan);
    case Fault::EndsBeforeStart:
        return tr("The last day lies before the first one, %1.").arg(QLocale().toString(m->firstDay, QLocale::ShortFormat));
    case Fault::None:
        break;
    }
    return {};
}

kladde::NewMedication Medications::newOf(const QVariantMap &entered)
{
    return {entered.value(QStringLiteral("name")).toString().trimmed(), entered.value(QStringLiteral("amount")).toString().trimmed(), planOf(entered),
            entered.value(QStringLiteral("firstDay")).toDateTime().date(), entered.value(QStringLiteral("lastDay")).toDateTime().date()};
}

bool Medications::add(const QVariantMap &entered)
{
    const kladde::NewMedication medication = newOf(entered);
    if (medication.fault() != kladde::NewMedication::Fault::None) {
        return false;
    }
    m_outbox->add({kladde::addMedicationCall(medication)}, EnteredMedication{{{}, {}, medication.dose, {}, {}, {}}, medication.name, m_clock()}.toJson());
    return true;
}

QString Medications::addFault(const QVariantMap &entered) const
{
    using Fault = kladde::NewMedication::Fault;
    const kladde::NewMedication medication = newOf(entered);
    switch (medication.fault()) {
    case Fault::NameMissing:
        return tr("The name is missing.");
    case Fault::DoseMissing:
        return tr("The dose is missing.");
    case Fault::Plan:
        return planFault(medication.plan);
    case Fault::FirstDayMissing:
        return tr("The first day is missing.");
    case Fault::EndsBeforeStart:
        return tr("The last day lies before the first one.");
    case Fault::None:
        break;
    }
    return {};
}

void Medications::pause(const QString &id)
{
    change({id, {}, {}, kladde::MedicationChange::Run::Paused, {}, {}});
}

void Medications::resume(const QString &id)
{
    change({id, {}, {}, kladde::MedicationChange::Run::Resumed, {}, {}});
}

void Medications::change(const kladde::MedicationChange &wanted)
{
    const kladde::Medication *m = find(wanted.medication);
    if (!m) {
        return;
    }
    const kladde::MedicationChange change = wanted.against(*m);
    if (!change.body().isEmpty()) {
        m_outbox->add({kladde::changeMedicationCall(change)}, EnteredMedication{change, m->name, m_clock()}.toJson());
    }
}

QDateTime Medications::replannedAt(const QString &id) const
{
    const QList<Pending::Medication> pending = m_pending.medications(m_dosesAsked);
    for (const Pending::Medication &p : pending) {
        if (p.entered.change.medication == id && p.entered.change.plan) {
            return p.entered.at;
        }
    }
    return {};
}

QList<kladde::Dose> Medications::doses() const
{
    QList<kladde::Dose> out = withPending();
    // Planned before another plan came: open ones from then on are no longer, and which there are
    // instead only HealthLog knows (known() is false until it says so).
    out.removeIf([this](const kladde::Dose &d) {
        const QDateTime since = replannedAt(d.medication);
        const bool open = d.state != DoseState::Taken && d.state != DoseState::Skipped && d.state != DoseState::Missed;
        return open && since.isValid() && d.at > since;
    });
    // What is paused or over must not ask to be taken; of a spaced one the plan has only some.
    out.removeIf([this](const kladde::Dose &d) {
        const kladde::Medication *m = find(d.medication);
        return m && (!m->active || m->spaced || (m->lastDay.isValid() && d.at.toLocalTime().date() > m->lastDay));
    });
    return out;
}

// The dose as this entry leaves it.
static void say(kladde::Dose &d, const Pending::Dose &p)
{
    using kladde::Corrected;
    const Intake &intake = p.entered.intake;
    const bool own = intake.medication == d.medication && intake.slot == d.at;
    const Corrected as = p.entered.unsure() ? kladde::corrected(d, intake) : Corrected::Untouched;
    const bool open = as == Corrected::Open || (own && p.entered.what == Entered::What::Deletion);
    if (open || as == Corrected::Unsure) {
        // Open: the clock says how it stands.
        d.state = open ? DoseState::Upcoming : DoseState::Unsure;
        d.takenAt = {};
        d.takenLate = false;
        d.waits = !open && p.state == Pending::State::Waits;
        return;
    }
    if (!own || p.entered.unsure()) {
        return;
    }
    const bool taken = intake.what == Intake::What::Taken;
    d.state = taken ? DoseState::Taken : DoseState::Skipped;
    d.takenAt = taken ? intake.at : QDateTime();
    d.takenLate = taken && d.overdueSince.isValid() && intake.at > d.overdueSince;
    d.waits = p.state == Pending::State::Waits;
}

QList<kladde::Dose> Medications::withPending() const
{
    QList<kladde::Dose> out;
    const QList<Pending::Dose> pending = m_pending.doses(m_dosesAsked);
    for (kladde::Dose d : m_plan.doses) {
        for (const Pending::Dose &p : pending) {
            say(d, p);
        }
        out << d;
    }
    return out;
}

QDateTime Medications::lastOf(const kladde::Medication &medication) const
{
    QDateTime last = medication.lastTakenAt;
    const QList<Pending::Dose> pending = m_pending.doses(m_listAsked);
    for (const Pending::Dose &p : pending) {
        const Intake &intake = p.entered.intake;
        if (intake.medication != medication.id) {
            continue;
        }
        // Corrected or removed: not taken then. The one before it only HealthLog knows.
        if (p.entered.was.isValid() && p.entered.was == last) {
            last = {};
        }
        if (p.entered.what == Entered::What::Deletion) {
            continue;
        }
        if (intake.what == Intake::What::Taken && (!last.isValid() || intake.at > last)) {
            last = intake.at;
        }
    }
    return last;
}

QVariantList Medications::today() const
{
    const QDateTime now = m_clock();
    const QLocale locale;
    QVariantList out;
    const QList<kladde::Dose> all = doses();
    for (const kladde::Dose &d : all) {
        if (!kladde::standsToday(d, now)) {
            continue;
        }
        const kladde::Medication *m = find(d.medication);
        if (!m) {
            continue; // the list is still on its way
        }
        out << QVariantMap{
            {QStringLiteral("id"), d.medication},
            {QStringLiteral("slot"), kladde::utc(d.at)},
            {QStringLiteral("time"), locale.toString(d.at.toLocalTime().time(), QLocale::ShortFormat)},
            {QStringLiteral("day"), kladde::daysAgo(d.at, now) == 0 ? QString() : Moments::near(d.at, now)},
            {QStringLiteral("name"), m->name},
            {QStringLiteral("amount"), m->dose},
            {QStringLiteral("state"), int(kladde::stateAt(d, now))},
            {QStringLiteral("taken"), Moments::near(d.takenAt, now)},
            {QStringLiteral("late"), d.takenLate},
            {QStringLiteral("waits"), d.waits},
            {QStringLiteral("open"), kladde::canRecord(d, now)},
        };
    }
    return out;
}

QVariantList Medications::due() const
{
    QVariantList out = today();
    out.removeIf([](const QVariant &row) {
        const auto state = DoseState(row.toMap().value(QStringLiteral("state")).toInt());
        return state != DoseState::Due && state != DoseState::Overdue && state != DoseState::Missed;
    });
    return out;
}

QStringList Medications::outside() const
{
    const QList<kladde::Dose> all = doses();
    QStringList out;
    for (const kladde::Medication &m : m_list) {
        if (kladde::isOutside(m, all, m_clock())) {
            out << m.name;
        }
    }
    return out;
}

QStringList Medications::added() const
{
    QStringList out;
    const QList<Pending::Medication> pending = m_pending.medications(m_listAsked);
    for (const Pending::Medication &p : pending) {
        if (p.entered.isNew()) {
            out << p.entered.name;
        }
    }
    return out;
}

QVariantList Medications::list() const
{
    constexpr int None = -1;
    const QDateTime now = m_clock();
    const QList<kladde::Dose> all = doses();
    QSet<QString> waiting;
    const QList<Pending::Medication> pending = m_pending.medications(m_listAsked);
    for (const Pending::Medication &p : pending) {
        if (p.state == Pending::State::Waits) {
            waiting << p.entered.change.medication;
        }
    }
    QVariantList out;
    for (const kladde::Medication &m : m_list) {
        const kladde::Adherence taken = m_adherence.value(m.id);
        out << QVariantMap{
            {QStringLiteral("id"), m.id},
            {QStringLiteral("name"), m.name},
            {QStringLiteral("amount"), m.dose},
            {QStringLiteral("active"), m.active},
            {QStringLiteral("paused"), m.paused},
            {QStringLiteral("ended"), m.ended},
            {QStringLiteral("once"), m.once},
            {QStringLiteral("ownDoses"), m.hasOwnDoses},
            {QStringLiteral("lastDay"), m.lastDay.isValid() ? QVariant(m.lastDay.startOfDay()) : QVariant()},
            {QStringLiteral("until"), m.lastDay.isValid() ? QLocale().toString(m.lastDay, QLocale::ShortFormat) : QString()},
            {QStringLiteral("plan"), shown(m.plan)},
            {QStringLiteral("since"), m.firstDay.isValid() ? QLocale().toString(m.firstDay, QLocale::ShortFormat) : QString()},
            {QStringLiteral("waits"), waiting.contains(m.id)},
            {QStringLiteral("asNeeded"), m.asNeeded},
            {QStringLiteral("takable"), m.asNeeded && m.takesIntake},
            {QStringLiteral("next"), Moments::near(kladde::nextDose(m, all, now), now)},
            {QStringLiteral("last"), Moments::near(lastOf(m), now)},
            {QStringLiteral("week"), taken.week.value_or(None)},
            {QStringLiteral("month"), taken.month.value_or(None)},
            {QStringLiteral("days"), m.daysLeft.value_or(None)},
            {QStringLiteral("doses"), m.dosesLeft.value_or(None)},
            {QStringLiteral("low"), m.runsLow},
            {QStringLiteral("perDose"), m.perDose ? kladde::unitsText(*m.perDose) : QString()},
        };
    }
    return out;
}
