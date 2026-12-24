#include "dashboard.h"
#include "entries.h"
#include "entry.h"
#include "modules.h"
#include "secretstore.h"
#include "viewfixture.h"

#include <QGuiApplication>
#include <QJSValue>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QJsonArray>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTranslator>

using kladde::ApiReply;
using kladde::MemorySecretStore;
using kladde::Session;

// The page Log with its real C++ objects, the server held back by the test.
class TestLogView : public QObject
{
    Q_OBJECT

    // The C++ objects of the page Log.
    static void fillLog(QQmlEngine &engine, Entry &entry, Entries &entries, Dashboard *dashboard)
    {
        qmlRegisterUncreatableMetaObject(kladde::staticMetaObject, "Kladde.Core", 1, 0, "EntryKind", QStringLiteral("test"));
        qmlRegisterUncreatableType<Entry>("Kladde.Core", 1, 0, "Entry", QStringLiteral("test"));
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("entry"), &entry);
        engine.rootContext()->setContextProperty(QStringLiteral("entries"), &entries);
        engine.rootContext()->setContextProperty(QStringLiteral("dashboard"), dashboard);
    }

    // The log page signed out, its two kinds of calls held back.
    struct LogPage {
        MemorySecretStore secrets;
        Session session{&secrets};
        Session::Callback modulesAnswer;
        Session::Callback summaryAnswer;
        kladde::Cache cache{&session, &secrets, {}};
        Modules modules{&session, &cache};
        AccountUnits units{&session, &cache};
        kladde::Outbox outbox{&session, &secrets, {}};
        Entry entry{&outbox, &modules, &units, &cache};
        Entries entries{&session, &cache, &units, &outbox};
        Dashboard dashboard{&session, &cache, &modules, &units, &outbox};
        QQmlEngine engine;
        std::unique_ptr<QQuickItem> view;

        LogPage()
        {
            session.setTransport([this](const QByteArray &, const QString &path, const QByteArray &, Session::Callback done) {
                (path == QLatin1String("/api/dashboard/summary") ? summaryAnswer : modulesAnswer) = done;
            });
            fillLog(engine, entry, entries, &dashboard);
            view.reset(made(engine, "LogView.qml"));
        }

        QQuickItem *tile(const char *key) const { return tileBelow(view.get(), key); }
    };

    QTemporaryDir m_settings;

