#include "arrangement.h"
#include "dashboard.h"
#include "entry.h"
#include "history.h"
#include "modules.h"
#include "secretstore.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using kladde::ApiReply;
using kladde::EntryKind;
using kladde::MemorySecretStore;
using kladde::Module;
using kladde::Session;

namespace {

const auto ModulesPath = QStringLiteral("/api/auth/me/modules");
const auto LayoutPath = QStringLiteral("/api/dashboard/widgets");

ApiReply answer(const QJsonObject &data, int status = 200)
{
    ApiReply r;
    r.status = status;
    r.root = {{QStringLiteral("data"), data}};
    return r;
}

ApiReply moduleMap(const QJsonObject &modules)
{
    return answer({{QStringLiteral("modules"), modules}});
}

ApiReply tokens()
{
    return answer({{QStringLiteral("user"), QJsonObject{{QStringLiteral("username"), QStringLiteral("weber")}}},
                   {QStringLiteral("token"), QStringLiteral("access")},
                   {QStringLiteral("tokenExpiresAt"),
                    QDateTime::currentDateTimeUtc().addSecs(900).toString(Qt::ISODateWithMs)},
                   {QStringLiteral("refreshToken"), QStringLiteral("refresh")}});
}

} // namespace

// The modules and what follows from them: home, history and the entry form, with a server the
// test answers for.
class TestModules : public QObject
{
    Q_OBJECT

    struct Call {
        QByteArray verb;
        QString path;
        QByteArray body;
        Session::Callback done;
    };

    struct Fixture {
        // One start of the app; with `kept` and `file` on the disk and keychain of an earlier one.
        explicit Fixture(MemorySecretStore *kept = nullptr, const QString &file = {})
            : secrets(kept ? *kept : own)
            , cacheFile(file)
        {
            session.setTransport([this](const QByteArray &verb, const QString &path, const QByteArray &body,
                                        Session::Callback done) { calls << Call{verb, path, body, done}; });
        }

        MemorySecretStore own;
        MemorySecretStore &secrets;
        QString cacheFile;
        Session session{&secrets};
        QList<Call> calls;
        kladde::Cache cache{&session, &secrets, cacheFile};
        Modules modules{&session, &cache};
        kladde::Outbox outbox{&session, &secrets, {}};
        Dashboard dashboard{&session, &cache, &modules, &outbox};
        Arrangement arrangement{&session, &cache};
        History history{&session, &cache, &modules, &outbox};
        Entry entry{&outbox, &modules};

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

    static ApiReply layout(const char *token, const QStringList &ids, const QString &hidden = {}, int status = 200)
    {
        QJsonArray widgets;
        for (const QString &id : ids) {
            widgets << QJsonObject{{QStringLiteral("id"), id},
                                   {QStringLiteral("tileVisible"), id != hidden},
                                   {QStringLiteral("order"), int(widgets.size())}};
        }
        return answer({{QStringLiteral("widgets"), widgets}, {QStringLiteral("updatedAt"), QLatin1String(token)},
                       {QStringLiteral("tilesCustomized"), true}}, status);
    }

    // "token: id id -id", a hidden one with a minus.
    static QString sentLayout(const Call &call)
    {
        const QJsonObject body = QJsonDocument::fromJson(call.body).object();
        QStringList out{body.value(QLatin1String("baseUpdatedAt")).toString() + QLatin1Char(':')};
        for (const QJsonValue &w : body.value(QLatin1String("widgets")).toArray()) {
            out << (w[QLatin1String("tileVisible")].toBool() ? QString() : QStringLiteral("-")) + w[QLatin1String("id")].toString();
        }
        return out.join(QLatin1Char(' '));
    }

