#include "medications.h"
#include "modules.h"
#include "secretstore.h"
#include "viewfixture.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QTest>

#include <memory>

using kladde::ApiReply;
using kladde::MemorySecretStore;
using kladde::Session;

// The row whose leading text starts so; null: none.
QQuickItem *rowAt(QQuickItem *parent, const char *leading)
{
    const QList<QQuickItem *> below = itemsBelow(parent);
    const auto row = std::find_if(below.begin(), below.end(), [leading](const QQuickItem *i) { return i->property("leadingText").toString().startsWith(QLatin1String(leading)); });
    return row == below.end() ? nullptr : *row;
}

// The page with its real C++ objects, the server held back by the test.
struct Page {
    MemorySecretStore secrets;
    Session session{&secrets};
    QMap<QString, Session::Callback> asked;
    kladde::Cache cache{&session, &secrets, {}};
    Modules modules{&session, &cache};
    kladde::Outbox outbox{&session, &secrets, {}};
    Medications medications{&session, &cache, &modules, &outbox};
    QDateTime now;
    QQmlEngine engine;
    std::unique_ptr<QQuickItem> view;

    explicit Page(const QDateTime &start)
        : now(start)
    {
        session.setTransport([this](const QByteArray &, const QString &path, const QByteArray &, Session::Callback done) { asked[path] = done; });
        medications.setClock([this] { return now; });
        qmlRegisterUncreatableMetaObject(kladde::staticMetaObject, "Kladde.Core", 1, 0, "EntryKind", QStringLiteral("test"));
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("medications"), &medications);
        view.reset(made(engine, "MedicineView.qml"));
        medications.reload();
    }

    void answerList(const QJsonArray &list) const
    {
        ApiReply r;
        r.status = 200;
        r.root = {{QStringLiteral("data"), list}};
        asked.value(QStringLiteral("/api/medications"))(r);
    }

    // Ramipril, missed four hours ago and due now, and one that is not in the daily plan.
    void answerTwo() const
    {
        const auto dose = [](const QDateTime &at, const char *state) {
            return QJsonObject{{QStringLiteral("slotInstant"), kladde::utc(at)}, {QStringLiteral("state"), QLatin1String(state)}};
        };
        asked.value(QStringLiteral("/api/medications/resolved-slots"))(answered({{QStringLiteral("from"), kladde::utc(now.addDays(-2))}, {QStringLiteral("to"), kladde::utc(now.addDays(8))},
            {QStringLiteral("medications"), QJsonArray{QJsonObject{{QStringLiteral("medicationId"), QStringLiteral("a")},
                {QStringLiteral("slots"), QJsonArray{dose(now.addSecs(-4 * 3600), "missed"), dose(now, "due")}}}}}}));
        answerList({QJsonObject{{QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("name"), QStringLiteral("Ramipril")}, {QStringLiteral("dose"), QStringLiteral("5 mg")},
                                {QStringLiteral("runwayDays"), 4}, {QStringLiteral("lowStockTriggerDays"), 7}},
                    QJsonObject{{QStringLiteral("id"), QStringLiteral("w")}, {QStringLiteral("name"), QStringLiteral("Weekly")}, {QStringLiteral("nextDueAt"), kladde::utc(now)}}});
    }
};

const QDateTime Noon(QDate(2001, 3, 5), QTime(12, 0));

