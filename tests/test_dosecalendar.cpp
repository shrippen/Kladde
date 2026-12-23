#include "appfixture.h"

using kladde::DoseState;

// The doses of one medication on a month's page (LF-56).
class TestDoseCalendar : public QObject
{
    Q_OBJECT

    const QDateTime m_now{QDate(2001, 3, 15), QTime(12, 0)};

    static QDateTime at(int day, int hour, int month = 3) { return {QDate(2001, month, day), QTime(hour, 0)}; }

    static QJsonObject planned(const QDateTime &at, const QString &state, const QString &id = {}, bool late = false)
    {
        return {{QStringLiteral("kind"), QStringLiteral("slot")}, {QStringLiteral("at"), kladde::utc(at)}, {QStringLiteral("state"), state}, {QStringLiteral("takenLate"), late},
                {QStringLiteral("intake"), id.isEmpty() ? QJsonValue() : QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("takenAt"), state == QLatin1String("taken") ? QJsonValue(kladde::utc(at.addSecs(300))) : QJsonValue()}}}};
    }
    static QJsonObject beside(const QDateTime &at, const QString &id)
    {
        return {{QStringLiteral("kind"), QStringLiteral("ad_hoc")}, {QStringLiteral("at"), kladde::utc(at)}, {QStringLiteral("state"), QJsonValue()},
                {QStringLiteral("intake"), QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("takenAt"), kladde::utc(at)}}}};
    }

    // `m_now` in March, two medications known.
    void start(Fixture &f, const QJsonArray &rows) const
    {
        f.signIn();
        f.name(QStringLiteral("anna"));
        f.doseCalendar.setClock([this] { return m_now; });
        f.takes.setClock([this] { return m_now; });
        f.doseCalendar.open(QStringLiteral("a"));
        answerMonth(f, rows);
    }
    static void answerMonth(Fixture &f, const QJsonArray &rows)
    {
        f.next("GET", QStringLiteral("/api/medications/a/dose-history")).done(answer({{QStringLiteral("rows"), rows}}));
    }
    static void queue(Fixture &f, const EnteredDose &dose)
    {
        f.outbox.add({{kladde::OutboxCall::Verb::Post, QStringLiteral("/api/medications/a/intake"), {}}}, dose.toJson());
    }

    static QList<int> marks(const Fixture &f, int day)
    {
        QList<int> out;
        const QVariantList states = f.doseCalendar.marks().value(QString::number(day)).toList();
        for (const QVariant &s : states) {
            out << s.toInt();
        }
        return out;
    }
    static QVariantMap row(const Fixture &f, int i = 0) { return f.doseCalendar.rows().value(i).toMap(); }

