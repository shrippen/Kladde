#include "account.h"
#include "arrangement.h"
#include "cache.h"
#include "dashboard.h"
#include "entries.h"
#include "entry.h"
#include "history.h"
#include "modules.h"
#include "outbox.h"
#include "syncbridge.h"

#ifdef KLADDE_DEMO
#include "demo/demostart.h"
#else
#include "keychainstore.h"
#ifdef Q_OS_ANDROID
#include "sessionvault.h"
#endif
#endif

#ifdef Q_OS_ANDROID
#include "platform/androidbackfilter.h"
#endif

#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QTranslator>
#include <QtQml/qqml.h>

// What QML gets as types; Session and EntryKind are the core's enums, passed on as they are.
static void registerTypes()
{
    const char *uri = "Kladde.Core";
    const QString why = QStringLiteral("provided by the app");
    qmlRegisterUncreatableType<Account>(uri, 1, 0, "Account", why);
    qmlRegisterUncreatableType<Entry>(uri, 1, 0, "Entry", why);
    qmlRegisterUncreatableMetaObject(kladde::Session::staticMetaObject, uri, 1, 0, "Session", why);
    qmlRegisterUncreatableMetaObject(kladde::staticMetaObject, uri, 1, 0, "EntryKind", why);
    qmlRegisterUncreatableType<SyncBridge>(uri, 1, 0, "SyncBridge", why);
}

// Names, organisation and icon theme: what the platform and the build need before any window.
static void setupIdentity()
{
    QGuiApplication::setOrganizationName(QStringLiteral("shrippen"));
#ifdef KLADDE_DEMO
    // Own settings file: the demo never touches the real server address.
    QGuiApplication::setApplicationName(QStringLiteral("kladde-demo"));
    // Every start the same: no tile sizes of the run before in a screenshot.
    QSettings().clear();
#else
    QGuiApplication::setApplicationName(QStringLiteral("kladde"));
#endif
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Kladde"));
#ifdef Q_OS_ANDROID
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("breeze-dark"));
#elif defined(KLADDE_DEMO)
    // The screenshots run offscreen, without the desktop's icon theme; Breeze for the light page.
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths()
                               + QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("icons"),
                                                           QStandardPaths::LocateDirectory));
    QIcon::setThemeName(QStringLiteral("breeze"));
#endif
}

// Makes the C++ objects QML's only way to the core.
static void exposeToQml(QQmlApplicationEngine &engine, Account &account, Modules &modules, Dashboard &dashboard,
                        Arrangement &arrangement, History &history, Entry &entry, Entries &entries, SyncBridge &sync)
{
    registerTypes();

    engine.rootContext()->setContextProperty(QStringLiteral("account"), &account);
    engine.rootContext()->setContextProperty(QStringLiteral("modules"), &modules);
    engine.rootContext()->setContextProperty(QStringLiteral("dashboard"), &dashboard);
    engine.rootContext()->setContextProperty(QStringLiteral("arrangement"), &arrangement);
    engine.rootContext()->setContextProperty(QStringLiteral("history"), &history);
    engine.rootContext()->setContextProperty(QStringLiteral("entry"), &entry);
    engine.rootContext()->setContextProperty(QStringLiteral("entries"), &entries);
    engine.rootContext()->setContextProperty(QStringLiteral("sync"), &sync);
}

// German where the system speaks it, English otherwise.
static void loadTranslation(QTranslator &translator)
{
#ifdef KLADDE_DEMO
    // The screenshot tool picks the language.
    if (const QString lang = qEnvironmentVariable("DEMO_LANG"); !lang.isEmpty())
        QLocale::setDefault(QLocale(lang));
#endif
    if (translator.load(QLocale(), QStringLiteral("kladde"), QStringLiteral("_"), QStringLiteral(":/i18n")))
        QCoreApplication::installTranslator(&translator);
}

// Where what is kept lies ("outbox", "cache"); the demo keeps nothing.
static QString dataFile(const QString &name)
{
#ifdef KLADDE_DEMO
    Q_UNUSED(name)
    return {};
#else
    const QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    dir.mkpath(QStringLiteral("."));
    return dir.filePath(name);
#endif
}

