#include "homepage.h"
#include "dosecalendar.h"
#include "packs.h"
#include "sideeffects.h"
#include "takes.h"

#include <QTest>

#include <memory>

using kladde::ApiReply;
using kladde::MemorySecretStore;
using kladde::Session;

// The row whose leading text starts so; null: none.
QQuickItem *rowAt(QQuickItem *parent, const char *leading)
{
    const QList<QQuickItem *> below = itemsBelow(parent);
    const auto row = std::find_if(below.begin(), below.end(), [leading](const QQuickItem *i) { return i->property("leadingText").toString().startsWith(QLatin1String(leading)); });
    return row == below.end() ? nullptr : *row;
}

// The page with its real C++ objects, the server held back by the test.
struct Page {
    MemorySecretStore secrets;
    Session session{&secrets};
    QMap<QString, Session::Callback> asked;
    kladde::Cache cache{&session, &secrets, {}};
    Modules modules{&session, &cache};
    kladde::Outbox outbox{&session, &secrets, {}};
    Medications medications{&session, &cache, &modules, &outbox};
    QDateTime now;
    QQmlEngine engine;
    std::unique_ptr<QQuickItem> view;

    explicit Page(const QDateTime &start)
        : now(start)
    {
        session.setTransport([this](const QByteArray &, const QString &path, const QByteArray &, Session::Callback done) { asked[path] = done; });
        medications.setClock([this] { return now; });
        qmlRegisterUncreatableMetaObject(kladde::staticMetaObject, "Kladde.Core", 1, 0, "EntryKind", QStringLiteral("test"));
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("medications"), &medications);
        view.reset(made(engine, "MedicineView.qml"));
        medications.reload();
    }

    void answerList(const QJsonArray &list) const
    {
        ApiReply r;
        r.status = 200;
        r.root = {{QStringLiteral("data"), list}};
        asked.value(QStringLiteral("/api/medications"))(r);
    }

    // Ramipril, missed four hours ago and due now, and one that is not in the daily plan.
    void answerTwo() const
    {
        const auto dose = [](const QDateTime &at, const char *state) {
            return QJsonObject{{QStringLiteral("slotInstant"), kladde::utc(at)}, {QStringLiteral("state"), QLatin1String(state)}};
        };
        asked.value(QStringLiteral("/api/medications/resolved-slots"))(answered({{QStringLiteral("from"), kladde::utc(now.addDays(-2))}, {QStringLiteral("to"), kladde::utc(now.addDays(8))},
            {QStringLiteral("medications"), QJsonArray{QJsonObject{{QStringLiteral("medicationId"), QStringLiteral("a")},
                {QStringLiteral("slots"), QJsonArray{dose(now.addSecs(-4 * 3600), "missed"), dose(now, "due")}}}}}}));
        answerList({QJsonObject{{QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("name"), QStringLiteral("Ramipril")}, {QStringLiteral("dose"), QStringLiteral("5 mg")},
                                {QStringLiteral("runwayDays"), 4}, {QStringLiteral("lowStockTriggerDays"), 7},
                                {QStringLiteral("schedules"), QJsonArray{QJsonObject{{QStringLiteral("rrule"), QStringLiteral("FREQ=DAILY")},
                                    {QStringLiteral("timesOfDay"), QJsonArray{QStringLiteral("07:00"), QStringLiteral("19:00")}}}}}},
                    QJsonObject{{QStringLiteral("id"), QStringLiteral("w")}, {QStringLiteral("name"), QStringLiteral("Weekly")}, {QStringLiteral("nextDueAt"), kladde::utc(now)}}});
    }
};

const QDateTime Noon(QDate(2001, 3, 5), QTime(12, 0));

