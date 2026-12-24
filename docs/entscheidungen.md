# Entscheidungen

Warum Kladde so arbeitet, wie es arbeitet. Anforderungen: [lastenheft.md](lastenheft.md), Aufbau:
`ARCHITECTURE.md`. Offene Arbeit steht in den Issues auf Gitea, Projekt „Lastenheft“.

## Abgleich im Hintergrund

- **Kotlin-Modul `android/sync`** (lesen, abbilden, Warteschlange, Upload per WorkManager): Den
  Qt-Kern ohne Oberfläche im Worker zu laden, braucht eine eigene QCoreApplication neben der der
  App und ist ohne Gerät nicht prüfbar. Kotlin und C++ prüfen gegen dieselbe Fixture
  (`tests/fixtures/pebble-day.expected.json`).
- **Er lädt mit der Sitzung der App hoch**, ohne eigenes Mess-Token (Eigentümer, 1.11.2026;
  HealthLog legt Mess-Tokens nur im Browser an). Das Token-Paar hält `TokenVault` mit einer Sperre:
  App und Job verbrauchen das Refresh-Token nie doppelt. Die Werte der Uhr stehen darum als
  `APPLE_HEALTH` da.

## Welche App zählt (Eigentümer, 1.11.2026)

Kladde liest jede Art, die HealthLog speichern kann, von jeder App.

- Doppelte über Health Connects App-Reihenfolge: Tagessummen (Schritte, Strecke, aktive
  Kalorien, Stockwerke) und die 10-Minuten-Blöcke der Herzfrequenz rechnet Health Connect
  selbst (`aggregateGroupByPeriod` / `…ByDuration`, beachtet die Reihenfolge in den
  Health-Connect-Einstellungen). Schlaf und Training: bei Überschneidung gewinnt die App, die
  in Kladde je Art vorne steht (Training: Freeletics, Pebble-App, Google Fit; Schlaf:
  Pebble-App, Sleep as Android, Google Fit). Einzelwerte (Gewicht, Blutdruck …) kommen von
  jeder App; messen zwei Apps dasselbe, gewinnt auch hier die vordere (LF-15, unten).
- Rücklesen wie eingestellt (30 Tage); davor deckt der Import des Owners ab.

```
Changes-API (alle Apps) ─▶ geänderte Tage ─▶ aggregate je Tag/10 min ─▶ Tagessummen, Puls
                        └▶ Sitzungen (Schlaf, Training) ─▶ Überschneidung nach App-Wahl
                        └▶ Einzelwerte ─▶ dieselbe Messung zweier Apps nach App-Wahl ───▶ Mapper
Mapper ─▶ /api/measurements/batch   |   Training ─▶ /api/workouts/batch (dieselbe Warteschlange)
```

## Löschen und Korrigieren (LF-12)

Der Abgleich bleibt auf dem bisherigen Weg (`/api/measurements/batch`, `/api/workouts/batch`). Was
Kladde dort über `by-external-ids` löscht, darf wiederkommen, auch zur selben Zeit mit neuer Id
(`reconcile-external-measurement.ts`). Zwei Grenzen:

- **Dieselbe Id zu einer Zeit, die schon ein anderer gelöschter Wert hatte:** Der Server legt den
  anderen still und weist dessen Id danach ab (`deleted_in_healthlog`). Darum bekommt eine
  Korrektur immer eine neue Id.
- **Zusammengefasste Werte:** Atemfrequenz wird nach rund zwei Tagen zum Tagesmittel, SpO₂
  nach 90 Tagen zum Stundenmittel; die Originale sind dann weg. Kladde korrigiert sie nicht
  (`folded_window`).

Wie `Revisions.kt` vorgeht:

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
  aus einer anderen Quelle). Später gelieferter Puls, Schritte, Strecke und Energie gelten
  darum nicht als Korrektur.
- Hat ein Training keine aktive Energie, geht die gesamte mit (freiwillige Berechtigung).
  Sie ist um den Grundumsatz der Trainingszeit zu hoch. Einträge, die über das Training
  hinausreichen, zählen nicht: Sie können den ganzen Tag enthalten. Ohne die Berechtigung für
  aktive Kalorien geht auch die gesamte nicht: Kladde wüsste nicht, ob es bessere gibt.
  Kladde nennt den Wert „Energie“; HealthLog zeigt ihn als aktive Energie.
- Der Verlauf des Pulses geht mit, höchstens 600 Werte und 20 Trainings je Anfrage: Eine
  Anfrage wartet verschlüsselt in einer Zeile der Datenbank, und Android liest keine über
  2 MB. Einem Training ohne Verlauf fügt HealthLog ihn
  beim erneuten Lesen des Rückblicks hinzu; einen vorhandenen ersetzt es nie.

Nach einer neuen Anmeldung weiß das Telefon nichts vom Gesendeten (`Held.kt`; Eigentümer,
24.12.2026):

- Vor jedem Lesen des ganzen Rückblicks fragt es HealthLog nach den eigenen Einträgen
  (`GET /api/measurements`, `GET /api/workouts`). Ohne Antwort liest es nicht weiter.
- **Bei einer Abweichung gilt die spätere Änderung:** `updatedAt` gegen die Änderungszeit in
  Health Connect. Geht eine Uhr falsch, kann die falsche gewinnen.
- Was HealthLog schon hat, geht nicht noch einmal hinaus: Es würde eine dort berichtigte
  Uhrzeit zurücksetzen.
