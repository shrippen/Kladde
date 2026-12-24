#include "homepage.h"
#include "syncbridge_fake.h"
#include "viewfixture.h"
#include "workoutcalendar.h"
#include "workouts.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QQmlContext>
#include <QTest>

using namespace kladde;

namespace {

QJsonObject run()
{
    return {{QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("sportType"), QStringLiteral("running")},
            {QStringLiteral("startedAt"), QDateTime(QDate(2001, 3, 5), QTime(6, 30)).toUTC().toString(Qt::ISODateWithMs)}, {QStringLiteral("durationSec"), 2700},
            {QStringLiteral("distanceM"), 7500}, {QStringLiteral("activeEnergyKcal"), 420}, {QStringLiteral("avgHr"), 142}, {QStringLiteral("maxHr"), 171}};
}

// A value a minute, without the one at `missing`.
// One value a minute; none in the five minutes from [gap] on.
QJsonObject runWithPulse(int gap = -5)
{
    QJsonArray points;
    for (int minute = 0; minute < 45; ++minute) {
        if (minute < gap || minute >= gap + 5) {
            points << QJsonObject{{QStringLiteral("tSec"), minute * 60}, {QStringLiteral("mean"), 100 + minute}};
        }
    }
    QJsonObject out = run();
    out.insert(QStringLiteral("hrSeries"), QJsonObject{{QStringLiteral("bucketSec"), 60}, {QStringLiteral("points"), points}});
    return out;
}

// The page with one training in its list.
struct Page {
    QHash<QString, Session::Callback> asked;
    HomePage home;
    Workouts workouts{&home.session, &home.cache, &home.modules, &home.units};
    WorkoutCalendar calendar{&home.session, &home.cache, &workouts};
    std::unique_ptr<QQuickItem> view;

    Page()
    {
        home.session.setTransport([this](const QByteArray &, const QString &path, const QByteArray &, Session::Callback done) { asked.insert(path, done); });
        calendar.setClock([] { return QDateTime(QDate(2001, 3, 5), QTime(20, 0)); });
        home.engine.rootContext()->setContextProperty(QStringLiteral("workouts"), &workouts);
        home.engine.rootContext()->setContextProperty(QStringLiteral("workoutCalendar"), &calendar);
        view.reset(made(home.engine, "WorkoutsPage.qml"));
        view->setSize({360, 780});
        workouts.reload();
        reply(workoutsPath(50, 0), {{QStringLiteral("workouts"), QJsonArray{run()}}, {QStringLiteral("meta"), QJsonObject{{QStringLiteral("total"), 1}}}});
    }

    void reply(const QString &path, const QJsonObject &data)
    {
        QTRY_VERIFY2(asked.contains(path), qPrintable(path));
        asked.take(path)(answered(data));
    }
    void open(const QJsonObject &training)
    {
        workouts.choose(QStringLiteral("a"));
        reply(workoutPath(QStringLiteral("a")), training);
    }
    QQuickItem *named(const char *name) const
    {
        const auto items = itemsBelow(view.get());
        const auto item = std::find_if(items.begin(), items.end(), [name](const QQuickItem *i) { return i->objectName() == QLatin1String(name); });
        return item == items.end() ? nullptr : *item;
    }
    bool back() const
    {
        QVariant handled;
        QMetaObject::invokeMethod(view.get(), "back", Q_RETURN_ARG(QVariant, handled));
        return handled.toBool();
    }
};

} // namespace

// The page of the trainings (LF-43).
class TestWorkoutsView : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void aTrainingShowsItsPulse()
    {
        Page page;
        QTRY_VERIFY(firstBelow(page.view.get(), "WorkoutRow"));
        QQuickItem *row = firstBelow(page.view.get(), "WorkoutRow");
        QCOMPARE(row->property("text").toString(), QStringLiteral("Running"));
        QMetaObject::invokeMethod(row, "clicked");
        QCOMPARE(page.view->property("title").toString(), QStringLiteral("Running"));
        page.reply(workoutPath(QStringLiteral("a")), runWithPulse());

        const QQuickItem *chart = firstBelow(page.view.get(), "KanteLineChart");
        QVERIFY(chart);
        QTRY_VERIFY(chart->isVisible());
        QCOMPARE(chart->property("labels").toStringList().constLast(), QStringLiteral("44:00"));
        QVERIFY(chart->property("readout").toBool());
        QVERIFY(!page.named("noPulse")->isVisible());

        // Back leads to the list, and then away from the page.
        QVERIFY(page.back());
        QTRY_VERIFY(!chart->isVisible());
        QVERIFY(!page.back());
        page.open(runWithPulse());
        QTRY_VERIFY(chart->isVisible());
        QMetaObject::invokeMethod(page.named("backToList"), "clicked");
        QVERIFY(!chart->isVisible());
    }

    // The line stays open where nothing was measured, also at the start; the scale ignores it.
    void aPulseWithGapsOrNone()
    {
        Page page;
        for (const int gap : {0, 10}) {
            page.open(runWithPulse(gap));
            QQuickItem *chart = firstBelow(page.view.get(), "KanteLineChart");
            QTRY_VERIFY(chart->isVisible());
            const QVariantList pulse = page.workouts.pulse();
            QCOMPARE(pulse.size(), 45);
            QVERIFY(qIsNaN(pulse[gap].toDouble()));
            QCOMPARE(page.workouts.pulseFloor(), gap == 0 ? 94.0 : 90.0);
            QVERIFY(chart->property("readout").toBool());
            QVariant text;
            QMetaObject::invokeMethod(chart, "valueText", Q_RETURN_ARG(QVariant, text), Q_ARG(QVariant, pulse[gap]));
            QCOMPARE(text.toString(), QStringLiteral("–"));
        }

        page.workouts.choose(QStringLiteral("a"));
        QVERIFY(!page.named("noPulse")->isVisible()); // not known yet
        page.reply(workoutPath(QStringLiteral("a")), run());
        QTRY_VERIFY(page.named("noPulse")->isVisible());
    }

    // Opened from the calendar Back leads there, then to the list.
    void theCalendarOpensATraining()
    {
        Page page;
        QMetaObject::invokeMethod(page.named("calendar"), "clicked");
        page.reply(workoutMonthPath(QDate(2001, 3, 1)), {{QStringLiteral("workouts"), QJsonArray{run()}}});
        const QQuickItem *grid = firstBelow(page.view.get(), "MonthGrid");
        QVERIFY(grid && grid->isVisible());
        QTRY_VERIFY(firstBelow(grid->parentItem(), "WorkoutRow"));
        QMetaObject::invokeMethod(firstBelow(grid->parentItem(), "WorkoutRow"), "clicked");
        QVERIFY(!grid->isVisible());
        QVERIFY(page.back());
        QVERIFY(grid->isVisible());
        QMetaObject::invokeMethod(page.named("backFromCalendar"), "clicked");
        QVERIFY(!grid->isVisible());
        QVERIFY(!page.back());
    }
};

QTEST_MAIN(TestWorkoutsView)
#include "test_workoutsview.moc"