class TestMedicineView : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // The page says of each dose how it stands, and of a medication what HealthLog knows.
    void theMedicationPageNamesDosesAndSupply()
    {
        Page page(Noon);
        QVERIFY(page.view);
        QTRY_COMPARE(page.asked.size(), 3);
        const auto *outside = page.view->findChild<QQuickItem *>(QStringLiteral("outside"));
        QVERIFY(outside);
        QVERIFY(!outside->isVisible());
        page.answerTwo();
        // The daily plan does not have it: the page says so.
        QVERIFY(outside->isVisible());
        QVERIFY(outside->property("text").toString().contains(QLatin1String("Weekly")));

        QStringList rows;
        for (QQuickItem *i : itemsBelow(page.view.get())) {
            const QByteArray type(i->metaObject()->className());
            if (type.startsWith("KantePill")) {
                rows << i->property("text").toString();
            } else if (type.startsWith("KanteListRow")) {
                rows << i->property("text").toString() + QLatin1String(" | ") + i->property("subtitle").toString();
            }
        }
        rows.sort();
        QCOMPARE(rows, QStringList({QStringLiteral("Ramipril | 5 mg"), QStringLiteral("Ramipril | 5 mg"),
                                    QStringLiteral("Ramipril · 5 mg | next: today %1 · Supply for 4 days, running low").arg(QLocale().toString(Noon.time(), QLocale::ShortFormat)),
                                    QStringLiteral("Weekly | next: today %1").arg(QLocale().toString(Noon.time(), QLocale::ShortFormat)), QStringLiteral("due"), QStringLiteral("missed")}));
    }

    // Tapped, the missed one asks when it was taken; the Back key closes that first.
    void aDoseIsRecordedInItsForm()
    {
        Page page(Noon);
        QVERIFY(page.view);
        QTRY_COMPARE(page.asked.size(), 3);
        page.answerTwo();

        QMetaObject::invokeMethod(firstBelow(page.view.get(), "KanteListRow"), "clicked");
        QVERIFY(firstBelow(page.view.get(), "DoseForm"));
        QVariant handled;
        QMetaObject::invokeMethod(page.view.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(handled.toBool());
        QMetaObject::invokeMethod(firstBelow(page.view.get(), "KanteListRow"), "clicked");
        // The clock moves on and the rows are made anew: the time chosen stays.
        const auto time = [&] { return firstBelow(firstBelow(page.view.get(), "DoseForm"), "KanteTimeField"); };
        time()->setProperty("hour", 7);
        QMetaObject::invokeMethod(time(), "timeEdited", Q_ARG(int, 7), Q_ARG(int, 15));
        Q_EMIT page.medications.changed();
        QVERIFY(time());
        QCOMPARE(time()->property("hour").toInt(), 7);
        QCOMPARE(time()->property("minute").toInt(), 15);
        QQuickItem *button = firstBelow(firstBelow(page.view.get(), "DoseForm"), "KanteButton");
        QVERIFY(button);
        QMetaObject::invokeMethod(button, "clicked");
        QCOMPARE(page.outbox.items().size(), 1);
        QVERIFY(!firstBelow(page.view.get(), "DoseForm"));
        QCOMPARE(page.medications.today().value(0).toMap().value(QStringLiteral("state")).toInt(), int(kladde::DoseState::Taken));

        // Taken by its button while its form is open: the Back key has nothing left to close.
        QMetaObject::invokeMethod(rowAt(page.view.get(), "12"), "clicked");
        QVERIFY(firstBelow(page.view.get(), "DoseForm"));
        page.medications.take(QStringLiteral("a"), kladde::utc(Noon));
        QVERIFY(!firstBelow(page.view.get(), "DoseForm"));
        QMetaObject::invokeMethod(page.view.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(!handled.toBool());
    }

    // A dose as needed has no row of its own: its medication's opens the form.
    void aMedicationAsNeededIsRecorded()
    {
        Page page(QDateTime(QDate(2001, 3, 5), QTime(9, 58)));
        QVERIFY(page.view);
        QTRY_COMPARE(page.asked.size(), 3);
        page.answerList({QJsonObject{{QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("name"), QStringLiteral("Ibuprofen")},
                                     {QStringLiteral("asNeeded"), true}, {QStringLiteral("intakeActionable"), true}}});

        QMetaObject::invokeMethod(firstBelow(page.view.get(), "KanteListRow"), "clicked");
        QQuickItem *form = firstBelow(page.view.get(), "DoseForm");
        QVERIFY(form);
        QMetaObject::invokeMethod(firstBelow(form, "KanteTimeField"), "timeEdited", Q_ARG(int, 10), Q_ARG(int, 0));
        const auto when = [form] { return form->property("when").toString(); };
        QVERIFY2(when().startsWith(QStringLiteral("yesterday")), qPrintable(when()));

        // The clock goes past the time chosen.
        page.now = page.now.addSecs(180);
        Q_EMIT page.medications.ticked();
        QVERIFY2(when().startsWith(QStringLiteral("today")), qPrintable(when()));
        QMetaObject::invokeMethod(firstBelow(form, "KanteButton"), "clicked");
        QCOMPARE(page.outbox.items().size(), 1);
    }

    // LF-40: home lists what is due or was missed, and says when it cannot know.
    void homeNamesTheDosesDue()
    {
        HomePage home;
        const QDateTime noon(QDate(2001, 3, 5), QTime(12, 0));
        home.medications.setClock([noon] { return noon; });
        QVERIFY(home.view);
        QTRY_COMPARE(home.doses.size(), 3);
        QQuickItem *due = firstBelow(home.view.get(), "DueList");
        QVERIFY(!due->property("visible").toBool());

        ApiReply list = answered({});
        list.root = {{QStringLiteral("data"), QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("name"), QStringLiteral("Ramipril")}}}}};
        home.doses.value(QStringLiteral("/api/medications"))(list);
        const auto dose = [](const QDateTime &at, const char *state) {
            return QJsonObject{{QStringLiteral("slotInstant"), kladde::utc(at)}, {QStringLiteral("state"), QLatin1String(state)}};
        };
        home.doses.value(QStringLiteral("/api/medications/resolved-slots"))(answered({{QStringLiteral("medications"), QJsonArray{QJsonObject{
            {QStringLiteral("medicationId"), QStringLiteral("a")},
            {QStringLiteral("slots"), QJsonArray{dose(noon.addSecs(-5 * 3600), "taken"), dose(noon.addSecs(-4 * 3600), "missed"), dose(noon, "due"),
                                                  dose(noon.addSecs(3600), "upcoming")}}}}}}));
        QVERIFY(!due->property("unsure").toBool());
        home.doses.value(QStringLiteral("/api/medications/compliance"))(ApiReply());
        QVERIFY(due->property("unsure").toBool());
        QCOMPARE(home.medications.due().size(), 2);
        QVERIFY(rowAt(due, "08"));

        QMetaObject::invokeMethod(rowAt(due, "12"), "clicked");
        QVERIFY(firstBelow(due, "DoseForm"));
        QVariant handled;
        QMetaObject::invokeMethod(home.view.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(handled.toBool());
        QVERIFY(!firstBelow(due, "DoseForm"));
    }

    // LF-55: from the page of a medication to its supply; the Back key closes the form, then the supply.
    void theSupplyIsKept()
    {
        Page page(Noon);
        QTRY_COMPARE(page.asked.size(), 3);
        page.answerTwo();
        Takes takes(&page.session, &page.cache, &page.outbox);
        Packs packs(&page.session, &page.cache, &page.outbox);
        page.engine.rootContext()->setContextProperty(QStringLiteral("takes"), &takes);
        page.engine.rootContext()->setContextProperty(QStringLiteral("packs"), &packs);
        const std::unique_ptr<QQuickItem> list(made(page.engine, "TakesPage.qml"));
        QVERIFY(list);
        takes.open(QStringLiteral("a"), QStringLiteral("Ramipril 5 mg"));
        const auto named = [&list](const char *name) -> QQuickItem * {
            const QList<QQuickItem *> below = itemsBelow(list.get());
            const auto item = std::find_if(below.begin(), below.end(), [name](const QQuickItem *i) { return i->objectName() == QLatin1String(name) && i->isVisible(); });
            return item == below.end() ? nullptr : *item;
        };
        const auto tap = [&named](const char *name) { return named(name) && QMetaObject::invokeMethod(named(name), "clicked"); };
        const auto back = [&list] {
            QVariant handled;
            QMetaObject::invokeMethod(list.get(), "back", Q_RETURN_ARG(QVariant, handled));
            return handled.toBool();
        };
        QVERIFY(tap("supply"));
        const QJsonObject open{{QStringLiteral("id"), QStringLiteral("p1")}, {QStringLiteral("state"), QStringLiteral("IN_USE")}, {QStringLiteral("containerType"), QStringLiteral("BLISTER")},
                               {QStringLiteral("unitsTotal"), 30}, {QStringLiteral("unitsRemaining"), 4}};
        QTRY_VERIFY(page.asked.contains(kladde::packsPath(QStringLiteral("a"))));
        page.asked.value(kladde::packsPath(QStringLiteral("a")))(answered({{QStringLiteral("items"), QJsonArray{open}}}));
        QVERIFY(named("left"));
        QQuickItem *row = firstBelow(firstBelow(list.get(), "SupplyView"), "KanteListRow");
        QVERIFY(row);
        QCOMPARE(row->property("text").toString(), QStringLiteral("Blister pack · 4 of 30 left"));

        // A new one; the empty form is not saved.
        QVERIFY(tap("addPack"));
        const auto form = [&list] { return firstBelow(list.get(), "PackForm"); };
        QVERIFY(form());
        QVERIFY(tap("savePack"));
        QVERIFY(form());
        named("count")->setProperty("text", QStringLiteral("30"));
        firstBelow(named("until"), "KanteTextField")->setProperty("text", QStringLiteral("01.06.2002"));
        QVERIFY(tap("savePack"));
        QVERIFY(!form());
        QCOMPARE(page.outbox.items().constLast().calls.constFirst().body.toObject().value(QStringLiteral("printedExpiry")).toString(), kladde::utc(QDate(2002, 6, 1).startOfDay()));

        QMetaObject::invokeMethod(firstBelow(firstBelow(list.get(), "SupplyView"), "KanteListRow"), "clicked");
        QCOMPARE(named("count")->property("text").toString(), QStringLiteral("4"));
        // Gone from HealthLog meanwhile: the form says so.
        QVERIFY(form()->property("fault").toString().isEmpty());
        page.asked.remove(kladde::packsPath(QStringLiteral("a")));
        packs.open(QStringLiteral("a"), QStringLiteral("Ramipril 5 mg"));
        QTRY_VERIFY(page.asked.contains(kladde::packsPath(QStringLiteral("a"))));
        page.asked.value(kladde::packsPath(QStringLiteral("a")))(answered({{QStringLiteral("items"), QJsonArray()}}));
        QVERIFY(!form()->property("fault").toString().isEmpty());
        QVERIFY(back());
        QVERIFY(!form() && firstBelow(list.get(), "SupplyView"));
        QVERIFY(back());
        QVERIFY(!firstBelow(list.get(), "SupplyView"));
        QVERIFY(!back());
    }

    // LF-56: noted in a form that says what is missing; one noted is opened to delete it.
    void aSideEffectIsNoted()
    {
        Page page(Noon);
        QTRY_COMPARE(page.asked.size(), 3);
        page.answerTwo();
        Takes takes(&page.session, &page.cache, &page.outbox);
        SideEffects sideEffects(&page.session, &page.cache, &page.outbox);
        page.engine.rootContext()->setContextProperty(QStringLiteral("takes"), &takes);
        page.engine.rootContext()->setContextProperty(QStringLiteral("sideEffects"), &sideEffects);
        const std::unique_ptr<QQuickItem> list(made(page.engine, "TakesPage.qml"));
        QVERIFY(list);
        takes.open(QStringLiteral("a"), QStringLiteral("Ramipril 5 mg"));
        const auto named = [&list](const char *name) -> QQuickItem * {
            const QList<QQuickItem *> below = itemsBelow(list.get());
            const auto item = std::find_if(below.begin(), below.end(), [name](const QQuickItem *i) { return i->objectName() == QLatin1String(name) && i->isVisible(); });
            return item == below.end() ? nullptr : *item;
        };
        const auto tap = [&named](const char *name) { return named(name) && QMetaObject::invokeMethod(named(name), "clicked"); };
        const auto form = [&list] { return firstBelow(list.get(), "SideEffectForm"); };
        QVERIFY(tap("effects"));
        const QString path = kladde::sideEffectsPath(QStringLiteral("a")) + QStringLiteral("?limit=200");
        QTRY_VERIFY(page.asked.contains(path));
        const QJsonObject before{{QStringLiteral("id"), QStringLiteral("e1")}, {QStringLiteral("entry"), QStringLiteral("HEADACHE")}, {QStringLiteral("severity"), 4},
                                 {QStringLiteral("occurredAt"), QStringLiteral("2001-03-04T08:00:00.000Z")}};
        page.asked.value(path)(answered({{QStringLiteral("items"), QJsonArray{before}}}));

        QQuickItem *row = firstBelow(firstBelow(list.get(), "SideEffectsView"), "KanteListRow");
        QCOMPARE(row->property("text").toString(), QStringLiteral("Headache · severe"));
        QMetaObject::invokeMethod(row, "clicked");
        QVERIFY(form() && !named("saveEffect"));
        QVERIFY(tap("removeEffect"));
        QVERIFY(!form());
        QCOMPARE(page.outbox.items().constLast().calls.constFirst().path, kladde::sideEffectsPath(QStringLiteral("a")) + QStringLiteral("/e1"));

        QVERIFY(tap("addEffect"));
        QVERIFY(tap("saveEffect"));
        QVERIFY(form() && !form()->property("fault").toString().isEmpty());
        named("symptom")->setProperty("currentIndex", 0);
        QMetaObject::invokeMethod(named("severity"), "picked", Q_ARG(int, 2));
        QVERIFY(tap("saveEffect"));
        QVERIFY(!form());
        const QJsonObject sent = page.outbox.items().constLast().calls.constFirst().body.toObject();
        QCOMPARE(sent.value(QStringLiteral("entry")).toString(), QStringLiteral("NAUSEA"));
        QCOMPARE(sent.value(QStringLiteral("severity")).toInt(), 2);
    }

    void aDeletedSideEffectKeepsThePlace()
    {
        Page page(Noon);
        QTRY_COMPARE(page.asked.size(), 3);
        page.answerTwo();
        SideEffects sideEffects(&page.session, &page.cache, &page.outbox);
        page.engine.rootContext()->setContextProperty(QStringLiteral("sideEffects"), &sideEffects);
        const std::unique_ptr<QQuickItem> view(made(page.engine, "SideEffectsView.qml"));
        QVERIFY(view);
        view->setSize({400, 600});
        sideEffects.open(QStringLiteral("a"), {});
        const QString path = kladde::sideEffectsPath(QStringLiteral("a")) + QStringLiteral("?limit=200");
        QTRY_VERIFY(page.asked.contains(path));
        QJsonArray many;
        for (int i = 0; i < 60; ++i) {
            many << QJsonObject{{QStringLiteral("id"), QStringLiteral("e%1").arg(i)}, {QStringLiteral("entry"), QStringLiteral("HEADACHE")}, {QStringLiteral("severity"), 1}};
        }
        page.asked.value(path)(answered({{QStringLiteral("items"), many}}));
        QQuickItem *list = firstBelow(view.get(), "QQuickListView");
        QVERIFY(list);
        QTest::qWait(50);
        QCOMPARE(list->property("contentY"), list->property("originY")); // the top, with the button

        list->setProperty("contentY", 1000);
        QMetaObject::invokeMethod(list, "movementEnded");
        QVERIFY(sideEffects.remove(QStringLiteral("e30")));
        QTest::qWait(50);
        QCOMPARE(list->property("contentY").toReal(), 1000);
    }

    // LF-56: a dot for how a day's doses stand; the day tapped has its doses below.
    void theCalendarShowsADay()
    {
        Page page(Noon);
        QTRY_COMPARE(page.asked.size(), 3);
        page.answerTwo();
        Takes takes(&page.session, &page.cache, &page.outbox);
        DoseCalendar calendar(&page.session, &page.cache, &page.outbox);
        calendar.setClock([] { return QDateTime(QDate(2001, 3, 15), QTime(12, 0)); });
        page.engine.rootContext()->setContextProperty(QStringLiteral("takes"), &takes);
        page.engine.rootContext()->setContextProperty(QStringLiteral("doseCalendar"), &calendar);
        const std::unique_ptr<QQuickItem> list(made(page.engine, "TakesPage.qml"));
        QVERIFY(list);
        takes.open(QStringLiteral("a"), QStringLiteral("Ramipril 5 mg"));
        const auto named = [&list](const char *name) -> QQuickItem * {
            const QList<QQuickItem *> below = itemsBelow(list.get());
            const auto item = std::find_if(below.begin(), below.end(), [name](const QQuickItem *i) { return i->objectName() == QLatin1String(name) && i->isVisible(); });
            return item == below.end() ? nullptr : *item;
        };
        QVERIFY(QMetaObject::invokeMethod(named("calendar"), "clicked"));
        const QString path = kladde::doseHistoryPath(QStringLiteral("a"), QDate(2001, 3, 15));
        QTRY_VERIFY(page.asked.contains(path));
        const QDateTime at(QDate(2001, 3, 5), QTime(8, 0));
        const QJsonObject missed{{QStringLiteral("kind"), QStringLiteral("slot")}, {QStringLiteral("at"), kladde::utc(at)}, {QStringLiteral("state"), QStringLiteral("missed")}};
        page.asked.value(path)(answered({{QStringLiteral("rows"), QJsonArray{missed}}}));

        QQuickItem *days = named("days");
        QVERIFY(days);
        QCOMPARE(days->property("dots").value<QJSValue>().property(QStringLiteral("5")).toVariant().toStringList(), QStringList{QStringLiteral("negative")});
        QVERIFY(QMetaObject::invokeMethod(days, "dayClicked", Q_ARG(int, 5)));
        QTRY_VERIFY(firstBelow(firstBelow(list.get(), "DoseCalendarView"), "KanteListRow"));
        QCOMPARE(firstBelow(firstBelow(list.get(), "DoseCalendarView"), "KanteListRow")->property("text").toString(), QStringLiteral("missed"));
        QVERIFY(!named("nextMonth")->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(named("previousMonth"), "clicked"));
        QCOMPARE(days->property("month").toInt(), 2);
        QVariant handled;
        QMetaObject::invokeMethod(list.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(handled.toBool() && !named("days"));
    }

    // LF-54: the page of a medication opens its form, which saves only what was changed.
    void aMedicationIsChangedInItsForm()
    {
        Page page(Noon);
        QTRY_COMPARE(page.asked.size(), 3);
        page.answerTwo();
        Takes takes(&page.session, &page.cache, &page.outbox);
        page.engine.rootContext()->setContextProperty(QStringLiteral("takes"), &takes);
        const std::unique_ptr<QQuickItem> list(made(page.engine, "TakesPage.qml"));
        QVERIFY(list);
        takes.open(QStringLiteral("a"), QStringLiteral("Ramipril 5 mg"));
        const auto tap = [&list](const char *name) {
            const QList<QQuickItem *> below = itemsBelow(list.get());
            const auto button = std::find_if(below.begin(), below.end(), [name](const QQuickItem *i) { return i->objectName() == QLatin1String(name) && i->isVisible(); });
            return button != below.end() && (*button)->isEnabled() && QMetaObject::invokeMethod(*button, "clicked");
        };
        QVERIFY(tap("change"));
        QQuickItem *form = firstBelow(list.get(), "MedicationForm");
        QVERIFY(form);
        QCOMPARE(form->findChild<QQuickItem *>(QStringLiteral("name"))->property("text").toString(), QStringLiteral("Ramipril"));

        QMetaObject::invokeMethod(form->findChild<QQuickItem *>(QStringLiteral("lastDay")), "dateEdited", Q_ARG(QVariant, Noon.date().startOfDay()));
        QVERIFY(tap("save"));
        QVERIFY(!firstBelow(list.get(), "MedicationForm"));
        QCOMPARE(page.outbox.items().size(), 1);
        QCOMPARE(page.outbox.items().constFirst().calls.constFirst().body.toObject(), QJsonObject({{QStringLiteral("endsOn"), QStringLiteral("2001-03-05")}}));

        // Its plan as it is; a time typed and not left yet counts.
        QVERIFY(tap("change"));
        form = firstBelow(list.get(), "MedicationForm");
        QQuickItem *plan = form->findChild<QQuickItem *>(QStringLiteral("plan"));
        QVERIFY(plan->isVisible());
        QCOMPARE(plan->property("times").toList().size(), 2);
        QQuickItem *time = firstBelow(plan, "KanteTimeField");
        QCOMPARE(time->property("hour").toInt(), 7);
        firstBelow(time, "KanteTextField")->setProperty("text", QStringLiteral("06:45"));
        QVERIFY(tap("save"));
        QCOMPARE(page.outbox.items().size(), 2);
        const QJsonObject body = page.outbox.items().constLast().calls.constFirst().body.toObject();
        QCOMPARE(body.keys(), (QStringList{QStringLiteral("asNeeded"), QStringLiteral("schedules")}));
        QCOMPARE(body.value(QStringLiteral("schedules"))[0][QLatin1String("timesOfDay")].toArray(), QJsonArray({QStringLiteral("06:45"), QStringLiteral("19:00")}));

        // Typed and not left yet: it counts, or stops the saving.
        QVERIFY(tap("change"));
        form = firstBelow(list.get(), "MedicationForm");
        QQuickItem *day = form->findChild<QQuickItem *>(QStringLiteral("lastDay"));
        QQuickItem *input = firstBelow(day, "KanteTextField");
        input->setProperty("text", QStringLiteral("31.02.2001"));
        QVERIFY(tap("save"));
        QVERIFY(firstBelow(list.get(), "MedicationForm"));
        QVERIFY(!form->property("fault").toString().isEmpty());
        QCOMPARE(page.outbox.items().size(), 2);
        QMetaObject::invokeMethod(form->findChild<QQuickItem *>(QStringLiteral("name")), "textEdited");
        QVERIFY(!tap("pause")); // it would be lost
        input->setProperty("text", QStringLiteral("09.03.2001"));
        QVERIFY(tap("save"));
        QCOMPARE(page.medications.list().constFirst().toMap().value(QStringLiteral("lastDay")).toDateTime(), QDate(2001, 3, 9).startOfDay());

        QVERIFY(tap("change"));
        QVERIFY(tap("pause"));
        QVERIFY(page.medications.list().constLast().toMap().value(QStringLiteral("paused")).toBool());
        // Android's Back key closes the form first.
        QVERIFY(tap("change"));
        QVariant handled;
        QMetaObject::invokeMethod(list.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(handled.toBool());
        QVERIFY(!firstBelow(list.get(), "MedicationForm"));
    }

    // LF-54: the form of a new one says what is missing, and counts a time still being typed.
    void aMedicationIsAddedInItsForm()
    {
        Page page(Noon);
        QTRY_COMPARE(page.asked.size(), 3);
        page.answerTwo();
        const auto tap = [&page](const char *name) {
            const QList<QQuickItem *> below = itemsBelow(page.view.get());
            const auto button = std::find_if(below.begin(), below.end(), [name](const QQuickItem *i) { return i->objectName() == QLatin1String(name) && i->isVisible(); });
            return button != below.end() && QMetaObject::invokeMethod(*button, "clicked");
        };
        const auto form = [&page] { return firstBelow(page.view.get(), "NewMedicationForm"); };
        QVERIFY(tap("add"));
        QVERIFY(form());
        const auto plan = [&form] { return form()->findChild<QQuickItem *>(QStringLiteral("plan")); };
        const auto fault = [&form] { return form()->findChild<QQuickItem *>(QStringLiteral("fault")); };
        QVERIFY(!fault()->isVisible());
        QVERIFY(tap("save"));
        QVERIFY(fault()->isVisible());

        form()->findChild<QQuickItem *>(QStringLiteral("name"))->setProperty("text", QStringLiteral("Metformin"));
        form()->findChild<QQuickItem *>(QStringLiteral("dose"))->setProperty("text", QStringLiteral("500 mg"));
        plan()->setProperty("rhythm", int(kladde::Rhythm::Weekly));
        QMetaObject::invokeMethod(plan(), "toggleDay", Q_ARG(QVariant, 7));
        QMetaObject::invokeMethod(plan(), "toggleDay", Q_ARG(QVariant, 1));
        QQuickItem *time = firstBelow(form(), "KanteTimeField");
        firstBelow(time, "KanteTextField")->setProperty("text", QStringLiteral("25:00"));
        QVERIFY(tap("more")); // it cannot be read: nothing is added
        QCOMPARE(plan()->property("times").toList().size(), 1);
        QVERIFY(tap("save"));
        QVERIFY(form());
        QVERIFY(fault()->isVisible());
        // As needed there is no time to put right.
        plan()->setProperty("rhythm", int(kladde::Rhythm::AsNeeded));
        QMetaObject::invokeMethod(plan(), "commit");
        QVERIFY(!fault()->isVisible());
        plan()->setProperty("rhythm", int(kladde::Rhythm::Weekly));
        firstBelow(time, "KanteTextField")->setProperty("text", QStringLiteral("07:30"));
        QVERIFY(tap("more"));
        QVERIFY(tap("save"));
        QVERIFY(form()); // the new one is empty
        QMetaObject::invokeMethod(plan(), "putTime", Q_ARG(QVariant, 1), Q_ARG(QVariant, QStringLiteral("20:00")));
        const QList<QQuickItem *> below = itemsBelow(form());
        const auto second = std::find_if(below.rbegin(), below.rend(), [](QQuickItem *i) { return QByteArray(i->metaObject()->className()).startsWith("KanteTimeField"); });
        (*second)->setProperty("hour", 20);
        (*second)->setProperty("minute", 0);
        QVERIFY(tap("save"));
        QVERIFY(!form());
        QCOMPARE(page.outbox.items().size(), 1);
        const QJsonValue sent = page.outbox.items().constFirst().calls.constFirst().body[QLatin1String("schedules")][0];
        QCOMPARE(sent[QLatin1String("timesOfDay")].toArray(), QJsonArray({QStringLiteral("07:30"), QStringLiteral("20:00")}));
        QCOMPARE(sent[QLatin1String("rrule")].toString(), QStringLiteral("FREQ=WEEKLY;BYDAY=MO,SU"));
        QVERIFY(page.view->findChild<QQuickItem *>(QStringLiteral("added"))->isVisible());

        // Android's Back key closes the form first.
        QVERIFY(tap("add"));
        QVariant handled;
        QMetaObject::invokeMethod(page.view.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(handled.toBool());
        QVERIFY(!form());
    }

    // LF-51: a tap opens the form, only a time that has come is saved.
    void aDoseIsCorrectedInItsForm()
    {
        Page page(Noon);
        Takes takes(&page.session, &page.cache, &page.outbox);
        takes.setClock([] { return Noon; });
        page.engine.rootContext()->setContextProperty(QStringLiteral("takes"), &takes);
        const std::unique_ptr<QQuickItem> list(made(page.engine, "TakesPage.qml"));
        QVERIFY(list);
        takes.open(QStringLiteral("a"), QStringLiteral("Ramipril 5 mg"));
        const QString path = kladde::takesPath(QStringLiteral("a"), 50);
        QTRY_VERIFY(page.asked.contains(path));
        page.asked.value(path)(answered({{QStringLiteral("events"), QJsonArray{QJsonObject{
            {QStringLiteral("id"), QStringLiteral("e1")}, {QStringLiteral("scheduledFor"), kladde::utc(Noon.addSecs(-4 * 3600))}, {QStringLiteral("takenAt"), kladde::utc(Noon.addSecs(-3600))}}}}}));
        QCOMPARE(list->property("title").toString(), QStringLiteral("Ramipril 5 mg"));

        const auto edit = [&](const QDateTime &at) {
            QVariantMap row = takes.rows().value(0).toMap();
            row.insert(QStringLiteral("at"), at);
            QMetaObject::invokeMethod(list.get(), "edit", Q_ARG(QVariant, row));
        };
        auto *save = list->findChild<QQuickItem *>(QStringLiteral("save"));
        QVERIFY(save);
        QQuickItem *fields = firstBelow(list.get(), "WhenFields");
        QVERIFY(fields);
        edit(Noon.addSecs(3600));
        QMetaObject::invokeMethod(fields, "edited");
        QVERIFY(!save->isEnabled());
        edit(Noon.addSecs(-1800));
        QVERIFY(!save->isEnabled()); // nothing was changed
        QMetaObject::invokeMethod(fields, "edited");
        QVERIFY(save->isEnabled());
        QMetaObject::invokeMethod(save, "clicked");
        QVERIFY(list->property("edited").isNull());
        QCOMPARE(takes.rows().value(0).toMap().value(QStringLiteral("at")).toDateTime(), Noon.addSecs(-1800));
        QCOMPARE(page.outbox.items().size(), 1);
    }

    // Done and leaving the page save what is arranged, also with a dose's form open.
    void anOpenFormDoesNotKeepArranging_data()
    {
        QTest::addColumn<bool>("done");
        QTest::newRow("done") << true;
        QTest::newRow("leaving") << false;
    }
    void anOpenFormDoesNotKeepArranging()
    {
        QFETCH(bool, done);
        HomePage home({QJsonObject{{QStringLiteral("id"), QStringLiteral("steps")}, {QStringLiteral("tileVisible"), true}}});
        QVERIFY(home.view);
        QTRY_COMPARE(home.doses.size(), 3);
        QQuickItem *bento = firstBelow(home.view.get(), "KanteBento_");
        QVERIFY(bento);
        QObject *choice = firstBelow(home.view.get(), "DueList")->property("choice").value<QObject *>();
        QVERIFY(choice);
        const auto open = [choice] { QMetaObject::invokeMethod(choice, "toggle", Q_ARG(QVariant, QStringLiteral("a"))); };

        open();
        bento->setProperty("picking", true);
        QCOMPARE(choice->property("key").toString(), QString());

        open();
        home.arrangement.hide(QStringLiteral("steps"));
        QVERIFY(home.sent.isEmpty());
        if (done) {
            QMetaObject::invokeMethod(home.view->findChild<QQuickItem *>(QStringLiteral("done")), "clicked");
        } else {
            home.view->setVisible(false);
        }
        QVERIFY(!bento->property("picking").toBool());
        QTRY_VERIFY(!home.sent.isEmpty());
    }

    // Due, though the daily plan is empty: Home does not keep quiet about it.
    void homeNamesADoseOutsideThePlan()
    {
        HomePage home;
        home.medications.setClock([] { return Noon; });
        QVERIFY(home.view);
        QTRY_COMPARE(home.doses.size(), 3);
        home.doses.value(QStringLiteral("/api/medications/resolved-slots"))(answered({{QStringLiteral("from"), kladde::utc(Noon.addDays(-2))}, {QStringLiteral("to"), kladde::utc(Noon.addDays(8))}}));
        const QQuickItem *due = firstBelow(home.view.get(), "DueList");
        QVERIFY(!due->isVisible());
        ApiReply list = answered({});
        list.root = {{QStringLiteral("data"), QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("w")}, {QStringLiteral("name"), QStringLiteral("Weekly")},
                                                                     {QStringLiteral("nextDueAt"), kladde::utc(Noon)}}}}};
        home.doses.value(QStringLiteral("/api/medications"))(list);
        QVERIFY(due->isVisible());
        const auto *outside = due->findChild<QQuickItem *>(QStringLiteral("outside"));
        QVERIFY(outside && outside->isVisible());
        QVERIFY(outside->property("text").toString().contains(QLatin1String("Weekly")));
    }
};

QTEST_MAIN(TestMedicineView)
#include "test_medicineview.moc"
