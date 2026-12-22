#include "fakeserver.h"
#include "laterstore.h"
#include "outbox.h"
#include "seal.h"
#include "secretstore.h"
#include "session.h"

#include <QFile>
#include <QJsonArray>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QDir>
#include <QTest>

#include <memory>

using kladde::ApiReply;
using kladde::MemorySecretStore;
using kladde::Outbox;
using kladde::OutboxItem;
using kladde::SecretStore;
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

// A renewed session, without the user's name.
ApiReply renewed(const QDateTime &until = {})
{
    return reply(200, {{QStringLiteral("data"), QJsonObject{{QStringLiteral("token"), QStringLiteral("a")},
                                                            {QStringLiteral("tokenExpiresAt"), until.toString(Qt::ISODateWithMs)},
                                                            {QStringLiteral("refreshToken"), QStringLiteral("r2")}}}});
}

// A keychain that can be told not to answer.
class MoodySecretStore : public MemorySecretStore
{
public:
    void read(const QString &key, ReadDone done) override
    {
        ++asked;
        if (holds)
            held = [this, key, done] { MemorySecretStore::read(key, done); };
        else if (cancelled)
            done(kladde::SecretRead::Missing, {});
        else if (silent)
            done(kladde::SecretRead::NoAnswer, {});
        else
            MemorySecretStore::read(key, std::move(done));
    }
    void write(const QString &key, const QString &value, Done done) override
    {
        ++asked;
        if (silent)
            done(false);
        else
            MemorySecretStore::write(key, value, std::move(done));
    }
    bool silent = false;
    // libsecret says "no such entry" when the user cancels the prompt that unlocks it.
    bool cancelled = false;
    // The answer is still to come (`held`).
    bool holds = false;
    std::function<void()> held;
    int asked = 0;
};

// One start of the app: a session and its queue; `answer` is what HealthLog says to an entry.
struct App {
    // `keys`: the queue's own keychain where it is not the session's (Android).
    App(SecretStore *secrets, const QString &file, SecretStore *keys = nullptr)
        : session(secrets)
        , outbox(&atServer(session), keys ? keys : secrets, file)
    {
        session.setTransport([this](const QByteArray &verb, const QString &path, const QByteArray &body, Session::Callback done) {
            if (verb == "POST" && path == QLatin1String("/api/measurements")) {
                take(body, done);
                return;
            }
            serveAccount(path, done);
        });
    }

    void take(const QByteArray &entry, const Session::Callback &done)
    {
        sent << QJsonDocument::fromJson(entry).object().value(QLatin1String("value")).toInt();
        if (hold) {
            held = done;
            return;
        }
        done(answer(sent.last()));
    }

    // Everything but the entries: who is signed in, and the version.
    void serveAccount(const QString &path, const Session::Callback &done)
    {
        const QJsonObject who{{QStringLiteral("id"), id()}, {QStringLiteral("username"), user}};
        if (path == QLatin1String("/api/auth/login")) {
            done(reply(200, {{QStringLiteral("data"), QJsonObject{
                {QStringLiteral("token"), QStringLiteral("a")}, {QStringLiteral("refreshToken"), QStringLiteral("r")},
                {QStringLiteral("user"), who}}}}));
            return;
        }
        if (path == QLatin1String("/api/auth/refresh")) {
            ++renewals;
            done(refresh);
            return;
        }
        if (path == QLatin1String("/api/auth/me")) {
            ++asked;
            const ApiReply named = user.isEmpty() ? offline() : reply(200, {{QStringLiteral("data"), who}});
            done(namelessAnswers ? reply(200) : named);
            return;
        }
        if (path == QLatin1String("/api/version")) {
            done(reply(200, {{QStringLiteral("data"), QJsonObject{}}}));
        }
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
                                       QStringLiteral("Foreign"), QStringLiteral("Unassigned")};
        QStringList out;
        for (const OutboxItem &i : outbox.items())
            out << QStringLiteral("%1 %2").arg(i.body.toObject().value(QLatin1String("value")).toInt()).arg(names[int(i.state)]);
        return out;
    }

    QString user;
    std::function<ApiReply(int)> answer = [](int) { return created(); };
    ApiReply refresh = offline();
    // The server's own name for the account; it stays when the user is renamed.
    QString userId;
    QString id() const { return !userId.isEmpty() ? userId : user.isEmpty() ? QString() : QStringLiteral("id-") + user; }
    bool namelessAnswers = false;
    int asked = 0;
    int renewals = 0;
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

    // The keychain's name for the queue's key: the first line of its file.
    QString keyEntry() const
    {
        QFile file(m_file);
        return file.open(QIODevice::ReadOnly) ? QStringLiteral("outbox-key-") + QString::fromLatin1(file.readLine().trimmed()) : QString();
    }

    // Writes an entry that waits on disk.
    void leave72()
    {
        App app(&m_secrets, m_file);
        app.signIn();
        app.answer = [](int) { return offline(); };
        app.add(72);
        QTRY_COMPARE(app.open(), QStringList{QStringLiteral("72 Waiting")});
    }

