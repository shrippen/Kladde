#include "outbox.h"
#include "secretstore.h"
#include "session.h"

#include <QFile>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>

using kladde::ApiReply;
using kladde::Outbox;
using kladde::OutboxCall;
using kladde::OutboxItem;
using kladde::Session;

namespace {

const auto Entries = QStringLiteral("/api/measurements");
const auto Spot = QStringLiteral("measurement 2001-03-05T06:30:00.000Z");

ApiReply reply(int status, const QJsonValue &data)
{
    ApiReply r;
    r.status = status;
    r.root = {{QStringLiteral("data"), data}};
    return r;
}

ApiReply created(const char *id)
{
    return reply(201, QJsonObject{{QStringLiteral("id"), QLatin1String(id)}});
}

ApiReply refusal(int status)
{
    return {.status = status, .root = {{QStringLiteral("error"), QStringLiteral("no")},
                                       {QStringLiteral("meta"), QJsonObject{{QStringLiteral("errorCode"), QStringLiteral("no")}}}}};
}

// The queue of someone signed in; `answers` in turn to what it sends, then nothing arrives.
struct Queue {
    enum class Start { SignIn, Again };

    // Again: a later start of the app, with the keychain `kept` of the one before.
    explicit Queue(const QString &file = {}, kladde::MemorySecretStore *kept = nullptr, Start start = Start::SignIn)
        : secrets(kept ? *kept : own)
        , outbox(atServer(), &secrets, file)
    {
        session.setTransport([this](const QByteArray &verb, const QString &path, const QByteArray &, Session::Callback done) {
            if (path == QLatin1String("/api/auth/login")) {
                done(reply(200, QJsonObject{{QStringLiteral("token"), QStringLiteral("a")}, {QStringLiteral("refreshToken"), QStringLiteral("r")},
                                            {QStringLiteral("user"), QJsonObject{{QStringLiteral("id"), QStringLiteral("u1")}, {QStringLiteral("username"), QStringLiteral("weber")}}}}));
                return;
            }
            sent << QString::fromLatin1(verb) + QLatin1Char(' ') + path;
            // An answer that got lost: HealthLog may have it.
            done(answers.isEmpty() ? ApiReply() : answers.takeFirst());
        });
        if (start == Start::Again) {
            session.restore();
            return;
        }
        session.login(QStringLiteral("weber"), QStringLiteral("x"));
    }

    // As in the app the server stands before the queue looks: another one is another sign-in.
    Session *atServer()
    {
        session.setServer(QUrl(QStringLiteral("https://hl.example.org")));
        return &session;
    }

    // Until nothing is under way any more.
    void settle()
    {
        QTRY_VERIFY(outbox.items().isEmpty() || outbox.items().first().state != OutboxItem::State::Sending);
    }

    // One entry whose answer got lost.
    QByteArray lose(OutboxCall::Undo undo = OutboxCall::Undo::ById, OutboxCall::Known known = OutboxCall::Known::Always)
    {
        outbox.add({{OutboxCall::Verb::Post, Entries, QJsonObject{{QStringLiteral("value"), 82}}, known, undo}}, {}, Spot);
        settle();
        return outbox.items().value(0).id;
    }

    kladde::MemorySecretStore own;
    kladde::MemorySecretStore &secrets;
    Session session{&secrets};
    QList<ApiReply> answers;
    QStringList sent;
    Outbox outbox;
};

} // namespace

