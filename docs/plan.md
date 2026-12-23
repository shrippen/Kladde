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
- [x] Web-Login mit PKCE für Passwort und Passkey (`healthlog://login-callback`, Android).
- [ ] Browser-Anmeldung unter Linux, Health-Connect-Rechte im Ablauf.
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
- [x] Training: Energie aus den aktiven Kalorien der eigenen App (`READ_ACTIVE_CALORIES_BURNED`,
      freiwillig); nur Gesamtkalorien: bleibt leer.
- [x] Berechtigungen je Art (Pflicht und optional, „Weitere Arten erlauben“).
- [x] App-Reihenfolge für Schlaf und Training unter „Mehr“ änderbar (`AppOrder`; gezeigt nur
      Apps, die die Art im Rücklesefenster geschrieben haben; gilt für Sitzungen, die danach
      beginnen, frühere behalten ihren Gewinner: `Ranking`).
- [x] Status je Art.
- [x] Benachrichtigung, wenn der Abgleich stillsteht (LF-81, `StallNotice`): drei Tage ohne
      vollständigen Abgleich oder beendete Sitzung.
- [ ] Umstellung der Tagessummen mit 0.4 entfernen, wenn kein Nutzer mehr 0.1/0.2 hat
      (`MIGRATION_FIRST`, MAPPING-Abfrage in `read`, `migrate`).
- [ ] C++-Abbildung (`core/mapper.cpp`) und Fixture nachziehen; Lastenheft LF-14/LF-15.

## 0.3: Fundament (Lastenheft Stufe 1)

Was hier und in „0.2“ oben noch offen ist und unten nicht vorkommt, bleibt offen.

Der Abgleich bleibt auf dem bisherigen Weg (`/api/measurements/batch`, `/api/workouts/batch`). Was
Kladde dort über `by-external-ids` löscht, darf wiederkommen, auch zur selben Zeit mit neuer Id
(`reconcile-external-measurement.ts`). Zwei Grenzen:

- **Dieselbe Id zu einer Zeit, die schon ein anderer gelöschter Wert hatte:** Der Server legt den
  anderen still und weist dessen Id danach ab (`deleted_in_healthlog`). Darum bekommt eine
  Korrektur immer eine neue Id.
- **Zusammengefasste Werte:** Atemfrequenz wird nach rund zwei Tagen zum Tagesmittel, SpO₂
  nach 90 Tagen zum Stundenmittel; die Originale sind dann weg. Kladde korrigiert sie nicht
  (`folded_window`).

### Schritte, je ein PR

1. [x] **Server verstehen** (LF-06, LF-07): Version und Module in `core/api`, ein Objekt in `app/`
       (`Modules`), beides unter „Mehr“; Aufrufe und Felder in `tests/contract.yaml`, geprüft gegen
       den OpenAPI-Vertrag (NF-07). Fähigkeiten (`features`) liest die erste Funktion, die eine
       neuere Version braucht.
       - [x] Vertragsprüfung in die CI (vom Eigentümer bestätigt, 22.12.2026).
2. [x] **Vorhandene Warteschlange verschlüsseln** (NF-02): Der Inhalt wartender Pakete in
       `kladde-sync.db` ist verschlüsselt, der Schlüssel liegt im Android Keystore. Wartendes wird
       übernommen; geht der Schlüssel verloren, liest der nächste Lauf neu.
3. [x] **Löschen und Korrigieren** (LF-12, `Revisions.kt`):
       - Einzelwerte und Schlaf: alte Id löschen, danach den neuen Stand unter neuer Id senden
         (Datensatz und Prüfsumme des Inhalts). Tagessummen und Puls-Blöcke überschreiben unter
         derselben Id; Trainings löschen und mit derselben Id neu senden.
       - Die Id folgt aus dem Inhalt: Derselbe Stand hat immer dieselbe Id. So trifft keine Id auf
         den Platz eines anderen Werts, und eine selbst gelöschte wird nie abgewiesen.
       - Ein ganz gelöschter Tag verschwindet; ein Tag ohne Uhr wird nicht mit 0 überschrieben.
       - Gesendete Ids stehen in der Tabelle `sent`; nach dem Update von 0.2 füllt sie ein erneutes
         Lesen des Rückblicks.
       - **Aus bloßem Fehlen wird nie gelöscht:** Auf einem neuen Telefon oder ohne Berechtigung
         fehlt alles. Gründe sind nur: von Health Connect als gelöscht gemeldet, durch eine neue
         Fassung ersetzt, durch eine vorrangige App verdrängt.
       - Ändern sich die erlaubten Arten oder wird alles neu gelesen, kommen zuerst die Änderungen
         zum alten Lesestand, dann der neue.
       - Ein Server vor 1.50 bekommt nichts; Gelesenes wartet auf dem Telefon.
       - Ein korrigiertes Training verliert, was in HealthLog daran hängt (Strecke, Pulsverlauf
         aus einer FIT-Datei). Später gelieferter Puls, Schritte, Strecke und Energie gelten
         darum nicht als Korrektur.
       - [ ] Stand vom Server lesen (`externalId` in `/api/measurements`), wo das Telefon ihn nicht
             kennt: nach neuer Anmeldung und für Nächte aus der Zeit vor 0.3.
