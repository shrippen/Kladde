# Changelog

The release notes of Kladde, newest first. Each section is the text of the release on Gitea and
GitHub and of its entry in `#changes` on the landing page (`docs/index.html`).

## [Unreleased]

### English

Kladde now says when the sync stands still, and says it in plain words.

#### New
- A notification when no sync has fully succeeded for more than three days, or when HealthLog ended your session. Once per stall, without values on the lock screen, and it can be switched off in Android. It needs the permission for notifications; without it Kladde stays quiet.
- A page for medication: today's doses and how they stand, every medication with its next and last dose, how much of the plan was taken over 7 and 30 days, and the supply. A medication taken some days after the last dose, or a dose more than two days late, is in the list only, with a line when it is due; such doses are still recorded in HealthLog. It works without a connection and is there while the module is on in HealthLog.
- Say of a dose that you took or skipped it, now or at an earlier time, and record medication taken as needed. It counts at once and goes to HealthLog as soon as there is a connection.
- See what is recorded of a medication, dose by dose, and correct when you took one or remove it.
- Add a medication: every day, on certain weekdays, some days after the last dose, in weeks with and without, or as needed.
- Change a medication: its name and dose and when it is taken, pause it and let it go on, or set its last day.
- Keep the supply of a medication: add a pack, count what is left in one, or delete it. HealthLog takes every dose off and says how long it lasts.
- Note side effects of a medication: what you noticed, how strong and when.
- See the doses of a medication on a calendar: taken, late, skipped or missed, a month at a time.
- Home lists the doses that are due, late or missed; a tap records them there.
- Below them stand the measurements and check-ups HealthLog says are due. Enter the value, or mark one done, put it off or skip it, right in its row.
- Mood has a history: tapping its tile on Home opens it.
- The history shows the last 24 hours and everything there is, by the month when that is long, beside week, month, half a year and year. Steps, sleep and mood come by the day and start at a week.
- The history draws the target ranges and limits HealthLog gives for a value as dashed lines.
- Your trainings: a button on History lists them, a calendar shows them by month, and one shows its figures, and, where HealthLog has a course of the pulse, a chart of it, open where nothing was measured for a while, and how long it was in which pulse zone. It is there while the module is on in HealthLog.
- Values stand in the units you chose in HealthLog: kg or lb, cm or in, km or mi, °C or °F, mg/dL or mmol/L. You type them in these units too.
- Workouts carry the active energy their own app wrote, if you allow active calories. Workouts already sent stay as they are.
- Where a workout has no active energy, its total energy goes instead, if you allow both active and total calories. That figure is too high by about what your body burns at rest in that time.
- Workouts carry the course of the pulse, so HealthLog can draw it and count the pulse zones. Workouts already sent get it as far back as Kladde reads when this version first runs.

#### Fixed
- The words in date and time fields are in the language of the app; some were always German, others always English.
- After you sign in again, Kladde first compares with HealthLog. What you corrected there stays, what changed later on the phone arrives, and nights and workouts another app delivered since no longer stand twice.
- A value, a mood, a pack or a side effect taken back after its answer from HealthLog got lost stayed there. Kladde now deletes it in HealthLog too, as soon as there is a connection.
- A value entered right after deleting a wrong one of the same minute could be deleted with it, when HealthLog's answer to the deletion got lost. It now waits until the deletion is through.
- Going back very quickly no longer leaves a page behind that kept it from opening again.
- On a wide screen the Back key closes the page beside; it did nothing there.
- Tapping Mood or BMI on Home opened the history of the value you had looked at last. Mood opens its own history now; BMI has none and opens nothing.
- Signing out dropped changes from Health Connect that were still waiting, without a word. Kladde now asks first and names their number.
- When HealthLog refuses a mood because its minute is taken, also by one you deleted, Kladde now says what to do.
- What went wrong in a sync is a sentence in your language that says what to do, no longer a raw English text with the server's name.