    QTemporaryDir m_settings;

private Q_SLOTS:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("kladde-test"));
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_settings.path());
    }

    void theArrangementIsSavedOnTopOfANewerOne()
    {
        const QString path = QStringLiteral("/api/dashboard/widgets");
        const QStringList ids{QStringLiteral("weight"), QStringLiteral("bp"), QStringLiteral("steps")};
        Fixture f;
        f.signIn();
        f.next("GET", path).done(layout("t1", ids));
        QCOMPARE(f.arrangement.order(), QStringList({QStringLiteral("weight"), QStringLiteral("bloodPressure"), QStringLiteral("steps"),
                                                    QStringLiteral("bmi")}));

        // Shown at once, sent in one go.
        f.arrangement.setOrder({QStringLiteral("steps"), QStringLiteral("weight")});
        f.arrangement.hide(QStringLiteral("bloodPressure"));
        QCOMPARE(f.arrangement.order().constFirst(), QStringLiteral("steps"));
        QCOMPARE(f.arrangement.hidden(), QStringList{QStringLiteral("bloodPressure")});
        f.arrangement.save();
        const Call first = f.next("PUT", path);
        QCOMPARE(sentLayout(first), QStringLiteral("t1: steps -bp weight bmi"));

        // Meanwhile the web added a tile: it stays, and so do the changes made here.
        first.done(layout("", {}, {}, 409));
        f.next("GET", path).done(layout("t2", QStringList{QStringLiteral("sleep")} + ids));
        const Call second = f.next("PUT", path);
        QCOMPARE(sentLayout(second), QStringLiteral("t2: sleep steps -bp weight bmi"));
        QVERIFY(f.arrangement.busy());
        second.done(layout("t3", {QStringLiteral("sleep"), QStringLiteral("steps"), QStringLiteral("bp"), QStringLiteral("weight")},
                           QStringLiteral("bp")));
        QVERIFY(!f.arrangement.busy());
        QVERIFY(f.arrangement.error().isEmpty());

        // Nothing changed since: nothing sent.
        f.arrangement.save();
        QVERIFY(!f.arrangement.busy());
    }

    // Never read: a save of the few known tiles would hide all others on the web.
    void theArrangementIsReadBeforeItIsSaved()
    {
        const QString path = QStringLiteral("/api/dashboard/widgets");
        Fixture f;
        f.signIn();
        f.next("GET", path).done({});
        QVERIFY(f.arrangement.order().isEmpty());

        f.arrangement.hide(QStringLiteral("steps"));
        f.arrangement.save();
        f.next("GET", path).done({});
        QVERIFY(!f.arrangement.error().isEmpty());
        QCOMPARE(f.arrangement.hidden(), QStringList{QStringLiteral("steps")});

        f.arrangement.save();
        f.next("GET", path).done(layout("t1", {QStringLiteral("steps"), QStringLiteral("medications")}));
        QCOMPARE(sentLayout(f.next("PUT", path)), QStringLiteral("t1: -steps medications bmi"));
    }

    void theArrangementKeepsAChangeMadeWhileSaving()
    {
        const QString path = QStringLiteral("/api/dashboard/widgets");
        const QStringList ids{QStringLiteral("steps"), QStringLiteral("weight")};
        Fixture f;
        f.signIn();
        f.next("GET", path).done(layout("t1", ids));
        f.arrangement.hide(QStringLiteral("steps"));
        f.arrangement.save();
        const Call first = f.next("PUT", path);
        f.arrangement.hide(QStringLiteral("weight"));
        f.arrangement.save();
        first.done(layout("t2", ids, QStringLiteral("steps")));
        QCOMPARE(sentLayout(f.next("PUT", path)), QStringLiteral("t2: -steps -weight bmi"));
    }

    // The default set comes with the snapshot alone. Without it a save would switch all tiles on.
    void theArrangementAsksForTheDefaultSet()
    {
        const QString path = QStringLiteral("/api/dashboard/widgets");
        const QString snapshot = QStringLiteral("/api/dashboard/snapshot");
        const auto untouched = answer({{QStringLiteral("widgets"), QJsonArray{
            QJsonObject{{QStringLiteral("id"), QStringLiteral("steps")}, {QStringLiteral("tileVisible"), true}, {QStringLiteral("order"), 0}},
            QJsonObject{{QStringLiteral("id"), QStringLiteral("boneMass")}, {QStringLiteral("tileVisible"), true}, {QStringLiteral("order"), 1}}}}});
        Fixture f;
        f.signIn();
        f.next("GET", path).done(untouched);
        QVERIFY(!f.arrangement.settled());
        f.next("GET", snapshot).done({});
        QVERIFY(f.arrangement.settled());
        QVERIFY(f.arrangement.order().isEmpty());

        f.arrangement.reload();
        f.next("GET", path).done(untouched);
        f.next("GET", snapshot).done(answer({{QStringLiteral("tiles"), QJsonObject{{QStringLiteral("defaultTiles"), QJsonArray{QStringLiteral("steps")}}}}}));
        QCOMPARE(f.arrangement.hidden(), QStringList({QStringLiteral("boneMass"), QStringLiteral("bmi")}));
        f.arrangement.setOrder({QStringLiteral("bmi"), QStringLiteral("steps")});
        f.arrangement.save();
        QCOMPARE(sentLayout(f.next("PUT", path)), QStringLiteral(": -bmi -boneMass steps"));
    }

    void theSizeStaysOnTheDevice()
    {
        {
            Fixture f;
            f.arrangement.setSize(QStringLiteral("weight"), 2);
            QVERIFY(f.calls.isEmpty());
        }
        Fixture again;
        QCOMPARE(again.arrangement.sizes().value(QStringLiteral("weight")).toInt(), 2);
    }

    // Loaded in the evening, opened again the next morning: "today" is yesterday then.
    void homeNamesTheDayAnew()
    {
        Fixture f;
        QDateTime now(QDate(2001, 3, 5), QTime(21, 0));
        f.dashboard.setClock([&now] { return now; });
        f.signIn();
        const auto load = [&] {
            f.next("GET", QStringLiteral("/api/dashboard/summary"))
                .done(answer({{QStringLiteral("metrics"),
                               QJsonArray{QJsonObject{{QStringLiteral("kind"), QStringLiteral("weight")},
                                                      {QStringLiteral("latestValue"), 72.5},
                                                      {QStringLiteral("updatedAt"),
                                                       QDateTime(QDate(2001, 3, 5), QTime(7, 30)).toUTC().toString(Qt::ISODate)}}}}}));
        };
        const auto when = [&] { return f.dashboard.metrics().constFirst().toMap().value(QStringLiteral("when")).toString(); };
        f.dashboard.reload();
        load();
        const QString time = QLocale().toString(QTime(7, 30), QLocale::ShortFormat);
        QCOMPARE(when(), QStringLiteral("today ") + time);

        // Only another window for a moment: nothing is asked again.
        f.dashboard.resume();
        QVERIFY(!f.dashboard.loading());

        now = now.addSecs(11 * 60 * 60);
        QSignalSpy changed(&f.dashboard, &Dashboard::changed);
        f.dashboard.resume();
        QVERIFY(changed.size() > 0);
        QCOMPARE(when(), QStringLiteral("yesterday ") + time);
        QVERIFY(f.dashboard.loading());

        // No answer: the next time asks again.
        f.next("GET", QStringLiteral("/api/dashboard/summary")).done({});
        QVERIFY(!f.dashboard.error().isEmpty());
        f.dashboard.resume();
        QVERIFY(f.dashboard.loading());
    }

    // The very first answer missing: "resume" may not take that for signed out.
    void homeAsksAgainAfterAFailure()
    {
        Fixture f;
        f.signIn();
        f.dashboard.reload();
        f.next("GET", QStringLiteral("/api/dashboard/summary")).done({});
        QVERIFY(!f.dashboard.loading());
        f.dashboard.resume();
        QVERIFY(f.dashboard.loading());
    }

    void everythingIsOnUntilTheServerAnswers()
    {
        Fixture f;
        for (Module m : kladde::allModules())
            QVERIFY(f.modules.isOn(m));
        QVERIFY(f.entry.kinds().contains(EntryKind::Mood));
    }

    void aSignInReadsTheModules()
    {
        Fixture f;
        f.signIn();
        f.next("GET", ModulesPath).done(moduleMap({{QStringLiteral("sleep"), false}, {QStringLiteral("mood"), true}}));

        QVERIFY(!f.modules.isOn(Module::Sleep));
        QVERIFY(f.modules.isOn(Module::Mood));
        // Not named by the server: on.
        QVERIFY(f.modules.isOn(Module::Glucose));
    }

    void whatIsOffIsMissingEverywhere()
    {
        Fixture f;
        f.signIn();
        f.history.setKind(QStringLiteral("sleep"));
        f.dashboard.reload();
        const auto metric = [](const QString &kind) {
            return QJsonObject{{QStringLiteral("kind"), kind}, {QStringLiteral("latestValue"), 7}};
        };
        f.next("GET", QStringLiteral("/api/dashboard/summary"))
            .done(answer({{QStringLiteral("metrics"),
                           QJsonArray{metric(QStringLiteral("weight")), metric(QStringLiteral("sleep")),
                                      metric(QStringLiteral("mood"))}}}));
        QCOMPARE(f.tiles(), QStringList({QStringLiteral("weight"), QStringLiteral("sleep"), QStringLiteral("mood")}));

        QSignalSpy home(&f.dashboard, &Dashboard::changed);
        QSignalSpy form(&f.entry, &Entry::kindsChanged);
        f.next("GET", ModulesPath).done(moduleMap({{QStringLiteral("sleep"), false}, {QStringLiteral("mood"), false}}));

        QCOMPARE(f.tiles(), QStringList({QStringLiteral("weight")}));
        QVERIFY(home.count() > 0);
        QVERIFY(!f.entry.kinds().contains(EntryKind::Mood));
        QVERIFY(form.count() > 0);
        QVERIFY(!f.history.kinds().contains(QStringLiteral("sleep")));
        // The metric on screen went with its module.
        QCOMPARE(f.history.kind(), QStringLiteral("steps"));
    }

    void aModuleBackOnBringsItsTileBack()
    {
        Fixture f;
        f.signIn();
        f.dashboard.reload();
        // HealthLog leaves out what is off.
        f.next("GET", QStringLiteral("/api/dashboard/summary")).done(answer({{QStringLiteral("metrics"), QJsonArray{}}}));
        f.next("GET", ModulesPath).done(moduleMap({{QStringLiteral("sleep"), false}}));

        f.modules.turnOn(Module::Sleep);
        f.next("PATCH", ModulesPath).done(moduleMap({{QStringLiteral("sleep"), true}}));
        f.next("GET", QStringLiteral("/api/dashboard/summary"))
            .done(answer({{QStringLiteral("metrics"),
                           QJsonArray{QJsonObject{{QStringLiteral("kind"), QStringLiteral("sleep")},
                                                  {QStringLiteral("latestValue"), 7}}}}}));
        QCOMPARE(f.tiles(), QStringList({QStringLiteral("sleep")}));
    }

    void aModuleTheOperatorBlocksSaysSo()
    {
        Fixture f;
        f.signIn();
        f.next("GET", ModulesPath).done(moduleMap({{QStringLiteral("sleep"), false}}));

        // HealthLog answers 200 and leaves it off.
        f.modules.turnOn(Module::Sleep);
        f.next("PATCH", ModulesPath).done(moduleMap({{QStringLiteral("sleep"), false}}));
        QVERIFY(!f.modules.isOn(Module::Sleep));
        QVERIFY(!f.modules.error().isEmpty());
    }

    void aSwitchChangesOneModuleOnTheServer()
    {
        Fixture f;
        f.signIn();
        f.next("GET", ModulesPath).done(moduleMap({}));

        f.modules.turnOff(Module::Mood);
        QVERIFY(f.modules.busy());
        const Call call = f.next("PATCH", ModulesPath);
        QCOMPARE(QJsonDocument::fromJson(call.body).object(), (QJsonObject{{QStringLiteral("mood"), false}}));
        call.done(moduleMap({{QStringLiteral("mood"), false}}));

        QVERIFY(!f.modules.busy());
        QVERIFY(!f.modules.isOn(Module::Mood));
    }

    void aRefusedSwitchGoesBack()
    {
        Fixture f;
        f.signIn();
        f.next("GET", ModulesPath).done(moduleMap({}));

        f.modules.turnOff(Module::Mood);
        QSignalSpy list(&f.modules, &Modules::changed);
        f.next("PATCH", ModulesPath).done(answer({}, 500));

        QVERIFY(f.modules.isOn(Module::Mood));
        QVERIFY(!f.modules.error().isEmpty());
        QCOMPARE(list.count(), 1); // the page draws the switch as it is again
    }

    void anAnswerFromBeforeASwitchIsDropped()
    {
        Fixture f;
        f.signIn();
        const Call old = f.next("GET", ModulesPath);
        f.modules.turnOff(Module::Mood);
        const Call change = f.next("PATCH", ModulesPath);

        change.done(moduleMap({{QStringLiteral("mood"), false}}));
        old.done(moduleMap({{QStringLiteral("mood"), true}}));
        QVERIFY(!f.modules.isOn(Module::Mood));
    }

    // The server is out of reach (at home, the phone is not): what it said last is there, at once.
    void theLastValuesStayWithoutAConnection()
    {
        MemorySecretStore secrets;
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("cache"));
        const auto summary = QStringLiteral("/api/dashboard/summary");
        const auto series = QStringLiteral("/api/measurements/series");
        {
            Fixture f(&secrets, file);
            f.signIn();
            f.next("GET", ModulesPath).done(moduleMap({{QStringLiteral("mood"), false}}));
            f.next("GET", LayoutPath).done(layout("t1", {QStringLiteral("weight"), QStringLiteral("steps")}, QStringLiteral("steps")));
            f.dashboard.reload();
            f.next("GET", summary).done(answer({{QStringLiteral("metrics"), QJsonArray{
                QJsonObject{{QStringLiteral("kind"), QStringLiteral("weight")}, {QStringLiteral("latestValue"), 72}},
                QJsonObject{{QStringLiteral("kind"), QStringLiteral("mood")}, {QStringLiteral("latestValue"), 4}}}}}));
            f.history.reload();
            f.next("GET", series).done(answer({{QStringLiteral("stats"), QJsonObject{{QStringLiteral("count"), 1}}}, {QStringLiteral("points"), QJsonArray{
                QJsonObject{{QStringLiteral("at"), QStringLiteral("2001-03-05T12:00:00Z")}, {QStringLiteral("value"), 8000}}}}}));
            QCOMPARE(f.history.count(), 1);
        }

        Fixture f(&secrets, file);
        QSignalSpy opened(&f.session, &Session::opened);
        f.session.restore();
        QCOMPARE(opened.size(), 1);
        QVERIFY(f.session.isOpen());
        f.dashboard.reload();
        f.history.reload();
        const auto shown = [&f] {
            return QStringLiteral("%1 | %2 | %3").arg(f.tiles().join(QLatin1Char(' ')), f.arrangement.hidden().join(QLatin1Char(' '))).arg(f.history.count());
        };
        QCOMPARE(shown(), QStringLiteral("weight | steps | 1"));
        QVERIFY(f.dashboard.loading() && f.dashboard.error().isEmpty());

        // The renewal of the session ends without an answer: nothing vanishes, and it says of when.
        f.next("POST", QStringLiteral("/api/auth/refresh")).done({});
        QCOMPARE(f.session.state(), Session::State::SignedIn);
        QCOMPARE(shown(), QStringLiteral("weight | steps | 1"));
        QVERIFY(!f.dashboard.loading());
        for (const QString &error : {f.dashboard.error(), f.history.error()}) {
            QVERIFY2(error.startsWith(QStringLiteral("No connection to the server. As of ")), qPrintable(error));
        }

        // Another range was never asked for: nothing is passed off as it.
        f.history.setDays(7);
        QCOMPARE(f.next("POST", QStringLiteral("/api/auth/refresh")).verb, "POST");
        f.session.logout();
        QCOMPARE(shown(), QStringLiteral(" |  | 0"));
        QVERIFY(!QFile::exists(file));
    }

    // What waits stands where it will stand once HealthLog has it.
    void whatWaitsIsShownAlready()
    {
        Fixture f;
        const QDateTime now = QDateTime::currentDateTime();
        const auto summary = QStringLiteral("/api/dashboard/summary");
        const auto series = QStringLiteral("/api/measurements/series");
        const auto weights = [&](double kilos, int hoursAgo) {
            return answer({{QStringLiteral("metrics"), QJsonArray{
                QJsonObject{{QStringLiteral("kind"), QStringLiteral("weight")}, {QStringLiteral("latestValue"), kilos},
                            {QStringLiteral("updatedAt"), now.addSecs(-3600 * hoursAgo).toUTC().toString(Qt::ISODateWithMs)}}}}});
        };
        const auto line = [&](const QList<double> &kilos) {
            QJsonArray points;
            for (double k : kilos) {
                points << QJsonObject{{QStringLiteral("at"), now.addDays(-3).toUTC().toString(Qt::ISODateWithMs)}, {QStringLiteral("value"), k}};
            }
            return answer({{QStringLiteral("unit"), QStringLiteral("kg")}, {QStringLiteral("points"), points},
                           {QStringLiteral("stats"), QJsonObject{{QStringLiteral("count"), points.size()}, {QStringLiteral("mean"), 72},
                                                                 {QStringLiteral("min"), 72}, {QStringLiteral("max"), 72}}}});
        };
        const auto tile = [&](const QString &kind) {
            for (const QVariant &t : f.dashboard.metrics()) {
                const QVariantMap m = t.toMap();
                if (m.value(QStringLiteral("kind")).toString() == kind) {
                    return m.value(QStringLiteral("value")).toString() + QLatin1Char(' ') + m.value(QStringLiteral("unit")).toString()
                        + (m.value(QStringLiteral("when")).toString().endsWith(QLatin1String(", waiting")) ? QStringLiteral(" waiting") : QString());
                }
            }
            return QStringLiteral("none");
        };
        const auto chart = [&f] {
            QStringList out;
            for (const QVariant &v : f.history.series().value(0).toList()) {
                out << v.toString();
            }
            return QStringLiteral("%1 | %2 waiting, mean %3").arg(out.join(QLatin1Char(' '))).arg(f.history.waiting()).arg(f.history.mean());
        };
        const auto enter = [&](EntryKind kind, const QVariantMap &values, int hoursAgo) {
            f.entry.save(kind, values, now.addSecs(-3600 * hoursAgo), {});
        };

        f.signIn();
        f.history.setKind(QStringLiteral("weight"));
        enter(EntryKind::Weight, {{QStringLiteral("value"), 71}}, 2);
        QCOMPARE(tile(QStringLiteral("weight")), QStringLiteral("none"));
        f.dashboard.reload();
        f.next("GET", summary).done(weights(72, 24));
        f.next("GET", series).done(line({72}));
        QCOMPARE(tile(QStringLiteral("weight")), QStringLiteral("71 kg waiting"));
        QCOMPARE(chart(), QStringLiteral("72 71 | 1 waiting, mean 72"));

        // An older one stands in the line alone, one beyond the range nowhere.
        enter(EntryKind::Weight, {{QStringLiteral("value"), 75}}, 24 * 5);
        enter(EntryKind::Weight, {{QStringLiteral("value"), 80}}, 24 * 60);
        QCOMPARE(tile(QStringLiteral("weight")), QStringLiteral("71 kg waiting"));
        QCOMPARE(chart(), QStringLiteral("75 72 71 | 2 waiting, mean 72"));

        // A metric HealthLog has nothing of yet; the pulse comes with the blood pressure.
        enter(EntryKind::BloodPressure, {{QStringLiteral("systolic"), 128}, {QStringLiteral("diastolic"), 82}, {QStringLiteral("pulse"), 64}}, 1);
        QCOMPARE(tile(QStringLiteral("bloodPressure")), QStringLiteral("128/82 mmHg waiting"));
        QCOMPARE(tile(QStringLiteral("pulse")), QStringLiteral("64 bpm waiting"));

        // Taken back: gone.
        f.entry.discard(f.entry.open().constFirst().toMap().value(QStringLiteral("id")).toString());
        QCOMPARE(tile(QStringLiteral("weight")), QStringLiteral("72 kg"));
        QCOMPARE(chart(), QStringLiteral("75 72 | 1 waiting, mean 72"));
    }

    // Between HealthLog's yes and its next answer the value does not jump back.
    void whatWasSentStaysUntilTheAnswer()
    {
        Fixture f;
        const auto summary = QStringLiteral("/api/dashboard/summary");
        const auto weight = [&f] { return f.dashboard.metrics().value(0).toMap().value(QStringLiteral("value")).toString(); };
        const auto weights = [](double kilos) {
            return answer({{QStringLiteral("metrics"), QJsonArray{
                QJsonObject{{QStringLiteral("kind"), QStringLiteral("weight")}, {QStringLiteral("latestValue"), kilos},
                            {QStringLiteral("updatedAt"), QStringLiteral("2001-03-05T12:00:00Z")}}}}});
        };
        f.signIn();
        f.dashboard.reload();
        f.next("GET", summary).done(weights(72));
        // Nothing is sent before HealthLog has named the user.
        f.next("GET", ModulesPath);
        f.next("GET", QStringLiteral("/api/auth/me")).done(answer({{QStringLiteral("id"), QStringLiteral("u1")}, {QStringLiteral("username"), QStringLiteral("weber")}}));
        f.entry.save(EntryKind::Weight, {{QStringLiteral("value"), 71}}, QDateTime::currentDateTime(), {});
        const Call post = f.next("POST", QStringLiteral("/api/measurements"));
        QCOMPARE(post.path, QStringLiteral("/api/measurements"));
        post.done(answer({}));
        QCOMPARE(f.entry.waiting(), 0);
        QCOMPARE(weight(), QStringLiteral("71"));

        f.next("GET", summary).done(weights(71.5));
        QCOMPARE(weight(), QLocale().toString(71.5));
    }

    // A tile hidden without a restart in between: the kept arrangement knows it too.
    void aSavedArrangementIsKept()
    {
        MemorySecretStore secrets;
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("cache"));
        {
            Fixture f(&secrets, file);
            f.signIn();
            f.next("GET", LayoutPath).done(layout("t1", {QStringLiteral("weight"), QStringLiteral("steps")}));
            f.arrangement.hide(QStringLiteral("weight"));
            f.arrangement.save();
            f.next("PUT", LayoutPath).done(layout("t2", {QStringLiteral("weight"), QStringLiteral("steps")}, QStringLiteral("weight")));
        }
        Fixture f(&secrets, file);
        f.session.restore();
        QCOMPARE(f.arrangement.hidden(), QStringList{QStringLiteral("weight")});
    }

    // The kept arrangement may be days old: the web's own is read before anything is saved.
    void aKeptArrangementIsNeverSaved()
    {
        MemorySecretStore secrets;
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("cache"));
        const QStringList ids{QStringLiteral("weight"), QStringLiteral("steps"), QStringLiteral("bmi")};
        {
            Fixture f(&secrets, file);
            f.signIn();
            f.next("GET", LayoutPath).done(layout("", ids));
        }
        Fixture f(&secrets, file);
        f.session.restore();
        f.next("POST", QStringLiteral("/api/auth/refresh")).done(tokens());
        f.next("GET", LayoutPath).done({});
        f.arrangement.hide(QStringLiteral("steps"));
        f.arrangement.save();
        QVERIFY(std::none_of(f.calls.begin(), f.calls.end(), [](const Call &c) { return c.verb == "PUT"; }));
        f.next("GET", LayoutPath).done(layout("web", ids, QStringLiteral("weight")));
        QCOMPARE(sentLayout(f.next("PUT", LayoutPath)), QStringLiteral("web: -weight -steps bmi"));
    }

    // A proxy's own page answers 200: that is no yes.
    void aForeignYesSavesNoArrangement()
    {
        Fixture f;
        f.signIn();
        f.next("GET", LayoutPath).done(layout("t1", {QStringLiteral("weight"), QStringLiteral("steps")}));
        f.arrangement.hide(QStringLiteral("steps"));
        f.arrangement.save();
        ApiReply page;
        page.status = 200;
        f.next("PUT", LayoutPath).done(page);
        QVERIFY(!f.arrangement.error().isEmpty());
        QCOMPARE(f.arrangement.hidden(), QStringList{QStringLiteral("steps")});
    }

    // Kept values say from the start that they are kept, not only once the server has failed.
    void theHistoryNamesTheTimeOfItsValues()
    {
        MemorySecretStore secrets;
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("cache"));
        const auto series = QStringLiteral("/api/measurements/series");
        const ApiReply one = answer({{QStringLiteral("stats"), QJsonObject{{QStringLiteral("count"), 1}}}});
        {
            Fixture f(&secrets, file);
            f.signIn();
            f.history.reload();
            f.next("GET", series).done(one);
            QCOMPARE(f.history.asOf(), QString());
        }
        Fixture f(&secrets, file);
        f.session.restore();
        f.next("POST", QStringLiteral("/api/auth/refresh")).done(tokens());
        f.history.reload();
        QVERIFY(f.history.loading() && f.history.error().isEmpty());
        QVERIFY2(f.history.asOf().startsWith(QStringLiteral("As of ")), qPrintable(f.history.asOf()));
        f.next("GET", series).done(one);
        QCOMPARE(f.history.asOf(), QString());
    }

    // The user has not chosen: which tiles that means is kept too.
    void theDefaultTilesAreKept()
    {
        MemorySecretStore secrets;
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("cache"));
        const auto snapshot = QStringLiteral("/api/dashboard/snapshot");
        const QStringList off{QStringLiteral("weight"), QStringLiteral("bmi")};
        QJsonObject data = layout("t1", {QStringLiteral("weight"), QStringLiteral("steps")}).data().toObject();
        data.insert(QStringLiteral("tilesCustomized"), false);
        {
            Fixture f(&secrets, file);
            f.signIn();
            f.next("GET", LayoutPath).done(answer(data));
            f.next("GET", snapshot).done(answer({{QStringLiteral("tiles"),
                                                  QJsonObject{{QStringLiteral("defaultTiles"), QJsonArray{QStringLiteral("steps")}}}}}));
            QCOMPARE(f.arrangement.hidden(), off);
        }
        Fixture f(&secrets, file);
        f.session.restore();
        QCOMPARE(f.arrangement.hidden(), off);
        QCOMPARE(f.session.state(), Session::State::Restoring);
    }

    void theNextUserStartsFresh()
    {
        Fixture f;
        f.signIn();
        f.next("GET", ModulesPath).done(moduleMap({{QStringLiteral("mood"), false}}));
        f.session.logout();
        QVERIFY(f.modules.isOn(Module::Mood));
    }
};

QTEST_MAIN(TestModules)
#include "test_modules.moc"