4. [x] **Keine doppelten Einzelwerte, spät gelieferte Nächte** (LF-15, `Readings.kt`, `Sessions.kt`):
       - App-Reihenfolge auch für Einzelwerte; das Verdrängte wird gelöscht und ersetzt, und
         kommt wieder, wenn der vorrangige Wert geht. Ebenso bei Nächten und Trainings.
       - Dieselbe Messung: gleiche Art, zwei Apps, höchstens eine Minute auseinander.
       - Zwei Werte einer App zur selben Zeit: der zuletzt geschriebene; HealthLog hat dort nur
         für einen Platz.
       - Prüfsummen in `sent` mit geheimem Schlüssel, damit niemand den Wert errät (NF-02).
5. [x] **Warteschlange für Eingaben** (LF-25, `core/outbox`): verschlüsselt (`core/seal`, Schlüssel
       im Schlüsselbund), mit `Idempotency-Key`; Wartendes und Abgelehntes mit Grund unter „Erfassen“.
       - Gesendet wird, solange Kladde läuft: sofort, dann nach 30 s bis 15 min und beim Öffnen.
       - Nur HealthLogs eigenes Nein lehnt ab; Anmeldeseite eines WLAN, Proxy oder 5xx: warten.
       - Einträge gehören zum Konto, in dem sie eingegeben wurden, und gehen nie an ein anderes: gesendet
         wird erst, wenn der Server in diesem Start gesagt hat, wer angemeldet ist.
       - Jede Warteschlange hat ihren eigenen Schlüssel, keiner wird überschrieben. Gibt der
         Schlüsselbund ihn nicht her, bleibt die Datei liegen und wird bei jedem Start neu versucht.
       - Abmelden löscht sie, nach Rückfrage (NF-02).
       - Offen: Ging eine Antwort verloren, löscht „Zurücknehmen“ nicht in HealthLog (Schritt 7);
         Wartendes schon in Startseite und Verlauf (Schritt 6).
6. [ ] **Zwischenspeicher** (LF-26, LF-27):
       - [x] HealthLogs letzte Antworten verschlüsselt (`core/cache`): Startseite, gesehene Verläufe,
             Module und Anordnung stehen beim Start sofort da, ohne Netz mit Stand. Jeder Wechsel der
             Anmeldung löscht sie.
       - [x] Änderungen von anderswo beim Öffnen: Startseite, Anordnung, Module und Verlauf fragen neu.
             `/api/sync/changes` braucht es dafür nicht; es nennt nur Einzelwerte, die Startseite
             zeigt Zusammenfassungen.
       - [ ] Beim Hintergrundlauf (LF-27): `android/sync` liest sie nicht; der Stand ohne Netz ist
             der vom letzten Öffnen.
       - [x] Wartendes steht schon in Startseite („wartet“) und Verlauf (Linie; Mittel und Spanne
             zählen es erst mit HealthLogs Antwort) und bleibt bis dahin auch nach dem Senden stehen.
7. [ ] **Von Hand** (LF-33, LF-60):
       - [x] Alle Arten, die HealthLogs Formular annimmt (`core/api`, eine Tabelle), zuletzt genutzte
             zuerst. Blutzucker mit Kontext.
       - [x] In der Einheit des Kontos (`core/units`): Erfassen, Einträge, Startseite und Verlauf in
             kg oder lb, cm oder in, °C oder °F, mg/dL oder mmol/L. Gesendet und gemerkt wird, wie
             HealthLog speichert. Den Blutzucker im Verlauf liefert es schon umgerechnet.
       - [x] Einträge ansehen, ändern, löschen, zurückholen, auch die von Uhr und Waage. Den Wert
             eines verbundenen Dienstes (z. B. Withings) behält HealthLog; Zeit und Notiz gehen.
             Blutdruck vom Telefon steht ohne Puls da und behält seine Zeit: HealthLog trennt den
             Puls des Messgeräts dort nicht von der übrigen Herzfrequenz.
       - [ ] Schlaf: HealthLog listet nur ganze Nächte, keine einzelnen Einträge.
8. [x] **Einrichtung und Status** (LF-04, LF-05, LF-24): Assistent, Anmeldung über die Seite des
       Servers, Status je Art. LF-Nummern in Code-Kommentaren berichtigen.
9. [ ] **Abnahme** 1 bis 4 auf dem Telefon, Demo-Welt, Screenshots, Release; README und
       Landing Page nennen HealthLog 1.50 statt 1.46.

### Bento (E8)

Gebaut wird, wofür es Daten gibt; der Rest kommt mit seiner Funktion.

