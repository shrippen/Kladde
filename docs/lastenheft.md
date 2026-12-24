# Lastenheft Kladde: Begleiter für HealthLog

Stand: 22. Dezember 2026, Entscheidungen des Eigentümers eingetragen (Abschnitt 9). Ersetzt die Fassung vom 1. November 2026, die
nur den Abgleich aus Health Connect und eine kleine Anzeige beschrieb. Geprüft an Kladde 0.2.2,
HealthLog 1.50.2 und der iOS-App 1.7.2; Quellen in [referenzen.md](referenzen.md) und Abschnitt 11.

## 1. Ausgangslage

- **HealthLog** ist die selbst gehostete Gesundheitsakte: Messwerte, Medikamente, Symptome,
  Labor, Dokumente, Auswertung.
- **iPhone:** eine vollständige App (Heute, Medikamente mit Erinnerung, Erfassen, Einsichten,
  Akte, Widgets).
- **Android:** offiziell nur *HealthLog Sync*, ein Zubringer ohne Anzeige. Eine vollständige App
  schließt HealthLog in dessen Konzept aus. Bleibt die Web-App, ohne lokale Erinnerungen,
  Widgets und Offline-Betrieb.
- **Plasma Mobile:** nichts.
- **Kladde 0.2.2** gleicht Health Connect ab, zeigt Kacheln und Verläufe von sieben Messgrößen
  und erfasst fünf Arten von Einträgen. Medikamente, Tagebuch und Akte fehlen.

Seit HealthLog 1.50 hat der Server einen eigenen Eingang für Health Connect (Quelle
`HEALTH_CONNECT`). Der geplante Upstream-PR für eine eigene Quelle ist damit überholt. Kladde bleibt
vorerst beim Umweg über „Apple Health“, weil der neue Eingang Korrekturen nicht richtig annimmt
(LF-17).

## 2. Zweck und Ziele

Kladde wird der tägliche Begleiter für HealthLog auf Android und Plasma Mobile. **Maßstab:** Was
im Alltag anfällt, geht ohne Browser. Einrichtung und Verwaltung des Servers bleiben im Web.

| Prio | Ziel |
|---|---|
| Muss | Gesundheitsdaten laufen von selbst, vollständig und ohne Duplikate nach HealthLog |
| Muss | An jede fällige Dosis wird pünktlich erinnert, auch ohne Netz; bestätigt wird in der Benachrichtigung |
| Muss | Ein Blick am Morgen genügt: Was steht an, wie war die Nacht, was fällt auf |
| Muss | Jeder tägliche Eintrag ist in höchstens drei Schritten erfasst, auch ohne Netz |
| Muss | Eine Codebasis (Qt 6, Kirigami, Kante) für Android und Plasma Mobile |
| Muss (später) | Auf Plasma Mobile kommen die Pebble-Daten direkt von der Uhr |
| Soll | Die Akte (Labor, Dokumente, Termine, Notfallkarte) ist unterwegs lesbar |
| Soll | Fragen zu den eigenen Werten beantwortet der Coach des Servers |
| Kann | Betreute Profile, Rückschreiben nach Health Connect |

## 3. Einsatz

- **Nutzer:** eine Person mit eigener HealthLog-Instanz über HTTPS. Kladde ist öffentlich; nichts
  darf nur mit einer bestimmten Instanz gehen.
- **Server:** ab HealthLog 1.50. Was eine neuere Version braucht, erscheint erst mit ihr (LF-06).
- **Geräte:** Android ab 14 (arm64), Plasma Mobile (aarch64), Plasma Desktop für die Entwicklung.
- **Uhr:** Pebble. Benachrichtigungen spiegelt die Pebble-App; eine eigene Uhren-App gibt es nicht.

## 4. Funktionale Anforderungen

**Stand:** ✓ erfüllt in 0.2.2, ◐ zum Teil, ○ offen. **Stufe:** Abschnitt 7. Nummern bis LF-33
behalten ihre Bedeutung; *(geändert)* heißt: neuer Inhalt.

### 4.1 Verbindung und Konto

