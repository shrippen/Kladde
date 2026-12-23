#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>

#include <limits>
#include <optional>

// The background sync as the app sees it (Lastenheft LF-10 … LF-24). On Android it drives
// the Kotlin module `android/sync` (KladdeSync) through JNI: Health Connect, WorkManager,
// the queue and the token in the Android Keystore all live there, so the sync runs without
// the app. Everywhere else there is no Health Connect: `available` is false and `reason`
// says why (Plasma Mobile gets its own source, phase 3).
class SyncBridge : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QString reason READ reason CONSTANT)
    Q_PROPERTY(bool configured READ configured NOTIFY changed)
    Q_PROPERTY(bool permitted READ permitted NOTIFY changed)
    // Permitted, and every optional kind (weight, trainings …) allowed too.
    Q_PROPERTY(bool complete READ complete NOTIFY changed)
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(QDateTime lastRun READ lastRun NOTIFY changed)
    Q_PROPERTY(QDateTime lastSuccess READ lastSuccess NOTIFY changed)
    Q_PROPERTY(QString lastError READ lastError NOTIFY changed)
    Q_PROPERTY(int uploaded READ uploaded NOTIFY changed)
    Q_PROPERTY(int pending READ pending NOTIFY changed)
    Q_PROPERTY(QStringList silentKinds READ silentKinds NOTIFY changed)
    // What the sync has of each kind, each {kind, lastSeen, waiting, error, silent}: the time of
    // its newest value, how many wait, what went wrong with it alone (LF-24).
    Q_PROPERTY(QVariantList kinds READ kinds NOTIFY changed)
    // Android lets Kladde show notifications.
    Q_PROPERTY(bool notifies READ notifies NOTIFY changed)
    Q_PROPERTY(int intervalMinutes READ intervalMinutes WRITE setIntervalMinutes NOTIFY changed)
    Q_PROPERTY(int backfillDays READ backfillDays WRITE setBackfillDays NOTIFY changed)
    // The bounds of the two settings above, as KladdeSync holds them; unbounded without it.
    Q_PROPERTY(int intervalMin READ intervalMin CONSTANT)
    Q_PROPERTY(int intervalMax READ intervalMax CONSTANT)
    Q_PROPERTY(int intervalStep READ intervalStep CONSTANT)
    Q_PROPERTY(int backfillMin READ backfillMin CONSTANT)
    Q_PROPERTY(int backfillMax READ backfillMax CONSTANT)
    // The apps that wrote sleep, trainings or single readings lately, in the user's order, each {app, label}:
    // where two apps saw the same night or training, the first one's goes to HealthLog.
    Q_PROPERTY(QVariantList sleepApps READ sleepApps NOTIFY appsChanged)
    Q_PROPERTY(QVariantList workoutApps READ workoutApps NOTIFY appsChanged)
    Q_PROPERTY(QVariantList readingApps READ readingApps NOTIFY appsChanged)
