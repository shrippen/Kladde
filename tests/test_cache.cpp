#include "cache.h"
#include "moodystore.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using kladde::ApiReply;
using kladde::Cache;
using kladde::MemorySecretStore;
using kladde::Session;

namespace {

const auto Path = QStringLiteral("/api/dashboard/summary");

ApiReply answered(int number)
{
    ApiReply r;
    r.status = 200;
    r.root = {{QStringLiteral("data"), QJsonObject{{QStringLiteral("number"), number}}}};
    return r;
}

ApiReply noConnection()
{
    ApiReply r;
    r.transportError = QStringLiteral("no network");
    return r;
}

} // namespace

// What is kept of HealthLog's answers, with a server the test answers for.
class TestCache : public QObject
{
    Q_OBJECT

    // One start of the app on the same disk and keychain.
    struct App {
        Session session;
        Cache cache;
        QList<Session::Callback> asked;
        QStringList got; // "kept 1", "new 2", "failed"

        App(kladde::SecretStore *secrets, const QString &file)
            : session(secrets)
            , cache((connectTo(), &session), secrets, file)
        {
        }

        void connectTo()
        {
            session.setTransport([this](const QByteArray &, const QString &, const QByteArray &, Session::Callback done) { asked << done; });
        }

        void ask(const QString &path = Path)
        {
            const auto before = asked.size();
            cache.get(path, [this](const Cache::Answer &a) {
                const QString number = QString::number(a.reply.data().toObject().value(QLatin1String("number")).toInt());
                got << (a.keptAt.isValid() ? QStringLiteral("kept ") + number : a.reply.ok() ? QStringLiteral("new ") + number : QStringLiteral("failed"));
            });
            QTRY_COMPARE(asked.size(), before + 1);
        }

        void answer(const ApiReply &reply) { asked.takeFirst()(reply); }
    };

    QTemporaryDir m_dir;
    QString m_file;
    int m_count = 0;

private Q_SLOTS:
    void init() { m_file = m_dir.filePath(QStringLiteral("cache%1").arg(++m_count)); }

    void theLastAnswerIsThereAfterARestart()
    {
        MemorySecretStore secrets;
        {
            App app(&secrets, m_file);
            app.ask();
            app.answer(answered(72));
            QCOMPARE(app.got, QStringList{QStringLiteral("new 72")});
        }

        App app(&secrets, m_file);
        app.ask();
        QCOMPARE(app.got, QStringList{QStringLiteral("kept 72")});
        app.answer(noConnection());
        QCOMPARE(app.got.last(), QStringLiteral("failed"));

        app.ask();
        app.answer(answered(73));
        app.ask();
        QCOMPARE(app.got.mid(2), (QStringList{QStringLiteral("kept 72"), QStringLiteral("new 73"), QStringLiteral("kept 73")}));
    }

    // Refused in a background run: the next start finds no sign-in and nobody signs out.
    void aStartWithoutASignInLeavesNothing()
    {
        MemorySecretStore secrets;
        App first(&secrets, m_file);
        first.ask();
        first.answer(answered(72));
        QVERIFY(QFile::exists(m_file));

        App next(&secrets, m_file);
        next.session.restore();
        QTRY_COMPARE(next.session.state(), Session::State::SignedOut);
        QVERIFY(!QFile::exists(m_file));
        next.ask();
        next.answer(noConnection());
        QCOMPARE(next.got, QStringList{QStringLiteral("failed")});
    }

    // The keychain does not answer right now: the sign-in is still in it, and so is the key.
    void aSilentKeychainCostsNothing()
    {
        MoodySecretStore secrets;
        App first(&secrets, m_file);
        first.ask();
        first.answer(answered(72));
        secrets.silent = true;
        App next(&secrets, m_file);
        next.session.restore();
        QTRY_COMPARE(next.session.state(), Session::State::SignedOut);
        QVERIFY(QFile::exists(m_file));
    }

    // The server refuses the sign-in while an answer is still under way.
    void aLateAnswerIsNotKept()
    {
        MemorySecretStore secrets;
        App app(&secrets, m_file);
        app.ask();
        Q_EMIT app.session.signedOutByServer();
        app.answer(answered(72));
        QVERIFY(!QFile::exists(m_file));
    }

    // A Wi-Fi's own page answers 200 to everything.
    void aForeignAnswerChangesNothing()
    {
        MemorySecretStore secrets;
        App app(&secrets, m_file);
        app.ask();
        app.answer(answered(72));
        app.ask();
        ApiReply page;
        page.status = 200;
        app.answer(page);
        app.ask();
        QCOMPARE(app.got.mid(1), (QStringList{QStringLiteral("kept 72"), QStringLiteral("failed"), QStringLiteral("kept 72")}));
    }

    void anotherPathHasNothing()
    {
        MemorySecretStore secrets;
        App app(&secrets, m_file);
        app.ask();
        app.answer(answered(72));
        app.ask(QStringLiteral("/api/measurements/series?kind=weight&days=30"));
        QCOMPARE(app.got.size(), 1);
    }

    void nothingReadableOnDisk()
    {
        MemorySecretStore secrets;
        App app(&secrets, m_file);
        app.ask();
        app.answer(answered(4711));
        QFile file(m_file);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray bytes = file.readAll();
        QVERIFY(!bytes.isEmpty());
        QVERIFY(!bytes.contains("4711") && !bytes.contains("dashboard"));
    }

    void signingOutDeletesIt()
    {
        MemorySecretStore secrets;
        App app(&secrets, m_file);
        app.ask();
        app.answer(answered(72));
        app.ask();
        app.session.logout();
        QVERIFY(!QFile::exists(m_file));

        // Asked before the sign-out, answered after: not kept either.
        app.answer(answered(73));
        QVERIFY(!QFile::exists(m_file));
        app.got.clear();
        app.ask();
        QVERIFY(app.got.isEmpty());
    }

    // The keychain takes its time: the server is asked meanwhile.
    void aSlowKeychainHoldsNothingUp()
    {
        MoodySecretStore secrets;
        {
            App app(&secrets, m_file);
            app.ask();
            app.answer(answered(72));
        }

        secrets.holds = true;
        {
            App app(&secrets, m_file);
            app.ask();
            QVERIFY(app.got.isEmpty());
            secrets.held();
            QCOMPARE(app.got, QStringList{QStringLiteral("kept 72")});
        }

        // The answer is faster: the kept one is of no use any more.
        secrets.holds = true;
        {
            App app(&secrets, m_file);
            app.ask();
            app.answer(answered(73));
            secrets.held();
            QCOMPARE(app.got, QStringList{QStringLiteral("new 73")});
        }

        // So is the failure: it is said at once, and the kept one still comes.
        secrets.holds = true;
        App app(&secrets, m_file);
        app.ask();
        app.answer(noConnection());
        secrets.held();
        QCOMPARE(app.got, (QStringList{QStringLiteral("failed"), QStringLiteral("kept 73")}));
    }

    void aLostKeyOrADamagedFileStartsAnew()
    {
        MemorySecretStore secrets;
        {
            App app(&secrets, m_file);
            app.ask();
            app.answer(answered(72));
        }
        MemorySecretStore empty;
        {
            App app(&empty, m_file);
            app.ask();
            QVERIFY(app.got.isEmpty());
            app.answer(answered(73));
        }
        {
            App app(&empty, m_file);
            app.ask();
            QCOMPARE(app.got, QStringList{QStringLiteral("kept 73")});
        }

        QFile file(m_file);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("no such thing");
        file.close();
        App app(&empty, m_file);
        app.ask();
        QVERIFY(app.got.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestCache)
#include "test_cache.moc"