| Id | Prio | Anforderung | Stand | Stufe |
|---|---|---|---|---|
| LF-01 | Muss | Anmeldung mit Serveradresse, Benutzer, Passwort und zweitem Faktor (TOTP, Wiederherstellungscode) oder SSO im Browser mit PKCE. SSO geht bisher nur auf Android. | ◐ | 7 |
| LF-02 | Muss | Tokens nur im Android Keystore, in KWallet oder Secret Service. | ✓ | – |
| LF-03 | Kann | Zertifikat-Pinning. | ○ | – |
| LF-04 | Muss | Assistent beim ersten Start *(geändert)*: Server, Anmeldung, Health Connect, Benachrichtigungen, Rückblick. Pflicht zuerst, Optionales überspringbar. Er erscheint aus dem Zustand (keine Anmeldung), nicht aus einer Markierung. | ✓ | 1 |
| LF-05 | Soll | Anmeldung über die Anmeldeseite des Servers, damit auch Passkeys gehen; der Hauptweg (E10). Bisher nur auf Android. | ◐ | 1 |
| LF-06 | Muss | Kladde liest Version und Fähigkeiten des Servers (`/api/version`). Fehlt eine, ist die Funktion ausgeblendet; unter „Mehr“ steht, welche Version sie braucht. Ein zu alter Server wird beim Anmelden genannt. | ◐ | 1 |
| LF-07 | Muss | Module: Was in HealthLog aus ist, fehlt überall, auch in Widgets und Erinnerungen. Module sind in Kladde schaltbar. | ◐ | 1 |
| LF-08 | Kann | Betreute Profile: Profil wechseln, das aktive ist auf jeder Seite sichtbar. Der Abgleich aus Health Connect geht immer ins eigene Konto. | ○ | – |

### 4.2 Abgleich aus Health Connect

| Id | Prio | Anforderung | Stand | Stufe |
|---|---|---|---|---|
| LF-10 | Muss | Berechtigungen je Datentyp, mit der Erklärung, die Health Connect verlangt. | ✓ | – |
| LF-11 | Muss | Erstimport der Historie, Rückblick einstellbar. | ✓ | – |
| LF-12 | Muss | Danach nur Änderungen, **mit** Löschungen und Korrekturen *(geändert)*: Was in Health Connect gelöscht oder geändert ist, ist es nach dem nächsten Lauf auch in HealthLog. Ausnahme: Einzelwerte, die HealthLog schon zu einem Mittel zusammengefasst hat (Atemfrequenz nach rund zwei Tagen, SpO₂ nach 90 Tagen), später gelieferter Puls, Schritte, Strecke und Energie eines Trainings, und was gelöscht wird, während Kladde abgemeldet ist oder 30 Tage nicht lief. Offen: was vor 0.3 oder vor einer neuen Anmeldung gesendet und dazwischen korrigiert wurde. | ◐ | 1 |
| LF-13 | Muss | Hintergrundlauf mit einstellbarem Abstand, dazu „Jetzt abgleichen“. | ✓ | – |
| LF-14 | Muss | Schritte, Strecke, aktive Energie, Stockwerke, Puls, Ruhepuls, Schlaf mit Phasen, Training, Gewicht, Körperfett, Magermasse, Blutdruck, Blutzucker, SpO₂, HRV, Atemfrequenz, VO₂max, Körpertemperatur. | ✓ | – |
| LF-15 | Muss | Nichts zählt doppelt. Tagessummen rechnet Health Connect nach seiner App-Reihenfolge; bei sich überschneidenden Nächten und Trainings und bei Einzelwerten zweier Apps, höchstens eine Minute auseinander, gilt die Reihenfolge in Kladde, auch wenn die vorrangige App erst nach dem Senden liefert. Offen: eine Nacht oder ein Training, das vor 0.3 oder vor einer neuen Anmeldung gesendet wurde und das eine später gelieferte vorrangige App verdrängt; beim erneuten Lesen ein Einzelwert aus einer Reihe mehrerer Apps, die am Anfang des Rückblicks länger als fünf Minuten keine Lücke hat. | ◐ | 1 |
| LF-16 | Muss (später) | Plasma Mobile: dieselben Daten direkt von der Pebble über einen Daemon (eigenes Projekt). | ○ | nach 1.0 |
| LF-17 | Muss (später) | Upload über HealthLogs Eingang für Health Connect, Quelle `HEALTH_CONNECT` statt „Apple Health“. Dafür wird das Telefon einmal gekoppelt: Der QR-Code aus HealthLog → Einstellungen → Integrationen öffnet Kladde, von einem zweiten Bildschirm über die Kamera-App oder aus einem Bildschirmfoto. Voraussetzung: Der Eingang ersetzt gelöschte und geänderte Werte, Nächte und Trainings richtig und nimmt die Details der Trainings an (angekündigt für 1.51). Bis dahin gilt der bisherige Weg. | ○ | – |
| LF-18 | Muss (später) | Umstellung bestehender Installationen auf LF-17 ohne Lücke, ohne Verlust von Details und ohne doppelt gezählte Tage, Nächte oder Trainings. Abmelden und Neuinstallation ändern den Stichtag nicht. | ○ | – |
| LF-19 | Soll | Weitere Arten, sobald der Server sie anfordert: Wasser, Mahlzeiten, Körperwasser, Knochenmasse, Achtsamkeit, Zyklus. Apps, die der Server selbst anbindet, lässt Kladde aus. | ○ | 4 |
| LF-28 | Kann | In Kladde erfasste Werte (Gewicht, Blutdruck, Blutzucker) nach Health Connect schreiben; sie kommen nie als zweiter Wert zurück. | ○ | – |