#### Improved
- The strengths of a side effect that are not chosen have an edge that can be seen in daylight.
- The limits of the sync settings are kept in one place. Sleep and workouts are read by shared code, and how each kind of value is translated on the phone is tested with values.

#### Note
- Your settings and waiting values carry over. The first sync after the update reads the days you set to look back once more.

### Deutsch

Kladde sagt jetzt Bescheid, wenn der Abgleich stillsteht, und zwar in verständlichen Worten.

#### Neu
- Eine Benachrichtigung, wenn seit mehr als drei Tagen kein Abgleich vollständig gelang oder HealthLog die Sitzung beendet hat. Einmal je Stillstand, ohne Werte auf dem Sperrbildschirm und in Android abschaltbar. Sie braucht die Berechtigung für Benachrichtigungen; ohne sie bleibt Kladde still.
- Eine Seite für Medikamente: die Dosen von heute und wie sie stehen, jedes Medikament mit nächster und letzter Einnahme, der Treue zum Plan über 7 und 30 Tage und dem Vorrat. Medikamente im Abstand zur letzten Einnahme und Dosen, die mehr als zwei Tage überfällig sind, stehen nur in der Liste, mit einem Satz, sobald sie fällig sind; solche Dosen trägst du weiter in HealthLog ein. Die Seite geht ohne Netz und ist da, solange das Modul in HealthLog an ist.
- Trage eine Dosis als genommen oder ausgelassen ein, jetzt oder zu einer früheren Uhrzeit, auch Medikamente bei Bedarf. Es zählt sofort und geht an HealthLog, sobald es eine Verbindung gibt.
- Sieh nach, was zu einem Medikament eingetragen ist, Dosis für Dosis, und berichtige die Zeit einer Einnahme oder lösche sie.
- Lege ein Medikament an: jeden Tag, an bestimmten Wochentagen, einige Tage nach der letzten Dosis, in Wochen mit und ohne oder bei Bedarf.
- Ändere ein Medikament: Name, Dosis und wann du es nimmst, pausiere es und setze es fort oder lege den letzten Tag fest.
- Führe den Vorrat eines Medikaments: Packung hinzufügen, Rest zählen oder Packung löschen. HealthLog zieht jede Dosis ab und sagt, wie lange er reicht.
- Halte Nebenwirkungen eines Medikaments fest: was, wie stark und wann.
- Sieh die Dosen eines Medikaments im Kalender: genommen, verspätet, ausgelassen oder verpasst, Monat für Monat.
- Die Startseite nennt unter „Steht an“ fällige, überfällige und verpasste Dosen; ein Tipp trägt sie dort ein.
- Darunter stehen die Messungen und Vorsorgen, die laut HealthLog fällig sind. Trage den Wert ein oder hake sie ab, verschiebe sie oder lass sie aus, direkt in der Zeile.
- Die Stimmung hat einen Verlauf: Ein Tipp auf ihre Kachel auf Start öffnet ihn.
- Der Verlauf zeigt auch die letzten 24 Stunden und alles, was es gibt, bei langer Zeit je Monat, neben Woche, Monat, halbem Jahr und Jahr. Schritte, Schlaf und Stimmung kommen je Tag und beginnen bei der Woche.
- Der Verlauf zeigt die Zielbereiche und Grenzen, die HealthLog zu einem Wert nennt, als gestrichelte Linien.
- Deine Trainings: Ein Knopf im Verlauf zeigt sie als Liste, ein Kalender je Monat, eines davon mit seinen Zahlen und, wo HealthLog einen Pulsverlauf hat, dessen Diagramm, offen, wo eine Weile nichts gemessen wurde, und der Zeit je Pulszone. Er ist da, solange das Modul in HealthLog an ist.
- Werte stehen in den Einheiten, die du in HealthLog gewählt hast: kg oder lb, cm oder in, km oder mi, °C oder °F, mg/dL oder mmol/L. So tippst du sie auch ein.
- Trainings bringen die aktive Energie mit, die ihre eigene App geschrieben hat, wenn du aktive Kalorien erlaubst. Schon gesendete Trainings bleiben, wie sie sind.
- Hat ein Training keine aktive Energie, geht seine Gesamtenergie mit, wenn du aktive und gesamte Kalorien erlaubst. Dieser Wert ist zu hoch, etwa um den Grundumsatz der Trainingszeit.
- Trainings bringen den Verlauf des Pulses mit; HealthLog zeichnet ihn und zählt die Pulszonen. Schon gesendete Trainings bekommen ihn beim ersten Abgleich dieser Fassung, so weit der Rückblick reicht.

