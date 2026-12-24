#pragma once

#include "arrangement.h"
#include "dashboard.h"
#include "entry.h"
#include "medications.h"
#include "modules.h"
#include "reminders.h"
#include "secretstore.h"
#include "viewfixture.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>

#include <memory>

// Home signed in, the summary held back until the test answers.
struct HomePage {
    kladde::MemorySecretStore secrets;
    kladde::Session session{&secrets};
    kladde::Session::Callback summaryAnswer;
    QJsonArray widgets; // what is arranged on the server
    QByteArray sent; // the arrangement saved
    kladde::Cache cache{&session, &secrets, {}};
    Modules modules{&session, &cache};
    AccountUnits units{&session, &cache};
    kladde::Outbox outbox{&session, &secrets, {}};
    Dashboard dashboard{&session, &cache, &modules, &units, &outbox};
    Arrangement arrangement{&session, &cache};
    Entry entry{&outbox, &modules, &units, &cache};
    Medications medications{&session, &cache, &modules, &outbox};
    Reminders reminders{&session, &cache, &modules, &outbox};
    QMap<QString, kladde::Session::Callback> doses; // the calls of medications
    QQmlEngine engine;
    std::unique_ptr<QQuickItem> view;

    QJsonArray checkUps; // what HealthLog reminds of; empty: it does not answer

    explicit HomePage(const QJsonArray &arranged = {}, const QJsonArray &reminding = {})
        : widgets(arranged)
        , checkUps(reminding)
    {
        session.setTransport([this](const QByteArray &verb, const QString &path, const QByteArray &body, kladde::Session::Callback done) {
            serve(verb, path, body, done);
        });
        session.login(QStringLiteral("weber"), QStringLiteral("pw"));
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("dashboard"), &dashboard);
        engine.rootContext()->setContextProperty(QStringLiteral("arrangement"), &arrangement);
        engine.rootContext()->setContextProperty(QStringLiteral("entry"), &entry);
        engine.rootContext()->setContextProperty(QStringLiteral("medications"), &medications);
        engine.rootContext()->setContextProperty(QStringLiteral("reminders"), &reminders);
        qmlRegisterUncreatableMetaObject(kladde::staticMetaObject, "Kladde.Core", 1, 0, "EntryKind", QStringLiteral("test"));
        view.reset(made(engine, "HomeView.qml"));
    }

private:
    void serve(const QByteArray &verb, const QString &path, const QByteArray &body, const kladde::Session::Callback &done)
    {
        if (path == QLatin1String("/api/dashboard/summary")) {
            summaryAnswer = done;
            return;
        }
        if (path == QLatin1String("/api/dashboard/widgets") && verb == "GET") {
            done(answered({{QStringLiteral("widgets"), widgets}, {QStringLiteral("tilesCustomized"), true}}));
            return;
        }
        if (path == QLatin1String("/api/dashboard/widgets")) {
            sent = body;
            return;
        }
        if (path.startsWith(QLatin1String("/api/medications"))) {
            doses[path] = done;
            return;
        }
        if (path == kladde::remindersPath() && !checkUps.isEmpty()) {
            kladde::ApiReply r = answered({});
            r.root = {{QStringLiteral("data"), checkUps}};
            done(r);
            return;
        }
        if (path == QLatin1String("/api/auth/login")) {
            done(answered({{QStringLiteral("token"), QStringLiteral("access")},
                           {QStringLiteral("tokenExpiresAt"), QDateTime::currentDateTimeUtc().addDays(1).toString(Qt::ISODateWithMs)},
                           {QStringLiteral("refreshToken"), QStringLiteral("refresh")}}));
        }
    }
};