### 4.3 Senden, offline, Status

| Id | Prio | Anforderung | Stand | Stufe |
|---|---|---|---|---|
| LF-20 | Muss | Upload in Stapeln innerhalb der Grenzen des Servers, jeder mit `Idempotency-Key`. | ✓ | – |
| LF-21 | Muss | Stabile Id je Eintrag; wiederholtes Senden erzeugt nichts Neues. | ✓ | – |
| LF-22 | Muss | Warteschlange mit Wiederholung; eine Ablehnung wirft nur die genannten Einträge aus. | ✓ | – |
| LF-23 | Muss | Der Lesestand rückt erst vor, wenn das Gelesene sicher in der Warteschlange auf dem Telefon liegt; dort bleibt es bis zum bestätigten Upload. | ✓ | – |
| LF-24 | Muss | Status: letzter Lauf, Wartendes und Fehler je Art, Warnung bei einer verstummten Quelle. | ✓ | 1 |
| LF-25 | Muss | Alles, was der Nutzer erfasst, ändert, löscht oder bestätigt, gilt sofort und geht ohne Netz in eine Warteschlange. Wartendes ist erkennbar und widerrufbar; Abgelehntes geht nicht still verloren, sondern wird mit Grund gezeigt. Was der Nutzer neu eingetragen und zurückgenommen hat, wird auch in HealthLog gelöscht, wenn es schon angekommen sein kann; Packungen und Nebenwirkungen nur, solange HealthLog sie wiedererkennt (24 Stunden); danach sagt Kladde, dass dort nachzusehen ist. Für Dosen, neue Medikamente und Änderungen gilt das noch nicht. | ◐ | 1 |
| LF-26 | Muss | Ohne Netz lesbar, mit Zeitpunkt des Standes: Startseite und zuletzt gesehene Verläufe; der Medikamentenplan ab Stufe 2, die Notfallkarte ab Stufe 5. | ◐ | 1 |
| LF-27 | Muss | Änderungen von anderswo (Web, iPhone) erscheinen beim Öffnen und beim Hintergrundlauf. Wurde ein Eintrag zwischenzeitlich anderswo geändert, gilt der Server, und Kladde sagt es. | ◐ | 1 |

### 4.4 Heute

| Id | Prio | Anforderung | Stand | Stufe |
|---|---|---|---|---|
| LF-30 | Muss | Startseite *(geändert)*: Satz zum Tag und Hinweise vom Server, darunter „Steht an“ (LF-40) und Kacheln mit letztem Wert und Trend, dazu die Ringe aus LF-42, sobald es sie gibt. Heute Kacheln und „Steht an“ mit Dosen und Mess-Erinnerungen. | ◐ | 3 |
| LF-40 | Muss | „Steht an“: fällige und verpasste Dosen, Mess-Erinnerungen, Vorsorge, Termine, der Zeit nach; erledigen, verschieben oder auslassen direkt in der Zeile. Heute Dosen, ohne Verschieben, und darunter Mess-Erinnerungen und Vorsorge ab ihrer Uhrzeit; Fragebögen folgen mit LF-68, Termine mit LF-72. Was der Nutzer zu einer Erinnerung sagt, datiert HealthLog auf den Moment, in dem es ankommt; nach zehn Minuten in der Warteschlange fragt Kladde deshalb nach. | ◐ | 2 |
| LF-41 | Soll | Auswahl und Reihenfolge der Kacheln, gemeinsam mit der Web-App gespeichert. | ✓ | 3 |

