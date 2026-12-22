#include "account.h"
#include "dashboard.h"
#include "entry.h"
#include "history.h"
#include "modules.h"
#include "secretstore.h"
#include "syncbridge.h"
#include "syncbridge_fake.h"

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
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using kladde::ApiReply;
using kladde::MemorySecretStore;
using kladde::Session;

// The app's pages with their real C++ objects, the server held back by the test.
class TestViews : public QObject
{
    Q_OBJECT

    // The QML of a page, straight from the sources (Kante next to it).
    static QUrl page(const char *name)
    {
        return QUrl::fromLocalFile(QStringLiteral(KLADDE_QML "/") + QLatin1String(name));
    }

    // Every item below `root` in the visual tree (a Repeater's items have no QObject parent).
    static QList<QQuickItem *> itemsBelow(QQuickItem *root)
    {
        QList<QQuickItem *> out;
        for (QQuickItem *child : root->childItems()) {
            out << child << itemsBelow(child);
        }
        return out;
    }

    static ApiReply answered(const QJsonObject &data)
    {
        ApiReply r;
        r.status = 200;
        r.root = {{QStringLiteral("data"), data}};
        return r;
    }

    // A card of GET /api/dashboard/summary. Blood pressure stands for one without a previous month.
    static QJsonObject metric(const char *kind, double value, const QDateTime &at)
    {
        const bool monthly = qstrcmp(kind, "bloodPressure") != 0;
        return {{QStringLiteral("kind"), QLatin1String(kind)},
                {QStringLiteral("latestValue"), value},
                {QStringLiteral("secondaryValue"), 82},
                {QStringLiteral("unit"), qstrcmp(kind, "steps") == 0 ? QJsonValue() : QJsonValue(QStringLiteral("u"))},
                {QStringLiteral("trend"), QStringLiteral("down")},
                {QStringLiteral("trendWindowDays"), monthly ? QJsonValue(30) : QJsonValue()},
                {QStringLiteral("sparkline"), QJsonArray{10, 12, 11}},
                {QStringLiteral("updatedAt"), at.toUTC().toString(Qt::ISODate)}};
    }

    // "name width in cells: figure, line under it, hint" of every tile.
    static QStringList tiles(QQuickItem *view)
    {
        QStringList out;
        for (QQuickItem *i : itemsBelow(view)) {
            if (!QByteArray(i->metaObject()->className()).startsWith("KanteBentoTile")) {
                continue;
            }
            out << QStringLiteral("%1 %2: %3, %4, %5")
                       .arg(i->property("text").toString()).arg(i->property("columnSpan").toInt())
                       .arg(i->property("figure").toString(), i->property("unit").toString(), i->property("hint").toString());
        }
        return out;
    }

    static constexpr auto Apps = R"({"sleep": [{"app": "coredevices.coreapp", "label": "Pebble"},
                                               {"app": "com.urbandroid.sleep", "label": "Sleep as Android"}],
                                     "workouts": [{"app": "com.freeletics.lite", "label": "Freeletics"}]})";

    enum class Shown { Visible, Hidden };

    // The More page with its C++ objects; Hidden as a tab not shown yet.
    static QQuickItem *more(QQmlEngine &engine, SyncBridge &sync, Account &account, Shown shown = Shown::Visible)
    {
        qmlRegisterUncreatableType<SyncBridge>("Kladde.Core", 1, 0, "SyncBridge", QStringLiteral("test"));
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("sync"), &sync);
        engine.rootContext()->setContextProperty(QStringLiteral("account"), &account);
        engine.rootContext()->setContextProperty(QStringLiteral("modules"), new Modules(account.session(), &engine));
        QQmlComponent component(&engine, page("MoreView.qml"));
        auto *view = qobject_cast<QQuickItem *>(component.beginCreate(engine.rootContext()));
        if (!view) {
            qWarning() << component.errorString();
            return nullptr;
        }
        view->setVisible(shown == Shown::Visible);
        component.completeCreate();
        return view;
    }

    // Kante's loader somewhere below `root`, shown.
    static bool showsLoader(QQuickItem *root)
    {
        const auto items = root->findChildren<QQuickItem *>();
        return std::any_of(items.begin(), items.end(), [](QQuickItem *i) {
            return QByteArray(i->metaObject()->className()).startsWith("KanteLoader") && i->isVisible();
        });
    }