// Taking back an entry HealthLog may have already (Lastenheft LF-25).
class TestTakeback : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void whatMayHaveArrivedIsDeletedThere()
    {
        Queue q;
        QTRY_COMPARE(q.session.state(), Session::State::SignedIn);
        const QByteArray id = q.lose();
        QVERIFY(q.outbox.items().value(0).uncertain);

        // Without a connection it waits, taken back; under the same id HealthLog says the same.
        q.outbox.discard(id);
        q.settle();
        QCOMPARE(q.outbox.items().size(), 1);
        QVERIFY(q.outbox.items().value(0).takingBack);
        QCOMPARE(q.outbox.items().value(0).id, id);

        q.sent.clear();
        q.answers = {created("m1"), reply(200, QJsonObject{})};
        q.outbox.flush();
        q.settle();
        QCOMPARE(q.sent, QStringList({QStringLiteral("POST /api/measurements"), QStringLiteral("DELETE /api/measurements/m1")}));
        QVERIFY(q.outbox.items().isEmpty());
    }

    // A blood pressure is several entries there.
    void everyPartIsDeleted()
    {
        Queue q;
        QTRY_COMPARE(q.session.state(), Session::State::SignedIn);
        q.outbox.discard(q.lose());
        q.settle();
        q.sent.clear();
        q.answers = {reply(201, QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("m1")}}, QJsonObject{{QStringLiteral("id"), QStringLiteral("m2")}}}),
                     reply(200, QJsonObject{}), reply(200, QJsonObject{})};
        q.outbox.flush();
        q.settle();
        QCOMPARE(q.sent.mid(1), QStringList({QStringLiteral("DELETE /api/measurements/m1"), QStringLiteral("DELETE /api/measurements/m2")}));
        QVERIFY(q.outbox.items().isEmpty());
    }

    // The connection goes between the two: the deletion waits, nothing is entered again.
    void theDeletionWaitsToo()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("outbox"));
        Queue q(file);
        QTRY_COMPARE(q.session.state(), Session::State::SignedIn);
        q.outbox.discard(q.lose());
        q.settle();
        q.answers = {created("m1")};
        q.outbox.flush();
        q.settle();
        QCOMPARE(q.outbox.items().size(), 1);
        QVERIFY(OutboxItem::fromJson(q.outbox.items().value(0).toJson()).takingBack);

        q.sent.clear();
        q.answers = {reply(200, QJsonObject{})};
        q.outbox.flush();
        q.settle();
        QCOMPARE(q.sent, QStringList(QStringLiteral("DELETE /api/measurements/m1")));
        QVERIFY(q.outbox.items().isEmpty());
    }

    // HealthLog holds one at this time and does not say which: the user looks, it never goes again.
    void aRefusalIsShown()
    {
        Queue q;
        QTRY_COMPARE(q.session.state(), Session::State::SignedIn);
        const QByteArray id = q.lose();
        q.outbox.discard(id);
        q.settle();
        q.answers = {refusal(409)};
        q.outbox.flush();
        q.settle();
        QCOMPARE(q.outbox.items().value(0).state, OutboxItem::State::Refused);
        q.sent.clear();
        q.outbox.retry(id);
        QCOMPARE(q.sent, QStringList());
        q.outbox.discard(id);
        QVERIFY(q.outbox.items().isEmpty());
    }

    void onlyHereIfTheUserSaysSoAgain()
    {
        Queue q;
        QTRY_COMPARE(q.session.state(), Session::State::SignedIn);
        const QByteArray id = q.lose();
        q.outbox.discard(id);
        q.settle();
        q.outbox.discard(id);
        QVERIFY(q.outbox.items().isEmpty());
    }

    // Started again without a connection, nobody has said yet who is signed in.
    void afterARestartItIsDeletedThereToo()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("outbox"));
        kladde::MemorySecretStore secrets;
        {
            Queue before(file, &secrets);
            QTRY_COMPARE(before.session.state(), Session::State::SignedIn);
            before.lose();
        }
        Queue q(file, &secrets, Queue::Start::Again);
        QTRY_COMPARE(q.outbox.items().size(), 1);
        QVERIFY(q.session.username().isEmpty());
        q.outbox.discard(q.outbox.items().value(0).id);
        QCOMPARE(q.outbox.items().size(), 1);
        QVERIFY(q.outbox.items().value(0).takingBack);
    }

    // Deleted there, but the answer was an error. HealthLog gives a new entry of the same moment
    // the same id: the deletion comes first, or it takes the new one.
    void theRightValueGoesAfterTheDeletion()
    {
        Queue q;
        QTRY_COMPARE(q.session.state(), Session::State::SignedIn);
        q.outbox.discard(q.lose());
        q.settle();
        q.answers = {created("m1"), refusal(502), created("m1")};
        q.sent.clear();
        q.outbox.add({{OutboxCall::Verb::Post, Entries, QJsonObject{{QStringLiteral("value"), 72}}}}, {}, Spot);
        q.settle();
        QCOMPARE(q.sent, QStringList({QStringLiteral("POST /api/measurements"), QStringLiteral("DELETE /api/measurements/m1")}));

        q.answers = {reply(200, QJsonObject{}), created("m1")};
        q.outbox.flush();
        QTRY_VERIFY(q.outbox.items().isEmpty());
        QCOMPARE(q.sent.mid(2), QStringList({QStringLiteral("DELETE /api/measurements/m1"), QStringLiteral("POST /api/measurements")}));
    }

    // A pack: after a day HealthLog knows it no more by its key and would add another one.
    void tooLateItIsTheUsersToLookFor()
    {
        Queue q;
        QTRY_COMPARE(q.session.state(), Session::State::SignedIn);
        QDateTime now(QDate(2001, 3, 5), QTime(8, 0), QTimeZone::UTC);
        q.outbox.setClock([&now] { return now; });
        const QByteArray id = q.lose(OutboxCall::Undo::ById, OutboxCall::Known::ForADay);
        q.outbox.discard(id);
        q.settle();
        now = now.addDays(1);
        q.sent.clear();
        q.answers = {created("p2")};
        q.outbox.flush();
        q.settle();
        QCOMPARE(q.sent, QStringList());
        QCOMPARE(q.outbox.items().value(0).state, OutboxItem::State::Unsure);
        QVERIFY(q.outbox.items().value(0).takingBack);
        q.outbox.retry(id);
        QCOMPARE(q.sent, QStringList());
    }

    // Sent again after that day it has a new key: the answer to it says nothing of the first one.
    void sentAgainTheFirstOneStaysThere()
    {
        Queue q;
        QTRY_COMPARE(q.session.state(), Session::State::SignedIn);
        QDateTime now(QDate(2001, 3, 5), QTime(8, 0), QTimeZone::UTC);
        q.outbox.setClock([&now] { return now; });
        const QByteArray id = q.lose(OutboxCall::Undo::ById, OutboxCall::Known::ForADay);
        now = now.addDays(1);
        q.outbox.retry(id);
        q.settle();
        const OutboxItem again = q.outbox.items().value(0);
        QVERIFY(again.uncertain);
        QVERIFY(!again.undoneThere());
        q.outbox.discard(again.id);
        QVERIFY(q.outbox.items().isEmpty());
    }

    // Likewise when its second try was refused before that day was over.
    void refusedAndSentAgainTheFirstOneStaysThere()
    {
        Queue q;
        QTRY_COMPARE(q.session.state(), Session::State::SignedIn);
        const QByteArray id = q.lose(OutboxCall::Undo::ById, OutboxCall::Known::ForADay);
        q.answers = {refusal(403)};
        q.outbox.flush();
        q.settle();
        QCOMPARE(q.outbox.items().value(0).state, OutboxItem::State::Refused);
        q.outbox.retry(id);
        q.settle();
        QVERIFY(q.outbox.items().value(0).uncertain);
        QVERIFY(!q.outbox.items().value(0).undoneThere());
    }

    // What names nothing to delete goes from here at once, as before.
    void withoutAnIdItOnlyGoesFromHere()
    {
        Queue q;
        QTRY_COMPARE(q.session.state(), Session::State::SignedIn);
        q.outbox.discard(q.lose(OutboxCall::Undo::None));
        QVERIFY(q.outbox.items().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestTakeback)
#include "test_takeback.moc"