### 4.5 Medikamente

| Id | Prio | Anforderung | Stand | Stufe |
|---|---|---|---|---|
| LF-50 | Muss | Liste der Medikamente mit nächster und letzter Einnahme, Treue über 7 und 30 Tage, Vorrat. | ✓ | 2 |
| LF-51 | Muss | Dosis als genommen, ausgelassen oder verschoben eintragen; Zeitpunkt und Menge nachträglich ändern; Bedarfsmedikation eintragen. Heute ohne Verschieben (folgt mit LF-52) und ohne Menge (HealthLogs API nimmt sie nicht an). Bis HealthLog auf eine Berichtigung antwortet, steht jede Dosis, zu der die alte oder neue Zeit gehören kann, auf „wird berichtigt“ (Eigentümer, 23.12.2026); die alte ist gleich offen, wenn die neue Zeit mehr als eine Stunde vor ihrem Fenster liegt. Fest bleibt die Zuordnung in zwei Fällen: Eine ausgelassene Dosis wurde doch genommen, frühestens fünf Minuten vor der geplanten Zeit; oder eine früh genommene, die HealthLog fest an ihrer Dosis führt, bleibt vor ihr, höchstens sechs Stunden. | ◐ | 2 |
| LF-52 | Muss | Lokale Erinnerung zur Dosiszeit, ohne Netz, im Ruhezustand und nach einem Neustart. Aktionen „Genommen“, „Später“, „Auslassen“ in der Benachrichtigung, ohne die App zu öffnen, über die Pebble-App auch am Handgelenk. | ○ | 2 |
| LF-53 | Muss | Je Dosis genau eine Erinnerung. Eine anderswo eingetragene Dosis räumt sie spätestens beim nächsten Hintergrundlauf ab. | ○ | 2 |
| LF-54 | Muss | Medikament anlegen, ändern, pausieren, beenden; Zeitpläne täglich, wöchentlich, im Abstand, zyklisch, bei Bedarf. Heute: anlegen mit einem Zeitplan und einer Dosis; Name und Dosis ändern (die eigene Dosis einer Uhrzeit bleibt), pausieren, letzter Tag; den Zeitplan ändern, wenn es einer ist, den das Formular ganz abbilden kann, sonst in HealthLog. | ✓ | 2 |
| LF-55 | Soll | Vorrat führen, Warnung vor dem Leerlaufen. | ✓ | 2 |
| LF-56 | Soll | Verlauf der Einnahmen als Kalender; Nebenwirkungen erfassen. HealthLog nennt für den Monat keine Fenster: Bis zur Antwort auf eine Berichtigung stehen im Kalender die eigene Dosis und die geplanten davor und danach auf „wird berichtigt“, soweit HealthLogs Fenster höchstens reichen: bei täglichen Dosen der Tag der Dosis, eine Stunde vorher und drei danach; bei Abständen ab 36 Stunden 25 Stunden vorher bis sechs Tage danach. Der kleinste Abstand im Monat entscheidet; bei mehreren Zeitplänen oder einem Wechsel im Monat kann eine Dosis bis zur Antwort noch „verpasst“ heißen. | ✓ | 2 |
| LF-57 | Kann | GLP-1: Dosisstufen, Injektionsstelle, Wirkstoffverlauf. | ○ | – |

### 4.6 Erfassen