#### Behoben
- Die Wörter in Datums- und Zeitfeldern stehen in der Sprache der App; manche waren immer deutsch, andere immer englisch.
- Nach einer neuen Anmeldung vergleicht Kladde zuerst mit HealthLog. Was du dort berichtigt hast, bleibt; was sich später auf dem Telefon geändert hat, kommt an; und Nächte und Trainings, die eine andere App inzwischen besser geliefert hat, stehen nicht mehr doppelt da.
- Ging HealthLogs Antwort auf einen Messwert, eine Stimmung, eine Packung oder eine Nebenwirkung verloren und nahmst du den Eintrag zurück, blieb er dort stehen. Jetzt löscht Kladde ihn auch in HealthLog, sobald eine Verbindung da ist.
- Ein Wert, der gleich nach dem Löschen eines falschen derselben Minute eingetragen wurde, konnte mit gelöscht werden, wenn HealthLogs Antwort auf das Löschen verloren ging. Er wartet jetzt, bis das Löschen durch ist.
- Sehr schnelles Zurück lässt keine Seite mehr liegen, die sich danach nicht wieder öffnen ließ.
- Auf einem breiten Bildschirm schließt die Zurück-Taste die Seite daneben; bisher tat sie dort nichts.
- Ein Tipp auf Stimmung oder BMI auf Start öffnete den Verlauf des zuletzt angesehenen Werts. Die Stimmung öffnet jetzt ihren eigenen; der BMI hat keinen und öffnet nichts.
- Beim Abmelden gingen wartende Änderungen aus Health Connect ohne ein Wort verloren. Kladde fragt jetzt vorher und nennt ihre Zahl.
- Was beim Abgleich schiefging, steht als Satz in deiner Sprache da und sagt, was zu tun ist, statt als roher englischer Text mit dem Namen des Servers.
- Lehnt HealthLog eine Stimmung ab, weil ihre Minute belegt ist, auch durch eine gelöschte, sagt Kladde jetzt, was zu tun ist.

#### Verbessert
- Bei der Stärke einer Nebenwirkung haben die nicht gewählten Felder einen Rand, der auch bei Tageslicht zu sehen ist.
- Die Grenzen der Sync-Einstellungen stehen an einer Stelle. Schlaf und Training liest gemeinsamer Code, und die Übersetzung jeder Art von Wert auf dem Telefon ist mit Werten getestet.

#### Hinweis
- Deine Einstellungen und wartende Werte bleiben erhalten. Der erste Abgleich nach dem Update liest die eingestellten Tage noch einmal.

## [0.2.2] — 2026-11-26

### English

A maintenance release: nothing changes in use. Inside, Kladde was tidied after a code audit, so later changes are less likely to break the sync.

#### Improved
- Paging through Health Connect's changes and records is one shared place for daily totals, readings, sleep and trainings instead of four copies, and each of them is now tested; a fix there reaches all four at once.
- The upload queue on the phone is now tested itself, not only a stand-in, so its order rules (strictly in turn, a replaced batch keeps its place) are checked where they run.
- Which direction of a value counts as good, and the blood pressure figures in the history, are worked out in one tested place.

#### Note
- From 0.2.1 your sync state carries over and the update reads nothing again. Coming from 0.2.0, Kladde sends the daily totals since 1 November 2025 once more, as described for 0.2.1.

