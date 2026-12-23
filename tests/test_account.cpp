#include "account.h"
#include "secretstore.h"
#include "syncbridge.h"
#include "syncbridge_fake.h"
#include "laterstore.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTest>
#include <QThread>

#include <thread>

using kladde::ApiReply;
using kladde::MemorySecretStore;
using kladde::Session;

namespace {

const auto ServerA = QStringLiteral("https://a.example.org");
const auto ServerB = QStringLiteral("https://b.example.org");
const auto MintPath = QLatin1String("/api/tokens/measurements");
constexpr int Unauthorized = 401;

struct Pending {
    QString path;
    Session::Callback done;
    QByteArray body;
};

ApiReply tokens()
{
    ApiReply r;
    r.status = 200;
    r.root = QJsonObject{{QStringLiteral("data"), QJsonObject{
        {QStringLiteral("user"), QJsonObject{{QStringLiteral("username"), QStringLiteral("weber")}}},
        {QStringLiteral("token"), QStringLiteral("access")},
        {QStringLiteral("tokenExpiresAt"), QDateTime::currentDateTimeUtc().addSecs(900).toString(Qt::ISODateWithMs)},
        {QStringLiteral("refreshToken"), QStringLiteral("refresh")}}}};
    return r;
}

ApiReply refused(int status, const QString &code)
{
    ApiReply r;
    r.status = status;
    r.root = QJsonObject{{QStringLiteral("meta"), QJsonObject{{QStringLiteral("errorCode"), code}}}};
    return r;
}

} // namespace

class TestAccount : public QObject
{
    Q_OBJECT

    // Requests the account sends, answered by the test.
    QList<Pending> m_pending;

    QStringList m_opened; // in the browser

    void capture(Account &account)
    {
        account.session()->setTransport([this](const QByteArray &, const QString &path, const QByteArray &body, Session::Callback done) {
            m_pending << Pending{path, done, body};
        });
    }

    qsizetype count(const QString &path) const
    {
        return std::count_if(m_pending.begin(), m_pending.end(), [&](const Pending &p) { return p.path == path; });
    }

public Q_SLOTS:
    void opened(const QUrl &url) { m_opened << url.toString(); }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void init()
    {
        m_pending.clear();
        m_opened.clear();
        FakeSync::forgets = 0;
        FakeSync::server.clear();
        FakeSync::device.clear();
        FakeSync::queueDrops = 0;
    }

    // Nothing opens before the address was checked: a page on http would take the password as
    // it is, and a server for SSO alone has no way back from its page.
    void theBrowserOpensOnlyWhatWasChecked()
    {
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        capture(account);
        QDesktopServices::setUrlHandler(QStringLiteral("http"), this, "opened");
        QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "opened");
        const auto done = qScopeGuard([] {
            QDesktopServices::unsetUrlHandler(QStringLiteral("http"));
            QDesktopServices::unsetUrlHandler(QStringLiteral("https"));
        });

        account.setServer(QStringLiteral("http://hl.example.org"));
        account.loginInBrowser(Session::Browser::Page);
        QCOMPARE(m_opened, QStringList());
        QVERIFY(!account.probeError().isEmpty());