- Trainings kann in HealthLog niemand ändern; weichen Zeit oder Sportart ab, gilt das Telefon.
  Pausen und Titel nennt die Liste nicht. Sind Trainings in HealthLog ausgeschaltet, entfällt
  der Vergleich.
- Gelöschtes nennt HealthLog nicht. Ein Wert, den Kladde berichtigt hat und der danach in
  HealthLog gelöscht wurde, kommt nach einer neuen Anmeldung darum wieder.

## Doppelte Einzelwerte und späte Nächte (LF-15)

- App-Reihenfolge auch für Einzelwerte; das Verdrängte wird gelöscht und ersetzt, und
  kommt wieder, wenn der vorrangige Wert geht. Ebenso bei Nächten und Trainings.
- Dieselbe Messung: gleiche Art, zwei Apps, höchstens eine Minute auseinander.
- Zwei Werte einer App zur selben Zeit: der zuletzt geschriebene; HealthLog hat dort nur
  für einen Platz.
- Prüfsummen in `sent` mit geheimem Schlüssel, damit niemand den Wert errät (NF-02).

## Warteschlange für Eingaben (LF-25)

- Gesendet wird, solange Kladde läuft: sofort, dann nach 30 s bis 15 min und beim Öffnen.
- Nur HealthLogs eigenes Nein lehnt ab; Anmeldeseite eines WLAN, Proxy oder 5xx: warten.
- Eine gezählte Packung gilt zehn Minuten: HealthLog zieht selbst Dosen ab, danach fragt Kladde vor dem
  Senden nach.
- Einträge gehören zum Konto, in dem sie eingegeben wurden, und gehen nie an ein anderes: gesendet
  wird erst, wenn der Server in diesem Start gesagt hat, wer angemeldet ist.
- Jede Warteschlange hat ihren eigenen Schlüssel, keiner wird überschrieben. Gibt der
  Schlüsselbund ihn nicht her, bleibt die Datei liegen und wird bei jedem Start neu versucht.
- Abmelden löscht sie, nach Rückfrage (NF-02).

## Zwischenspeicher (LF-26)

- Jeder Wechsel der Anmeldung löscht ihn.
- `/api/sync/changes` fragt Kladde nicht: Es nennt nur Einzelwerte, die Startseite zeigt
  Zusammenfassungen.
- Mittel und Spanne im Verlauf zählen Wartendes erst mit HealthLogs Antwort.

## Einträge von Hand (LF-33, LF-60)

- Gesendet und gemerkt wird, wie HealthLog speichert; angezeigt in der Einheit des Kontos.
- Den Wert eines verbundenen Dienstes (z. B. Withings) behält HealthLog; Zeit und Notiz gehen.
- Blutdruck vom Telefon steht ohne Puls da und behält seine Zeit: HealthLog trennt den Puls des
  Messgeräts dort nicht von der übrigen Herzfrequenz.

## Medikamente (LF-50, LF-51; Eigentümer, 23.12.2026)

- HealthLog rechnet Fälligkeit, Treue und Reichweite aus; Kladde zeigt sie und rechnet keinen Plan
  nach.
- „Heute“ ist HealthLogs Tagesplan: Medikamente im Abstand zur letzten Einnahme und Dosen, die mehr
  als zwei Tage überfällig sind, stehen nur in der Liste; ein Satz nennt sie.
- Zu welcher Dosis eine berichtigte Zeit gehört, weiß nur HealthLog. Bis zur Antwort steht jede, zu
  der sie gehören kann, auf „wird berichtigt“.

## Verschoben: Quelle `HEALTH_CONNECT` (LF-17, LF-18)

Eigentümer, 22.12.2026: erst, wenn HealthLogs Eingang Korrekturen richtig annimmt. In 1.50.2 sperrt
ein gelöschter Wert seinen Zeitpunkt (`@@unique` zählt gelöschte Zeilen mit): Ein neuer mit anderer
Id wird verworfen (`same_instant_exists`), dieselbe Id auch (`deleted_in_healthlog`). Eine geänderte
Nacht behält weggefallene Phasen.

Beim Wiederaufnehmen zu lösen, Einzelheiten in PR 48, Runden 3 und 4:

- **Stichtag:** HealthLog wählt je Tag eine Quelle und stellt „Apple Health“ vor `HEALTH_CONNECT`;
  einen Tag dürfen nicht beide füllen. Schlaf wechselt mittags.
- **Stichtag behalten** über Abmelden und Neuinstallation. Der älteste `HEALTH_CONNECT`-Wert taugt
  nicht: Datei-Import und HealthLog Sync schreiben dieselbe Quelle.
- **Korrekturen über den Stichtag hinweg** und das Löschen von Tagessummen und Puls.
- **Kopplung:** Das Konto muss zur Anmeldung passen (`deviceId` in `/api/auth/me/devices`); ein 401
  des neuen Wegs darf den alten nicht anhalten.
- **Testdaten:** Der Eingang nimmt nur UUIDs, `agent.md` und `REVIEW.md` verlangen `kladde-test-`.

## Veröffentlichung

Arbeits-Repo auf Gitea, öffentlicher Spiegel github.com/shrippen/Kladde. CI nur auf GitHub,
Status `github / test` zurück nach Gitea (`agent.md`). Release-APK nur über GitHub Actions
(`release.yml`, Ablauf in `RELEASE.md`). Landing Page https://shrippen.github.io/Kladde/ (GitHub
Pages, `main`, `/docs`). Lizenz GPL-3.0-or-later (wie die Pebble-App).