[All changes](https://github.com/shrippen/Kladde/compare/v0.2.1...v0.2.2)

### Deutsch

Ein Wartungs-Release: Im Gebrauch ändert sich nichts. Innen wurde Kladde nach einem Code-Audit aufgeräumt, damit spätere Änderungen den Abgleich seltener brechen.

#### Verbessert
- Das Blättern durch Änderungen und Datensätze von Health Connect ist eine gemeinsame Stelle für Tagessummen, Einzelwerte, Schlaf und Training statt vier Kopien, und jede Art ist jetzt getestet; eine Korrektur dort wirkt auf alle vier zugleich.
- Die Warteschlange auf dem Telefon wird jetzt selbst getestet, nicht nur ein Ersatz; ihre Regeln (streng der Reihe nach, ein ersetzter Stapel behält seinen Platz) werden dort geprüft, wo sie laufen.
- Welche Richtung eines Werts als gut gilt und die Blutdruck-Kennzahlen im Verlauf werden an einer getesteten Stelle berechnet.

#### Hinweis
- Ab 0.2.1 bleibt der Stand des Abgleichs erhalten, und das Update liest nichts neu. Wer von 0.2.0 kommt, bei dem schickt Kladde die Tagessummen seit dem 1. November 2025 einmal neu, wie zu 0.2.1 beschrieben.

[Alle Änderungen](https://github.com/shrippen/Kladde/compare/v0.2.1...v0.2.2)

## [0.2.1] — 2026-11-26

### English

Daily totals now land on their own day in HealthLog. Up to now steps, distance, energy and floors showed one day late.

#### Fixed
- Steps, distance, active energy and floors showed in HealthLog on the following day: HealthLog dates a value by its end, and Kladde ended a day's total at the next midnight. They now start and end at the day's own midnight, as the HealthLog iPhone app sends them.
- The refresh icon when pulling down on Home was missing on the phone.

#### Note
- After the update Kladde sends the daily totals since 1 November 2025 once more, and HealthLog moves each to its day. Nothing to do; the first sync takes a little longer. No day is lost, and values from other apps stay as they are.

[All changes](https://github.com/shrippen/Kladde/compare/v0.2.0...v0.2.1)

### Deutsch

Tagessummen stehen in HealthLog jetzt an ihrem eigenen Tag. Bisher zeigten Schritte, Strecke, Energie und Stockwerke einen Tag zu spät.

#### Behoben
- Schritte, Strecke, aktive Energie und Stockwerke standen in HealthLog am Folgetag: HealthLog datiert einen Wert nach seinem Ende, und Kladde ließ die Summe eines Tages um Mitternacht danach enden. Jetzt beginnt und endet sie um Mitternacht des Tages selbst, so wie die iPhone-App von HealthLog sie schickt.
- Das Symbol zum Aktualisieren beim Herunterziehen auf „Start“ fehlte auf dem Telefon.

#### Hinweis
- Nach dem Update schickt Kladde die Tagessummen seit dem 1. November 2025 einmal neu, und HealthLog setzt jede an ihren Tag. Nichts zu tun; der erste Abgleich dauert etwas länger. Kein Tag geht verloren, Werte anderer Apps bleiben, wie sie sind.

[Alle Änderungen](https://github.com/shrippen/Kladde/compare/v0.2.0...v0.2.1)

## [0.2.0] — 2026-11-02

### English

Kladde now brings everything HealthLog can store from Health Connect, from every app: trainings, weight, blood pressure and more, sleep from any sleep app, and daily totals as Health Connect adds them up.

#### New
- Trainings from every app (Freeletics, the Pebble app, Google Fit …) with sport, time, pause, heart rate, steps and distance; the sections of one Freeletics training arrive as one.
- Readings from every app: weight, body fat, lean mass, blood pressure, blood glucose, oxygen saturation, heart rate variability, respiratory rate, VO₂ max, body temperature and resting heart rate.
- Sleep from every app. Where two apps saw the same night, the first in Kladde's order goes to HealthLog (Pebble app, Sleep as Android, Google Fit); a night goes four hours after it ended, so the watch's is in.
- App order for sleep and trainings under More: move an app up or down, the upper one wins where two saw the same night or training.
- Active energy and floors climbed as daily totals.

#### Improved
- Daily totals (steps, distance, energy, floors) and heart rate now come from every app, added up by Health Connect in the app order set there, so phone and watch never count twice.
- "Allow more kinds" on More asks for the new kinds; one left out does not stop the sync.

#### Note
- After the update tap "Allow more kinds" on More, so Kladde may read trainings, weight and the other new kinds. The first sync then reads 30 days again; daily totals are replaced, nothing counts twice.
- Daily totals count only the apps in Health Connect's priority list (Health Connect → Activity → Data sources and priority). If distance is missing, add the app that records it, for example Google Fit, and tap "Read everything again".
- A changed app order applies to nights and trainings that begin after the change; those sent before stay as they were.
- The energy of a training does not arrive yet.
- A reading written by two apps, for example the same weighing, arrives twice; readings have no app order yet.

[All changes](https://github.com/shrippen/Kladde/compare/v0.1.0...v0.2.0)

### Deutsch

Kladde bringt jetzt alles aus Health Connect, was HealthLog speichern kann, von jeder App: Training, Gewicht, Blutdruck und mehr, Schlaf aus jeder Schlaf-App und Tagessummen so, wie Health Connect sie zusammenzählt.

#### Neu
- Training von jeder App (Freeletics, Pebble-App, Google Fit …) mit Sportart, Zeit, Pause, Puls, Schritten und Strecke; die Abschnitte eines Freeletics-Trainings kommen als eines an.
- Einzelwerte von jeder App: Gewicht, Körperfett, Magermasse, Blutdruck, Blutzucker, Sauerstoffsättigung, Herzfrequenzvariabilität, Atemfrequenz, VO₂max, Körpertemperatur und Ruhepuls.
- Schlaf von jeder App. Sahen zwei Apps dieselbe Nacht, geht die erste in Kladdes Reihenfolge an HealthLog (Pebble-App, Sleep as Android, Google Fit); eine Nacht geht vier Stunden nach ihrem Ende raus, damit die der Uhr da ist.
- App-Reihenfolge für Schlaf und Training unter „Mehr“: eine App hoch- oder runterschieben, die obere gewinnt, wenn zwei dieselbe Nacht oder dasselbe Training sahen.
- Aktive Energie und Stockwerke als Tagessummen.

#### Verbessert
- Tagessummen (Schritte, Strecke, Energie, Stockwerke) und Puls kommen jetzt von jeder App, zusammengezählt von Health Connect in der dort eingestellten App-Reihenfolge, damit Telefon und Uhr nie doppelt zählen.
- „Weitere Arten erlauben“ unter „Mehr“ fragt nach den neuen Arten; eine nicht erlaubte hält den Abgleich nicht auf.

#### Hinweis
- Nach dem Update unter „Mehr“ auf „Weitere Arten erlauben“ tippen, damit Kladde Training, Gewicht und die anderen neuen Arten lesen darf. Der erste Abgleich liest dann 30 Tage neu; Tagessummen werden ersetzt, nichts zählt doppelt.
- Tagessummen zählen nur die Apps in Health Connects Prioritätsliste (Health Connect → Aktivität → Datenquellen und Priorität). Fehlt die Strecke, die App aufnehmen, die sie aufzeichnet, zum Beispiel Google Fit, und „Alles neu lesen“ tippen.
- Eine geänderte App-Reihenfolge gilt für Nächte und Trainings, die nach der Änderung beginnen; vorher gesendete bleiben, wie sie sind.
- Die Energie eines Trainings kommt noch nicht an.
- Einen Einzelwert, den zwei Apps schreiben, zum Beispiel dieselbe Wägung, bekommt HealthLog doppelt; für Einzelwerte gibt es noch keine App-Reihenfolge.

[Alle Änderungen](https://github.com/shrippen/Kladde/compare/v0.1.0...v0.2.0)

## [0.1.0] — 2026-11-01

### English

The first release: Kladde brings what your Pebble writes to Health Connect into your own HealthLog, in the background, and shows your values on the phone.

#### New
- Sign in to your HealthLog instance like the iOS app: the server is checked first, then password with a second factor (TOTP or recovery code) or single sign-on in the browser.
- Watch sync from Health Connect: steps as daily totals, distance, heart rate in 10-minute blocks, resting heart rate and sleep with its stages, only from the Pebble app, so nothing counts twice.
- Runs in the background (every 60 minutes, from 15 on), reads 30 days back on the first run and then only what changed; "Sync now" and "Read everything again" by hand.
- Nothing gets lost offline: what could not be sent waits in a queue and goes out later, in order and without duplicates.
- Status: last run, entries waiting, errors, and a warning when the watch has sent a kind of data for two days no more.
- Home with the latest value of each metric and its last seven days, History from a week to a year with scale and figures, Log for weight, blood pressure, pulse, body fat and mood.
- German and English.

#### Note
- Needs Android 14 or newer (Health Connect is part of the system) on a 64-bit ARM phone, and HealthLog 1.46 or newer.
- Your values show up in HealthLog with the source "Apple Health": HealthLog does not know Health Connect as a source yet.
- Kladde keeps only a renewable sign-in, encrypted with a key in the Android Keystore; the background sync uses the same sign-in, no extra token.
- Plasma Mobile and reading the watch directly come later.

[All changes](https://github.com/shrippen/Kladde/commits/v0.1.0)

### Deutsch

Das erste Release: Kladde bringt, was deine Pebble nach Health Connect schreibt, im Hintergrund in dein eigenes HealthLog und zeigt deine Werte auf dem Telefon.

#### Neu
- Anmelden an deiner HealthLog-Instanz wie mit der iOS-App: erst wird der Server geprüft, dann Passwort mit zweitem Faktor (TOTP oder Wiederherstellungscode) oder Single Sign-on im Browser.
- Abgleich der Uhr aus Health Connect: Schritte als Tagessummen, Strecke, Herzfrequenz in 10-Minuten-Blöcken, Ruhepuls und Schlaf mit seinen Phasen, nur aus der Pebble-App, damit nichts doppelt zählt.
- Läuft im Hintergrund (alle 60 Minuten, ab 15 möglich), liest beim ersten Lauf 30 Tage zurück und danach nur, was sich geändert hat; „Jetzt abgleichen“ und „Alles neu lesen“ von Hand.
- Offline geht nichts verloren: was nicht gesendet werden konnte, wartet in einer Warteschlange und geht später raus, der Reihe nach und ohne Duplikate.
- Status: letzter Lauf, wartende Einträge, Fehler und eine Warnung, wenn die Uhr eine Art Daten seit zwei Tagen nicht mehr geschickt hat.
- Start mit dem neuesten Wert jeder Messgröße und ihren letzten sieben Tagen, Verlauf von einer Woche bis zu einem Jahr mit Skala und Kennzahlen, Erfassen für Gewicht, Blutdruck, Puls, Körperfett und Stimmung.
- Deutsch und Englisch.

#### Hinweis
- Braucht Android 14 oder neuer (Health Connect gehört zum System) auf einem Telefon mit 64-Bit-ARM und HealthLog 1.46 oder neuer.
- Deine Werte erscheinen in HealthLog mit der Quelle „Apple Health“: HealthLog kennt Health Connect noch nicht als Quelle.
- Kladde behält nur eine erneuerbare Anmeldung, verschlüsselt mit einem Schlüssel im Android Keystore; der Abgleich im Hintergrund nutzt dieselbe Anmeldung, kein zusätzliches Token.
- Plasma Mobile und das direkte Lesen der Uhr kommen später.

[Alle Änderungen](https://github.com/shrippen/Kladde/commits/v0.1.0)