private Q_SLOTS:
    // main.cpp loads them (check_resources.py: the app has the file); without them a German form says "Hour".
    void theWordsOfKanteInGerman()
    {
        QTranslator words;
        QVERIFY(words.load(QLocale(QLocale::German), QStringLiteral("kante"), QStringLiteral("_"), QStringLiteral(KLADDE_QML "/Kante/i18n")));
        QCOMPARE(words.translate("KanteTimeField", "Hour"), QStringLiteral("Stunde"));
    }

    // The settings of this test alone.
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("kladde-test"));
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_settings.path());
    }

    void theLogLeavesOutWhatIsOff()
    {
        LogPage log;
        QVERIFY(log.view);
        QObject *view = log.view.get();
        const auto forms = [&] { return view->property("kinds").value<QJSValue>().property(QStringLiteral("length")).toInt(); };
        const int all = forms();
        QCOMPARE(all, int(kladde::entryKinds().size()));
        // More than a phone shows at once: the rest behind a button.
        QVERIFY(!log.tile("gripStrength"));
        view->setProperty("all", true);
        QVERIFY(log.tile("gripStrength"));
        // HealthLog's summary says nothing of it, not that there is none.
        QCOMPARE(log.tile("gripStrength")->property("unit").toString(), QString());

        // "Pulse" chosen and 62 typed before the server answers.
        QVERIFY(log.tile("pulse"));
        QVERIFY(!view->property("picked").toBool());
        QMetaObject::invokeMethod(log.tile("pulse"), "clicked");
        QVERIFY(view->property("picked").toBool());
        view->setProperty("values", QVariantMap{{QStringLiteral("value"), QStringLiteral("62")}});
        const auto kind = [&] { return view->property("current").value<QJSValue>().property(QStringLiteral("kind")).toInt(); };
        QCOMPARE(kind(), int(kladde::EntryKind::Pulse));

        log.modules.reload();
        QTRY_VERIFY(log.modulesAnswer);
        ApiReply off;
        off.status = 200;
        off.root = {{QStringLiteral("data"),
                     QJsonObject{{QStringLiteral("modules"), QJsonObject{{QStringLiteral("mood"), false}}}}}};
        log.modulesAnswer(off);
        QCOMPARE(forms(), all - 1);
        // Still a pulse of 62, not a weight.
        QCOMPARE(kind(), int(kladde::EntryKind::Pulse));
        QVERIFY(view->property("picked").toBool());
        QVERIFY(!log.tile("mood"));
    }

    // What the form asks for is what is checked: a field it left out would keep every entry back.
    void theFormHasTheFieldsThatAreChecked()
    {
        LogPage log;
        QVERIFY(log.view);
        QMetaObject::invokeMethod(log.tile("weight"), "clicked");
        QQuickItem *form = firstBelow(log.view.get(), "EntryForm");
        QVERIFY(form);
        for (const kladde::EntryKind kind : kladde::entryKinds()) {
            form->setProperty("kind", int(kind));
            const QJSValue fields = form->property("about").value<QJSValue>().property(QStringLiteral("fields"));
            QStringList asked;
            for (int i = 0; i < fields.property(QStringLiteral("length")).toInt(); ++i) {
                asked << fields.property(quint32(i)).property(QStringLiteral("name")).toString();
            }
            QCOMPARE(asked, log.entry.typedFields(kind));
        }
    }

    // After a day without an answer HealthLog can no longer say which entry it was.
    void whatIsNotTakenBackIsToBeDeletedThere()
    {
        LogPage log;
        QQuickItem *open = firstBelow(log.view.get(), "OpenEntries");
        QVERIFY(open);
        const auto status = [open](Entry::State state) {
            QVariant text;
            QMetaObject::invokeMethod(open, "status", Q_RETURN_ARG(QVariant, text),
                                      Q_ARG(QVariant, QVariantMap({{QStringLiteral("takingBack"), true}, {QStringLiteral("state"), int(state)},
                                                                   {QStringLiteral("note"), QStringLiteral("The medication is gone.")}})));
            return text.toString();
        };
        QCOMPARE(status(Entry::Unsure), QStringLiteral("Not taken back in time: HealthLog may have it. Delete it there."));
        QCOMPARE(status(Entry::Refused), QStringLiteral("Not taken back: The medication is gone. Look for it in HealthLog."));
        QVERIFY(status(Entry::Waiting).startsWith(QStringLiteral("Is taken back")));
    }

    // The answer comes while a number stands in the form: 82 for kg is none for lb.
    void theFormFollowsTheAccountsUnits()
    {
        LogPage log;
        QVERIFY(log.view);
        QMetaObject::invokeMethod(log.tile("weight"), "clicked");
        QQuickItem *form = firstBelow(log.view.get(), "EntryForm");
        QVERIFY(form);
        const auto says = [&](const char *text) {
            const auto items = itemsBelow(form);
            return std::any_of(items.begin(), items.end(), [&](QQuickItem *i) { return i->property("text").toString() == QLatin1String(text); });
        };
        const auto typed = [&] { return QQmlProperty::read(form, QStringLiteral("values")).value<QVariantMap>(); };
        form->setProperty("values", QVariantMap{{QStringLiteral("value"), QStringLiteral("82")}});
        QVERIFY(says("kg"));

        log.units.reload();
        QTRY_VERIFY(log.modulesAnswer);
        log.modulesAnswer(answered({{QStringLiteral("unitPreference"), QStringLiteral("imperial")}}));
        QVERIFY(says("lb"));
        QVERIFY(!says("kg"));
        QVERIFY(!typed().contains(QStringLiteral("value")));
    }

    // Only the glucose is read otherwise from now on: a weight just typed stays.
    void anotherKindsUnitLeavesTheForm()
    {
        LogPage log;
        QVERIFY(log.view);
        QMetaObject::invokeMethod(log.tile("weight"), "clicked");
        QQuickItem *form = firstBelow(log.view.get(), "EntryForm");
        QVERIFY(form);
        form->setProperty("values", QVariantMap{{QStringLiteral("value"), QStringLiteral("82")}});
        QSignalSpy changed(&log.units, &AccountUnits::changed);
        log.units.reload();
        QTRY_VERIFY(log.modulesAnswer);
        log.modulesAnswer(answered({{QStringLiteral("glucoseUnit"), QStringLiteral("mmol/L")}}));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(QQmlProperty::read(form, QStringLiteral("values")).value<QVariantMap>().value(QStringLiteral("value")).toString(), QStringLiteral("82"));
    }

    // The least waist HealthLog takes, 40 cm, stands as 15.7 in, which are 39.88 cm: unchanged it can be saved.
    void anEntryAtTheLimitCanBeSaved()
    {
        LogPage log;
        log.units.reload();
        QTRY_VERIFY(log.modulesAnswer);
        log.modulesAnswer(answered({{QStringLiteral("unitPreference"), QStringLiteral("imperial")}}));
        const std::unique_ptr<QQuickItem> list(made(log.engine, "EntriesPage.qml"));
        QVERIFY(list);
        log.modulesAnswer = {};
        log.entries.open(kladde::EntryKind::Waist);
        QTRY_VERIFY(log.modulesAnswer);
        log.modulesAnswer(answered({{QStringLiteral("measurements"), QJsonArray{QJsonObject{
            {QStringLiteral("id"), QStringLiteral("kladde-test-1")}, {QStringLiteral("value"), 40},
            {QStringLiteral("measuredAt"), QStringLiteral("2001-03-05T06:30:00.000Z")}, {QStringLiteral("source"), QStringLiteral("MANUAL")}}}}}));
        QMetaObject::invokeMethod(list.get(), "edit", Q_ARG(QVariant, log.entries.rows().value(0)));
        QQuickItem *form = firstBelow(list.get(), "EntryForm");
        QVERIFY(form);
        QCOMPARE(QQmlProperty::read(form, QStringLiteral("values")).value<QVariantMap>().value(QStringLiteral("value")).toString(), QStringLiteral("15.7"));
        QVERIFY(form->property("complete").toBool());
    }

    // Tapped, an entry opens in the form with its values; the Back key closes the form first.
    void anEntryOpensInItsForm()
    {
        LogPage log;
        const std::unique_ptr<QQuickItem> list(made(log.engine, "EntriesPage.qml"));
        QVERIFY(list);
        log.entries.open(kladde::EntryKind::Steps);
        QTRY_VERIFY(log.modulesAnswer);
        log.modulesAnswer(answered({{QStringLiteral("measurements"), QJsonArray{QJsonObject{
            {QStringLiteral("id"), QStringLiteral("kladde-test-1")}, {QStringLiteral("value"), 8412},
            {QStringLiteral("measuredAt"), QStringLiteral("2001-03-05T06:30:00.000Z")}, {QStringLiteral("source"), QStringLiteral("WITHINGS")}}}}}));
        QMetaObject::invokeMethod(list.get(), "edit", Q_ARG(QVariant, log.entries.rows().value(0)));
        QQuickItem *form = firstBelow(list.get(), "EntryForm");
        QVERIFY(form);
        // Without a thousands mark, which would read as 8.412.
        const QVariantMap values = QQmlProperty::read(form, QStringLiteral("values")).value<QVariantMap>();
        QCOMPARE(values.value(QStringLiteral("value")).toString(), QStringLiteral("8412"));
        QVERIFY(form->property("valuesLocked").toBool());
        QVERIFY(!form->property("touched").toBool());

        QVariant handled;
        QMetaObject::invokeMethod(list.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(handled.toBool());
        QMetaObject::invokeMethod(list.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(!handled.toBool());
    }

    // Another kind chosen beside an open form (a wide window), and a glucose without a context.
    void theFormGoesWithItsKind()
    {
        LogPage log;
        const std::unique_ptr<QQuickItem> list(made(log.engine, "EntriesPage.qml"));
        QVERIFY(list);
        log.entries.open(kladde::EntryKind::Glucose);
        QTRY_VERIFY(log.modulesAnswer);
        log.modulesAnswer(answered({{QStringLiteral("measurements"), QJsonArray{QJsonObject{
            {QStringLiteral("id"), QStringLiteral("kladde-test-1")}, {QStringLiteral("value"), 95},
            {QStringLiteral("measuredAt"), QStringLiteral("2001-03-05T06:30:00.000Z")}, {QStringLiteral("source"), QStringLiteral("MANUAL")}}}}}));
        QMetaObject::invokeMethod(list.get(), "edit", Q_ARG(QVariant, log.entries.rows().value(0)));
        QQuickItem *form = firstBelow(list.get(), "EntryForm");
        const QVariantMap entered = QQmlProperty::read(form, QStringLiteral("entered")).value<QVariantMap>();
        QVERIFY(!entered.contains(QStringLiteral("context")));
        QVERIFY(form->property("complete").toBool());

        log.entries.open(kladde::EntryKind::Weight);
        QVariant handled;
        QMetaObject::invokeMethod(list.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(!handled.toBool());
    }

    void theLogKeepsWhatIsTyped()
    {
        LogPage log;
        QVERIFY(log.view);
        QObject *view = log.view.get();
        QMetaObject::invokeMethod(log.tile("pulse"), "clicked");
        view->setProperty("values", QVariantMap{{QStringLiteral("value"), QStringLiteral("62")}});
        view->setProperty("touched", true);

        // Back to the tiles and in again: the 62 is still there. Another kind starts empty.
        const auto typed = [&] { return QQmlProperty::read(view, QStringLiteral("values")).value<QVariantMap>().size(); };
        QVariant was;
        QMetaObject::invokeMethod(view, "back", Q_RETURN_ARG(QVariant, was));
        QVERIFY(was.toBool());
        QMetaObject::invokeMethod(view, "back", Q_RETURN_ARG(QVariant, was));
        QVERIFY(!was.toBool());
        QMetaObject::invokeMethod(log.tile("pulse"), "clicked");
        QCOMPARE(typed(), 1);
        QQuickItem *note = nullptr;
        QQuickItem *time = nullptr;
        for (QQuickItem *i : itemsBelow(log.view.get())) {
            const QByteArray name = i->metaObject()->className();
            if (name.startsWith("KanteTimeField")) {
                time = i;
            } else if (i->property("placeholderText").toString() == QLatin1String("Optional")) {
                note = i;
            }
        }
        QVERIFY(note && time);
        note->setProperty("text", QStringLiteral("after the run"));
        const int other = (QTime::currentTime().hour() + 12) % 24;
        time->setProperty("hour", other);
        QMetaObject::invokeMethod(log.tile("weight"), "clicked");
        QCOMPARE(typed(), 0);
        QVERIFY(note->property("text").toString().isEmpty());
        QVERIFY(time->property("hour").toInt() != other);

        // Left open overnight with nothing typed: the time is now, not that of the evening.
        time->setProperty("hour", other);
        QMetaObject::invokeMethod(view, "back", Q_RETURN_ARG(QVariant, was));
        QMetaObject::invokeMethod(log.tile("weight"), "clicked");
        QVERIFY(time->property("hour").toInt() != other);
    }

    // A mood and yesterday chosen, a look at the tiles: both still stand. Another kind lets go of both.
    void theLogKeepsWhatIsChosen()
    {
        LogPage log;
        QVERIFY(log.view);
        QQuickItem *view = log.view.get();
        QQuickItem *moods = firstBelow(view, "KanteSegmented");
        QQuickItem *date = firstBelow(view, "KanteDateField");
        QVERIFY(moods && date);
        const QDate yesterday = QDate::currentDate().addDays(-1);
        const auto day = [&] { return QQmlProperty::read(date, QStringLiteral("date")).toDateTime().date(); };

        QMetaObject::invokeMethod(log.tile("mood"), "clicked");
        QMetaObject::invokeMethod(moods, "activated", Q_ARG(int, 0));
        date->setProperty("date", yesterday.startOfDay());
        QMetaObject::invokeMethod(date, "dateEdited", Q_ARG(QVariant, yesterday.startOfDay()));
        view->setProperty("picked", false);
        QMetaObject::invokeMethod(log.tile("mood"), "clicked");
        QCOMPARE(day(), yesterday);
        QCOMPARE(view->property("mood").toInt(), 1);

        QMetaObject::invokeMethod(log.tile("weight"), "clicked");
        QCOMPARE(day(), QDate::currentDate());
        QCOMPARE(view->property("mood").toInt(), 3);

        // The date field entered and left again: nothing was typed.
        QMetaObject::invokeMethod(date, "commit");
        QVERIFY(!view->property("touched").toBool());
    }

    void theLogTellsLoadingFromNoValue()
    {
        LogPage log;
        QVERIFY(log.view);
        const auto unit = [&] { return log.tile("weight")->property("unit").toString(); };
        QCOMPARE(unit(), QStringLiteral("no value yet"));
        log.dashboard.reload();
        QCOMPARE(unit(), QString());
        QTRY_VERIFY(log.summaryAnswer);
        log.summaryAnswer({});
        QCOMPARE(unit(), QStringLiteral("not loaded"));
    }

    // 0.2.2 cut the first digit: "17:41" read "7:41".
    void theLogShowsTheWholeTime()
    {
        MemorySecretStore secrets;
        Session session(&secrets);
        kladde::Cache cache(&session, &secrets, {});
        Modules modules(&session, &cache);
        AccountUnits units(&session, &cache);
        kladde::Outbox outbox(&session, &secrets, {});
        Entry entry(&outbox, &modules, &units, &cache);

        QQmlEngine engine;
        fillLog(engine, entry, *new Entries(&session, &cache, &units, &outbox, &engine), new Dashboard(&session, &cache, &modules, &units, &outbox, &engine));
        // The app's look: its figures are wider than the system font's.
        QObject *style = engine.singletonInstance<QObject *>("Kante", "KanteStyle");
        QVERIFY(style);
        QVERIFY(style->setProperty("kind", 1));

        const std::unique_ptr<QQuickItem> view(made(engine, "LogView.qml"));
        QVERIFY(view);
        auto *log = qobject_cast<QQuickItem *>(view.get());
        QQuickWindow window;
        log->setParentItem(window.contentItem());
        constexpr int PhoneWidth = 400;
        log->setSize({PhoneWidth, 2 * PhoneWidth});
        window.show();

        QVERIFY(view->setProperty("picked", true));
        QQuickItem *time = nullptr;
        for (QQuickItem *i : itemsBelow(log)) {
            if (QByteArray(i->metaObject()->className()).startsWith("KanteTimeField")) {
                time = i;
            }
        }
        QVERIFY(time);
        // "22:41" and "10:41 PM", the widest of both clocks.
        QVERIFY(time->setProperty("hour", 22) && time->setProperty("minute", 41));
        for (QQuickItem *i : itemsBelow(time)) {
            if (!QByteArray(i->metaObject()->className()).startsWith("KanteTextField")) {
                continue;
            }
            for (const bool twelve : {false, true}) {
                time->setProperty("twelveHour", twelve);
                QTRY_COMPARE(i->property("text").toString(), twelve ? QStringLiteral("10:41 PM") : QStringLiteral("22:41"));
                QTRY_COMPARE_GE(i->width() - i->property("leftPadding").toReal() - i->property("rightPadding").toReal(),
                                i->property("contentWidth").toReal());
            }
        }
    }

    void theLogListsWhatWaits()
    {
        LogPage log;
        QVERIFY(log.view);
        log.entry.save(kladde::EntryKind::Weight, {{QStringLiteral("value"), QStringLiteral("72.5")}}, QDateTime::currentDateTime(), {});
        log.entry.save(kladde::EntryKind::Mood, {{QStringLiteral("value"), 4}}, QDateTime::currentDateTime(), {});

        const auto rows = [&] {
            QStringList out;
            for (QQuickItem *i : itemsBelow(log.view.get())) {
                if (QByteArray(i->metaObject()->className()).startsWith("KanteListRow"))
                    out << i->property("text").toString();
            }
            return out;
        };
        QCOMPARE(rows(), QStringList({QStringLiteral("Weight: ") + QLocale().toString(72.5) + QStringLiteral(" kg"), QStringLiteral("Mood: Good")}));

        // Taken back with the row's button.
        for (QQuickItem *i : itemsBelow(log.view.get())) {
            if (i->property("text").toString() == QLatin1String("Take back")) {
                QMetaObject::invokeMethod(i, "clicked");
                break;
            }
        }
        QTRY_COMPARE(rows(), QStringList{QStringLiteral("Mood: Good")});
    }

    void aLostQueueIsSaidWithoutEntries()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("outbox"));
        QFile broken(file);
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("some-key\nnot a queue");
        broken.close();

        MemorySecretStore secrets;
        Session session(&secrets);
        kladde::Cache cache(&session, &secrets, {});
        Modules modules(&session, &cache);
        AccountUnits units(&session, &cache);
        kladde::Outbox outbox(&session, &secrets, file);
        Entry entry(&outbox, &modules, &units, &cache);
        QVERIFY(entry.lost());

        QQmlEngine engine;
        fillLog(engine, entry, *new Entries(&session, &cache, &units, &outbox, &engine), new Dashboard(&session, &cache, &modules, &units, &outbox, &engine));
        QQmlComponent component(&engine, page("LogView.qml"));
        QQuickWindow window;
        std::unique_ptr<QObject> view(component.create());
        QVERIFY2(view, qPrintable(component.errorString()));
        auto *item = qobject_cast<QQuickItem *>(view.get());
        item->setParentItem(window.contentItem());

        const auto said = [&] {
            for (QQuickItem *i : itemsBelow(item)) {
                if (i->isVisible() && i->property("text").toString().startsWith(QLatin1String("Entries of an earlier start cannot")))
                    return true;
            }
            return false;
        };
        QTRY_VERIFY(said());
        entry.discardLost();
        QTRY_VERIFY(!said());
        item->setParentItem(nullptr);
    }
};

QTEST_MAIN(TestLogView)
#include "test_logview.moc"
