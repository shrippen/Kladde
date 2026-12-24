#pragma once

#include "account.h"
#include "entries.h"
#include "history.h"
#include "homepage.h"
#include "platform/backaction.h"
#include "syncbridge.h"
#include "syncbridge_fake.h"
#include "viewfixture.h"
#include "workouts.h"

#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickWindow>
#include <QTest>

// The whole app just signed in, its window open: the main page and over or beside it the setup.
struct OpenApp {
    SyncBridge sync;
    HomePage home;
    Account account{&home.secrets, &sync};
    std::unique_ptr<QObject> window; // none: see error
    QObject *pages = nullptr;
    QString error;

    explicit OpenApp(int width)
    {
        FakeSync::status = "{}";
        FakeSync::permissions = R"({"available": true, "missing": ["READ_STEPS"]})";
        signIn();
        if (!QTest::qWaitFor([this] { return account.isOpen(); })) {
            error = QStringLiteral("not signed in");
            return;
        }

        QQmlContext *context = home.engine.rootContext();
        context->setContextProperty(QStringLiteral("sync"), &sync);
        context->setContextProperty(QStringLiteral("account"), &account);
        context->setContextProperty(QStringLiteral("modules"), &home.modules);
        context->setContextProperty(QStringLiteral("history"), new History(&home.session, &home.cache, &home.modules, &home.units, &home.outbox, &home.engine));
        context->setContextProperty(QStringLiteral("entries"), new Entries(&home.session, &home.cache, &home.units, &home.outbox, &home.engine));
        context->setContextProperty(QStringLiteral("workouts"), new Workouts(&home.session, &home.cache, &home.modules, &home.units, &home.engine));
        QQmlComponent component(&home.engine, page("Main.qml"));
        window.reset(component.create());
        if (!window) {
            error = component.errorString();
            return;
        }
        window->setProperty("width", width);
        window->setProperty("visible", true);
        pages = window->property("pageStack").value<QObject *>();
    }
    ~OpenApp() { FakeSync::status.clear(); }

    // What the app says to the Back key (platform/backaction.h).
    QString back() { return BackAction::decide(window.get()); }

private:
    void signIn()
    {
        account.session()->setTransport([](const QByteArray &, const QString &path, const QByteArray &, kladde::Session::Callback done) {
            if (path == QLatin1String("/api/auth/login")) {
                done(answered({{QStringLiteral("token"), QStringLiteral("access")},
                               {QStringLiteral("tokenExpiresAt"), QDateTime::currentDateTimeUtc().addDays(1).toString(Qt::ISODateWithMs)},
                               {QStringLiteral("refreshToken"), QStringLiteral("refresh")}}));
            }
        });
        account.setServer(QStringLiteral("https://hl.example"));
        account.login(QStringLiteral("weber"), QStringLiteral("pw"));
    }
};
