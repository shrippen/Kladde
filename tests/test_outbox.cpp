#include "fakeserver.h"
#include "outbox.h"
#include "seal.h"
#include "secretstore.h"
#include "session.h"

#include <QFile>
#include <QJsonArray>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using kladde::ApiReply;
using kladde::MemorySecretStore;
using kladde::Outbox;
using kladde::OutboxItem;
using kladde::Session;
using State = kladde::OutboxItem::State;

namespace {

ApiReply reply(int status, const QJsonObject &root = {})
{
    ApiReply r;
    r.status = status;
    r.root = root;
    return r;
}

ApiReply created()
{
    return reply(201, {{QStringLiteral("data"), QJsonObject{{QStringLiteral("id"), QStringLiteral("m1")}}}});
}

ApiReply refusal(int status, const char *code = "")
{
    QJsonObject root{{QStringLiteral("data"), QJsonValue()}, {QStringLiteral("error"), QStringLiteral("no")}};
    if (*code)
        root.insert(QStringLiteral("meta"), QJsonObject{{QStringLiteral("errorCode"), QLatin1String(code)}});
    return reply(status, root);
}

ApiReply offline()
{
    ApiReply r;
    r.neverSent = true;
    return r;
}

// A keychain that can be told not to answer.
class MoodySecretStore : public MemorySecretStore
{
public:
    void read(const QString &key, ReadDone done) override
    {
        if (silent)
            done(false, {});
        else
            MemorySecretStore::read(key, std::move(done));
    }
    void write(const QString &key, const QString &value, Done done) override
    {
        if (silent)
            done(false);
        else
            MemorySecretStore::write(key, value, std::move(done));
    }
    bool silent = false;
};

// One start of the app: a session and its queue; `answer` is what HealthLog says to an entry.
struct App {
    App(MemorySecretStore *secrets, const QString &file)
        : session(secrets)
        , outbox(&atServer(session), secrets, file)
    {
        session.setTransport([this](const QByteArray &verb, const QString &path, const QByteArray &body, Session::Callback done) {
            if (path == QLatin1String("/api/auth/login")) {
                done(reply(200, {{QStringLiteral("data"), QJsonObject{
                    {QStringLiteral("token"), QStringLiteral("a")}, {QStringLiteral("refreshToken"), QStringLiteral("r")},
                    {QStringLiteral("user"), QJsonObject{{QStringLiteral("username"), user}}}}}}));
            } else if (path == QLatin1String("/api/auth/refresh")) {
                done(refresh);
            } else if (path == QLatin1String("/api/auth/me")) {
                done(user.isEmpty() ? offline() : reply(200, {{QStringLiteral("data"), QJsonObject{{QStringLiteral("username"), user}}}}));
            } else if (path == QLatin1String("/api/version")) {
                done(reply(200, {{QStringLiteral("data"), QJsonObject{}}}));
            } else if (verb == "POST" && path == QLatin1String("/api/measurements")) {
                sent << QJsonDocument::fromJson(body).object().value(QLatin1String("value")).toInt();
                if (hold)
                    held = done;
                else
                    done(answer(sent.last()));
            }
        });
    }

    // The app knows its server before anything else (Account).
    static Session &atServer(Session &session)
    {
        session.setServer(QUrl(QStringLiteral("https://hl.example.org")));
        return session;
    }

    void signIn(const QString &as = QStringLiteral("weber"))
    {
        user = as;
        session.login(user, QStringLiteral("x"));
        QTRY_COMPARE(session.state(), Session::State::SignedIn);
    }

    void add(int value)
    {
        outbox.add(QStringLiteral("/api/measurements"), QJsonObject{{QStringLiteral("value"), value}},
                   {{QStringLiteral("kind"), QStringLiteral("Weight")}});
    }

    // The values still here with their state, e.g. "72 Refused".
    QStringList open() const
    {
        static const QStringList names{QStringLiteral("Waiting"), QStringLiteral("Sending"), QStringLiteral("Refused"),
                                       QStringLiteral("Foreign")};
        QStringList out;
        for (const OutboxItem &i : outbox.items())
            out << QStringLiteral("%1 %2").arg(i.body.toObject().value(QLatin1String("value")).toInt()).arg(names[int(i.state)]);
        return out;
    }