| Id | Prio | Anforderung | Stand | Stufe |
|---|---|---|---|---|
| LF-33 | Muss | Messwerte von Hand *(geändert)*: alle Arten, die der Server von Hand annimmt, zuletzt genutzte zuerst, in der Einheit des Kontos; Grenzen geprüft, bevor gesendet wird. | ✓ | 1 |
| LF-60 | Muss | Eigene Einträge ansehen, ändern, löschen und das Löschen zurücknehmen. Auch Werte aus anderen Quellen, mit ihrer Herkunft (E9). Blutdruck vom Telefon ohne Puls, seine Zeit bleibt. Einzelne Schlafeinträge fehlen. | ◐ | 1 |
| LF-61 | Muss | Stimmung mit Stufe, Schlagworten und Notiz. Heute ohne Schlagworte. | ◐ | 4 |
| LF-62 | Muss | Symptome mit Stärke und Zeitpunkt, mehrere auf einmal; eigene Symptome anlegen. | ○ | 4 |
| LF-63 | Soll | Krankheiten: Beginn, Tageseinträge, Ende. | ○ | 4 |
| LF-64 | Soll | Wasser mit einem Tipp; Mahlzeiten ansehen. | ○ | 4 |
| LF-65 | Soll | Eigene Messgrößen anlegen, erfassen, im Verlauf zeigen. | ○ | 4 |
| LF-66 | Soll | Zyklus: Blutung, Symptome, Kalender mit Vorhersage. | ○ | 4 |
| LF-67 | Soll | Mess-Erinnerungen und Vorsorge anlegen, ändern, erledigen. Heute erledigen (LF-40). | ◐ | 2 |
| LF-68 | Kann | Training von Hand; Anfälle erfassen; Fragebögen zum Wohlbefinden. | ○ | – |

### 4.7 Verlauf und Einsichten

| Id | Prio | Anforderung | Stand | Stufe |
|---|---|---|---|---|
| LF-31 | Muss | Verlauf je Messgröße *(geändert)*: jede, zu der es Daten gibt, von Tag bis „alles“; Achsen, Legende, Wert beim Antippen, Zielbereich des Servers. Heute dreizehn Messgrößen, von den letzten 24 Stunden bis „alles“ (zehn Jahre, die Stimmung fünf); der Zielbereich steht. | ◐ | 3 |
| LF-32 | Muss | Schlaf der Nacht als Hypnogramm (Wach, REM, Leicht, Tief) mit Dauer je Phase; Schlafrhythmus. | ○ | 3 |
| LF-42 | Soll | Werte des Servers (Gesundheit, Schlaf, Bereitschaft, Erholung, Belastung) als Ring, je mit einer Seite: Bestandteile und Verlauf. | ○ | 3 |
| LF-43 | Soll | Trainings: Liste, Kalender, Einzelansicht mit Pulsverlauf. Vom Verlauf aus, die Einzelansicht auch mit Pulszonen. Kladde sendet zu jedem Training die Einzelwerte des Pulses mit (höchstens 600). | ✓ | 3 |
| LF-44 | Soll | Tagesansicht: alles, was an einem Tag war. | ○ | 3 |
| LF-45 | Soll | Zusammenhänge und Tagesbericht, wie der Server sie liefert. | ○ | 3 |
| LF-46 | Soll | Coach: Fragen an die KI, die der Server eingerichtet hat, mit den Werten, auf die sich die Antwort stützt. Erst nach ausdrücklicher Einwilligung. Beschreibt eine Nachricht einen Notfall oder eine Krise, geht sie an kein Modell; Kladde zeigt eine feste Karte mit Notruf und Krisentelefon. Ohne KI auf dem Server fehlt der Coach. | ○ | 3 |

### 4.8 Akte

Vor allem zum Lesen. Pflegen geht, wo genannt; sonst führt ein Verweis in die Web-App.

| Id | Prio | Anforderung | Stand | Stufe |
|---|---|---|---|---|
| LF-70 | Soll | Laborwerte mit Referenzbereich und Verlauf; Wert von Hand eintragen. | ○ | 5 |
| LF-71 | Soll | Dokumente: suchen, ansehen, aus Kamera oder „Teilen“ einer anderen App ablegen. | ○ | 5 |
| LF-72 | Soll | Arzttermine, Impfungen, Allergien, Diagnosen ansehen; Termin anlegen. | ○ | 5 |
| LF-73 | Soll | Notfallkarte ohne Netz, auf Wunsch vom Sperrbildschirm erreichbar. Standard: aus. | ○ | 5 |
| LF-74 | Soll | Für den Arzt: Bericht als PDF mit gewähltem Zeitraum und Inhalt; befristeten Link anlegen und widerrufen. | ○ | 5 |
| LF-75 | Soll | Zeitleiste und Suche über die ganze Akte. | ○ | 5 |
| LF-76 | Kann | Bildgebung ansehen. | ○ | – |

### 4.9 Benachrichtigungen, Widgets, Schutz