// Coming back to the app sends what waits (Android stops its timers in the background) and
// brings Home and History up to date.
static void refreshWhenOpened(QGuiApplication &app, kladde::Outbox &outbox, Dashboard &dashboard, Arrangement &arrangement,
                              History &history, Modules &modules)
{
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &dashboard, [&](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) {
            outbox.resume();
            if (dashboard.resume() == Dashboard::Resume::Asked) {
                arrangement.reload();
                history.reload();
                modules.reload();
                return;
            }
            // Home is fresh; what failed beside it is asked again.
            if (!history.error().isEmpty()) {
                history.reload();
            }
            if (!modules.error().isEmpty()) {
                modules.reload();
            }
        }
    });
}

// Before the application is made.
static void chooseStyle()
{
#ifdef Q_OS_ANDROID
    // Android has no Kirigami platform theme: Material Dark, coloured by Kante (Main.qml).
    qputenv("QT_QUICK_CONTROLS_STYLE", "Material");
    qputenv("QT_QUICK_CONTROLS_MATERIAL_THEME", "Dark");
#endif
}

int main(int argc, char **argv)
{
    chooseStyle();
    QGuiApplication app(argc, argv);
    setupIdentity();

    QTranslator translator;
    loadTranslation(translator);

    QCommandLineParser cli;
    cli.addHelpOption();
    // For CI and screenshots: render the first page, save it and quit.
    QCommandLineOption shotOpt(QStringLiteral("shot"),
                               QStringLiteral("Save a screenshot of the window and quit"),
                               QStringLiteral("png"));
    cli.addOption(shotOpt);
    cli.process(app);

#ifdef KLADDE_DEMO
    // Nothing goes to the keychain or the disk.
    kladde::MemorySecretStore secrets;
    kladde::MemorySecretStore &keys = secrets;
#elif defined(Q_OS_ANDROID)
    // The sync module keeps and renews the session for the app and the background job.
    SessionVault secrets;
    KeychainStore keys;
#else
    KeychainStore secrets;
    KeychainStore &keys = secrets;
#endif
    SyncBridge sync;
    Account account(&secrets, &sync);
#if defined(Q_OS_ANDROID) && !defined(KLADDE_DEMO)
    account.session()->setRenewer([&secrets](const QString &stale, kladde::Session::Callback done) {
        secrets.renew(stale, std::move(done));
    });
#endif
    // What HealthLog said last, for a start without a connection.
    kladde::Cache cache(account.session(), &keys, dataFile(QStringLiteral("cache")));
    Modules modules(account.session(), &cache);
    // What the user enters: kept encrypted, its key in the keychain, sent when it can be.
    kladde::Outbox outbox(account.session(), &keys, dataFile(QStringLiteral("outbox")));
    Dashboard dashboard(account.session(), &cache, &modules, &outbox);
    Arrangement arrangement(account.session(), &cache);
    History history(account.session(), &cache, &modules, &outbox);
    refreshWhenOpened(app, outbox, dashboard, arrangement, history, modules);
    Entry entry(&outbox, &modules, &cache);
    Entries entries(account.session(), &cache, &outbox);

    QQmlApplicationEngine engine;
    exposeToQml(engine, account, modules, dashboard, arrangement, history, entry, entries, sync);
#ifdef Q_OS_ANDROID
    // Kirigami's style modules sit in the resources there.
    engine.addImportPath(QStringLiteral("qrc:/qt/qml"));
#endif
#ifdef KLADDE_DEMO
    startDemo(app, engine, account, dashboard, history, sync);
#endif
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Kladde/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;
#ifdef Q_OS_ANDROID
    app.installEventFilter(new AndroidBackFilter(&engine));
#endif

    if (cli.isSet(shotOpt)) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        const QString path = cli.value(shotOpt);
        QTimer::singleShot(1500, &app, [window, path] {
            QCoreApplication::exit(window && window->grabWindow().save(path) ? 0 : 1);
        });
    } else {
#ifndef KLADDE_DEMO
        account.restore();
#endif
    }
    return app.exec();
}