private Q_SLOTS:
    void eachDaySaysHowItsDosesStand()
    {
        Fixture f;
        start(f, {planned(at(1, 8), QStringLiteral("taken"), QStringLiteral("i1")), planned(at(1, 20), QStringLiteral("taken"), QStringLiteral("i2")),
                  planned(at(2, 8), QStringLiteral("taken"), QStringLiteral("i3"), true), planned(at(2, 20), QStringLiteral("missed")),
                  planned(at(3, 8), QStringLiteral("skipped"), QStringLiteral("i4")), planned(at(15, 20), QStringLiteral("upcoming")),
                  beside(at(1, 8, 4), QStringLiteral("i5"))});
        QCOMPARE(marks(f, 1), QList<int>{int(DoseState::Taken)});
        QCOMPARE(marks(f, 2), QList<int>({int(DoseState::Missed), int(DoseState::Overdue)}));
        QCOMPARE(marks(f, 3), QList<int>{int(DoseState::Skipped)});
        QVERIFY(marks(f, 4).isEmpty());
        QCOMPARE(f.doseCalendar.marks().size(), 3); // none for today's open one, nor one of April

        QCOMPARE(f.doseCalendar.day(), 15);
        QCOMPARE(f.doseCalendar.rows().size(), 1);
        QCOMPARE(row(f).value(QStringLiteral("state")).toInt(), int(DoseState::Upcoming));
        f.doseCalendar.choose(2);
        QCOMPARE(f.doseCalendar.rows().size(), 2);
        QVERIFY(row(f).value(QStringLiteral("late")).toBool());
        QVERIFY(!row(f).value(QStringLiteral("taken")).toString().isEmpty());
        QVERIFY(row(f, 1).value(QStringLiteral("taken")).toString().isEmpty());
    }

    void monthsArePaged()
    {
        Fixture f;
        start(f, {});
        QCOMPARE(f.doseCalendar.today(), 15);
        QVERIFY(!f.doseCalendar.hasNext());
        f.doseCalendar.next();
        QCOMPARE(f.doseCalendar.month(), 3);
        f.doseCalendar.previous();
        QCOMPARE(f.doseCalendar.month(), 2);
        QCOMPARE(f.doseCalendar.today(), 0);
        QCOMPARE(f.doseCalendar.day(), 0);
        QVERIFY(f.doseCalendar.hasNext());
        answerMonth(f, {planned(at(28, 8, 2), QStringLiteral("missed"))});
        QCOMPARE(marks(f, 28), QList<int>{int(DoseState::Missed)});
        f.doseCalendar.next();
        QVERIFY(f.doseCalendar.marks().isEmpty());
        QCOMPARE(f.doseCalendar.day(), 15);
    }

    // LF-25: what is said of a dose shows at once.
    void whatWaitsShows()
    {
        Fixture f;
        start(f, {planned(at(15, 8), QStringLiteral("overdue")), planned(at(14, 8), QStringLiteral("taken"), QStringLiteral("i1")), beside(at(13, 9), QStringLiteral("i2"))});
        kladde::Intake intake{QStringLiteral("a"), at(15, 8), at(15, 7), at(15, 11)};
        queue(f, {intake, {}});
        QCOMPARE(marks(f, 15), QList<int>{int(DoseState::Taken)});
        QVERIFY(row(f).value(QStringLiteral("waits")).toBool());
        QCOMPARE(f.doseCalendar.rows().size(), 1);

        // As needed; and another medication's.
        intake.slot = {};
        intake.at = at(12, 11);
        queue(f, {intake, {}});
        QCOMPARE(marks(f, 12), QList<int>{int(DoseState::Taken)});
        intake.medication = QStringLiteral("b");
        intake.at = at(11, 11);
        queue(f, {intake, {}});
        QVERIFY(marks(f, 11).isEmpty());

        // Removed: what a planned one is then, HealthLog says; one beside the plan is gone.
        intake.medication = QStringLiteral("a");
        queue(f, {intake, {}, Entered::What::Deletion, QStringLiteral("i1")});
        QCOMPARE(marks(f, 14), QList<int>{int(DoseState::Unsure)});
        queue(f, {intake, {}, Entered::What::Deletion, QStringLiteral("i2")});
        QVERIFY(marks(f, 13).isEmpty());
    }

    void aCorrectionShows()
    {
        Fixture f;
        start(f, {planned(at(14, 8), QStringLiteral("skipped"), QStringLiteral("i1")), planned(at(13, 8), QStringLiteral("taken"), QStringLiteral("i2"))});
        queue(f, {{QStringLiteral("a"), at(14, 8), {}, at(14, 9), kladde::Intake::What::Taken, true}, {}, Entered::What::Change, QStringLiteral("i1")});
        QCOMPARE(marks(f, 14), QList<int>{int(DoseState::Taken)});
        queue(f, {{QStringLiteral("a"), at(13, 8), {}, at(13, 19)}, {}, Entered::What::Change, QStringLiteral("i2")});
        QCOMPARE(marks(f, 13), QList<int>{int(DoseState::Unsure)});
    }

    // LF-51: every dose the new time can belong to, also when the old one is of another month.
    void aCorrectionLeavesOthersUnsure()
    {
        Fixture f;
        start(f, {planned(at(1, 8), QStringLiteral("missed")), planned(at(13, 8), QStringLiteral("missed")), planned(at(14, 8), QStringLiteral("taken"), QStringLiteral("i1")),
                  planned(at(15, 8), QStringLiteral("overdue"))});
        queue(f, {{QStringLiteral("a"), at(14, 8), {}, at(13, 8)}, {}, Entered::What::Change, QStringLiteral("i1")});
        QCOMPARE(marks(f, 13), QList<int>{int(DoseState::Unsure)});
        QCOMPARE(marks(f, 14), QList<int>{int(DoseState::Unsure)});
        QVERIFY(marks(f, 15).isEmpty());
        QCOMPARE(marks(f, 1), QList<int>{int(DoseState::Missed)});

        queue(f, {{QStringLiteral("a"), at(28, 8, 2), {}, at(1, 5)}, {}, Entered::What::Change, QStringLiteral("i0")});
        QCOMPARE(marks(f, 1), QList<int>{int(DoseState::Unsure)});
    }

    // A dose taken once a week counts from a day before to five after it, also into the next month.
    void aWeeklyDoseIsLeftUnsureFromAfar()
    {
        Fixture f;
        start(f, {planned(at(1, 8), QStringLiteral("taken"), QStringLiteral("i1")), planned(at(8, 8), QStringLiteral("missed")), planned(at(15, 8), QStringLiteral("overdue"))});
        queue(f, {{QStringLiteral("a"), at(1, 8), {}, at(7, 20)}, {}, Entered::What::Change, QStringLiteral("i1")});
        QCOMPARE(marks(f, 8), QList<int>{int(DoseState::Unsure)});
        QVERIFY(marks(f, 15).isEmpty());
    }

    void theLastDoseOfTheMonthIsLeftUnsureFromTheNext()
    {
        Fixture f;
        start(f, {});
        f.doseCalendar.previous();
        answerMonth(f, {planned(at(27, 22, 2), QStringLiteral("missed")), planned(at(28, 22, 2), QStringLiteral("missed"))});
        queue(f, {{QStringLiteral("a"), at(1, 22), {}, at(1, 0)}, {}, Entered::What::Change, QStringLiteral("i1")});
        QCOMPARE(marks(f, 28), QList<int>{int(DoseState::Unsure)});
        QCOMPARE(marks(f, 27), QList<int>{int(DoseState::Missed)});
        queue(f, {{QStringLiteral("a"), at(5, 22), {}, at(6, 0)}, {}, Entered::What::Change, QStringLiteral("i2")});
        QCOMPARE(marks(f, 27), QList<int>{int(DoseState::Missed)});
    }

    // HealthLog calls a dose upcoming until it is missed; an answer kept longer says so still.
    void anOpenDoseOfThePastIsNotLater()
    {
        Fixture f;
        start(f, {planned(at(15, 8), QStringLiteral("upcoming")), planned(at(15, 20), QStringLiteral("upcoming"))});
        QVERIFY(row(f).value(QStringLiteral("open")).toBool());
        QVERIFY(!row(f, 1).value(QStringLiteral("open")).toBool());
    }

    void anAnsweredDoseIsAskedForAnew()
    {
        Fixture f;
        start(f, {planned(at(15, 8), QStringLiteral("overdue"))});
        queue(f, {{QStringLiteral("a"), at(15, 8), at(15, 7), at(15, 11)}, {}});
        f.next("POST", QStringLiteral("/api/medications/a/intake")).done(answer({}, 201));
        QCOMPARE(marks(f, 15), QList<int>{int(DoseState::Taken)});
        answerMonth(f, {planned(at(15, 8), QStringLiteral("taken"), QStringLiteral("i1"), true)});
        QCOMPARE(marks(f, 15), QList<int>{int(DoseState::Overdue)});
        f.session.logout();
        QVERIFY(f.doseCalendar.marks().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestDoseCalendar)
#include "test_dosecalendar.moc"
