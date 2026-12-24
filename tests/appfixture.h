#pragma once

#include "arrangement.h"
#include "dashboard.h"
#include "dosecalendar.h"
#include "entries.h"
#include "entry.h"
#include "history.h"
#include "medications.h"
#include "modules.h"
#include "packs.h"
#include "reminders.h"
#include "sideeffects.h"
#include "secretstore.h"
#include "takes.h"
#include "workoutcalendar.h"
#include "workouts.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

// The app without its pages: every model, with a server the test answers for.

using kladde::ApiReply;
using kladde::EntryKind;
using kladde::MemorySecretStore;
using kladde::Module;
using kladde::Session;

inline const auto ModulesPath = QStringLiteral("/api/auth/me/modules");
inline const auto SystemPath = QStringLiteral("/api/auth/me/unit-preference");
inline const auto GlucosePath = QStringLiteral("/api/auth/me/glucose-unit");
inline const auto LayoutPath = QStringLiteral("/api/dashboard/widgets");

inline ApiReply answer(const QJsonObject &data, int status = 200)
{
    ApiReply r;
    r.status = status;
    r.root = {{QStringLiteral("data"), data}};
    return r;
}

inline ApiReply moduleMap(const QJsonObject &modules)
{
    return answer({{QStringLiteral("modules"), modules}});
}

inline ApiReply tokens()
{
    return answer({{QStringLiteral("user"), QJsonObject{{QStringLiteral("username"), QStringLiteral("weber")}}},
                   {QStringLiteral("token"), QStringLiteral("access")},
                   {QStringLiteral("tokenExpiresAt"),
                    QDateTime::currentDateTimeUtc().addSecs(900).toString(Qt::ISODateWithMs)},
                   {QStringLiteral("refreshToken"), QStringLiteral("refresh")}});
}

struct Call {
    QByteArray verb;
    QString path;
    QByteArray body;
    Session::Callback done;
};

struct Fixture {
    // One start of the app; with `kept` and `file` on the disk and keychain of an earlier one.
    explicit Fixture(MemorySecretStore *kept = nullptr, const QString &file = {}, const QString &queue = {})
        : secrets(kept ? *kept : own)
        , cacheFile(file)
        , queueFile(queue)
    {
        session.setTransport([this](const QByteArray &verb, const QString &path, const QByteArray &body,
                                    Session::Callback done) { calls << Call{verb, path, body, done}; });
    }

    MemorySecretStore own;
    MemorySecretStore &secrets;
    QString cacheFile;
    QString queueFile;
    Session session{&secrets};
    QList<Call> calls;
    kladde::Cache cache{&session, &secrets, cacheFile};
    Modules modules{&session, &cache};
    AccountUnits units{&session, &cache};
    kladde::Outbox outbox{&session, &secrets, queueFile};
    Dashboard dashboard{&session, &cache, &modules, &units, &outbox};
    Arrangement arrangement{&session, &cache};
    History history{&session, &cache, &modules, &units, &outbox};
    Entry entry{&outbox, &modules, &units, &cache};
    Entries entries{&session, &cache, &units, &outbox};
    Medications medications{&session, &cache, &modules, &outbox};
    Takes takes{&session, &cache, &outbox};
    Workouts workouts{&session, &cache, &modules, &units};
    WorkoutCalendar workoutCalendar{&session, &cache, &workouts};
    Packs packs{&session, &cache, &outbox};
    SideEffects sideEffects{&session, &cache, &outbox};
    Reminders reminders{&session, &cache, &modules, &outbox};
    DoseCalendar doseCalendar{&session, &cache, &outbox};

    // Waits for the next call of this kind and takes it out.
    Call next(const QByteArray &verb, const QString &path)
    {
        Call found;
        const bool came = QTest::qWaitFor([&] {
            for (qsizetype i = 0; i < calls.size(); ++i) {
                if (calls[i].verb == verb && calls[i].path.startsWith(path)) {
                    found = calls.takeAt(i);
                    return true;
                }
            }
            return false;
        }, 5000);
        return came ? found : Call{verb, path, {}, [](const ApiReply &) { QFAIL("no such call"); }};
    }

    // HealthLog says who this is: until then nothing is sent.
    void name(const QString &id)
    {
        next("GET", ModulesPath);
        calls.removeIf([](const Call &c) { return c.path == SystemPath || c.path == GlucosePath; });
        next("GET", QStringLiteral("/api/auth/me")).done(answer({{QStringLiteral("id"), id}, {QStringLiteral("username"), id}}));
    }

    void signIn()
    {
        session.login(QStringLiteral("weber"), QStringLiteral("pw"));
        next("POST", QStringLiteral("/api/auth/login")).done(tokens());
    }

    QStringList tiles() const
    {
        QStringList out;
        for (const QVariant &tile : dashboard.metrics())
            out << tile.toMap().value(QStringLiteral("kind")).toString();
        return out;
    }
};