    QString user;
    std::function<ApiReply(int)> answer = [](int) { return created(); };
    ApiReply refresh = offline();
    bool hold = false;
    Session::Callback held;
    QList<int> sent;
    Session session;
    Outbox outbox;
};

const auto Entered = QJsonObject{{QStringLiteral("value"), 72}};

} // namespace

class TestOutbox : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QString m_file;
    MoodySecretStore m_secrets;

private Q_SLOTS:
    void init()
    {
        m_file = m_dir.filePath(QStringLiteral("outbox"));
        QFile::remove(m_file);
        QFile::remove(m_file + QStringLiteral(".unreadable"));
        m_secrets = {};
    }

    void sealedOpensOnlyWithItsKey()
    {
        const QByteArray key = kladde::newSealKey();
        const QByteArray sealed = kladde::seal(key, "72.4 kg");
        QVERIFY(!sealed.contains("72.4"));
        QCOMPARE(kladde::unseal(key, sealed), std::optional<QByteArray>("72.4 kg"));
        QVERIFY(sealed != kladde::seal(key, "72.4 kg"));

        QVERIFY(!kladde::unseal(kladde::newSealKey(), sealed));
        QByteArray changed = sealed;
        changed[14] = char(changed[14] ^ 1);
        QVERIFY(!kladde::unseal(key, changed));
        QVERIFY(!kladde::unseal(key, sealed.chopped(1)));
        QVERIFY(!kladde::unseal(key, {}));
    }

    void anEntryGoesAtOnce()
    {
        App app(&m_secrets, m_file);
        app.signIn();
        QSignalSpy sent(&app.outbox, &Outbox::sent);
        app.add(72);
        QCOMPARE(app.open(), QStringList{QStringLiteral("72 Sending")});
        QTRY_COMPARE(sent.size(), 1);
        QCOMPARE(app.open(), QStringList());
    }

    void withoutNetItWaitsAndSurvivesARestart()
    {
        {
            App app(&m_secrets, m_file);
            app.signIn();
            app.answer = [](int) { return offline(); };
            app.add(72);
            app.add(73);
            QTRY_COMPARE(app.open(), QStringList({QStringLiteral("72 Waiting"), QStringLiteral("73 Waiting")}));
            // Without an answer to the first the second is not tried.
            QCOMPARE(app.sent, QList<int>{72});
            QVERIFY(!app.outbox.items().first().uncertain);

            QFile file(m_file);
            QVERIFY(file.open(QIODevice::ReadOnly));
            QVERIFY(!file.readAll().contains("Weight"));
        }
        App app(&m_secrets, m_file);
        QCOMPARE(app.open().size(), 2);
        app.signIn();
        QTRY_COMPARE(app.open(), QStringList());
        QCOMPARE(app.sent, QList<int>({72, 73}));
    }

    void aRefusedOneStaysWithItsReason()
    {
        App app(&m_secrets, m_file);
        app.signIn();
        app.answer = [](int v) { return v == 72 ? refusal(422, "measurement.create.invalid") : created(); };
        app.add(72);
        app.add(73);
        QTRY_COMPARE(app.open(), QStringList{QStringLiteral("72 Refused")});
        QCOMPARE(app.outbox.items().first().problem, QStringLiteral("measurement.create.invalid"));

        // It does not go again by itself, also not after a restart.
        app.outbox.flush();
        QTest::qWait(20);
        QCOMPARE(app.sent, QList<int>({72, 73}));
        App next(&m_secrets, m_file);
        next.signIn();
        QCOMPARE(next.open(), QStringList{QStringLiteral("72 Refused")});

        // Sent again it is a new request: HealthLog answers the old id with the old no.
        const QByteArray old = next.outbox.items().first().id;
        next.hold = true;
        next.outbox.retry(old);
        QVERIFY(next.outbox.items().first().id != old);
    }

    void aServerErrorHoldsUpOnlyItsOwn()
    {
        App app(&m_secrets, m_file);
        app.signIn();
        app.answer = [](int v) { return v == 72 ? refusal(500) : created(); };
        app.add(72);
        app.add(73);
        QTRY_COMPARE(app.open(), QStringList{QStringLiteral("72 Waiting")});
        QCOMPARE(app.sent, QList<int>({72, 73}));
        QVERIFY(app.outbox.items().first().uncertain);
    }

    void onlyHealthLogsNoCounts_data()
    {
        QTest::addColumn<ApiReply>("answer");
        QTest::addColumn<QString>("state");
        const QString waits = QStringLiteral("Waiting");
        const QString refused = QStringLiteral("Refused");
        QTest::newRow("a Wi-Fi's login page") << reply(200) << waits;
        QTest::newRow("a proxy's 404") << reply(404) << waits;
        QTest::newRow("busy") << refusal(429) << waits;
        QTest::newRow("still at it") << refusal(409) << waits;
        QTest::newRow("session ended") << refusal(401) << waits;
        QTest::newRow("duplicate") << refusal(409, "measurement.duplicate_timestamp") << refused;
        QTest::newRow("not allowed") << refusal(403, "auth.forbidden") << refused;
    }

    void onlyHealthLogsNoCounts()
    {
        QFETCH(ApiReply, answer);
        QFETCH(QString, state);
        App app(&m_secrets, m_file);
        app.signIn();
        app.refresh = answer;
        app.answer = [&](int) { return answer; };
        app.add(72);
        QTRY_COMPARE(app.open(), QStringList{QStringLiteral("72 ") + state});
    }

    void aRefusedSessionRefusesNoEntry()
    {
        // 403 for the renewal of the session says nothing about the entry waiting for it.
        {
            App before(&m_secrets, m_file);
            before.signIn();
        }
        App app(&m_secrets, m_file);
        app.session.restore();
        QTRY_COMPARE(app.session.state(), Session::State::SignedIn);
        app.refresh = refusal(403, "auth.refresh.revoked");
        app.add(72);
        QTRY_COMPARE(app.session.state(), Session::State::SignedOut);
        QCOMPARE(app.open(), QStringList{QStringLiteral("72 Waiting")});
        QVERIFY(app.sent.isEmpty());
    }

    void anotherAccountNeverGetsIt()
    {
        {
            App app(&m_secrets, m_file);
            app.signIn();
            app.answer = [](int) { return offline(); };
            app.add(72);
            QTRY_COMPARE(app.open(), QStringList{QStringLiteral("72 Waiting")});
        }
        {
            App other(&m_secrets, m_file);
            other.signIn(QStringLiteral("mara"));
            other.add(80);
            QTRY_COMPARE(other.open(), QStringList{QStringLiteral("72 Foreign")});
            QCOMPARE(other.sent, QList<int>{80});
        }
        App app(&m_secrets, m_file);
        app.signIn();
        QTRY_COMPARE(app.open(), QStringList());
        QCOMPARE(app.sent, QList<int>{72});
    }

    void afterAnOfflineStartItIsStillTheUsers()
    {
        {
            App app(&m_secrets, m_file);
            app.signIn();
            app.hold = true;
            app.add(71);
            QTRY_VERIFY(app.held);
        }
        // The server does not answer: signed in with the kept token, without a name.
        App app(&m_secrets, m_file);
        app.session.restore();
        QTRY_COMPARE(app.session.state(), Session::State::SignedIn);
        QVERIFY(app.session.username().isEmpty());
        app.add(72);
        QCOMPARE(app.open(), QStringList({QStringLiteral("71 Sending"), QStringLiteral("72 Waiting")}));
        // The first was under way when the app ended: nobody knows whether it arrived.
        QVERIFY(app.outbox.items().first().uncertain);

        app.signIn(QStringLiteral("mara"));
        QCOMPARE(app.open(), QStringList({QStringLiteral("71 Foreign"), QStringLiteral("72 Foreign")}));
    }

    void withoutANameItIsAskedFor()
    {
        // First start after the update, without net: no account is known yet.
        m_secrets.write(QStringLiteral("refresh-token@https://hl.example.org"), QStringLiteral("r"), [](bool) {});
        App app(&m_secrets, m_file);
        app.session.restore();
        QTRY_COMPARE(app.session.state(), Session::State::SignedIn);
        app.add(72);
        QTest::qWait(20);
        QCOMPARE(app.open(), QStringList{QStringLiteral("72 Waiting")});

        app.user = QStringLiteral("weber");
        app.refresh = reply(200, {{QStringLiteral("data"), QJsonObject{{QStringLiteral("token"), QStringLiteral("a")},
                                                                      {QStringLiteral("refreshToken"), QStringLiteral("r2")}}}});
        app.outbox.flush();
        QTRY_COMPARE(app.open(), QStringList());
        QCOMPARE(app.sent, QList<int>{72});
    }

    void signingOutDeletesWhatWaits()
    {
        App app(&m_secrets, m_file);
        app.signIn();
        app.hold = true;
        app.add(72);
        QTRY_VERIFY(app.held);
        app.session.logout();
        QCOMPARE(app.open(), QStringList());
        QVERIFY(!QFile::exists(m_file));
        // The late answer finds nothing.
        app.held(refusal(422, "x"));
        QCOMPARE(app.open(), QStringList());
    }

    void aSilentKeychainLosesNothing()
    {
        {
            App app(&m_secrets, m_file);
            app.signIn();
            app.answer = [](int) { return offline(); };
            app.add(72);
            QTRY_COMPARE(app.open(), QStringList{QStringLiteral("72 Waiting")});
        }
        m_secrets.silent = true;
        App app(&m_secrets, m_file);
        app.answer = [](int) { return offline(); };
        app.add(73);
        QVERIFY(!app.outbox.kept());
        QCOMPARE(app.open(), QStringList{QStringLiteral("73 Waiting")});

        m_secrets.silent = false;
        app.outbox.flush();
        QVERIFY(app.outbox.kept());
        QCOMPARE(app.open().size(), 2);
        App next(&m_secrets, m_file);
        QCOMPARE(next.open().size(), 2);
    }

    void aQueueThatCannotBeReadIsSaid()
    {
        QFile file(m_file);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("not sealed with this key, long enough to be");
        file.close();
        m_secrets.write(QStringLiteral("outbox-key"), QString::fromLatin1(kladde::newSealKey().toBase64()), [](bool) {});
        App app(&m_secrets, m_file);
        QVERIFY(app.outbox.lost());
        QVERIFY(QFile::exists(m_file + QStringLiteral(".unreadable")));
        app.add(72);
        QVERIFY(app.outbox.kept());
    }

    void takenBackItIsNeverSent()
    {
        App app(&m_secrets, m_file);
        app.signIn();
        app.hold = true;
        app.add(72);
        app.add(73);
        QTRY_VERIFY(app.held);
        // Not the one under way: its answer decides.
        for (const OutboxItem &i : app.outbox.items())
            app.outbox.discard(i.id);
        QCOMPARE(app.open(), QStringList{QStringLiteral("72 Sending")});
        app.held(created());
        QCOMPARE(app.open(), QStringList());
        QTest::qWait(20);
        QCOMPARE(app.sent, QList<int>{72});
    }

    void aLostAnswerIsAskedForWithTheSameKey()
    {
        QList<QByteArray> keys;
        FakeServer server([&](const FakeServer::Request &r) -> FakeServer::Answer {
            if (r.path == QLatin1String("/api/measurements"))
                keys << r.headers.value("idempotency-key");
            if (keys.size() == 1)
                return {504, {}};
            return {200, {{QStringLiteral("data"), QJsonObject{
                {QStringLiteral("token"), QStringLiteral("a")}, {QStringLiteral("refreshToken"), QStringLiteral("r")},
                {QStringLiteral("user"), QJsonObject{{QStringLiteral("username"), QStringLiteral("weber")}}}}}}};
        });
        Session session(&m_secrets);
        session.setServer(server.url());
        Outbox outbox(&session, &m_secrets, m_file);
        session.login(QStringLiteral("weber"), QStringLiteral("x"));
        QTRY_COMPARE(session.state(), Session::State::SignedIn);
        outbox.add(QStringLiteral("/api/measurements"), Entered, {});
        QTRY_COMPARE(keys.size(), 1);
        QTRY_COMPARE(outbox.items().value(0).state, State::Waiting);
        outbox.flush();
        QTRY_VERIFY(outbox.items().isEmpty());
        QCOMPARE(keys.size(), 2);
        QCOMPARE(keys[0], keys[1]);
        QVERIFY(!keys[0].isEmpty());
    }
};

QTEST_MAIN(TestOutbox)
#include "test_outbox.moc"