- [x] Startseite: eine Kachel je Messgröße, vier Spalten auf dem Tablet.
- [ ] Kante: Kachel ohne Tippziel; `StatTile` und die Diagrammkachel im Verlauf bilden ihr Aussehen nach.
- [x] Kante: Größe wählen und ausblenden beim Anordnen.
- [ ] Kante: Blutdruck als Spannen mit Zielband.
- [x] Startseite anordnen (LF-41): Reihenfolge und Auswahl gemeinsam mit der Web-App, Größe je Gerät.
- [x] Verlauf einer Messgröße, Mehr und die Auswahl unter „Erfassen“; die Formulare bleiben.
- [ ] Verlauf: Übersicht mit einer Kachel „Letzte 30 Tage“ je Messgröße; braucht je eine Abfrage,
  darum nach dem Zwischenspeicher (Schritt 6).
- Mit der Funktion: „Steht an“ und Medizin (0.4); Schlaf mit Hypnogramm (0.5, zuerst in Kante);
  Wasser mit einem Tipp (0.6); „Kein Netz, Stand …“ (Schritt 6).

Reihenfolge: 1 zuerst; 2 → 3 → 4 und 5 → 6 → 7 sind unabhängige Stränge.
`ARCHITECTURE.md` ändert der PR, der den Baustein bringt (5).

**Nur auf dem Telefon prüfbar:** echte Health-Connect-Daten, Hintergrundlauf.

## Verschoben: Quelle `HEALTH_CONNECT` (LF-17, LF-18)

Eigentümer, 22.12.2026: erst, wenn HealthLogs Eingang Korrekturen richtig annimmt. In 1.50.2 sperrt
ein gelöschter Wert seinen Zeitpunkt (`@@unique` zählt gelöschte Zeilen mit): Ein neuer mit anderer
Id wird verworfen (`same_instant_exists`), dieselbe Id auch (`deleted_in_healthlog`). Eine geänderte
Nacht behält weggefallene Phasen.

- [ ] Issue bei HealthLog (Text vorher freigeben): Korrekturen am Eingang; Kopplung mit nur einem
      Gerät (anklickbarer Link).

Beim Wiederaufnehmen zu lösen, Einzelheiten in PR 48, Runden 3 und 4:

- **Stichtag:** HealthLog wählt je Tag eine Quelle und stellt „Apple Health“ vor `HEALTH_CONNECT`;
  einen Tag dürfen nicht beide füllen. Schlaf wechselt mittags.
- **Stichtag behalten** über Abmelden und Neuinstallation. Der älteste `HEALTH_CONNECT`-Wert taugt
  nicht: Datei-Import und HealthLog Sync schreiben dieselbe Quelle.
- **Korrekturen über den Stichtag hinweg** und das Löschen von Tagessummen und Puls.
- **Kopplung:** Das Konto muss zur Anmeldung passen (`deviceId` in `/api/auth/me/devices`); ein 401
  des neuen Wegs darf den alten nicht anhalten.
- **Testdaten:** Der Eingang nimmt nur UUIDs, `agent.md` und `REVIEW.md` verlangen `kladde-test-`.

## 0.4: Medikamente (Lastenheft Stufe 2)

HealthLog rechnet Fälligkeit, Treue und Reichweite aus; Kladde zeigt sie und rechnet keinen Plan
nach. Je Punkt ein PR.

1. [x] **Lesen** (LF-50, LF-26): Seite „Medikamente“ mit den Dosen von heute und der Liste, auch
       ohne Netz (`core/medication`, `app/medications`). Der Tab fehlt, wenn das Modul aus ist.
       „Heute“ ist HealthLogs Tagesplan: Medikamente im Abstand zur letzten Einnahme und Dosen,
       die mehr als zwei Tage überfällig sind, stehen nur in der Liste; ein Satz nennt sie (Eigentümer, 23.12.2026).
2. [ ] **Eintragen** (LF-51), über die Warteschlange (`core/outbox`):
       - [x] genommen, ausgelassen, bei Bedarf, auch zu einer früheren Uhrzeit.
       - [x] Zeitpunkt einer Einnahme ändern, die HealthLog schon hat, oder sie löschen (`app/takes`).
       - [ ] Verschieben: kommt mit den Erinnerungen (6). HealthLog verschiebt nicht die Dosis,
             sondern alle Erinnerungen des Medikaments.
       - [ ] Menge einer Einnahme: HealthLog nimmt sie über diese API nicht an.
3. [x] **„Steht an“** auf der Startseite (LF-40), zuerst mit Dosen (`DueList.qml`).
4. [x] **Demo-Welt:** Medikamente für Mara (Repo `shrippen.github.io`, `health.medication`).
5. [ ] **Probe auf dem Telefon:** exakte Wecker im Ruhezustand und nach Neustart.
6. [ ] **Erinnern** (LF-52, LF-53, LF-81), nach der Probe.
7. [ ] **Anlegen und ändern** (LF-54), **Vorrat** (LF-55), **Kalender** (LF-56).

## 0.5 bis 1.0

Umfang: Lastenheft, Abschnitte 4 und 7. Jede Stufe bekommt ihren Plan, wenn sie beginnt. Vorab:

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
