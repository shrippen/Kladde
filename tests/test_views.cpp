#include "account.h"
#include "arrangement.h"
#include "dashboard.h"
#include "entries.h"
#include "entry.h"
#include "errors.h"
#include "history.h"
#include "medications.h"
#include "modules.h"
#include "secretstore.h"
#include "syncbridge.h"
#include "syncbridge_fake.h"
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

// The app's pages with their real C++ objects, the server held back by the test.
class TestViews : public QObject
{
    Q_OBJECT

    // Home signed in, the summary held back until the test answers.
    struct HomePage {
        MemorySecretStore secrets;
        Session session{&secrets};
        Session::Callback summaryAnswer;
        QJsonArray widgets; // what is arranged on the server
        QByteArray sent; // the arrangement saved
        kladde::Cache cache{&session, &secrets, {}};
        Modules modules{&session, &cache};
        AccountUnits units{&session, &cache};
        kladde::Outbox outbox{&session, &secrets, {}};
        Dashboard dashboard{&session, &cache, &modules, &units, &outbox};
        Arrangement arrangement{&session, &cache};
        Entry entry{&outbox, &modules, &units, &cache};
        QQmlEngine engine;
        std::unique_ptr<QQuickItem> view;

        explicit HomePage(const QJsonArray &arranged = {})
            : widgets(arranged)
        {
            session.setTransport([this](const QByteArray &verb, const QString &path, const QByteArray &body, Session::Callback done) {
                if (path == QLatin1String("/api/dashboard/summary")) {
                    summaryAnswer = done;
                } else if (path == QLatin1String("/api/dashboard/widgets") && verb == "GET") {
                    done(answered({{QStringLiteral("widgets"), widgets}, {QStringLiteral("tilesCustomized"), true}}));
                } else if (path == QLatin1String("/api/dashboard/widgets")) {
                    sent = body;
                } else if (path == QLatin1String("/api/auth/login")) {
                    done(answered({{QStringLiteral("token"), QStringLiteral("access")},
                                   {QStringLiteral("tokenExpiresAt"),
                                    QDateTime::currentDateTimeUtc().addDays(1).toString(Qt::ISODateWithMs)},
                                   {QStringLiteral("refreshToken"), QStringLiteral("refresh")}}));
                }
            });
            session.login(QStringLiteral("weber"), QStringLiteral("pw"));
            engine.addImportPath(QStringLiteral(KLADDE_QML));
            engine.rootContext()->setContextProperty(QStringLiteral("dashboard"), &dashboard);
            engine.rootContext()->setContextProperty(QStringLiteral("arrangement"), &arrangement);
            engine.rootContext()->setContextProperty(QStringLiteral("entry"), &entry);
            view.reset(made(engine, "HomeView.qml"));
        }
    };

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
        static MemorySecretStore none;
        auto *cache = new kladde::Cache(account.session(), &none, {}, &engine);
        engine.rootContext()->setContextProperty(QStringLiteral("modules"), new Modules(account.session(), cache, &engine));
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