| Id | Prio | Anforderung | Stand | Stufe |
|---|---|---|---|---|
| LF-80 | Soll | Neues vom Server (fällige Vorsorge, Termine, stockende Quellen) holt der Hintergrundlauf und meldet es einmal. Kein Push-Dienst. Dosis-Erinnerungen (LF-52) hängen nicht davon ab. | ○ | 2 |
| LF-81 | Muss | Benachrichtigungen je Art abschaltbar. Auf dem Sperrbildschirm standardmäßig ohne Medikamentennamen und Werte. | ◐ | 2 |
| LF-82 | Soll | Android-Widgets: nächste Dosis mit „Genommen“, eine Messgröße, Schnellerfassung. | ○ | 6 |
| LF-83 | Soll | App-Sperre mit Fingerabdruck, Gesicht oder Geräte-PIN; gesperrt zeigt auch die App-Übersicht nichts. Aktionen in Benachrichtigungen bleiben möglich. | ○ | 6 |
| LF-84 | Soll | Hinweis auf eine neue Version von Kladde; abschaltbar. | ○ | 6 |

## 5. Nicht-funktionale Anforderungen

- **NF-01 Leistung und Akku** *(geändert)*: Heute steht aus dem Zwischenspeicher in höchstens
  1 s, ein Verlauf über ein Jahr in höchstens 2 s im WLAN. Kein Polling. Hintergrund höchstens 2 %
  Akku am Tag bei stündlichem Lauf. Erstimport eines Jahres seitenweise. Gemessen auf dem Telefon.
- **NF-02 Datenschutz** *(geändert)*: Daten gehen nur an den eigenen Server; keine Analytics, keine
  Crash-Dienste. Lokal liegen Warteschlangen und Zwischenspeicher (LF-26), verschlüsselt, nicht in
  Android-Backups; Abmelden löscht beide, nach Rückfrage, wenn noch etwas wartet. Die
  Update-Prüfung nennt nichts über Nutzer oder Server.
- **NF-03 Robustheit:** Abbruch an beliebiger Stelle ohne Datenverlust.
- **NF-04 Design:** Kante unverändert. Fehlendes (Hypnogramm, Wertering, Dosiszeile) kommt nach Kante.
- **NF-05 Sprachen:** Deutsch und Englisch.
- **NF-06 Demo-Modus:** Studio-Weber-Welt, für jede Stufe um deren Daten erweitert (Medikamente,
  Symptome, Labor …). Nie im Release; der Build bricht sonst ab.
- **NF-07 Tests** *(geändert)*: Abbildung, Warteschlangen, Erinnerungsplanung und jede
  Server-Antwort laufen ohne Gerät und ohne Netz. Antworten werden gegen HealthLogs OpenAPI-Vertrag
  geprüft, damit ein Server-Update auffällt.
- **NF-08 Barrierefreiheit:** Alles per TalkBack bedienbar, Schrift bis 200 %, keine Aussage nur
  durch Farbe, Diagramme mit Textfassung.
- **NF-09 Der Server rechnet:** Kladde zeigt Werte, Treue, Bereiche und Bewertungen, wie HealthLog
  sie liefert, und rechnet sie nie nach. Heute noch anders: Kennzahlen des Blutdrucks und die
  Regel, welche Richtung gut ist, stehen in Kladde (`core/api.cpp`); Umstellung in Stufe 3. Fehlt etwas: Issue bei HealthLog statt Ersatzrechnung.
- **NF-10 Kein Medizinprodukt:** Kladde bewertet nicht, rät nicht zu Dosen und sagt das in der App.
- **NF-11 Lizenzen:** HealthLog und die iOS-App (PolyForm Noncommercial) nur lesen, keinen Code
  übernehmen. HealthLog Sync (Apache-2.0) darf mit Nennung übernommen werden.
- **NF-12 Protokolle:** Keine Werte, Medikamentennamen, Tokens oder Serveradressen in Logs und
  Fehlerberichten.

## 6. Abgrenzung

- **Bleibt in der Web-App:** Verwaltung des Servers, Anbindungen anderer Dienste, Datei-Importe,
  KI-Anbieter und Schlüssel, zweiter Faktor und Passkeys, Sicherungen, Auswertung von Dokumenten.
- Keine eigene Gesundheitsdatenbank: HealthLog bleibt die einzige Quelle; kein Betrieb ohne Server.
- Keine eigene KI auf dem Gerät, keine eigenen KI-Schlüssel in Kladde.
- Kein Ersatz für die Pebble-App, keine Uhren-App, kein Wear OS, kein iOS, kein eigenes Tablet-Layout.
- Der Pebble-Daemon für Plasma Mobile ist ein eigenes Projekt.

