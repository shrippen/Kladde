# Plan

Stand: 22. Dezember 2026. Anforderungen: [lastenheft.md](lastenheft.md), Quellen:
[referenzen.md](referenzen.md).

## Aufbau

```
core/      C++ (nur Qt Core + Network): Austauschformat, Abbildung auf HealthLog, Batches, Client
tools/     kladde-push (Export -> HealthLog, ohne App), sync-kante.sh
app/       Kirigami-App mit Kante (Android und Plasma Mobile)
android/   (Phase 1) Kotlin: Health-Connect-Leser, WorkManager, Berechtigungen
spikes/    Wegwerf-Code für Phase 0 (hc-probe)
```

Das Austauschformat (`core/hcjson.h`) nutzen `kladde-push` und später der Adapter für den
Pebble-Daemon. Auf Android bildet `android/sync` selbst ab (Entscheidung unten); gleich
bleibt die Abbildung über die gemeinsame Fixture.

## Phase 0: Machbarkeit

- [x] HealthLog-API gelesen: `POST /api/measurements/batch` mit HealthKit-Bezeichnern,
      `measurements:write`-Token als Brücke (Quelle `EXTERNAL`).
- [x] Offizielle Pebble-App gelesen (GPL-3.0): schreibt Steps, HeartRate, Sleep, Exercise.
- [x] Kern: Abbildung (Tagessummen, 10-Minuten-Herzfrequenz, Schlafphasen), Batches mit
      Idempotency-Key, Client, Tests.