        account.setServer(ServerA);
        account.loginInBrowser(Session::Browser::Page);
        QCOMPARE(m_opened, QStringList());
        ApiReply version;
        version.status = 200;
        version.root = QJsonObject{{QStringLiteral("data"), QJsonObject{{QStringLiteral("version"), QStringLiteral("1.50.2")}}}};
        QTRY_COMPARE(m_pending.size(), 1);
        m_pending.takeLast().done(version);
        QTRY_COMPARE(m_pending.size(), 1);
        QCOMPARE(m_pending.last().path, QStringLiteral("/api/auth/oidc/status"));
        ApiReply sso;
        sso.status = 200;
        sso.root = QJsonObject{{QStringLiteral("data"), QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("only"), true}}}};
        m_pending.takeLast().done(sso);
        QVERIFY(account.ssoOnly());
        account.loginInBrowser(Session::Browser::Sso);
        QCOMPARE(m_opened.size(), 1);
        QVERIFY(m_opened.first().startsWith(ServerA + QStringLiteral("/api/auth/oidc/login")));
    }

    void aServerTooOldIsNamed()
    {
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        account.setServer(ServerA);
        capture(account);
        QVERIFY(account.serverTooOld().isEmpty());

        const auto check = [&](const QString &version) {
            const qsizetype before = count(QStringLiteral("/api/version"));
            account.checkServer();
            QVERIFY(QTest::qWaitFor([&] { return count(QStringLiteral("/api/version")) > before; }, 5000));
            ApiReply r;
            r.status = 200;
            r.root = {{QStringLiteral("data"), QJsonObject{{QStringLiteral("version"), version}}}};
            m_pending.last().done(r);
        };
        check(QStringLiteral("1.49.3"));
        QCOMPARE(account.probe(), Account::Probe::Reachable);
        QVERIFY(account.serverTooOld().contains(QLatin1String("1.50")));
        check(QStringLiteral("1.50.2"));
        QVERIFY(account.serverTooOld().isEmpty());
    }

    void aWrongPasswordIsNamedAsSuch()
    {
        // HealthLog refuses a wrong password with 401 and an auth.* code; at the sign-in that
        // is wrong input, not an ended session.
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        account.setServer(ServerA);
        capture(account);

        account.login(QStringLiteral("weber@x"), QStringLiteral("wrong"));
        QVERIFY(QTest::qWaitFor([&] { return m_pending.size() == 1; }, 5000));
        m_pending[0].done(refused(Unauthorized, QStringLiteral("auth.invalid_credentials")));

        QCOMPARE(account.state(), Session::State::SignedOut);
        QCOMPARE(account.error(), QStringLiteral("Not accepted: the e-mail, user name or password is not right."));
    }

    void aSignInMintsNoToken()
    {
        // HealthLog mints measurement tokens only for a browser session with a fresh sign-in
        // (v1.46); the app's attempt was answered 401 and spent a refresh token.
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        account.setServer(ServerA);
        capture(account);

        account.login(QStringLiteral("weber@x"), QStringLiteral("pw"));
        QVERIFY(QTest::qWaitFor([&] { return m_pending.size() == 1; }, 5000));
        m_pending[0].done(tokens());
        QCOMPARE(account.state(), Session::State::SignedIn);
        QTest::qWait(50);
        QCOMPARE(count(MintPath), 0);
    }

    void aSignInConfiguresTheSync()
    {
        // The sync uploads with this session: it gets the server and the device id the
        // session signed in with (HealthLog renews only for that device).
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        account.setServer(ServerB);
        capture(account);

        account.login(QStringLiteral("weber@x"), QStringLiteral("pw"));
        QVERIFY(QTest::qWaitFor([&] { return m_pending.size() == 1; }, 5000));
        m_pending[0].done(tokens());
        QCOMPARE(account.state(), Session::State::SignedIn);
        QVERIFY(account.fresh());
        QVERIFY(sync.configured());
        QCOMPARE(FakeSync::server, ServerB);
        QVERIFY(!FakeSync::device.isEmpty());
        QCOMPARE(FakeSync::device, account.session()->deviceId());
    }

    void aSignInDropsAnEarlierQueue()
    {
        // The vault may have lost an earlier session (refused in the background) while its
        // queue stayed: a new sign-in, maybe another account or server, must not upload it.
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        account.setServer(ServerA);
        capture(account);
        account.login(QStringLiteral("weber@x"), QStringLiteral("pw"));
        QVERIFY(QTest::qWaitFor([&] { return m_pending.size() == 1; }, 5000));
        m_pending[0].done(tokens());
        QCOMPARE(FakeSync::queueDrops, 1);

        // A restart keeps it.
        Account again(&secrets, &sync);
        again.setServer(ServerA);
        capture(again);
        again.restore();
        QVERIFY(QTest::qWaitFor([&] { return count(QStringLiteral("/api/auth/refresh")) == 1; }, 5000));
        m_pending.last().done(tokens());
        QCOMPARE(again.state(), Session::State::SignedIn);
        QCOMPARE(FakeSync::queueDrops, 1);
    }

    void aSignOutStopsTheSync()
    {
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        account.setServer(ServerA);
        capture(account);
        account.login(QStringLiteral("weber@x"), QStringLiteral("pw"));
        QVERIFY(QTest::qWaitFor([&] { return m_pending.size() == 1; }, 5000));
        m_pending[0].done(tokens());

        account.logout();
        QVERIFY(!sync.configured());
        QCOMPARE(FakeSync::forgets, 1);
    }

    void aSignOutRevokesTheVaultsToken()
    {
        // Android: the vault holds the live refresh token (the background job renewed, ours
        // is spent) and answers later, off the UI thread (SessionVault).
        LaterSecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        account.setServer(ServerA);
        capture(account);
        account.login(QStringLiteral("weber@x"), QStringLiteral("pw"));
        QVERIFY(QTest::qWaitFor([&] { return m_pending.size() == 1; }, 5000));
        m_pending[0].done(tokens());

        const QString key = QStringLiteral("refresh-token@") + ServerA;
        secrets.write(key, QStringLiteral("r9"), [](bool) {});
        account.logout();

        QVERIFY(QTest::qWaitFor([&] { return count(QStringLiteral("/api/auth/refresh")) == 1; }, 5000));
        const auto revoke = std::find_if(m_pending.begin(), m_pending.end(), [](const Pending &p) { return p.path == QLatin1String("/api/auth/refresh"); });
        QCOMPARE(QJsonDocument::fromJson(revoke->body).object().value(QLatin1String("refreshToken")).toString(), QStringLiteral("r9"));
    }

    // The check waited for the renewal of a session that turned out to be over: asked again.
    void anEndedSessionDoesNotSpoilTheCheck_data()
    {
        QTest::addColumn<bool>("byHand");
        QTest::newRow("refused by the server") << false;
        QTest::newRow("signed out by hand") << true;
    }
    void anEndedSessionDoesNotSpoilTheCheck()
    {
        QFETCH(bool, byHand);
        MemorySecretStore secrets;
        secrets.write(QStringLiteral("refresh-token@") + ServerA, QStringLiteral("old"), [](bool) {});
        SyncBridge sync;
        Account account(&secrets, &sync);
        account.setServer(ServerA);
        capture(account);
        account.restore();
        QTRY_COMPARE(count(QStringLiteral("/api/auth/refresh")), 1);
        account.checkServer();
        if (byHand) {
            account.logout();
        } else {
            m_pending.takeFirst().done(refused(Unauthorized, QStringLiteral("auth.refresh.invalid")));
        }
        QTRY_COMPARE(count(QStringLiteral("/api/version")), 1);
        ApiReply version;
        version.status = 200;
        version.root = QJsonObject{{QStringLiteral("data"), QJsonObject{{QStringLiteral("version"), QStringLiteral("1.50.2")}}}};
        std::find_if(m_pending.begin(), m_pending.end(), [](const Pending &p) { return p.path == QLatin1String("/api/version"); })->done(version);
        QCOMPARE(account.probe(), Account::Probe::Reachable);
    }

    void aCallbackFromAnotherThreadIsHandledOnOurs()
    {
        // Qt on Android hands healthlog:// to the URL handler on Android's UI thread. The
        // session lives on the main thread: a network call from there never finishes.
        MemorySecretStore secrets;
        SyncBridge sync;
        Account account(&secrets, &sync);
        account.setServer(ServerA);
        capture(account);
        QThread *sessionThread = nullptr;
        connect(account.session(), &Session::stateChanged, this, [&] {
            if (account.session()->state() == Session::State::SigningIn) {
                sessionThread = QThread::currentThread();
            }
        }, Qt::DirectConnection);

        account.session()->startInBrowser(Session::Browser::Sso);
        std::thread android([&] {
            QMetaObject::invokeMethod(&account, "finishInBrowser", Qt::DirectConnection,
                                      Q_ARG(QUrl, QUrl(QStringLiteral("healthlog://oidc-callback?code=hlh_code"))));
        });
        android.join();

        QVERIFY(QTest::qWaitFor([&] { return sessionThread != nullptr; }, 5000));
        QVERIFY2(sessionThread == QThread::currentThread(), "the session ran on Android's thread");
    }
};

QTEST_GUILESS_MAIN(TestAccount)
#include "test_account.moc"