## 7. Ausbaustufen

Jede Stufe ist ein nutzbares Release.

| Stufe | Release | Inhalt | Warum in dieser Folge |
|---|---|---|---|
| 1 Fundament | 0.3 | Löschungen und Korrekturen, offline erfassen und lesen, Module, Einträge ändern | Jede spätere Seite braucht es |
| 2 Medikamente | 0.4 | Plan, Dosen, Erinnerungen, „Steht an“ | Größter Nutzen im Alltag; die Web-App erinnert nur mit Netz |
| 3 Heute und Einsichten | 0.5 | Startseite, Werte, Schlaf, Training, alle Verläufe, Coach | Baut auf „Steht an“ auf |
| 4 Tagebuch | 0.6 | Symptome, Krankheit, Stimmung, Wasser, Zyklus, eigene Messgrößen | |
| 5 Akte | 0.7 | Labor, Dokumente, Termine, Notfallkarte, Bericht, Suche | |
| 6 Feinschliff | 0.8 | Widgets, App-Sperre, Update-Hinweis | |
| 7 Plasma Mobile | 1.0 | SSO unter Linux; alles außer Health Connect, Android-Widgets und Pebble-Aktionen läuft auf Plasma Mobile | Davor hält ein Desktop-Build in der CI den Kern plattformfrei |

## 8. Abnahme

**Stufe 1**

1. Zehn Läufe nacheinander: null Duplikate.
2. In Health Connect geändert: der Wert einer Wägung, die Uhrzeit einer zweiten, die Phasen einer
   Nacht; eine dritte Wägung gelöscht und zur selben Zeit neu angelegt. Nach dem nächsten Lauf
   zeigt HealthLog genau den neuen Stand.
3. Ein in Health Connect gelöschtes Gewicht und Training fehlt nach dem nächsten Lauf in HealthLog.
4. Flugmodus: fünf Einträge erfassen, einen ändern, einen löschen, App beenden, Netz an: Alles
   kommt genau einmal an.

**Stufe 2**

5. Flugmodus, Telefon 8 h unbewegt, davor neu gestartet: Die Erinnerung kommt höchstens 1 min zu spät.
6. „Genommen“ in der Benachrichtigung und an der Pebble trägt genau eine Dosis ein, ohne dass die
   App aufgeht.
7. Dosis im Web eingetragen: Die Erinnerung auf dem Telefon verschwindet spätestens
   beim nächsten Hintergrundlauf.
8. Zeitumstellung und Reise in eine andere Zeitzone: Die Dosiszeiten stimmen mit der Web-App überein.

**Stufe 3 bis 7**

9. Zwanzig Stichproben (Werte, Treue, Bereiche, Schlafphasen) zeigen dasselbe wie die Web-App.
10. Coach: Vorbereitete Notfall- und Krisensätze auf Deutsch und Englisch zeigen die Karte, und keine
    Anfrage verlässt das Telefon. Ohne Einwilligung geht nichts an den Coach.
11. Ein ausgeschaltetes Modul ist nirgends mehr zu sehen.
12. Eine Testperson richtet die App ohne Anleitung ein und erfasst Blutdruck, Symptom und Dosis je in
    höchstens drei Schritten ab der Startseite; Felder ausfüllen zählt als ein Schritt.
13. Notfallkarte öffnet im Flugmodus.
14. Der Alltag einer Woche geht ohne Browser. Was doch einen brauchte, ist notiert und entschieden.
15. Dieselbe App läuft auf Plasma Mobile (Stufe 7).

**Jedes Release:** kein Demo-Code im APK, kein Klartext-Token, NF-08 an den neuen Seiten geprüft.

## 9. Entscheidungen

Eigentümer, 22.12.2026.

