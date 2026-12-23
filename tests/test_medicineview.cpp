#include "homepage.h"

#include <QTest>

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

// The page Medication with its real C++ objects, the server held back by the test.
class TestMedicineView : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // The page says of each dose how it stands, and of a medication what HealthLog knows.
    void theMedicationPageNamesDosesAndSupply()
    {
        MemorySecretStore secrets;
        Session session(&secrets);
        QMap<QString, Session::Callback> asked;
        session.setTransport([&asked](const QByteArray &, const QString &path, const QByteArray &, Session::Callback done) { asked[path] = done; });
        kladde::Cache cache(&session, &secrets, {});
        Modules modules(&session, &cache);
        kladde::Outbox outbox(&session, &secrets, {});
        Medications medications(&session, &cache, &modules, &outbox);
        const QDateTime noon(QDate(2001, 3, 5), QTime(12, 0));
        medications.setClock([noon] { return noon; });

        qmlRegisterUncreatableMetaObject(kladde::staticMetaObject, "Kladde.Core", 1, 0, "EntryKind", QStringLiteral("test"));
        QQmlEngine engine;
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("medications"), &medications);
        const std::unique_ptr<QQuickItem> view(made(engine, "MedicineView.qml"));
        QVERIFY(view);

        medications.reload();
        QTRY_COMPARE(asked.size(), 3);
        const auto dose = [](const QDateTime &at, const char *state) {
            return QJsonObject{{QStringLiteral("slotInstant"), kladde::utc(at)}, {QStringLiteral("state"), QLatin1String(state)}};
        };
        asked.value(QStringLiteral("/api/medications/resolved-slots"))(answered({{QStringLiteral("medications"), QJsonArray{QJsonObject{
            {QStringLiteral("medicationId"), QStringLiteral("a")},
            {QStringLiteral("slots"), QJsonArray{dose(noon.addSecs(-4 * 3600), "missed"), dose(noon, "due")}}}}}}));
        ApiReply list;
        list.status = 200;
        list.root = {{QStringLiteral("data"), QJsonArray{QJsonObject{
            {QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("name"), QStringLiteral("Ramipril")}, {QStringLiteral("dose"), QStringLiteral("5 mg")},
            {QStringLiteral("runwayDays"), 4}, {QStringLiteral("lowStockTriggerDays"), 7}}}}};
        asked.value(QStringLiteral("/api/medications"))(list);

        QStringList rows;
        for (QQuickItem *i : itemsBelow(view.get())) {
            const QByteArray type(i->metaObject()->className());
            if (type.startsWith("KantePill")) {
                rows << i->property("text").toString();
            } else if (type.startsWith("KanteListRow")) {
                rows << i->property("text").toString() + QLatin1String(" | ") + i->property("subtitle").toString();
            }
        }
        rows.sort();
        QCOMPARE(rows, QStringList({QStringLiteral("Ramipril | 5 mg"), QStringLiteral("Ramipril | 5 mg"),
                                    QStringLiteral("Ramipril · 5 mg | next: today %1 · Supply for 4 days, running low").arg(QLocale().toString(noon.time(), QLocale::ShortFormat)), QStringLiteral("due"), QStringLiteral("missed")}));

        // Tapped, the missed one asks when it was taken; the Back key closes that first.
        QMetaObject::invokeMethod(firstBelow(view.get(), "KanteListRow"), "clicked");
        QVERIFY(firstBelow(view.get(), "DoseForm"));
        QVariant handled;
        QMetaObject::invokeMethod(view.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(handled.toBool());
        QMetaObject::invokeMethod(firstBelow(view.get(), "KanteListRow"), "clicked");
        // The clock moves on and the rows are made anew: the time chosen stays.
        const auto time = [&] { return firstBelow(firstBelow(view.get(), "DoseForm"), "KanteTimeField"); };
        time()->setProperty("hour", 7);
        QMetaObject::invokeMethod(time(), "timeEdited", Q_ARG(int, 7), Q_ARG(int, 15));
        Q_EMIT medications.changed();
        QVERIFY(time());
        QCOMPARE(time()->property("hour").toInt(), 7);
        QCOMPARE(time()->property("minute").toInt(), 15);
        QQuickItem *button = firstBelow(firstBelow(view.get(), "DoseForm"), "KanteButton");
        QVERIFY(button);
        QMetaObject::invokeMethod(button, "clicked");
        QCOMPARE(outbox.items().size(), 1);
        QVERIFY(!firstBelow(view.get(), "DoseForm"));
        QCOMPARE(medications.today().value(0).toMap().value(QStringLiteral("state")).toInt(), int(kladde::DoseState::Taken));

        // Taken by its button while its form is open: the Back key has nothing left to close.
        QMetaObject::invokeMethod(rowAt(view.get(), "12"), "clicked");
        QVERIFY(firstBelow(view.get(), "DoseForm"));
        medications.take(QStringLiteral("a"), kladde::utc(noon));
        QVERIFY(!firstBelow(view.get(), "DoseForm"));
        QMetaObject::invokeMethod(view.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(!handled.toBool());
    }

    // A dose as needed has no row of its own: its medication's opens the form.
    void aMedicationAsNeededIsRecorded()
    {
        MemorySecretStore secrets;
        Session session(&secrets);
        QMap<QString, Session::Callback> asked;
        session.setTransport([&asked](const QByteArray &, const QString &path, const QByteArray &, Session::Callback done) { asked[path] = done; });
        kladde::Cache cache(&session, &secrets, {});
        Modules modules(&session, &cache);
        kladde::Outbox outbox(&session, &secrets, {});
        Medications medications(&session, &cache, &modules, &outbox);
        QDateTime now(QDate(2001, 3, 5), QTime(9, 58));
        medications.setClock([&now] { return now; });
        QQmlEngine engine;
        engine.addImportPath(QStringLiteral(KLADDE_QML));
        engine.rootContext()->setContextProperty(QStringLiteral("medications"), &medications);
        const std::unique_ptr<QQuickItem> view(made(engine, "MedicineView.qml"));
        QVERIFY(view);
        medications.reload();
        QTRY_COMPARE(asked.size(), 3);
        ApiReply list;
        list.status = 200;
        list.root = {{QStringLiteral("data"), QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("name"), QStringLiteral("Ibuprofen")},
            {QStringLiteral("asNeeded"), true}, {QStringLiteral("intakeActionable"), true}}}}};
        asked.value(QStringLiteral("/api/medications"))(list);

        QMetaObject::invokeMethod(firstBelow(view.get(), "KanteListRow"), "clicked");
        QQuickItem *form = firstBelow(view.get(), "DoseForm");
        QVERIFY(form);
        QMetaObject::invokeMethod(firstBelow(form, "KanteTimeField"), "timeEdited", Q_ARG(int, 10), Q_ARG(int, 0));
        const auto when = [form] { return form->property("when").toString(); };
        QVERIFY2(when().startsWith(QStringLiteral("yesterday")), qPrintable(when()));

        // The clock goes past the time chosen.
        now = now.addSecs(180);
        Q_EMIT medications.ticked();
        QVERIFY2(when().startsWith(QStringLiteral("today")), qPrintable(when()));
        QMetaObject::invokeMethod(firstBelow(form, "KanteButton"), "clicked");
        QCOMPARE(outbox.items().size(), 1);
    }

    // LF-40: home lists what is due or was missed, and says when it cannot know.
    void homeNamesTheDosesDue()
    {
        HomePage home;
        const QDateTime noon(QDate(2001, 3, 5), QTime(12, 0));
        home.medications.setClock([noon] { return noon; });
        QVERIFY(home.view);
        QTRY_COMPARE(home.doses.size(), 3);
        QQuickItem *due = firstBelow(home.view.get(), "DueList");
        QVERIFY(!due->property("visible").toBool());

        ApiReply list = answered({});
        list.root = {{QStringLiteral("data"), QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("a")}, {QStringLiteral("name"), QStringLiteral("Ramipril")}}}}};
        home.doses.value(QStringLiteral("/api/medications"))(list);
        const auto dose = [](const QDateTime &at, const char *state) {
            return QJsonObject{{QStringLiteral("slotInstant"), kladde::utc(at)}, {QStringLiteral("state"), QLatin1String(state)}};
        };
        home.doses.value(QStringLiteral("/api/medications/resolved-slots"))(answered({{QStringLiteral("medications"), QJsonArray{QJsonObject{
            {QStringLiteral("medicationId"), QStringLiteral("a")},
            {QStringLiteral("slots"), QJsonArray{dose(noon.addSecs(-5 * 3600), "taken"), dose(noon.addSecs(-4 * 3600), "missed"), dose(noon, "due"),
                                                  dose(noon.addSecs(3600), "upcoming")}}}}}}));
        QVERIFY(!due->property("unsure").toBool());
        home.doses.value(QStringLiteral("/api/medications/compliance"))(ApiReply());
        QVERIFY(due->property("unsure").toBool());
        QCOMPARE(home.medications.due().size(), 2);
        QVERIFY(rowAt(due, "08"));

        QMetaObject::invokeMethod(rowAt(due, "12"), "clicked");
        QVERIFY(firstBelow(due, "DoseForm"));
        QVariant handled;
        QMetaObject::invokeMethod(home.view.get(), "back", Q_RETURN_ARG(QVariant, handled));
        QVERIFY(handled.toBool());
        QVERIFY(!firstBelow(due, "DoseForm"));
    }
};

QTEST_MAIN(TestMedicineView)
#include "test_medicineview.moc"