private Q_SLOTS:
    void homeShowsItIsLoading()
    {
        // Seen on the phone, 1.11.2026: the first load took 30 s (until the time-out) on an
        // empty page, as if there was nothing.
        MemorySecretStore secrets;
        Session session(&secrets);
        session.setTransport([](const QByteArray &, const QString &, const QByteArray &, Session::Callback) {});
        Modules modules(&session);
        kladde::Outbox outbox(&session, &secrets, {});
        Dashboard dashboard(&session, &modules, &outbox);
        Entry entry(&outbox, &modules);

        QQmlEngine engine;
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("dashboard"), &dashboard);
        engine.rootContext()->setContextProperty(QStringLiteral("entry"), &entry);
        QQmlComponent component(&engine, page("HomeView.qml"));
        std::unique_ptr<QObject> view(component.create());
        QVERIFY2(view, qPrintable(component.errorString()));

        QVERIFY(dashboard.loading());
        QVERIFY(showsLoader(qobject_cast<QQuickItem *>(view.get())));
    }

    void homeLaysOutATilePerMetric()
    {
        MemorySecretStore secrets;
        Session session(&secrets);
        Session::Callback answer;
        session.setTransport([&](const QByteArray &, const QString &path, const QByteArray &, Session::Callback done) {
            if (path == QLatin1String("/api/dashboard/summary")) {
                answer = done;
            } else if (path == QLatin1String("/api/auth/login")) {
                done(answered({{QStringLiteral("token"), QStringLiteral("access")},
                               {QStringLiteral("tokenExpiresAt"),
                                QDateTime::currentDateTimeUtc().addDays(1).toString(Qt::ISODateWithMs)},
                               {QStringLiteral("refreshToken"), QStringLiteral("refresh")}}));
            }
        });
        session.login(QStringLiteral("weber"), QStringLiteral("pw"));
        Modules modules(&session);
        kladde::Outbox outbox(&session, &secrets, {});
        Dashboard dashboard(&session, &modules, &outbox);
        Entry entry(&outbox, &modules);

        QQmlEngine engine;
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("dashboard"), &dashboard);
        engine.rootContext()->setContextProperty(QStringLiteral("entry"), &entry);
        QQmlComponent component(&engine, page("HomeView.qml"));
        std::unique_ptr<QObject> view(component.create());
        QVERIFY2(view, qPrintable(component.errorString()));
        auto *home = qobject_cast<QQuickItem *>(view.get());
        constexpr int PhoneWidth = 400;
        home->setSize({PhoneWidth, 2 * PhoneWidth});

        const QDateTime noon(QDate::currentDate(), QTime(12, 0));
        QTRY_VERIFY(answer);
        answer(answered({{QStringLiteral("metrics"),
                          QJsonArray{metric("steps", 8412, noon), metric("bloodPressure", 128, noon.addDays(-1)),
                                     metric("weight", 72.5, noon), metric("pulse", 61, noon)}}}));

        const QString time = QLocale().toString(QTime(12, 0), QLocale::ShortFormat);
        QTRY_COMPARE(tiles(home), QStringList({
            // A total belongs to its day, the hour says nothing.
            QStringLiteral("Steps 1: %1, today, 3 days · lower than last month").arg(QLocale().toString(8412)),
            QStringLiteral("Blood pressure 2: 128/82, u, yesterday %1, 3 days · falling").arg(time),
            QStringLiteral("Weight 1: %1, u, today %2, 3 days · lower than last month").arg(QLocale().toString(72.5), time),
            // The odd one fills its row.
            QStringLiteral("Pulse 2: 61, u, today %1, 3 days · lower than last month").arg(time),
        }));

        QStringList scales;
        for (const QVariant &m : dashboard.metrics()) {
            scales << m.toMap().value(QStringLiteral("scaleMin")).toString();
        }
        QCOMPARE(scales, QStringList({QStringLiteral("0"), QStringLiteral("9"), QStringLiteral("9"), QStringLiteral("9")}));

        QSignalSpy opened(home, SIGNAL(open(QString)));
        for (QQuickItem *i : itemsBelow(home)) {
            if (i->property("key").toString() == QLatin1String("weight")) {
                QMetaObject::invokeMethod(i, "clicked");
            }
        }
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.constFirst().constFirst().toString(), QStringLiteral("weight"));
    }

    void historyShowsItIsLoading()
    {
        MemorySecretStore secrets;
        Session session(&secrets);
        session.setTransport([](const QByteArray &, const QString &, const QByteArray &, Session::Callback) {});
        Modules modules(&session);
        History history(&session, &modules);

        QQmlEngine engine;
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("history"), &history);
        QQmlComponent component(&engine, page("HistoryView.qml"));
        std::unique_ptr<QObject> view(component.create());
        QVERIFY2(view, qPrintable(component.errorString()));

        QVERIFY(history.loading());
        QVERIFY(showsLoader(qobject_cast<QQuickItem *>(view.get())));
    }

    void moreShowsTheAppOrder()
    {
        FakeSync::apps = Apps;
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        QQmlEngine engine;
        std::unique_ptr<QQuickItem> view(more(engine, sync, account));
        QVERIFY(view);

        // Sleep has two apps to order, trainings one: only sleep's rows are there.
        QStringList rows;
        for (QQuickItem *i : itemsBelow(view.get())) {
            if (QByteArray(i->metaObject()->className()).startsWith("KanteListRow") && i->isVisible()) {
                rows << i->property("text").toString();
            }
        }
        QCOMPARE(rows, QStringList({QStringLiteral("Pebble"), QStringLiteral("Sleep as Android")}));
    }

    void theArrowsOfARowSitSideBySide()
    {
        // Seen on the phone, 1.11.2026: up and down drawn on top of each other, an "X".
        FakeSync::apps = Apps;
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        QQmlEngine engine;
        QQuickWindow window;
        window.resize(400, 2000);
        std::unique_ptr<QQuickItem> view(more(engine, sync, account));
        QVERIFY(view);
        view->setParentItem(window.contentItem());
        view->setSize(window.size());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        QList<qreal> lefts;
        for (QQuickItem *i : itemsBelow(view.get())) {
            if (QByteArray(i->metaObject()->className()).startsWith("KanteToolButton") && i->isVisible()) {
                lefts << i->mapToScene(QPointF()).x();
            }
        }
        QVERIFY(lefts.size() >= 2);
        QVERIFY2(lefts[0] != lefts[1], "up and down on top of each other");
    }

    void aModuleSwitchReachesTheServer()
    {
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        QByteArray sent;
        account.session()->setTransport([&](const QByteArray &verb, const QString &, const QByteArray &body, Session::Callback) {
            if (verb == "PATCH")
                sent = body;
        });
        QQmlEngine engine;
        std::unique_ptr<QQuickItem> view(more(engine, sync, account));
        QVERIFY(view);

        QList<QQuickItem *> switches;
        for (QQuickItem *i : itemsBelow(view.get())) {
            if (QByteArray(i->metaObject()->className()).startsWith("KanteSwitch"))
                switches << i;
        }
        QCOMPARE(switches.size(), kladde::allModules().size());

        // As a tap does it: the switch flips, then says so.
        switches.first()->setProperty("checked", false);
        QMetaObject::invokeMethod(switches.first(), "toggled");
        QTRY_COMPARE(sent, QByteArray(R"({"sleep":false})"));
    }

    void theLogLeavesOutWhatIsOff()
    {
        MemorySecretStore secrets;
        Session session(&secrets);
        Session::Callback modulesAnswer;
        session.setTransport([&](const QByteArray &, const QString &, const QByteArray &, Session::Callback done) {
            modulesAnswer = done;
        });
        Modules modules(&session);
        kladde::Outbox outbox(&session, &secrets, {});
        Entry entry(&outbox, &modules);

        QQmlEngine engine;
        qmlRegisterUncreatableMetaObject(kladde::staticMetaObject, "Kladde.Core", 1, 0, "EntryKind", QStringLiteral("test"));
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("entry"), &entry);
        engine.rootContext()->setContextProperty(QStringLiteral("dashboard"), new Dashboard(&session, &modules, &outbox, &engine));
        QQmlComponent component(&engine, page("LogView.qml"));
        std::unique_ptr<QObject> view(component.create());
        QVERIFY2(view, qPrintable(component.errorString()));
        const auto forms = [&] { return view->property("kinds").value<QJSValue>().property(QStringLiteral("length")).toInt(); };
        QCOMPARE(forms(), 5);

        // "Pulse" chosen and 62 typed before the server answers.
        const auto tile = [&](const char *key) -> QQuickItem * {
            for (QQuickItem *i : itemsBelow(qobject_cast<QQuickItem *>(view.get()))) {
                if (QByteArray(i->metaObject()->className()).startsWith("KanteBentoTile")
                    && i->property("key").toString() == QLatin1String(key)) {
                    return i;
                }
            }
            return nullptr;
        };
        QVERIFY(tile("pulse"));
        QVERIFY(!view->property("picked").toBool());
        QMetaObject::invokeMethod(tile("pulse"), "clicked");
        QVERIFY(view->property("picked").toBool());
        view->setProperty("values", QVariantMap{{QStringLiteral("value"), QStringLiteral("62")}});
        const auto kind = [&] { return view->property("current").value<QJSValue>().property(QStringLiteral("kind")).toInt(); };
        QCOMPARE(kind(), int(kladde::EntryKind::Pulse));

        modules.reload();
        QTRY_VERIFY(modulesAnswer);
        ApiReply off;
        off.status = 200;
        off.root = {{QStringLiteral("data"),
                     QJsonObject{{QStringLiteral("modules"), QJsonObject{{QStringLiteral("mood"), false}}}}}};
        modulesAnswer(off);
        QCOMPARE(forms(), 4);
        // Still a pulse of 62, not a weight.
        QCOMPARE(kind(), int(kladde::EntryKind::Pulse));
        QVERIFY(view->property("picked").toBool());
        QVERIFY(!tile("mood"));

        // Back to the tiles and in again: the 62 is still there. Another kind starts empty.
        const auto typed = [&] { return QQmlProperty::read(view.get(), QStringLiteral("values")).value<QVariantMap>().size(); };
        QVariant was;
        QMetaObject::invokeMethod(view.get(), "back", Q_RETURN_ARG(QVariant, was));
        QVERIFY(was.toBool());
        QMetaObject::invokeMethod(view.get(), "back", Q_RETURN_ARG(QVariant, was));
        QVERIFY(!was.toBool());
        QMetaObject::invokeMethod(tile("pulse"), "clicked");
        QCOMPARE(typed(), 1);
        QMetaObject::invokeMethod(tile("weight"), "clicked");
        QCOMPARE(typed(), 0);
    }

    // 0.2.2 cut the first digit: "17:41" read "7:41".
    void theLogShowsTheWholeTime()
    {
        MemorySecretStore secrets;
        Session session(&secrets);
        Modules modules(&session);
        kladde::Outbox outbox(&session, &secrets, {});
        Entry entry(&outbox, &modules);

        QQmlEngine engine;
        qmlRegisterUncreatableMetaObject(kladde::staticMetaObject, "Kladde.Core", 1, 0, "EntryKind", QStringLiteral("test"));
        qmlRegisterUncreatableType<Entry>("Kladde.Core", 1, 0, "Entry", QStringLiteral("test"));
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("entry"), &entry);
        engine.rootContext()->setContextProperty(QStringLiteral("dashboard"), new Dashboard(&session, &modules, &outbox, &engine));
        // The app's look: its figures are wider than the system font's.
        QObject *style = engine.singletonInstance<QObject *>("Kante", "KanteStyle");
        QVERIFY(style);
        QVERIFY(style->setProperty("kind", 1));

        QQmlComponent component(&engine, page("LogView.qml"));
        std::unique_ptr<QObject> view(component.create());
        QVERIFY2(view, qPrintable(component.errorString()));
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
        MemorySecretStore secrets;
        Session session(&secrets);
        Modules modules(&session);
        kladde::Outbox outbox(&session, &secrets, {});
        Entry entry(&outbox, &modules);
        entry.save(kladde::EntryKind::Weight, {{QStringLiteral("value"), QStringLiteral("72.5")}}, QDateTime::currentDateTime(), {});
        entry.save(kladde::EntryKind::Mood, {{QStringLiteral("value"), 4}}, QDateTime::currentDateTime(), {});

        QQmlEngine engine;
        qmlRegisterUncreatableMetaObject(kladde::staticMetaObject, "Kladde.Core", 1, 0, "EntryKind", QStringLiteral("test"));
        qmlRegisterUncreatableType<Entry>("Kladde.Core", 1, 0, "Entry", QStringLiteral("test"));
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("entry"), &entry);
        engine.rootContext()->setContextProperty(QStringLiteral("dashboard"), new Dashboard(&session, &modules, &outbox, &engine));
        QQmlComponent component(&engine, page("LogView.qml"));
        std::unique_ptr<QObject> view(component.create());
        QVERIFY2(view, qPrintable(component.errorString()));

        const auto rows = [&] {
            QStringList out;
            for (QQuickItem *i : itemsBelow(qobject_cast<QQuickItem *>(view.get()))) {
                if (QByteArray(i->metaObject()->className()).startsWith("KanteListRow"))
                    out << i->property("text").toString();
            }
            return out;
        };
        QCOMPARE(rows(), QStringList({QStringLiteral("Weight: ") + QLocale().toString(72.5) + QStringLiteral(" kg"), QStringLiteral("Mood: Good")}));

        // Taken back with the row's button.
        for (QQuickItem *i : itemsBelow(qobject_cast<QQuickItem *>(view.get()))) {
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
        Modules modules(&session);
        kladde::Outbox outbox(&session, &secrets, file);
        Entry entry(&outbox, &modules);
        QVERIFY(entry.lost());

        QQmlEngine engine;
        qmlRegisterUncreatableMetaObject(kladde::staticMetaObject, "Kladde.Core", 1, 0, "EntryKind", QStringLiteral("test"));
        qmlRegisterUncreatableType<Entry>("Kladde.Core", 1, 0, "Entry", QStringLiteral("test"));
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("entry"), &entry);
        engine.rootContext()->setContextProperty(QStringLiteral("dashboard"), new Dashboard(&session, &modules, &outbox, &engine));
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

    void signingOutAsksAboutALostQueue()
    {
        FakeSync::apps = Apps;
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("outbox"));
        QFile aside(file + QStringLiteral(".some-key.unreadable"));
        QVERIFY(aside.open(QIODevice::WriteOnly));
        aside.write("some-key\nsealed");
        aside.close();

        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        Modules modules(account.session());
        kladde::Outbox outbox(account.session(), &secrets, file);
        Entry entry(&outbox, &modules);
        QVERIFY(entry.lost());

        QQmlEngine engine;
        engine.rootContext()->setContextProperty(QStringLiteral("entry"), &entry);
        QQuickWindow window;
        std::unique_ptr<QQuickItem> view(more(engine, sync, account));
        QVERIFY(view);
        view->setParentItem(window.contentItem());
        for (QQuickItem *i : itemsBelow(view.get())) {
            if (i->property("text").toString() == QLatin1String("Sign out")) {
                QMetaObject::invokeMethod(i, "clicked");
                break;
            }
        }
        // The question is open and nothing has gone.
        const auto dialogs = view->findChildren<QObject *>();
        QVERIFY(std::any_of(dialogs.begin(), dialogs.end(), [](QObject *o) {
            return o->property("title").toString() == QLatin1String("Sign out?") && o->property("visible").toBool();
        }));
        QVERIFY(aside.exists());
        view->setParentItem(nullptr);
    }

    void moreReadsTheAppsOnlyWhenShown()
    {
        // The tabs create every page at the start; a hidden More reads nothing.
        FakeSync::apps = Apps;
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        QQmlEngine engine;
        QQuickItem tabs;
        const int loads = FakeSync::appLoads;
        std::unique_ptr<QQuickItem> view(more(engine, sync, account, Shown::Hidden));
        QVERIFY(view);
        view->setParentItem(&tabs);
        QCOMPARE(FakeSync::appLoads, loads);

        view->setVisible(true);
        QCOMPARE(FakeSync::appLoads, loads + 1);
    }

    void newAccessShowsTheAppsAgain()
    {
        // Seen on the phone, 1.11.2026: the list stayed empty after allowing Health Connect,
        // until the app was started again.
        FakeSync::apps = Apps;
        FakeSync::permissions = R"({"available": true, "granted": [], "missing": ["android.permission.health.READ_SLEEP"]})";
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        QQmlEngine engine;
        std::unique_ptr<QQuickItem> view(more(engine, sync, account));
        QVERIFY(view);
        const int loads = FakeSync::appLoads;

        FakeSync::permissions = R"({"available": true, "granted": ["android.permission.health.READ_SLEEP"], "missing": []})";
        sync.refresh();
        QCOMPARE(FakeSync::appLoads, loads + 1);
    }
};

QTEST_MAIN(TestViews)
#include "test_views.moc"
