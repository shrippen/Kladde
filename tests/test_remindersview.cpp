#include "homepage.h"

#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

// The reminders on Home with their real C++ objects.
class TestRemindersView : public QObject
{
    Q_OBJECT

    QTemporaryDir m_settings;

private Q_SLOTS:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName(QStringLiteral("kladde-test"));
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_settings.path());
    }

    // LF-40: a reminder is answered in its row; one for a value leads to its form.
    void homeNamesTheRemindersDue()
    {
        const QDateTime noon(QDate(2001, 3, 5), QTime(12, 0));
        const auto reminder = [&noon](const char *id, const QJsonValue &type) {
            return QJsonObject{{QStringLiteral("id"), QLatin1String(id)}, {QStringLiteral("label"), QLatin1String(id)}, {QStringLiteral("measurementType"), type},
                               {QStringLiteral("nextDueAt"), kladde::utc(noon.addSecs(-3600))}, {QStringLiteral("enabled"), true}};
        };
        HomePage home({}, {reminder("a", QStringLiteral("WEIGHT")), reminder("b", {})});
        home.reminders.setClock([noon] { return noon; });
        QVERIFY(home.view);
        QTRY_COMPARE(home.reminders.due().size(), 2);
        QQuickItem *due = firstBelow(home.view.get(), "DueList");
        QTRY_VERIFY(due->property("visible").toBool());
        const auto row = [due](int i) {
            QList<QQuickItem *> rows = itemsBelow(due);
            rows.removeIf([](QQuickItem *item) { return !QByteArray(item->metaObject()->className()).startsWith("ReminderRow"); });
            return rows.value(i);
        };
        const auto below = [](QQuickItem *in, const char *name) { return in->findChild<QObject *>(QLatin1String(name)); };

        QSignalSpy enter(home.view.get(), SIGNAL(enter(int)));
        QVERIFY(row(0) && row(1));
        QMetaObject::invokeMethod(below(row(0), "answer"), "clicked");
        QCOMPARE(enter.value(0).value(0).toInt(), int(kladde::EntryKind::Weight));

        // The other answers open below the row; Back closes them.
        QVERIFY(!row(0)->property("open").toBool());
        QMetaObject::invokeMethod(row(0), "toggled");
        QVERIFY(row(0)->property("open").toBool() && !row(1)->property("open").toBool());
        QVariant closed;
        QMetaObject::invokeMethod(home.view.get(), "back", Q_RETURN_ARG(QVariant, closed));
        QVERIFY(closed.toBool());
        QVERIFY(!row(0)->property("open").toBool());

        QMetaObject::invokeMethod(below(row(1), "answer"), "clicked");
        QCOMPARE(home.outbox.items().value(0).calls.value(0).path, QStringLiteral("/api/measurement-reminders/b/complete"));
        QCOMPARE(home.reminders.due().size(), 1);
    }
};

QTEST_MAIN(TestRemindersView)
#include "test_remindersview.moc"