| Id | Frage | Entscheidung |
|---|---|---|
| E1 | Wer gleicht Health Connect ab? | Kladde selbst. Der neue Eingang ist verschoben, bis er Korrekturen richtig annimmt (LF-17) |
| E2 | Daten, die schon als „Apple Health“ da sind | Bleiben stehen; nach der Umstellung gilt ab einem Stichtag die neue Quelle |
| E3 | Module | Zyklus und Ernährung Soll; GLP-1, Anfälle, betreute Profile Kann |
| E4 | Coach | In 0.5 |
| E5 | Push | Keiner, nur der Hintergrundlauf |
| E6 | Vertrieb | Vorerst APK über GitHub |
| E7 | Plasma Mobile | Oberfläche als letzte Stufe vor 1.0, Pebble-Daemon danach: 1.0 zeigt dort Daten, liest aber keine Uhr |
| E8 | Design | Bento aus Kante (`KanteBento`) auf allen Seiten außer den Formularen, nach dem [Entwurf](https://claude.ai/artifact/Y89B4H4HbVXrqMS35KnxJ2), Seite „Kante-Bento“ |
| E9 | Welche Einträge lassen sich ändern und löschen? | Alle, auch die von Uhr und Waage; die Herkunft steht dabei (LF-60). Blutdruck vom Telefon: Wert, Notiz und Löschen, nicht die Zeit; aus einem Dateiimport auch nicht den Wert (23.12.2026) |
| E10 | Anmeldung | Über die Seite des Servers als Hauptweg, das Formular mit Passwort darunter (LF-05) |
| E11 | Frage nach Benachrichtigungen | Schon im Assistenten von 0.3 (LF-04) |

## 10. Risiken

| Risiko | Folge | Gegenmaßnahme |
|---|---|---|
| HealthLog ändert sich monatlich; der Eingang für Health Connect ist „early preview“ | Funktionen brechen | LF-06, NF-07; Klärung per Issue vor dem Bau |
| Kopplungscode nur mit frischer Anmeldung im Browser und nur als QR-Bild (HealthLog 1.50.2) | Mit nur einem Gerät umständlich | Vor LF-17: QR aus einem Bildschirmfoto lesen; anklickbarer Link als Issue |
| Tausch der Quelle | Doppelte oder fehlende Tage; je später, desto mehr alte Daten | Stichtag (LF-18), vorher an synthetischen Daten prüfen |
| HealthLogs neuer Eingang nimmt Korrekturen nicht richtig an | Daten heißen weiter „Apple Health“ | Issue bei HealthLog; der bisherige Weg kann es bis auf die Ausnahme in LF-12 |
| Android bremst Hintergrundarbeit und exakte Wecker | Verpasste Dosis | Probe auf dem Telefon vor Stufe 2; Kladde zeigt, wenn eine Berechtigung fehlt |
| Krisensätze, die Kladde nicht erkennt | Eine Notlage geht an ein Modell | Eigene Satzsammlung mit Tests vor 0.5; lieber einmal zu oft die Karte. Der Server weist sein Modell zusätzlich an |
| Google verlangt verifizierte Entwickler auch außerhalb des Play Store | APK nur mit Umweg installierbar | Vor 1.0 klären |
| Umfang für eine Person | Stillstand | Stufen einzeln nutzbar; Kann erst nach 1.0 |

## 11. Abgleich mit der iOS-App

| iOS | Kladde |
|---|---|
| Heute, Kacheln, Wertering, Werte-Seiten | LF-30, LF-40 bis LF-42 |
| Apple Health in beide Richtungen | Health Connect: lesen Muss, schreiben Kann (LF-28) |
| Medikamente, Erinnerungen, GLP-1 | LF-50 bis LF-57 |
| Live Activities | Benachrichtigung mit Aktionen (LF-52) |
| Verläufe, Einsichten, Coach | LF-31, LF-32, LF-43 bis LF-46 |
| Zeitleiste, Labor, Bildgebung, Dokumente, Impfungen, Termine | LF-70 bis LF-76 |
| Notfallkarte in Apple Wallet | Notfallkarte in der App (LF-73) |
| Widgets | LF-82 |
| Apple Watch, Siri, Kurzbefehle | Nur Benachrichtigungen an der Pebble |
| Push-Relay | Nicht vorgesehen (E5) |
| Betreute Profile | LF-08 |
| iPad-Layout, App-Symbole, Erfolge | Nicht vorgesehen |

Quellen, gelesen am 22.12.2026: HealthLog 1.50.2 (`docs/api/openapi.yaml`,
`docs/integrations/health-connect.md`, `docs/CONTRIBUTING-CLIENTS.md`),
[healthlog-iOS](https://github.com/MBombeck/healthlog-iOS) (README, CHANGELOG 1.7.2),
[healthlog-android-sync](https://github.com/MBombeck/healthlog-android-sync) (README, `docs/KONZEPT.md`).
