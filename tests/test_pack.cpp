#include "pack.h"

#include <QJsonArray>
#include <QLocale>
#include <QTest>

using namespace kladde;
using What = PackChange::What;
using Fault = PackChange::Fault;

class TestPack : public QObject
{
    Q_OBJECT

    static Pack pack(const char *id, PackState state, std::optional<double> left)
    {
        return {QLatin1String(id), PackKind::Blister, state, left, 30, {}};
    }

private Q_SLOTS:
    void theOneInUseComesFirst()
    {
        const QDate until(2002, 6, 1);
        const QJsonArray items{
            QJsonObject{{QStringLiteral("id"), QStringLiteral("empty")}, {QStringLiteral("state"), QStringLiteral("USED_UP")}, {QStringLiteral("unitsRemaining"), 0}},
            QJsonObject{{QStringLiteral("id"), QStringLiteral("new")}, {QStringLiteral("state"), QStringLiteral("ACTIVE")}, {QStringLiteral("unitsRemaining"), QJsonValue()}},
            QJsonObject{{QStringLiteral("id"), QStringLiteral("open")}, {QStringLiteral("state"), QStringLiteral("IN_USE")}, {QStringLiteral("containerType"), QStringLiteral("PEN")},
                        {QStringLiteral("unitsTotal"), 30}, {QStringLiteral("unitsRemaining"), 29.5}, {QStringLiteral("expiresAt"), utc(until.startOfDay())}}};
        const QList<Pack> packs = parsePacks({{QStringLiteral("items"), items}});
        QCOMPARE(packs.size(), 3);
        QCOMPARE(packs[0].id, QStringLiteral("open"));
        QCOMPARE(packs[0].kind, PackKind::Pen);
        QCOMPARE(packs[0].left, std::optional(29.5));
        QCOMPARE(packs[0].until, until);
        QCOMPARE(packs[1].id, QStringLiteral("new"));
        QVERIFY(!packs[1].left);
        QCOMPARE(packs[1].kind, PackKind::OtherPack);
        QCOMPARE(packs[2].state, PackState::UsedUp);
    }

    void whatIsLeftCountsOnlyWhatCanBeTaken()
    {
        const QList<Pack> packs{pack("a", PackState::Opened, 4.5), pack("b", PackState::Unopened, 30), pack("c", PackState::Expired, 7), pack("d", PackState::UsedUp, 0)};
        QCOMPARE(unitsLeft(packs), std::optional(34.5));
        QVERIFY(!unitsLeft({pack("a", PackState::Opened, std::nullopt)}));
    }

    void eachChangeHasItsCall()
    {
        OutboxCall call = packCall({QStringLiteral("m"), What::New, {}, PackKind::Bottle, 90, QDate(2002, 6, 1)});
        QCOMPARE(call.verb, OutboxCall::Verb::Post);
        QCOMPARE(call.known, OutboxCall::Known::ForADay);
        QCOMPARE(call.undo, OutboxCall::Undo::ById);
        QCOMPARE(call.path, QStringLiteral("/api/medications/m/inventory"));
        QCOMPARE(call.body.toObject(), QJsonObject({{QStringLiteral("unitsTotal"), 90}, {QStringLiteral("containerType"), QStringLiteral("BOTTLE")},
                                                    {QStringLiteral("printedExpiry"), utc(QDate(2002, 6, 1).startOfDay())}}));
        call = packCall({QStringLiteral("m"), What::Count, QStringLiteral("p"), {}, 12, {}});
        QCOMPARE(call.verb, OutboxCall::Verb::Patch);
        QCOMPARE(call.path, QStringLiteral("/api/medications/m/inventory/p"));
        QCOMPARE(call.body.toObject(), QJsonObject({{QStringLiteral("unitsRemaining"), 12}}));
        call = packCall({QStringLiteral("m"), What::Deletion, QStringLiteral("p"), {}, 0, {}});
        QCOMPARE(call.verb, OutboxCall::Verb::Delete);
        QCOMPARE(call.path, QStringLiteral("/api/medications/m/inventory/p"));
    }

    void whatHealthLogWouldRefuseIsNamed()
    {
        PackChange c{QStringLiteral("m"), What::New, {}, {}, 0, {}};
        QCOMPARE(c.fault(), Fault::Count);
        c.units = 1000;
        QCOMPARE(c.fault(), Fault::None);
        c.units = 1001;
        QCOMPARE(c.fault(), Fault::TooMany);
        c = {QStringLiteral("m"), What::Count, QStringLiteral("p"), {}, 0, {}};
        QCOMPARE(c.fault(30), Fault::None);
        c.units = 31;
        QCOMPARE(c.fault(30), Fault::TooMany); // HealthLog would cut it to 30 without a word
        c.units = -1;
        QCOMPARE(c.fault(30), Fault::Count);
    }

    void aCountMovesThePack()
    {
        QList<Pack> packs{pack("a", PackState::Opened, 4), pack("b", PackState::Unopened, 30)};
        packs = withPackChange(packs, {QStringLiteral("m"), What::Count, QStringLiteral("a"), {}, 0, {}}, true);
        QCOMPARE(packs[1].id, QStringLiteral("a"));
        QCOMPARE(packs[1].state, PackState::UsedUp);
        QVERIFY(packs[1].waits);
        packs = withPackChange(packs, {QStringLiteral("m"), What::Count, QStringLiteral("a"), {}, 2, {}}, false);
        QCOMPARE(packs[0].state, PackState::Opened);
        packs = withPackChange(packs, {QStringLiteral("m"), What::Deletion, QStringLiteral("b"), {}, 0, {}}, true);
        QCOMPARE(packs.size(), 1);
    }

    // What is shown stands in the field and is read back.
    void aThousandHasNoSeparator()
    {
        const QLocale before;
        QLocale::setDefault(QLocale(QLocale::German));
        QCOMPARE(unitsText(1000), QStringLiteral("1000"));
        QCOMPARE(unitsText(29.5), QStringLiteral("29,5"));
        QLocale::setDefault(before);
    }
};

QTEST_GUILESS_MAIN(TestPack)
#include "test_pack.moc"