private Q_SLOTS:
    void init()
    {
        m_file = m_dir.filePath(QStringLiteral("outbox"));
        QDir dir(m_dir.path());
        for (const QString &name : dir.entryList(QDir::Files))
            dir.remove(name);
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
        auto first = std::make_unique<App>(&m_secrets, m_file);
        App &app = *first;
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
        first.reset();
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
        app.user = QStringLiteral("weber");
        app.refresh = renewed(QDateTime::currentDateTimeUtc());
        app.session.restore();
        QTRY_COMPARE(app.session.username(), QStringLiteral("weber"));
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

    void anEntryUnderWayAtTheEndIsUncertain()
    {
        {
            App app(&m_secrets, m_file);
            app.signIn();
            app.hold = true;
            app.add(71);
            QTRY_VERIFY(app.held);
        }
        App app(&m_secrets, m_file);
        QCOMPARE(app.open(), QStringList{QStringLiteral("71 Waiting")});
        QVERIFY(app.outbox.items().first().uncertain);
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
        app.refresh = renewed();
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
        // Only the name of the key is left.
        QFile file(m_file);
        QVERIFY(file.open(QIODevice::ReadOnly));
        file.readLine();
        QVERIFY(file.atEnd());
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
        auto second = std::make_unique<App>(&m_secrets, m_file);
        App &app = *second;
        QVERIFY(app.outbox.locked());
        app.answer = [](int) { return offline(); };
        app.add(73);
        QVERIFY(!app.outbox.kept());
        QCOMPARE(app.open(), QStringList{QStringLiteral("73 Waiting")});

        m_secrets.silent = false;
        app.outbox.flush();
        QVERIFY(app.outbox.kept());
        QVERIFY(!app.outbox.locked());
        QCOMPARE(app.open().size(), 2);
        second.reset();
        App next(&m_secrets, m_file);
        QCOMPARE(next.open().size(), 2);
    }

    void aQueueThatCannotBeReadIsSaid()
    {
        QFile file(m_file);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("mine\nnot sealed with this key, long enough to be");
        file.close();
        m_secrets.write(QStringLiteral("outbox-key-mine"), QString::fromLatin1(kladde::newSealKey().toBase64()), [](bool) {});
        App app(&m_secrets, m_file);
        QVERIFY(app.outbox.lost());
        app.add(72);
        QVERIFY(app.outbox.kept());
        // Said until the user deletes it; the new queue stays.
        app.outbox.discardLost();
        QVERIFY(!app.outbox.lost());
        QCOMPARE(app.open(), QStringList{QStringLiteral("72 Waiting")});
    }

    void withoutItsKeyTheQueueStartsAnew()
    {
        {
            App app(&m_secrets, m_file);
            app.add(72);
        }
        m_secrets.remove(keyEntry(), [](bool) {});
        {
            App app(&m_secrets, m_file);
            QVERIFY(app.outbox.lost());
            app.add(73);
            QVERIFY(app.outbox.kept());
        }
        App app(&m_secrets, m_file);
        QVERIFY(app.outbox.lost());
        QCOMPARE(app.open(), QStringList{QStringLiteral("73 Waiting")});
    }

    void aLostKeyWithoutEntriesIsNoLoss()
    {
        {
            App app(&m_secrets, m_file);
            app.signIn();
            app.add(72);
            QTRY_COMPARE(app.open(), QStringList());
        }
        m_secrets.remove(keyEntry(), [](bool) {});
        App app(&m_secrets, m_file);
        QVERIFY(!app.outbox.lost());
        QVERIFY(app.outbox.kept());
    }

    void aCancelledPromptLosesNothing()
    {
        leave72();
        m_secrets.cancelled = true;
        {
            App app(&m_secrets, m_file);
            QVERIFY(app.outbox.lost());
            app.add(73);
        }
        // Cancelled a second time: neither queue goes.
        App(&m_secrets, m_file).add(74);
        m_secrets.cancelled = false;
        App app(&m_secrets, m_file);
        QStringList open = app.open();
        open.sort();
        QCOMPARE(open, QStringList({QStringLiteral("72 Waiting"), QStringLiteral("73 Waiting"), QStringLiteral("74 Waiting")}));
        QVERIFY(!app.outbox.lost());
    }

    void whileTheKeychainIsAskedTheQueueIsLocked()
    {
        leave72();
        m_secrets.holds = true;
        App app(&m_secrets, m_file);
        QVERIFY(app.outbox.locked());
        m_secrets.holds = false;
        m_secrets.held();
        QVERIFY(!app.outbox.locked());
        QCOMPARE(app.open(), QStringList{QStringLiteral("72 Waiting")});
    }

    void aLockedQueueIsAskedForAgain()
    {
        leave72();
        m_secrets.silent = true;
        App app(&m_secrets, m_file);
        const auto timers = app.outbox.findChildren<QTimer *>();
        QVERIFY(std::any_of(timers.begin(), timers.end(), [](QTimer *t) { return t->isActive(); }));
    }

    void comingBackDoesNotAskASilentKeychainAtOnce()
    {
        leave72();
        m_secrets.silent = true;
        App app(&m_secrets, m_file);
        const int asked = m_secrets.asked;
        for (int i = 0; i < 5; ++i) {
            app.outbox.resume();
        }
        QCOMPARE(m_secrets.asked, asked);
    }

    void aCancelledPromptIsNotShownAgainAtOnce()
    {
        // Cancelled with nothing here: no key read, none written.
        m_secrets.cancelled = true;
        m_secrets.silent = true;
        App app(&m_secrets, m_file);
        const int asked = m_secrets.asked;
        for (int i = 0; i < 5; ++i) {
            app.outbox.resume();
        }
        QCOMPARE(m_secrets.asked, asked);
    }

    void comingBackOftenDoesNotPutOffTheQuestion()
    {
        leave72();
        m_secrets.silent = true;
        App app(&m_secrets, m_file);
        app.signIn();
        app.answer = [](int) { return offline(); };
        constexpr int PauseMs = 100;
        for (QTimer *timer : app.outbox.findChildren<QTimer *>()) {
            if (timer->isActive()) {
                timer->start(PauseMs);
            }
        }
        const int asked = m_secrets.asked;
        for (int i = 0; i < 10; ++i) {
            app.outbox.resume();
            QTest::qWait(PauseMs / 2);
        }
        QVERIFY(m_secrets.asked > asked);
    }

    void aRenamedAccountIsTheSame()
    {
        leave72();
        App app(&m_secrets, m_file);
        app.userId = QStringLiteral("id-weber");
        app.signIn(QStringLiteral("wagner"));
        QTRY_COMPARE(app.sent, QList<int>{72});
        QTRY_COMPARE(app.open(), QStringList());
    }

    void signingOutInASecondWindowDeletesToo()
    {
        App one(&m_secrets, m_file);
        one.answer = [](int) { return offline(); };
        one.signIn();
        one.add(72);
        QTRY_COMPARE(one.open(), QStringList{QStringLiteral("72 Waiting")});
        App two(&m_secrets, m_file);
        two.signIn();
        QVERIFY(two.outbox.locked());
        two.session.logout();
        QTRY_VERIFY(!QFile::exists(m_file));
    }

    void aSecondWindowOverwritesNothing()
    {
        App one(&m_secrets, m_file);
        one.add(72);
        {
            App two(&m_secrets, m_file);
            two.add(73);
            QVERIFY(!two.outbox.kept());
        }
        one.add(74);
        QCOMPARE(one.open(), QStringList({QStringLiteral("72 Waiting"), QStringLiteral("74 Waiting")}));
    }

    void withoutANameNothingGoesToTheNextAccount()
    {
        // The queue knows weber; mara signs in, but her name does not arrive before the restart.
        {
            App app(&m_secrets, m_file);
            app.signIn();
            app.answer = [](int) { return offline(); };
            app.add(72);
            QTRY_COMPARE(app.open(), QStringList{QStringLiteral("72 Waiting")});
        }
        {
            App app(&m_secrets, m_file);
            app.session.login(QStringLiteral("mara"), QStringLiteral("x"));
            QTRY_COMPARE(app.session.state(), Session::State::SignedIn);
            QVERIFY(app.session.username().isEmpty());
        }
        App app(&m_secrets, m_file);
        app.session.restore();
        QTRY_COMPARE(app.session.state(), Session::State::SignedIn);
        QTest::qWait(20);
        QVERIFY(app.sent.isEmpty());
        app.user = QStringLiteral("mara");
        app.refresh = renewed();
        app.outbox.flush();
        QTRY_COMPARE(app.open(), QStringList{QStringLiteral("72 Foreign")});
        QVERIFY(app.sent.isEmpty());
    }

    void aSilentKeychainAtTheSwitchKeepsAccountsApart()
    {
        {
            App app(&m_secrets, m_file);
            app.signIn();
            app.answer = [](int) { return offline(); };
            app.add(72);
            QTRY_COMPARE(app.open(), QStringList{QStringLiteral("72 Waiting")});
        }
        MemorySecretStore tokens;
        {
            m_secrets.silent = true;
            App app(&tokens, m_file, &m_secrets);
            app.signIn(QStringLiteral("mara"));
        }
        m_secrets.silent = false;
        App app(&tokens, m_file, &m_secrets);
        app.user = QStringLiteral("mara");
        app.refresh = renewed();
        app.session.restore();
        QTRY_COMPARE(app.open(), QStringList{QStringLiteral("72 Foreign")});
        QTest::qWait(20);
        QVERIFY(app.sent.isEmpty());
    }

    void aNamelessEntrySurvivesARestart()
    {
        // Entered after an offline start, then Android ended the app: still the same sign-in.
        {
            App app(&m_secrets, m_file);
            app.signIn();
        }
        {
            App app(&m_secrets, m_file);
            app.session.restore();
            QTRY_COMPARE(app.session.state(), Session::State::SignedIn);
            app.add(72);
            QCOMPARE(app.open(), QStringList{QStringLiteral("72 Waiting")});
        }
        // The keychain answers only after the sign-in is back.
        LaterSecretStore keys;
        m_secrets.read(keyEntry(), [&](kladde::SecretRead, const QString &key) {
            keys.write(keyEntry(), key, [](bool) {});
        });
        App app(&m_secrets, m_file, &keys);
        app.user = QStringLiteral("weber");
        app.refresh = renewed();
        app.session.restore();
        QTRY_COMPARE(app.sent, QList<int>{72});
        QTRY_COMPARE(app.open(), QStringList());
    }

    void aNamelessEntryOfAnEarlierSignInIsAskedAbout()
    {
        App app(&m_secrets, m_file);
        app.add(72);
        app.signIn();
        QCOMPARE(app.open(), QStringList{QStringLiteral("72 Unassigned")});
        QTest::qWait(20);
        QVERIFY(app.sent.isEmpty());
        // The user says: mine.
        app.outbox.retry(app.outbox.items().first().id);
        QTRY_COMPARE(app.open(), QStringList());
        QCOMPARE(app.sent, QList<int>{72});
    }

    void aNamelessAnswerIsNotAskedForWithoutEnd()
    {
        m_secrets.write(QStringLiteral("refresh-token@https://hl.example.org"), QStringLiteral("r"), [](bool) {});
        App app(&m_secrets, m_file);
        app.namelessAnswers = true;
        app.refresh = renewed();
        app.add(72);
        app.session.restore();
        QTest::qWait(100);
        QVERIFY2(app.asked < 10, qPrintable(QString::number(app.asked)));
    }

    void aFailedRenewalIsTriedOncePerRun()
    {
        {
            App app(&m_secrets, m_file);
            app.signIn();
        }
        App app(&m_secrets, m_file);
        app.user = QStringLiteral("weber");
        app.refresh = renewed(QDateTime::currentDateTimeUtc());
        app.session.restore();
        QTRY_COMPARE(app.session.username(), QStringLiteral("weber"));
        app.refresh = refusal(503);
        app.renewals = 0;
        app.add(72);
        app.add(73);
        QTRY_COMPARE(app.open(), QStringList({QStringLiteral("72 Waiting"), QStringLiteral("73 Waiting")}));
        app.renewals = 0;
        app.outbox.flush();
        QTest::qWait(50);
        QCOMPARE(app.renewals, 1);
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
                {QStringLiteral("user"), QJsonObject{{QStringLiteral("id"), QStringLiteral("w")}, {QStringLiteral("username"), QStringLiteral("weber")}}}}}}};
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