class TestMedicineView : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // The page says of each dose how it stands, and of a medication what HealthLog knows.
    void theMedicationPageNamesDosesAndSupply()
    {
        Page page(Noon);
        QVERIFY(page.view);
        QTRY_COMPARE(page.asked.size(), 3);
        const auto *outside = page.view->findChild<QQuickItem *>(QStringLiteral("outside"));
        QVERIFY(outside);
        QVERIFY(!outside->isVisible());
        page.answerTwo();
        // The daily plan does not have it: the page says so.
        QVERIFY(outside->isVisible());
        QVERIFY(outside->property("text").toString().contains(QLatin1String("Weekly")));

        QStringList rows;
        for (QQuickItem *i : itemsBelow(page.view.get())) {
            const QByteArray type(i->metaObject()->className());
            if (type.startsWith("KantePill")) {
                rows << i->property("text").toString();
            } else if (type.startsWith("KanteListRow")) {
                rows << i->property("text").toString() + QLatin1String(" | ") + i->property("subtitle").toString();
            }
        }
        rows.sort();
        QCOMPARE(rows, QStringList({QStringLiteral("Ramipril | 5 mg"), QStringLiteral("Ramipril | 5 mg"),
                                    QStringLiteral("Ramipril · 5 mg | next: today %1 · Supply for 4 days, running low").arg(QLocale().toString(Noon.time(), QLocale::ShortFormat)),
                                    QStringLiteral("Weekly | next: today %1").arg(QLocale().toString(Noon.time(), QLocale::ShortFormat)), QStringLiteral("due"), QStringLiteral("missed")}));
    }

    // Tapped, the missed one asks when it was taken; the Back key closes that first.
    void aDoseIsRecordedInItsForm()
    {
        Page page(Noon);
        QVERIFY(page.view);
        QTRY_COMPARE(page.asked.size(), 3);
        page.answerTwo();

        QMetaObject::invokeMethod(firstBelow(page.view.get(), "KanteListRow"), "clicked");
        QVERIFY(firstBelow(page.view.get(), "DoseForm"));
        QVariant handled;
        QMetaObject::invokeMethod(page.view.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(handled.toBool());
        QMetaObject::invokeMethod(firstBelow(page.view.get(), "KanteListRow"), "clicked");
        // The clock moves on and the rows are made anew: the time chosen stays.
        const auto time = [&] { return firstBelow(firstBelow(page.view.get(), "DoseForm"), "KanteTimeField"); };
        time()->setProperty("hour", 7);
        QMetaObject::invokeMethod(time(), "timeEdited", Q_ARG(int, 7), Q_ARG(int, 15));
        Q_EMIT page.medications.changed();
        QVERIFY(time());
        QCOMPARE(time()->property("hour").toInt(), 7);
        QCOMPARE(time()->property("minute").toInt(), 15);
        QQuickItem *button = firstBelow(firstBelow(page.view.get(), "DoseForm"), "KanteButton");
        QVERIFY(button);
        QMetaObject::invokeMethod(button, "clicked");
        QCOMPARE(page.outbox.items().size(), 1);
        QVERIFY(!firstBelow(page.view.get(), "DoseForm"));
        QCOMPARE(page.medications.today().value(0).toMap().value(QStringLiteral("state")).toInt(), int(kladde::DoseState::Taken));

        // Taken by its button while its form is open: the Back key has nothing left to close.
        QMetaObject::invokeMethod(rowAt(page.view.get(), "12"), "clicked");
        QVERIFY(firstBelow(page.view.get(), "DoseForm"));
        page.medications.take(QStringLiteral("a"), kladde::utc(Noon));
        QVERIFY(!firstBelow(page.view.get(), "DoseForm"));
        QMetaObject::invokeMethod(page.view.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(!handled.toBool());
    }

    // A dose as needed has no row of its own: its medication's opens the form.
    void aMedicationAsNeededIsRecorded()
    {
        Page page(QDateTime(QDate(2001, 3, 5), QTime(9, 58)));
        QVERIFY(page.view);
        QTRY_COMPARE(page.asked.size(), 3);
        page.answerList({QJsonObject{{QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("name"), QStringLiteral("Ibuprofen")},
                                     {QStringLiteral("asNeeded"), true}, {QStringLiteral("intakeActionable"), true}}});

        QMetaObject::invokeMethod(firstBelow(page.view.get(), "KanteListRow"), "clicked");
        QQuickItem *form = firstBelow(page.view.get(), "DoseForm");
        QVERIFY(form);
        QMetaObject::invokeMethod(firstBelow(form, "KanteTimeField"), "timeEdited", Q_ARG(int, 10), Q_ARG(int, 0));
        const auto when = [form] { return form->property("when").toString(); };
        QVERIFY2(when().startsWith(QStringLiteral("yesterday")), qPrintable(when()));

        // The clock goes past the time chosen.
        page.now = page.now.addSecs(180);
        Q_EMIT page.medications.ticked();
        QVERIFY2(when().startsWith(QStringLiteral("today")), qPrintable(when()));
        QMetaObject::invokeMethod(firstBelow(form, "KanteButton"), "clicked");
        QCOMPARE(page.outbox.items().size(), 1);
    }
};

QTEST_MAIN(TestMedicineView)
#include "test_medicineview.moc"