public:
    // The kinds two apps may both write (KladdeSync's Ranked).
    enum class Ranked { Sleep, Workouts, Readings };
    Q_ENUM(Ranked)

    // How configure treats what an earlier session left (queue, cursor, status).
    enum class Start {
        Resume, // the same session again (a restart)
        Fresh,  // a new sign-in: maybe another account or server, drop it
    };

    // Whether refresh() could read the queue; it may be locked by a run. Then `pending` says nothing.
    enum class Queue { Read, Unreadable };
    Q_ENUM(Queue)

    explicit SyncBridge(QObject *parent = nullptr);

    bool available() const;
    QString reason() const;
    bool configured() const { return m_configured; }
    bool permitted() const { return m_permitted; }
    bool complete() const { return m_complete; }
    // A sync is under way or about to start; the status follows it until it ends.
    bool running() const { return m_running; }
    QDateTime lastRun() const { return m_lastRun; }
    QDateTime lastSuccess() const { return m_lastSuccess; }
    QString lastError() const { return m_lastError; }
    int uploaded() const { return m_uploaded; }
    int pending() const { return m_pending; }
    QStringList silentKinds() const { return m_silent; }
    QVariantList kinds() const { return m_kinds; }
    bool notifies() const { return m_notifies; }
    int intervalMinutes() const { return m_interval; }
    void setIntervalMinutes(int minutes);
    int backfillDays() const { return m_backfill; }
    void setBackfillDays(int days);
    int intervalMin() const { return m_intervalLimits.min; }
    int intervalMax() const { return m_intervalLimits.max; }
    int intervalStep() const { return m_intervalLimits.step; }
    int backfillMin() const { return m_backfillLimits.min; }
    int backfillMax() const { return m_backfillLimits.max; }
    QVariantList sleepApps() const { return m_apps.value(Ranked::Sleep); }
    QVariantList workoutApps() const { return m_apps.value(Ranked::Workouts); }
    QVariantList readingApps() const { return m_apps.value(Ranked::Readings); }

    // Where the session lives and the device it was signed in from; the background sync
    // uploads with the session the vault keeps (SessionVault).
    void configure(const QString &server, const QString &deviceId, Start start);
    // Stop the background work and drop its queue (sign-out); the session ends the vault.
    Q_INVOKABLE void forget();

    Q_INVOKABLE void requestPermissions();
    Q_INVOKABLE void requestNotifications();
    // How far to read back, chosen after the sign-in: a run since may have read the days set
    // before, so the next one reads everything again.
    Q_INVOKABLE void readBack(int days);
    Q_INVOKABLE void syncNow();
    // Read the backfill window again (after a wrong time zone, a new phone …).
    Q_INVOKABLE void resync();
    // Read the status the background work left (on showing the page).
    Q_INVOKABLE void refresh();
    // Read which apps wrote what may count twice (asks Health Connect, on showing the order).
    Q_INVOKABLE void loadApps();
    // Move the app at `from` to `to` in the kind's order; the next run picks by it.
    Q_INVOKABLE void moveApp(Ranked kind, int from, int to);

#ifdef KLADDE_DEMO
    // The demo build shows the Android status from the demo world.
    // `apps` as KladdeSync's appsJson, `settings` as its limitsJson with a "value" per setting.
    void showDemo(const QDateTime &lastRun, const QDateTime &lastSuccess, int uploaded, int pending, const QByteArray &apps,
                  const QByteArray &settings);
#endif

Q_SIGNALS:
    void changed();
    // refresh() is through: what is shown now is as fresh as it gets.
    void refreshed(SyncBridge::Queue queue);
    void appsChanged();

private:
    struct Limits {
        int min = 0;
        int max = std::numeric_limits<int>::max();
        int step = 1;
    };

    // Platform side (syncbridge_android.cpp, syncbridge_none.cpp).
    void platformInit();
    void storeInterval();
    void storeBackfill();
    void readAgain();
    void startSync();
    // Takes KladdeSync's statusJson and permissionsJson (see there).
    void applyStatus(const QByteArray &status, const QByteArray &permissions);
    void applyKinds(const QJsonArray &kinds);
    void storeOrder(Ranked kind, const QStringList &apps);
    // The kind's name in KladdeSync (Ranked.key): "sleep", "workouts", "readings".
    static QString keyOf(Ranked kind);
    // Takes KladdeSync's appsJson (see there).
    void applyApps(const QByteArray &apps);
    // Takes KladdeSync's limitsJson (see there).
    void applyLimits(const QByteArray &limits);

    bool m_demo = false;
    bool m_configured = false;
    bool m_permitted = false;
    bool m_complete = false;
    bool m_running = false;
    QDateTime m_lastRun;
    QDateTime m_lastSuccess;
    QString m_lastError;
    int m_uploaded = 0;
    int m_pending = 0;
    QStringList m_silent;
    QVariantList m_kinds;
    bool m_notifies = false;
    QHash<Ranked, QVariantList> m_apps;
    // The read permissions granted at the last refresh, none before the first; a new one
    // may bring new apps.
    std::optional<QStringList> m_granted;
    Limits m_intervalLimits;
    Limits m_backfillLimits;
    // The settings come from the platform side; 0 without a sync.
    int m_interval = 0;
    int m_backfill = 0;
    // Asks again while a sync runs (applyStatus).
    QTimer m_watch;
    // Reads everything again once the days stand still (readBack).
    QTimer m_again;
};