    QTemporaryDir m_settings;

private Q_SLOTS:
    // The settings of this test alone.
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("kladde-test"));
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_settings.path());
    }

    void homeShowsItIsLoading()
    {
        // Seen on the phone, 1.11.2026: the first load took 30 s (until the time-out) on an
        // empty page, as if there was nothing.
        HomePage home;
        QVERIFY(home.view);
        QTRY_VERIFY(home.summaryAnswer);
        QVERIFY(home.dashboard.loading());
        QVERIFY(showsLoader(home.view.get()));
        home.summaryAnswer({});
        QTRY_VERIFY(!home.dashboard.loading());
        QVERIFY(!showsLoader(home.view.get()));
    }

    void homeLaysOutATilePerMetric()
    {
        HomePage page;
        QVERIFY(page.view);
        QQuickItem *home = page.view.get();
        const Dashboard &dashboard = page.dashboard;
        constexpr int PhoneWidth = 400;
        home->setSize({PhoneWidth, 2 * PhoneWidth});

        const QDateTime noon(QDate::currentDate(), QTime(12, 0));
        QTRY_VERIFY(page.summaryAnswer);
        page.summaryAnswer(answered({{QStringLiteral("metrics"),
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
        kladde::Cache cache(&session, &secrets, {});
        Modules modules(&session, &cache);
        AccountUnits units(&session, &cache);
        kladde::Outbox outbox(&session, &secrets, {});
        History history(&session, &cache, &modules, &units, &outbox);

        QQmlEngine engine;
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("history"), &history);
        engine.rootContext()->setContextProperty(QStringLiteral("entries"), new Entries(&session, &cache, &units, &outbox, &engine));
        const std::unique_ptr<QQuickItem> view(made(engine, "HistoryView.qml"));
        QVERIFY(view);

        QVERIFY(history.loading());
        QVERIFY(showsLoader(view.get()));
    }

    // Seen in 0.2.2: the Mood tile opened the history of the metric chosen before.
    void aTileWithoutHistoryOpensNone()
    {
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        Session &session = *account.session();
        Session::Callback modulesAnswer;
        session.setTransport([&modulesAnswer](const QByteArray &, const QString &path, const QByteArray &, Session::Callback done) {
            if (path == QLatin1String("/api/auth/me/modules")) {
                modulesAnswer = done;
            }
        });
        kladde::Cache cache(&session, &secrets, {});
        Modules modules(&session, &cache);
        AccountUnits units(&session, &cache);
        kladde::Outbox outbox(&session, &secrets, {});
        Dashboard dashboard(&session, &cache, &modules, &units, &outbox);
        Arrangement arrangement(&session, &cache);
        Entry entry(&outbox, &modules, &units, &cache);
        History history(&session, &cache, &modules, &units, &outbox);

        Medications medications(&session, &cache, &modules, &outbox);

        qmlRegisterUncreatableType<SyncBridge>("Kladde.Core", 1, 0, "SyncBridge", QStringLiteral("test"));
        QQmlEngine engine;
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        const QList<std::pair<const char *, QObject *>> objects{
            {"sync", &sync}, {"account", &account}, {"modules", &modules}, {"dashboard", &dashboard},
            {"arrangement", &arrangement}, {"entry", &entry}, {"history", &history},
            {"medications", &medications}};
        for (const auto &[name, object] : objects) {
            engine.rootContext()->setContextProperty(QLatin1String(name), object);
        }
        // The window the page asks for its tab.
        QQmlComponent component(&engine);
        component.setData("import QtQuick\nItem { id: window; property string tab: \"home\"\n"
                          "function applicationWindow() { return window }\n"
                          "property Item page: MainPage {} }", page("Window.qml"));
        const std::unique_ptr<QObject> window(component.create());
        QVERIFY2(window, qPrintable(component.errorString()));
        QObject *main = window->property("page").value<QObject *>();
        const auto open = [&](const char *kind) {
            QMetaObject::invokeMethod(main, "showHistory", Q_ARG(QVariant, QString::fromLatin1(kind)));
            return QStringLiteral("%1 %2").arg(window->property("tab").toString()).arg(history.kind());
        };

        QCOMPARE(open("bmi"), QStringLiteral("home steps"));
        QCOMPARE(open("mood"), QStringLiteral("history mood"));

        // The pages reach it too.
        QMetaObject::invokeMethod(firstBelow(qobject_cast<QQuickItem *>(main), "HomeView"), "open", Q_ARG(QString, QStringLiteral("weight")));
        QCOMPARE(history.kind(), QStringLiteral("weight"));

        // Switched off in HealthLog, the open tab goes; Home takes its place.
        window->setProperty("tab", QStringLiteral("medicine"));
        QCOMPARE(main->property("title").toString(), QStringLiteral("Medication"));
        modules.reload();
        QTRY_VERIFY(modulesAnswer);
        modulesAnswer(answered({{QStringLiteral("modules"), QJsonObject{{QStringLiteral("medications"), false}}}}));
        QCOMPARE(main->property("title").toString(), QStringLiteral("Home"));
        QCOMPARE(window->property("tab").toString(), QStringLiteral("home"));
    }

    // The page says of each dose how it stands, and of a medication what HealthLog knows.
    void theMedicationPageNamesDosesAndSupply()
    {
        MemorySecretStore secrets;
        Session session(&secrets);
        QMap<QString, Session::Callback> asked;
        session.setTransport([&asked](const QByteArray &, const QString &path, const QByteArray &, Session::Callback done) { asked[path] = done; });
        kladde::Cache cache(&session, &secrets, {});
        Modules modules(&session, &cache);
        kladde::Outbox outbox(&session, &secrets, {});
        Medications medications(&session, &cache, &modules, &outbox);
        const QDateTime noon(QDate(2001, 3, 5), QTime(12, 0));
        medications.setClock([noon] { return noon; });

        qmlRegisterUncreatableMetaObject(kladde::staticMetaObject, "Kladde.Core", 1, 0, "EntryKind", QStringLiteral("test"));
        QQmlEngine engine;
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("medications"), &medications);
        const std::unique_ptr<QQuickItem> view(made(engine, "MedicineView.qml"));
        QVERIFY(view);

        medications.reload();
        QTRY_COMPARE(asked.size(), 3);
        const auto dose = [](const QDateTime &at, const char *state) {
            return QJsonObject{{QStringLiteral("slotInstant"), kladde::utc(at)}, {QStringLiteral("state"), QLatin1String(state)}};
        };
        asked.value(QStringLiteral("/api/medications/resolved-slots"))(answered({{QStringLiteral("medications"), QJsonArray{QJsonObject{
            {QStringLiteral("medicationId"), QStringLiteral("a")},
            {QStringLiteral("slots"), QJsonArray{dose(noon.addSecs(-4 * 3600), "missed"), dose(noon, "due")}}}}}}));
        ApiReply list;
        list.status = 200;
        list.root = {{QStringLiteral("data"), QJsonArray{QJsonObject{
            {QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("name"), QStringLiteral("Ramipril")}, {QStringLiteral("dose"), QStringLiteral("5 mg")},
            {QStringLiteral("runwayDays"), 4}, {QStringLiteral("lowStockTriggerDays"), 7}}}}};
        asked.value(QStringLiteral("/api/medications"))(list);

        QStringList rows;
        for (QQuickItem *i : itemsBelow(view.get())) {
            const QByteArray type(i->metaObject()->className());
            if (type.startsWith("KantePill")) {
                rows << i->property("text").toString();
            } else if (type.startsWith("KanteListRow")) {
                rows << i->property("text").toString() + QLatin1String(" | ") + i->property("subtitle").toString();
            }
        }
        rows.sort();
        QCOMPARE(rows, QStringList({QStringLiteral("Ramipril | 5 mg"), QStringLiteral("Ramipril | 5 mg"),
                                    QStringLiteral("Ramipril · 5 mg | Supply for 4 days, running low"), QStringLiteral("due"), QStringLiteral("missed")}));

        // Tapped, the missed one asks when it was taken; the Back key closes that first.
        QMetaObject::invokeMethod(firstBelow(view.get(), "KanteListRow"), "clicked");
        QVERIFY(firstBelow(view.get(), "DoseForm"));
        QVariant handled;
        QMetaObject::invokeMethod(view.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(handled.toBool());
        QMetaObject::invokeMethod(firstBelow(view.get(), "KanteListRow"), "clicked");
        // The clock moves on and the rows are made anew: the time chosen stays.
        const auto time = [&] { return firstBelow(firstBelow(view.get(), "DoseForm"), "KanteTimeField"); };
        time()->setProperty("hour", 7);
        QMetaObject::invokeMethod(time(), "timeEdited", Q_ARG(int, 7), Q_ARG(int, 15));
        Q_EMIT medications.changed();
        QVERIFY(time());
        QCOMPARE(time()->property("hour").toInt(), 7);
        QCOMPARE(time()->property("minute").toInt(), 15);
        QQuickItem *button = firstBelow(firstBelow(view.get(), "DoseForm"), "KanteButton");
        QVERIFY(button);
        QMetaObject::invokeMethod(button, "clicked");
        QCOMPARE(outbox.items().size(), 1);
        QVERIFY(!firstBelow(view.get(), "DoseForm"));
        QCOMPARE(medications.today().value(0).toMap().value(QStringLiteral("state")).toInt(), int(kladde::DoseState::Taken));

        // Taken by its button while its form is open: the Back key has nothing left to close.
        QMetaObject::invokeMethod(rowAt(view.get(), "12"), "clicked");
        QVERIFY(firstBelow(view.get(), "DoseForm"));
        medications.take(QStringLiteral("a"), kladde::utc(noon));
        QVERIFY(!firstBelow(view.get(), "DoseForm"));
        QMetaObject::invokeMethod(view.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(!handled.toBool());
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

    // The longest sentence the sync has, longer than a phone is wide.
    void moreShowsASyncErrorInFull()
    {
        const QString code = QStringLiteral("sync.keystore|KeyStoreException: locked");
        const QString error = Errors::describeSync(code);
        FakeSync::permissions = R"({"available": true, "missing": []})";
        FakeSync::status = QJsonDocument(QJsonObject{{QStringLiteral("lastError"), code}}).toJson();
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        QQmlEngine engine;
        QQuickWindow window;
        constexpr int PhoneWidth = 400;
        window.resize(PhoneWidth, 2000);
        std::unique_ptr<QQuickItem> view(more(engine, sync, account));
        QVERIFY(view);
        view->setParentItem(window.contentItem());
        view->setSize(window.size());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        sync.refresh();
        FakeSync::status.clear();

        int shown = 0;
        for (QQuickItem *i : itemsBelow(view.get())) {
            if (!i->isVisible() || !i->property("contentWidth").isValid() || !i->property("text").toString().contains(error)) {
                continue;
            }
            ++shown;
            QTRY_COMPARE_LE(i->mapToScene(QPointF(i->property("contentWidth").toReal(), 0)).x(), qreal(PhoneWidth));
            QVERIFY(!i->property("truncated").toBool());
        }
        QVERIFY(shown > 0);
    }

    // The setup after the sign-in: "Skip" without access, "Done" with it.
    void theSetupGoesOnAfterTheSignIn()
    {
        FakeSync::status = "{}";
        FakeSync::permissions = R"({"available": true, "missing": ["READ_STEPS"]})";
        SyncBridge sync;
        sync.refresh();
        QQmlEngine engine;
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("sync"), &sync);
        QQmlComponent component(&engine, page("WatchSetupPage.qml"));
        const std::unique_ptr<QObject> view(component.create());
        QVERIFY2(view, qPrintable(component.errorString()));
        QSignalSpy finished(view.get(), SIGNAL(finished()));

        const auto button = [&view](const QString &text) {
            const QList<QQuickItem *> all = itemsBelow(qobject_cast<QQuickItem *>(view.get()));
            const auto it = std::find_if(all.begin(), all.end(), [&](QQuickItem *i) { return i->inherits("QQuickAbstractButton") && i->property("text") == text; });
            return it == all.end() ? nullptr : *it;
        };
        QVERIFY(button(QStringLiteral("Skip")));
        FakeSync::permissions = R"({"available": true, "missing": []})";
        FakeSync::syncs = 0;
        sync.refresh();
        QQuickItem *done = button(QStringLiteral("Done"));
        QVERIFY(done);
        QMetaObject::invokeMethod(done, "click");
        QCOMPARE(finished.size(), 1);
        QCOMPARE(FakeSync::syncs, 1);
        FakeSync::status.clear();
    }

    // Left with Back, the setup is gone: under it no other page would open any more.
    void backLeavesTheSetupForGood()
    {
        FakeSync::status = "{}";
        FakeSync::permissions = R"({"available": true, "missing": ["READ_STEPS"]})";
        SyncBridge sync;
        HomePage home;
        Account account(&home.secrets, &sync);
        account.session()->setTransport([](const QByteArray &, const QString &path, const QByteArray &, Session::Callback done) {
            if (path == QLatin1String("/api/auth/login")) {
                done(answered({{QStringLiteral("token"), QStringLiteral("access")},
                               {QStringLiteral("tokenExpiresAt"), QDateTime::currentDateTimeUtc().addDays(1).toString(Qt::ISODateWithMs)},
                               {QStringLiteral("refreshToken"), QStringLiteral("refresh")}}));
            }
        });
        account.setServer(QStringLiteral("https://hl.example"));
        account.login(QStringLiteral("weber"), QStringLiteral("pw"));
        QTRY_VERIFY(account.isOpen());

        QQmlContext *context = home.engine.rootContext();
        context->setContextProperty(QStringLiteral("sync"), &sync);
        context->setContextProperty(QStringLiteral("account"), &account);
        context->setContextProperty(QStringLiteral("modules"), &home.modules);
        context->setContextProperty(QStringLiteral("history"), new History(&home.session, &home.cache, &home.modules, &home.units, &home.outbox, &home.engine));
        context->setContextProperty(QStringLiteral("entries"), new Entries(&home.session, &home.cache, &home.units, &home.outbox, &home.engine));
        QQmlComponent component(&home.engine, page("Main.qml"));
        const std::unique_ptr<QObject> window(component.create());
        QVERIFY2(window, qPrintable(component.errorString()));
        window->setProperty("visible", true);

        auto *pages = window->property("pageStack").value<QObject *>();
        QTRY_COMPARE(pages->property("currentIndex").toInt(), 1);
        QTest::qWait(500); // the page slides in
        QMetaObject::invokeMethod(pages, "goBack", Q_ARG(QVariant, {}));
        QTRY_COMPARE(pages->property("depth").toInt(), 1);
        FakeSync::status.clear();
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

    void homeIsArrangedByTaps()
    {
        QJsonArray widgets;
        for (const char *id : {"steps", "weight", "pulse"}) {
            widgets << QJsonObject{{QStringLiteral("id"), QLatin1String(id)}, {QStringLiteral("tileVisible"), true},
                                   {QStringLiteral("order"), int(widgets.size())}};
        }
        HomePage page(widgets);
        QVERIFY(page.view);
        QQuickItem *home = page.view.get();
        Arrangement &arrangement = page.arrangement;
        const QDateTime noon(QDate::currentDate(), QTime(12, 0));
        QTRY_VERIFY(page.summaryAnswer);
        page.summaryAnswer(answered({{QStringLiteral("metrics"), QJsonArray{metric("pulse", 61, noon), metric("weight", 72.5, noon),
                                                                             metric("steps", 8412, noon)}}}));

        QQuickWindow window;
        window.resize(400, 1000);
        home->setParentItem(window.contentItem());
        home->setSize(window.size());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        QQuickItem *bento = firstBelow(home, "KanteBento_");
        QVERIFY(bento);
        const auto shown = [&] { return QQmlProperty::read(bento, QStringLiteral("shownKeys")).value<QStringList>().join(QLatin1Char(' ')); };
        QTRY_COMPARE(shown(), QStringLiteral("steps weight pulse"));

        QSignalSpy opened(home, SIGNAL(open(QString)));
        // Held outside arranging: nothing is lifted that no one would save.
        QVERIFY(!bento->property("arrangeable").toBool());
        const auto tap = [&](const char *key) {
            QTest::mouseClick(&window, Qt::LeftButton, {}, tileBelow(bento, key)->mapToScene({20, 20}).toPoint());
        };
        bento->setProperty("picking", true);
        window.grabWindow(); // lays out what has come
        tap("steps");
        tap("weight");
        QCOMPARE(opened.size(), 0);
        QTRY_COMPARE(shown(), QStringLiteral("weight steps pulse"));

        arrangement.hide(QStringLiteral("steps"));
        QTRY_COMPARE(shown(), QStringLiteral("weight pulse"));
        QVERIFY(page.sent.isEmpty());

        // Done, or leaving the page: sent once.
        home->setVisible(false);
        QTRY_VERIFY(!page.sent.isEmpty());
        QVERIFY(!bento->property("picking").toBool());
    }

    // Values, but every tile hidden: the page says so instead of standing empty.
    void homeSaysThatNoTileIsShown()
    {
        HomePage page({QJsonObject{{QStringLiteral("id"), QStringLiteral("pulse")}, {QStringLiteral("tileVisible"), false}}});
        QVERIFY(page.view);
        QTRY_VERIFY(page.summaryAnswer);
        page.summaryAnswer(answered({{QStringLiteral("metrics"), QJsonArray{metric("pulse", 61, QDateTime::currentDateTime())}}}));
        const auto said = [&] {
            const auto items = itemsBelow(page.view.get());
            return std::any_of(items.begin(), items.end(), [](QQuickItem *i) { return i->isVisible() && i->property("title") == QStringLiteral("No tile is shown"); });
        };
        QTRY_VERIFY(said());
        page.arrangement.show(QStringLiteral("pulse"));
        QTRY_VERIFY(!said());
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
        kladde::Cache cache(account.session(), &secrets, {});
        Modules modules(account.session(), &cache);
        AccountUnits units(account.session(), &cache);
        kladde::Outbox outbox(account.session(), &secrets, file);
        Entry entry(&outbox, &modules, &units, &cache);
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

    // The bounds of both number fields are the sync's, none of the page's own.
    void moreTakesTheLimitsFromSync()
    {
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        QQmlEngine engine;
        std::unique_ptr<QQuickItem> view(more(engine, sync, account));
        QVERIFY(view);

        QStringList limits;
        for (QQuickItem *i : itemsBelow(view.get())) {
            if (QByteArray(i->metaObject()->className()).startsWith("KanteSpinBox")) {
                limits << QStringLiteral("%1..%2 by %3").arg(i->property("from").toInt())
                              .arg(i->property("to").toInt()).arg(i->property("stepSize").toInt());
            }
        }
        QCOMPARE(limits, QStringList({QStringLiteral("20..200 by 20"), QStringLiteral("2..90 by 1")}));
    }

    void signingOutAsksAboutTheSyncQueue_data()
    {
        QTest::addColumn<QByteArray>("status");
        QTest::addColumn<QString>("said");
        // A deletion made here is no entry.
        QTest::newRow("deletion") << QByteArray(R"({"pending": 0})")
            << QStringLiteral("An entry or a change is not in HealthLog yet. Signing out deletes it from this device.");
        QTest::newRow("waiting") << QByteArray(R"({"pending": 12})")
            << QStringLiteral("Changes from Health Connect that are not in HealthLog yet: 12. Signing out drops them from this device.");
        // KladdeSync threw, e.g. the queue is locked by a run: no answer is not an empty queue.
        QTest::newRow("unreadable") << QByteArray()
            << QStringLiteral("Changes from Health Connect may still wait here, but the queue cannot be read right now. Signing out drops them from this device.");
    }

    // What the sync still has to send is dropped too: the question comes for it alone, with the
    // number of now, not of when the page was shown (a run in the background may have added it).
    void signingOutAsksAboutTheSyncQueue()
    {
        QFETCH(QByteArray, status);
        QFETCH(QString, said);
        FakeSync::apps = Apps;
        FakeSync::status = R"({"pending": 0})";
        const auto reset = qScopeGuard([] { FakeSync::status.clear(); });
        QTemporaryDir dir;
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        kladde::Cache cache(account.session(), &secrets, {});
        Modules modules(account.session(), &cache);
        AccountUnits units(account.session(), &cache);
        kladde::Outbox outbox(account.session(), &secrets, dir.filePath(QStringLiteral("outbox")));
        Entry entry(&outbox, &modules, &units, &cache);
        QVERIFY(entry.open().isEmpty());
        if (QByteArray(QTest::currentDataTag()) == "deletion") {
            outbox.add({{kladde::OutboxCall::Verb::Delete, QStringLiteral("/api/measurements/kladde-test-1"), {}}},
                       {{QStringLiteral("kind"), QStringLiteral("Weight")}, {QStringLiteral("what"), QStringLiteral("delete")}});
        }

        QQmlEngine engine;
        engine.rootContext()->setContextProperty(QStringLiteral("entry"), &entry);
        QQuickWindow window;
        std::unique_ptr<QQuickItem> view(more(engine, sync, account));
        QVERIFY(view);
        view->setParentItem(window.contentItem());
        QCOMPARE(sync.pending(), 0);
        FakeSync::status = status;
        const int forgets = FakeSync::forgets;
        for (QQuickItem *i : itemsBelow(view.get())) {
            if (i->property("text").toString() == QLatin1String("Sign out")) {
                QMetaObject::invokeMethod(i, "clicked");
                break;
            }
        }

        QCOMPARE(FakeSync::forgets, forgets);
        const auto dialogs = view->findChildren<QObject *>();
        const auto asked = std::find_if(dialogs.begin(), dialogs.end(), [](QObject *o) {
            return o->property("title").toString() == QLatin1String("Sign out?") && o->property("visible").toBool();
        });
        QVERIFY(asked != dialogs.end());
        const auto below = (*asked)->findChildren<QObject *>();
        QVERIFY(std::any_of(below.begin(), below.end(), [&said](QObject *o) { return o->property("text").toString() == said; }));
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