- [x] `kladde-push`: Export nach HealthLog vom Desktop.
- [x] App-Gerüst mit Kante, Screenshot ohne Display für die CI.
- [x] `spikes/hc-probe`: zählt je Typ und App, exportiert JSON.
- [ ] Probe auf dem Telefon: Was schreibt die Pebble wirklich (coredevices/mobileapp#469)?
- [x] Upload mit `kladde-push` nach hl.arianw.de mit synthetischen Daten vom März 2001:
      10 eingefügt, beim zweiten Lauf 0 neu (5 Duplikate, 5 überschrieben). Zeitzone: das
      Mess-Token erreicht `/api/auth/me` nicht, `kladde-push` nimmt die des Rechners.
- [ ] Der erste echte Upload.
- [ ] Echten Export (gekürzt, anonymisiert) als zweite Fixture.
- [x] Entscheidung Hintergrund-Sync: Kotlin-Modul `android/sync` (lesen, abbilden, Warteschlange,
      Upload per WorkManager). Den Qt-Kern ohne Oberfläche im Worker zu laden, braucht eine
      eigene QCoreApplication neben der der App und ist ohne Gerät nicht prüfbar. Kotlin und
      C++ bilden gleich ab: beide prüfen gegen `tests/fixtures/pebble-day.expected.json`.
- [x] Upstream-PR für eine Quelle `HEALTH_CONNECT`: entfällt. HealthLog hat sie seit 1.50 mit
      eigenem Eingang (`/api/health-connect/*`); Umstellung: LF-17, LF-18.
- [ ] Issue bei MBombeck/HealthLog (v1.46.2): `readActivityDayKeys` (`summary-reads.ts`) fragt je
      Tag `user_id` + `measured_at` ab; Postgres wählte `measurements_live_covering_idx`
      (`user_id, type, measured_at`) und las für jeden der 365 Tage den ganzen Index des Nutzers.
      Mit aufgeblähter Tabelle (85 000 Zeilen, 12 GB) lief `/api/dashboard/summary` in den
      60-s-Timeout (HTTP 500), ausgelöst nach dem ersten Upload von Kladde (1.11.2026).
      `VACUUM FULL measurements` behob es (82 MB, 2,4 ms). Text vorher freigeben.

## Phase 1: Android (Muss und Soll, LF-01 … LF-33)

Aufbau nach der iOS-App ([ios-aufbau.md](ios-aufbau.md)).

- [x] `android/sync`: Health Connect mit Changes-Token, ganze Tage für Summen und Blöcke,
      Warteschlange in SQLite (Cursor in derselben Transaktion), Upload mit Backoff, 422 je
      Eintrag, Token im Android Keystore, WorkManager, Statusdaten (LF-10 … LF-24).
- [x] Qt für Android bauen (Vorlage Plasmai, `scripts/build-android.sh`), JNI zu `KladdeSync`
      (`app/syncbridge_android.cpp`); Debug-APK `de.arianw.kladde.dev` aus der CI.
- [ ] APK auf dem Telefon: Anmeldung (SSO geht), Health-Connect-Rechte, Sync.
- [x] SSO-Anmeldung (OIDC) wie die iOS-App: Browser mit PKCE, Rücksprung über
      `healthlog://oidc-callback`, Code gegen Tokens (Android).
- [x] Der Sync lädt mit der Sitzung der App hoch, ohne eigenes Mess-Token (Owner, 1.11.2026;
      HealthLog legt Mess-Tokens nur im Browser an). Das Token-Paar hält `TokenVault` in
      `android/sync` (Keystore, eine Sperre: App und Job verbrauchen das Refresh-Token nie
      doppelt). Folge bis zum Upstream-PR: die Werte der Uhr stehen als `APPLE_HEALTH` da.
- [x] Einrichtung: Server prüfen, Anmeldung mit Passwort und zweitem Faktor; Refresh-Token im
      Schlüsselbund (QtKeychain), Erneuerung einzeln und mit Rotation.
- [x] Vault (Review #6): Aufrufe der App in einer eigenen Warteschlange abseits des UI-Threads,
      ein verspätet zurückgegebenes Refresh-Token ersetzt nie das lebende, Widerruf beim Server,
      zu dem das Token gehört.
- [ ] Web-Login mit PKCE für Passwort und Passkey (`healthlog://login-callback`), SSO unter
      Linux, Health-Connect-Rechte im Ablauf.
- [x] Start (Kacheln mit letzten 7 Tagen), Erfassen (Gewicht, Blutdruck mit Puls, Puls,
      Körperfett, Stimmung; Bereiche geprüft), Verlauf (Woche bis Jahr, Achse, Kennzahlen),
      Mehr (Sync-Status, Konto). Deutsch und Englisch.
- [x] Demo-Modus mit Studio-Weber-Gesundheitsdaten (`demo/start.sh`, `demo/shots.json`), ein
      Test hält die Demo aus normalen Builds.
- [ ] Android-Schlüsselspeicher für das Refresh-Token: QtKeychain (Android Keystore) ist im
      APK, auf dem Telefon ungeprüft.

## 0.2: Alles aus Health Connect (Owner, 1.11.2026)

Kladde liest jede Art, die HealthLog speichern kann, von jeder App (z. B. Training aus
Freeletics), nicht nur von der Pebble-App. Entscheidungen des Owners:

- Doppelte über Health Connects App-Reihenfolge: Tagessummen (Schritte, Strecke, aktive
  Kalorien, Stockwerke) und die 10-Minuten-Blöcke der Herzfrequenz rechnet Health Connect
  selbst (`aggregateGroupByPeriod` / `…ByDuration`, beachtet die Reihenfolge in den
  Health-Connect-Einstellungen). Schlaf und Training: bei Überschneidung gewinnt die App, die
  in Kladde je Art vorne steht (Training: Freeletics, Pebble-App, Google Fit; Schlaf:
  Pebble-App, Sleep as Android, Google Fit). Einzelwerte (Gewicht, Blutdruck …) von
  jeder App.
- Rücklesen wie eingestellt (30 Tage); davor deckt der Import des Owners ab.

```
Changes-API (alle Apps) ─▶ geänderte Tage ─▶ aggregate je Tag/10 min ─▶ Tagessummen, Puls
                        └▶ Sitzungen (Schlaf, Training) ─▶ Überschneidung nach App-Wahl
                        └▶ Einzelwerte ─────────────────────────────────────────────────▶ Mapper
Mapper ─▶ /api/measurements/batch   |   Training ─▶ /api/workouts/batch (dieselbe Warteschlange)
```

- [x] Probe: welche App schreibt was (alle Typen, 30 Tage), vor allem Freeletics.
- [x] Tagessummen (Schritte, Strecke, aktive Kalorien, Stockwerke) und Puls über `aggregate` /
      `aggregateGroupByDuration` von allen Apps statt Summe der Pebble-Datensätze.
- [x] Einzelwerte: Gewicht, Körperfett, Magermasse, Blutdruck, Blutzucker, SpO₂, HRV,
      Atemfrequenz, VO₂max, Körpertemperatur, Ruhepuls von jeder App (`ReadingSource`, eigener
      Cursor, nur erlaubte Arten; Ids und Einheiten wie HealthLogs `apple-health-mapping.ts`).
- [x] Schlaf aller Apps, Überschneidung nach App-Reihenfolge (`SleepSource`, eigener Cursor,
      gesendet 4 h nach dem Ende; Auswahl mit Training gemeinsam in `Sessions.select`).
- [x] Training → `/api/workouts/batch` (Sportart, Pause, Puls, Schritte, Strecke), eigener
      Changes-Token, Batches mit Ziel in derselben Warteschlange (`WorkoutSource`, `WorkoutMapper`).
- [ ] Training: Energie (braucht `READ_*_CALORIES_BURNED`), gelöschte Sitzungen.
- [x] Berechtigungen je Art (Pflicht und optional, „Weitere Arten erlauben“).
- [x] App-Reihenfolge für Schlaf und Training unter „Mehr“ änderbar (`AppOrder`; gezeigt nur
      Apps, die die Art im Rücklesefenster geschrieben haben; gilt für Sitzungen, die danach
      beginnen, frühere behalten ihren Gewinner: `Ranking`).
- [ ] Status je Art.
- [ ] Umstellung der Tagessummen mit 0.4 entfernen, wenn kein Nutzer mehr 0.1/0.2 hat
      (`MIGRATION_FIRST`, MAPPING-Abfrage in `read`, `migrate`).
- [ ] C++-Abbildung (`core/mapper.cpp`) und Fixture nachziehen; Lastenheft LF-14/LF-15.

## 0.3: Fundament (Lastenheft Stufe 1)

Was hier und in „0.2“ oben noch offen ist und unten nicht vorkommt, bleibt offen.

### Umstellung auf `HEALTH_CONNECT` (LF-17, LF-18)

HealthLog wählt je Tag eine Quelle und stellt „Apple Health“ vor `HEALTH_CONNECT`
(`source-priority.ts`). Ein Tag, den beide füllen, zeigte also die alte, halbe Summe. Darum teilt
ein Stichtag die Daten: der Tag nach der Kopplung, 0 Uhr am Telefon.

```
                      Stichtag (Tag nach der ersten Kopplung)
 Summen, Puls,  alter Weg ──┤                    /api/measurements/batch
 Einzelwerte                ├─────────▶ neuer    /api/health-connect/batch
 Training       alter Weg ────── bis 1.51 ──┤    /api/workouts/batch, danach neu
 Schlaf         alter Weg ────── bis HealthLog geänderte Nächte ersetzt ──┤
```

- Tagessummen und Puls nach ihrem Tag, Einzelwerte nach ihrer Zeit. Der alte Weg schickt auch
  späte Änderungen an Tagen vor dem Stichtag.
- Der Stichtag gilt je Server und Konto und wird nie verschoben, auch nicht durch Abmelden oder
  neue Kopplung. Er liegt darum nicht in `kladde-sync.db`, die das Abmelden löscht. Nach einer
  Neuinstallation liest Kladde ihn aus dem ältesten Wert mit Quelle `HEALTH_CONNECT` auf dem
  Server, bevor der erste Lauf etwas sendet.
- Ist das Telefon nicht mehr gekoppelt, warten die Daten ab dem Stichtag; sie gehen nie ersatzweise
  über den alten Weg.
- Training und Schlaf bekommen später je einen eigenen Stichtag. Woran Kladde die Trainingsdetails
  erkennt (`capabilities` in `state`), steht erst mit 1.51 fest. Schlaf wechselt um 12 Uhr mittags,
  damit keine Nacht geteilt wird.
- Der neue Eingang will Rohwerte: Puls als Serie, nur älter als 90 Tage je Stunde; Schlaf als
  Sitzung mit Phasen; Tagessummen wie bisher von Health Connect gerechnet.
- Die Auswahl zwischen Apps bleibt in Kladde. Der Server verwirft gleiche Werte nur, wenn sie aus
  einer anderen *Quelle* kommen, nicht aus zwei Apps in Health Connect.

### Schritte, je ein PR

1. [ ] **Server verstehen** (LF-06, LF-07): Version, Fähigkeiten und Module in `core/`, ein Objekt
       in `app/`, Anzeige unter „Mehr“; Prüfung der Antworten gegen den OpenAPI-Vertrag (NF-07).
2. [ ] **Kopplung** (LF-17): Link `healthlog-sync://pair` öffnet Kladde, Geräte-Token im
       `TokenVault`, Zustand und Trennen unter „Mehr“, Hinweis, solange die Kopplung fehlt.
       Angenommen nur, wenn Server und Konto zur Anmeldung passen: Die `deviceId` aus der Antwort
       steht in `/api/auth/me/devices`, sonst verwirft Kladde das Token.
       Ist HealthLog Sync auch installiert, fragt Android, welche App öffnet.
3. [ ] **Neuer Eingang** (LF-17, LF-20 bis LF-23): eigenes Ziel in der Warteschlange, Grenzen und
       gewünschte Arten aus `state`, Ergebnis je Eintrag. Je Weg eine eigene Reihenfolge: Ein
       401 des neuen hält den alten nicht auf. Beide Warteschlangen verschlüsselt (NF-02; heute Klartext), Wartendes wird
       übernommen. Noch ohne Umstellung.
4. [ ] **Stichtag** (LF-18): beide Wege teilen nach Tag; Tests für den Tag davor und danach,
       Zeitumstellung, Abmelden und neu anmelden, Neuinstallation, neue Kopplung, widerrufenes Token.
5. [ ] **Löschen und Korrigieren** (LF-12): Kladde merkt sich je Datensatz, was gesendet ist.
       Ein ganz gelöschter Tag verschwindet, ein Tag ohne Uhr wird nicht mit 0 überschrieben.

       | Art | Weg | Korrektur |
       |---|---|---|
       | Einzelwert, nur der Wert | neu | mit derselben Id erneut senden |
       | Einzelwert, die Zeit | neu | alte Id löschen, danach mit neuer Id senden (UUID aus Datensatz und Fassung) |
       | Schlaf, Training, Einzelwerte vor dem Stichtag | alt | `by-external-ids` löschen, danach erneut senden |

       Löschen und Senden sind zwei Stapel nacheinander: In einem schreibt der Server zuerst und
       löscht dann. Eine gelöschte Id nimmt er nicht wieder an (`deleted_in_healthlog`).
       Geänderte Nächte scheitern am neuen Eingang auch mit neuer Id: Eine gelöschte Phase sperrt
       eine neue mit gleichem Ende und gleicher Art (`@@unique` in `schema.prisma`).
6. [ ] **Keine doppelten Einzelwerte, spät gelieferte Nächte** (LF-15): App-Reihenfolge auch für
       Einzelwerte; die verdrängte Nacht wird gelöscht und ersetzt.
7. [ ] **Warteschlange für Eingaben** (LF-25): in `core/`, verschlüsselt, mit
       `Idempotency-Key`; Wartendes sichtbar, Abgelehntes mit Grund.
8. [ ] **Zwischenspeicher** (LF-26, LF-27): Startseite und Verläufe mit Stand; Abgleich über
       `/api/sync/changes`; Abmelden löscht alles außer dem Stichtag.
9. [ ] **Einträge ansehen, ändern, löschen, zurückholen** (LF-60) und **alle Arten von Hand** (LF-33).
10. [ ] **Einrichtung und Status** (LF-04, LF-05, LF-24): Assistent, Anmeldung über die Seite des
        Servers, Status je Art. LF-Nummern in Code-Kommentaren berichtigen.
11. [ ] **Abnahme** 1 bis 4 auf dem Telefon, Demo-Welt, Screenshots, Release.

Reihenfolge: 1 zuerst; 2 → 3 → 4 → 5 → 6 und 7 → 8 → 9 sind unabhängige Stränge.
`ARCHITECTURE.md` ändert der PR, der den Baustein bringt: 3 und 7 fügen je einen hinzu.

**Nur auf deinem Telefon oder deiner Instanz prüfbar:** Kopplung, echte Health-Connect-Daten,
Hintergrundlauf. Vor Schritt 4 läuft der Weg einmal mit synthetischen Daten vom März 2001 gegen
`hl.arianw.de`. Der neue Eingang nimmt nur UUIDs; dafür braucht `agent.md` neben `kladde-test-` feste
Test-UUIDs (Bestätigung des Eigentümers).

**Issues bei HealthLog, Text vorher freigeben:** Kopplung mit nur einem Gerät (anklickbarer
Link); geänderte Nächte am Eingang für Health Connect.

## 0.4 bis 1.0

Umfang: Lastenheft, Abschnitte 4 und 7. Jede Stufe bekommt ihren Plan, wenn sie beginnt. Vorab:

- **0.4:** Probe auf dem Telefon: exakte Wecker im Ruhezustand und nach Neustart.
- **0.5:** Hypnogramm und Wertering zuerst in Kante. Satzsammlung für Notfall und Krise vor dem Coach.
- **1.0:** Linux-Paket für aarch64, SSO unter Linux.
- **Danach:** Daemon aus libpebble3 (Vorlage Rockpool, Lizenz klären) mit BlueZ und D-Bus, eigenes
  Repo; in Kladde eine Datenquelle, die ihn liest (LF-16).

## Veröffentlichung

Arbeits-Repo auf Gitea, öffentlicher Spiegel github.com/shrippen/Kladde. CI nur auf GitHub,
Status `github / test` zurück nach Gitea (`agent.md`). Release-APK nur über GitHub Actions
(`release.yml`, Ablauf in `RELEASE.md`). Landing Page https://shrippen.github.io/Kladde/ (GitHub
Pages, `main`, `/docs`). Lizenz GPL-3.0-or-later (wie die Pebble-App).

- [x] 0.1.0: CHANGELOG, `release.yml`, Landing Page, README
