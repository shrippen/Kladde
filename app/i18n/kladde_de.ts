<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="de">
<context>
    <name>Account</name>
    <message>
        <location filename="../account.cpp" line="100"/>
        <source>Kladde needs HealthLog %1 or newer. Please update the server.</source>
        <translation>Kladde braucht HealthLog %1 oder neuer. Bitte aktualisiere den Server.</translation>
    </message>
    <message>
        <location filename="../account.cpp" line="107"/>
        <source>The address must start with https://</source>
        <translation>Die Adresse muss mit https:// beginnen</translation>
    </message>
    <message>
        <location filename="../account.cpp" line="120"/>
        <source>No HealthLog at this address</source>
        <translation>Unter dieser Adresse antwortet kein HealthLog</translation>
    </message>
</context>
<context>
    <name>Arrangement</name>
    <message>
        <location filename="../arrangement.cpp" line="219"/>
        <source>The arrangement is not saved: %1</source>
        <translation>Die Anordnung ist nicht gespeichert: %1</translation>
    </message>
</context>
<context>
    <name>Dashboard</name>
    <message>
        <location filename="../dashboard.cpp" line="25"/>
        <source>today %1</source>
        <translation>heute %1</translation>
    </message>
    <message>
        <location filename="../dashboard.cpp" line="25"/>
        <source>today</source>
        <translation>heute</translation>
    </message>
    <message>
        <location filename="../dashboard.cpp" line="28"/>
        <source>yesterday %1</source>
        <translation>gestern %1</translation>
    </message>
    <message>
        <location filename="../dashboard.cpp" line="28"/>
        <source>yesterday</source>
        <translation>gestern</translation>
    </message>
    <message>
        <location filename="../dashboard.cpp" line="37"/>
        <source>higher than last month</source>
        <translation>höher als im Vormonat</translation>
    </message>
    <message>
        <location filename="../dashboard.cpp" line="37"/>
        <source>rising</source>
        <translation>steigend</translation>
    </message>
    <message>
        <location filename="../dashboard.cpp" line="40"/>
        <source>lower than last month</source>
        <translation>niedriger als im Vormonat</translation>
    </message>
    <message>
        <location filename="../dashboard.cpp" line="40"/>
        <source>falling</source>
        <translation>fallend</translation>
    </message>
    <message>
        <location filename="../dashboard.cpp" line="43"/>
        <source>as last month</source>
        <translation>wie im Vormonat</translation>
    </message>
    <message>
        <location filename="../dashboard.cpp" line="43"/>
        <source>steady</source>
        <translation>gleichbleibend</translation>
    </message>
    <message>
        <location filename="../dashboard.cpp" line="126"/>
        <source>%1, waiting</source>
        <extracomment>%1: &quot;today 07:30&quot;</extracomment>
        <translation>%1, wartet</translation>
    </message>
</context>
<context>
    <name>Entry</name>
    <message>
        <location filename="../entry.cpp" line="112"/>
        <source>Entries of an earlier start cannot be read: the system keychain has no key for them. Kladde tries again at every start.</source>
        <translation>Frühere Einträge lassen sich nicht lesen: Der Schlüsselbund des Systems gibt keinen Schlüssel dafür her. Kladde versucht es bei jedem Start wieder.</translation>
    </message>
    <message>
        <location filename="../entry.cpp" line="115"/>
        <source>Entries of an earlier start wait here, but the system keychain does not give their key right now. Kladde keeps asking.</source>
        <translation>Hier warten Einträge von einem früheren Start, aber der Schlüsselbund des Systems gibt ihren Schlüssel gerade nicht her. Kladde fragt weiter nach.</translation>
    </message>
    <message>
        <location filename="../entry.cpp" line="109"/>
        <source>What waits here is lost when Kladde closes: the system keychain or the storage did not answer, or Kladde runs twice.</source>
        <translation>Was hier wartet, geht verloren, wenn Kladde beendet wird: Schlüsselbund oder Speicher des Systems antworten nicht, oder Kladde läuft doppelt.</translation>
    </message>
</context>
<context>
    <name>Errors</name>
    <message>
        <location filename="../errors.cpp" line="21"/>
        <source>The sign-in is not kept for the next start: the system keychain did not answer.</source>
        <translation>Die Anmeldung bleibt nicht bis zum nächsten Start: Der Schlüsselbund des Systems hat nicht geantwortet.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="23"/>
        <source>The server answered without a sign-in.</source>
        <translation>Der Server hat ohne Anmeldung geantwortet.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="25"/>
        <source>Link this account with the SSO once in HealthLog&apos;s web app (sign in there with the password), then try again.</source>
        <translation>Verknüpfe das Konto einmal in der Web-App von HealthLog mit dem SSO (dort mit Passwort anmelden), dann erneut versuchen.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="27"/>
        <source>The SSO sign-in did not work (%1).</source>
        <translation>Die SSO-Anmeldung hat nicht geklappt (%1).</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="29"/>
        <source>No connection to the server.</source>
        <translation>Keine Verbindung zum Server.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="31"/>
        <source>The code is not right or has expired.</source>
        <translation>Der Code stimmt nicht oder ist abgelaufen.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="34"/>
        <source>HealthLog already has a value for this time, maybe this very one.</source>
        <translation>HealthLog hat zu dieser Zeit schon einen Wert, vielleicht genau diesen.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="36"/>
        <location filename="../errors.cpp" line="40"/>
        <source>The sign-in has ended. Please sign in again.</source>
        <translation>Die Anmeldung ist abgelaufen. Bitte neu anmelden.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="58"/>
        <source>%1 As of %2.</source>
        <extracomment>%1: &quot;No connection to the server.&quot;, %2: date and time</extracomment>
        <translation>%1 Stand: %2.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="70"/>
        <source>Not accepted: the e-mail, user name or password is not right.</source>
        <translation>Nicht angenommen: E-Mail, Benutzername oder Passwort stimmen nicht.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="42"/>
        <source>This account may not do that (%1).</source>
        <translation>Dieses Konto darf das nicht (%1).</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="44"/>
        <source>Not found at this address. Is it a HealthLog?</source>
        <translation>Unter dieser Adresse nicht gefunden. Ist es ein HealthLog?</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="46"/>
        <source>Too many attempts. Please wait a moment.</source>
        <translation>Zu viele Versuche. Bitte einen Moment warten.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="51"/>
        <source>The server has a problem (HTTP %1). Please try again later.</source>
        <translation>Der Server hat ein Problem (HTTP %1). Bitte später noch einmal versuchen.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="52"/>
        <source>Error: %1</source>
        <translation>Fehler: %1</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="34"/>
        <source>HealthLog does not let this account upload (%1). Check the account&apos;s rights in HealthLog.</source>
        <translation>HealthLog lässt dieses Konto nichts hochladen (%1). Prüfe die Rechte des Kontos in HealthLog.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="36"/>
        <source>HealthLog is still busy with the last upload. Kladde tries again by itself.</source>
        <translation>HealthLog ist noch mit dem letzten Hochladen beschäftigt. Kladde versucht es von selbst erneut.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="38"/>
        <source>HealthLog refused some values (%1). They are not sent again.</source>
        <translation>HealthLog hat Werte abgelehnt (%1). Sie werden nicht noch einmal geschickt.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="40"/>
        <source>HealthLog is asked too often. Kladde tries again by itself.</source>
        <translation>HealthLog wird zu oft gefragt. Kladde versucht es von selbst erneut.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="50"/>
        <source>HealthLog refused the upload (%1). What was read waits here.</source>
        <translation>HealthLog hat das Hochladen abgelehnt (%1). Das Gelesene wartet hier.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="52"/>
        <source>The server refused the upload. Something other than HealthLog may have answered (HTTP %1).</source>
        <translation>Der Server hat das Hochladen abgelehnt. Vielleicht hat etwas anderes als HealthLog geantwortet (HTTP %1).</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="108"/>
        <source>The server&apos;s certificate is not accepted. Check whether it has expired or is not trusted by this phone.</source>
        <translation>Das Zertifikat des Servers wird nicht angenommen. Prüfe, ob es abgelaufen ist oder dieses Telefon ihm nicht vertraut.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="98"/>
        <source>No connection to the server. Kladde tries again by itself.</source>
        <translation>Keine Verbindung zum Server. Kladde versucht es von selbst erneut.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="104"/>
        <source>Kladde may not read everything it needs from Health Connect. Allow it in Health Connect&apos;s settings.</source>
        <translation>Kladde darf nicht alles Nötige aus Health Connect lesen. Erlaube es in den Einstellungen von Health Connect.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="107"/>
        <source>Health Connect could not be read. Kladde tries again at the next sync. (%1)</source>
        <translation>Health Connect ließ sich nicht lesen. Kladde versucht es beim nächsten Abgleich erneut. (%1)</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="110"/>
        <source>Android&apos;s key store did not work. Kladde tries again at the next sync; if this stays, restart the phone. (%1)</source>
        <translation>Der Schlüsselspeicher von Android hat nicht funktioniert. Kladde versucht es beim nächsten Abgleich erneut; bleibt das so, starte das Telefon neu. (%1)</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="114"/>
        <source>Android lost the key of the waiting values. The next sync reads the last days again; older waiting values are lost.</source>
        <translation>Android hat den Schlüssel der wartenden Werte verloren. Der nächste Abgleich liest die letzten Tage erneut; ältere wartende Werte sind verloren.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="118"/>
        <source>HealthLog %1 is too old. Update the server to %2 or newer; what was read waits here.</source>
        <extracomment>%1: the server&apos;s version, %2: the oldest one Kladde works with</extracomment>
        <translation>HealthLog %1 ist zu alt. Aktualisiere den Server auf %2 oder neuer; das Gelesene wartet hier.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="122"/>
        <source>The upload is waiting to be tried again. Kladde does that by itself.</source>
        <translation>Das Hochladen wartet auf einen neuen Versuch. Kladde macht das von selbst.</translation>
    </message>
    <message>
        <location filename="../errors.cpp" line="125"/>
        <source>Values HealthLog could not save: %1. Kladde sends them again by itself.</source>
        <translation>Werte, die HealthLog nicht speichern konnte: %1. Kladde schickt sie von selbst erneut.</translation>
    </message>
</context>
<context>
    <name>History</name>
    <message>
        <location filename="../history.cpp" line="211"/>
        <source>As of %1</source>
        <translation>Stand: %1</translation>
    </message>
</context>
<context>
    <name>HistoryView</name>
    <message>
        <location filename="../qml/HistoryView.qml" line="29"/>
        <source>Metric</source>
        <translation>Messwert</translation>
    </message>
    <message>
        <location filename="../qml/HistoryView.qml" line="33"/>
        <source>Week</source>
        <translation>Woche</translation>
    </message>
    <message>
        <location filename="../qml/HistoryView.qml" line="33"/>
        <source>Month</source>
        <translation>Monat</translation>
    </message>
    <message>
        <location filename="../qml/HistoryView.qml" line="33"/>
        <source>6 months</source>
        <translation>6 Monate</translation>
    </message>
    <message>
        <location filename="../qml/HistoryView.qml" line="33"/>
        <source>Year</source>
        <translation>Jahr</translation>
    </message>
    <message>
        <location filename="../qml/HistoryView.qml" line="107"/>
        <source>With an entry HealthLog does not count in the figures below yet.</source>
        <translation>Mit einem Eintrag, den HealthLog in den Zahlen darunter noch nicht zählt.</translation>
    </message>
    <message>
        <location filename="../qml/HistoryView.qml" line="108"/>
        <source>With %1 entries HealthLog does not count in the figures below yet.</source>
        <translation>Mit %1 Einträgen, die HealthLog in den Zahlen darunter noch nicht zählt.</translation>
    </message>
    <message>
        <location filename="../qml/HistoryView.qml" line="118"/>
        <source>Systolic</source>
        <translation>Systolisch</translation>
    </message>
    <message>
        <location filename="../qml/HistoryView.qml" line="118"/>
        <source>Diastolic</source>
        <translation>Diastolisch</translation>
    </message>
    <message>
        <location filename="../qml/HistoryView.qml" line="45"/>
        <source>Nothing in this range</source>
        <translation>Nichts in diesem Zeitraum</translation>
    </message>
    <message>
        <location filename="../qml/HistoryView.qml" line="46"/>
        <source>Choose a longer range or another metric.</source>
        <translation>Einen längeren Zeitraum oder einen anderen Messwert wählen.</translation>
    </message>
    <message>
        <location filename="../qml/HistoryView.qml" line="138"/>
        <source>Average</source>
        <translation>Durchschnitt</translation>
    </message>
    <message>
        <location filename="../qml/HistoryView.qml" line="144"/>
        <source>Change</source>
        <translation>Veränderung</translation>
    </message>
    <message>
        <location filename="../qml/HistoryView.qml" line="144"/>
        <source>Change, systolic</source>
        <translation>Veränderung, systolisch</translation>
    </message>
    <message>
        <location filename="../qml/HistoryView.qml" line="151"/>
        <source>Lowest</source>
        <translation>Niedrigster</translation>
    </message>
    <message>
        <location filename="../qml/HistoryView.qml" line="156"/>
        <source>Highest</source>
        <translation>Höchster</translation>
    </message>
</context>
<context>
    <name>HomeView</name>
    <message>
        <location filename="../qml/HomeView.qml" line="73"/>
        <source>Try again</source>
        <translation>Erneut versuchen</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="85"/>
        <source>An entry was not accepted.</source>
        <translation>Ein Eintrag wurde nicht angenommen.</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="86"/>
        <source>%1 entries were not accepted.</source>
        <translation>%1 Einträge wurden nicht angenommen.</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="87"/>
        <source>An entry needs your decision.</source>
        <translation>Ein Eintrag wartet auf deine Entscheidung.</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="88"/>
        <source>%1 entries need your decision.</source>
        <translation>%1 Einträge warten auf deine Entscheidung.</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="89"/>
        <source>An entry waits for the server.</source>
        <translation>Ein Eintrag wartet auf den Server.</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="90"/>
        <source>%1 entries wait for the server.</source>
        <translation>%1 Einträge warten auf den Server.</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="92"/>
        <source>Show</source>
        <translation>Anzeigen</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="104"/>
        <source>Delete the earlier entries</source>
        <translation>Frühere Einträge löschen</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="120"/>
        <source>No measurements yet</source>
        <translation>Noch keine Messwerte</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="121"/>
        <source>Values arrive here from the watch and from the Log tab.</source>
        <translation>Werte kommen von der Uhr und aus „Erfassen“ hierher.</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="130"/>
        <source>No tile is shown</source>
        <translation>Keine Kachel eingeblendet</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="131"/>
        <source>Arrange brings hidden tiles back.</source>
        <translation>„Anordnen“ holt ausgeblendete Kacheln zurück.</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="179"/>
        <source>%1 days</source>
        <translation>%1 Tage</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="200"/>
        <source>Arrange</source>
        <translation>Anordnen</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="210"/>
        <source>Small</source>
        <translation>Klein</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="210"/>
        <source>Wide</source>
        <translation>Breit</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="210"/>
        <source>Big</source>
        <translation>Groß</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="211"/>
        <source>Tap a tile, then its new place. Or hold and drag it.</source>
        <translation>Tippe auf eine Kachel, dann auf ihren neuen Platz. Oder halte und ziehe sie.</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="212"/>
        <source>Hide</source>
        <translation>Ausblenden</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="213"/>
        <source>Hidden</source>
        <translation>Ausgeblendet</translation>
    </message>
    <message>
        <location filename="../qml/HomeView.qml" line="222"/>
        <source>Done</source>
        <translation>Fertig</translation>
    </message>
</context>
<context>
    <name>LogView</name>
    <message>
        <location filename="../qml/LogView.qml" line="34"/>
        <source>Systolic</source>
        <translation>Systolisch</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="35"/>
        <source>Diastolic</source>
        <translation>Diastolisch</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="36"/>
        <source>Pulse (optional)</source>
        <translation>Puls (optional)</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="222"/>
        <source>Between %1 mmHg and below the systolic value</source>
        <translation>Zwischen %1 mmHg und unter dem systolischen Wert</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="223"/>
        <source>Expected %1</source>
        <translation>Erwartet: %1</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="231"/>
        <source>How are you?</source>
        <translation>Wie geht es dir?</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="53"/>
        <source>Awful</source>
        <translation>Lausig</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="24"/>
        <source>Fasting</source>
        <translation>Nüchtern</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="24"/>
        <source>After a meal</source>
        <translation>Nach dem Essen</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="24"/>
        <source>At any time</source>
        <translation>Beliebig</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="24"/>
        <source>Before sleeping</source>
        <translation>Vor dem Schlafen</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="53"/>
        <source>Bad</source>
        <translation>Schlecht</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="53"/>
        <source>Okay</source>
        <translation>Okay</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="53"/>
        <source>Good</source>
        <translation>Gut</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="53"/>
        <source>Great</source>
        <translation>Super</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="149"/>
        <source>no value yet</source>
        <translation>noch kein Wert</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="149"/>
        <source>not loaded</source>
        <translation>nicht geladen</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="157"/>
        <source>More kinds</source>
        <translation>Mehr Messarten</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="170"/>
        <source>Back</source>
        <translation>Zurück</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="246"/>
        <location filename="../qml/LogView.qml" line="251"/>
        <source>Measured</source>
        <translation>Gemessen</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="259"/>
        <source>When</source>
        <translation>Wann</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="265"/>
        <source>Date</source>
        <translation>Datum</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="272"/>
        <source>Time</source>
        <translation>Uhrzeit</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="277"/>
        <location filename="../qml/LogView.qml" line="282"/>
        <source>Note</source>
        <translation>Notiz</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="281"/>
        <source>Optional</source>
        <translation>Optional</translation>
    </message>
    <message>
        <location filename="../qml/LogView.qml" line="288"/>
        <source>Save</source>
        <translation>Speichern</translation>
    </message>
</context>
<context>
    <name>MainPage</name>
    <message>
        <location filename="../qml/MainPage.qml" line="44"/>
        <source>Home</source>
        <translation>Start</translation>
    </message>
    <message>
        <location filename="../qml/MainPage.qml" line="44"/>
        <source>Log</source>
        <translation>Erfassen</translation>
    </message>
    <message>
        <location filename="../qml/MainPage.qml" line="44"/>
        <source>History</source>
        <translation>Verlauf</translation>
    </message>
    <message>
        <location filename="../qml/MainPage.qml" line="44"/>
        <source>More</source>
        <translation>Mehr</translation>
    </message>
</context>
<context>
    <name>Metrics</name>
    <message>
        <location filename="../qml/Metrics.js" line="7"/>
        <source>Steps</source>
        <translation>Schritte</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="8"/>
        <source>Sleep</source>
        <translation>Schlaf</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="9"/>
        <source>Pulse</source>
        <translation>Puls</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="10"/>
        <source>Resting heart rate</source>
        <translation>Ruhepuls</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="11"/>
        <source>Heart rate variability</source>
        <translation>Herzfrequenzvariabilität</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="12"/>
        <source>Weight</source>
        <translation>Gewicht</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="13"/>
        <source>Blood pressure</source>
        <translation>Blutdruck</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="14"/>
        <source>Body fat</source>
        <translation>Körperfett</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="15"/>
        <source>Glucose</source>
        <translation>Blutzucker</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="16"/>
        <source>Body water</source>
        <translation>Körperwasser</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="17"/>
        <source>Bone mass</source>
        <translation>Knochenmasse</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="18"/>
        <source>Oxygen saturation</source>
        <translation>Sauerstoffsättigung</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="19"/>
        <source>Mood</source>
        <translation>Stimmung</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="20"/>
        <source>Recovery (HRV, resting heart rate)</source>
        <translation>Erholung (HRV, Ruhepuls)</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="21"/>
        <source>BMI</source>
        <translation>BMI</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="22"/>
        <source>Ketones</source>
        <translation>Ketone</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="23"/>
        <source>Body temperature</source>
        <translation>Körpertemperatur</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="24"/>
        <source>Fat mass</source>
        <translation>Fettmasse</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="25"/>
        <source>Fat-free mass</source>
        <translation>Fettfreie Masse</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="26"/>
        <source>Lean mass</source>
        <translation>Magermasse</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="27"/>
        <source>Muscle mass</source>
        <translation>Muskelmasse</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="28"/>
        <source>Visceral fat</source>
        <translation>Viszeralfett</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="29"/>
        <source>Waist</source>
        <translation>Taillenumfang</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="30"/>
        <source>Waist to height</source>
        <translation>Taille zu Größe</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="31"/>
        <source>Grip strength</source>
        <translation>Griffkraft</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="32"/>
        <source>Pain</source>
        <translation>Schmerz</translation>
    </message>
    <message>
        <location filename="../qml/Metrics.js" line="40"/>
        <source>bpm</source>
        <translation>S/min</translation>
    </message>
</context>
<context>
    <name>Modules</name>
    <message>
        <location filename="../modules.cpp" line="84"/>
        <source>HealthLog did not change this. The server&apos;s operator may have switched the module off.</source>
        <translation>HealthLog hat das nicht geändert. Vielleicht hat der Betreiber des Servers das Modul abgeschaltet.</translation>
    </message>
</context>
<context>
    <name>MoreView</name>
    <message>
        <location filename="../qml/MoreView.qml" line="16"/>
        <source>never</source>
        <translation>nie</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="70"/>
        <source>Up</source>
        <translation>Hoch</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="77"/>
        <source>Down</source>
        <translation>Runter</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="96"/>
        <source>Watch sync</source>
        <translation>Uhr-Abgleich</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="102"/>
        <source>Health Connect</source>
        <translation>Health Connect</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="116"/>
        <source>No access to the watch&apos;s data</source>
        <translation>Kein Zugriff auf die Daten der Uhr</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="128"/>
        <source>values in the last run</source>
        <translation>Werte im letzten Lauf</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="131"/>
        <source>Last upload %1</source>
        <translation>Zuletzt hochgeladen %1</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="144"/>
        <source>Allow access</source>
        <translation>Zugriff erlauben</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="144"/>
        <source>Allow more kinds</source>
        <translation>Weitere Arten erlauben</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="152"/>
        <source>Silent for two days</source>
        <translation>Seit zwei Tagen still</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="125"/>
        <source>Sync now</source>
        <translation>Jetzt abgleichen</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="131"/>
        <source>Running …</source>
        <translation>Läuft …</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="140"/>
        <source>Last run %1 · waiting: %2</source>
        <translation>Letzter Lauf %1 · wartend: %2</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="157"/>
        <source>Every</source>
        <translation>Alle</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="158"/>
        <source>Minutes between background runs; Android allows %1 at the least.</source>
        <translation>Minuten zwischen zwei Läufen im Hintergrund; Android erlaubt mindestens %1.</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="169"/>
        <source>Days to read back</source>
        <translation>Tage zurück lesen</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="170"/>
        <source>On the first run and after reading again.</source>
        <translation>Beim ersten Lauf und nach „Alles neu lesen“.</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="179"/>
        <source>Read everything again</source>
        <translation>Alles neu lesen</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="186"/>
        <source>App order</source>
        <translation>App-Reihenfolge</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="193"/>
        <source>Where two apps wrote the same night, training or reading, the upper one&apos;s goes to HealthLog. Applies to what begins from now on; what was before keeps the order it was sent by.</source>
        <translation>Haben zwei Apps dieselbe Nacht, dasselbe Training oder denselben Wert geschrieben, geht der Eintrag der oberen an HealthLog. Gilt für alles, was ab jetzt beginnt; Früheres behält die Reihenfolge, in der es gesendet wurde.</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="212"/>
        <source>Weight and other single readings</source>
        <translation>Gewicht und andere Einzelwerte</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="198"/>
        <source>Sleep</source>
        <translation>Schlaf</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="205"/>
        <source>Trainings</source>
        <translation>Training</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="220"/>
        <source>Modules</source>
        <translation>Module</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="226"/>
        <source>What you switch off disappears here and in HealthLog, on every device. Your values stay.</source>
        <translation>Was du ausschaltest, verschwindet hier und in HealthLog, auf jedem Gerät. Deine Werte bleiben.</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="253"/>
        <source>Account</source>
        <translation>Konto</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="259"/>
        <source>%1 · HealthLog %2</source>
        <translation>%1 · HealthLog %2</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="269"/>
        <source>Sign out</source>
        <translation>Abmelden</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="289"/>
        <source>Sign out?</source>
        <translation>Abmelden?</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="291"/>
        <source>Sign out and delete</source>
        <translation>Abmelden und löschen</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="298"/>
        <source>Entries that are not in HealthLog yet may lie here, but cannot be read right now. Signing out deletes them from this device.</source>
        <translation>Hier liegen vielleicht Einträge, die noch nicht in HealthLog sind, sich aber gerade nicht lesen lassen. Beim Abmelden werden sie von diesem Gerät gelöscht.</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="300"/>
        <source>An entry is not in HealthLog yet. Signing out deletes it from this device.</source>
        <translation>Ein Eintrag ist noch nicht in HealthLog. Beim Abmelden wird er von diesem Gerät gelöscht.</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="301"/>
        <source>%1 entries are not in HealthLog yet. Signing out deletes them from this device.</source>
        <translation>%1 Einträge sind noch nicht in HealthLog. Beim Abmelden werden sie von diesem Gerät gelöscht.</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="294"/>
        <source>Changes from Health Connect that are not in HealthLog yet: %1. Signing out drops them from this device.</source>
        <translation>Änderungen aus Health Connect, die noch nicht in HealthLog sind: %1. Beim Abmelden verfallen sie auf diesem Gerät.</translation>
    </message>
    <message>
        <location filename="../qml/MoreView.qml" line="327"/>
        <source>Changes from Health Connect may still wait here, but the queue cannot be read right now. Signing out drops them from this device.</source>
        <translation>Hier warten vielleicht noch Änderungen aus Health Connect, die Warteschlange lässt sich aber gerade nicht lesen. Beim Abmelden verfallen sie auf diesem Gerät.</translation>
    </message>
</context>
<context>
    <name>OpenEntries</name>
    <message>
        <location filename="../qml/OpenEntries.qml" line="29"/>
        <source>Being sent …</source>
        <translation>Wird gesendet …</translation>
    </message>
    <message>
        <location filename="../qml/OpenEntries.qml" line="31"/>
        <source>Not accepted: %1</source>
        <translation>Nicht angenommen: %1</translation>
    </message>
    <message>
        <location filename="../qml/OpenEntries.qml" line="33"/>
        <source>Entered in another account.</source>
        <translation>In einem anderen Konto eingegeben.</translation>
    </message>
    <message>
        <location filename="../qml/OpenEntries.qml" line="35"/>
        <source>Entered before Kladde knew the account. Send it to the one signed in now?</source>
        <translation>Eingegeben, bevor Kladde das Konto kannte. An das jetzt angemeldete senden?</translation>
    </message>
    <message>
        <location filename="../qml/OpenEntries.qml" line="37"/>
        <source>Waits: %1</source>
        <translation>Wartet: %1</translation>
    </message>
    <message>
        <location filename="../qml/OpenEntries.qml" line="37"/>
        <source>Waits for the server.</source>
        <translation>Wartet auf den Server.</translation>
    </message>
    <message>
        <location filename="../qml/OpenEntries.qml" line="38"/>
        <source>It may have arrived already; taking it back here does not delete it there.</source>
        <translation>Vielleicht ist er schon angekommen; Zurücknehmen löscht ihn dort nicht.</translation>
    </message>
    <message>
        <location filename="../qml/OpenEntries.qml" line="43"/>
        <source>Not in HealthLog yet</source>
        <translation>Noch nicht in HealthLog</translation>
    </message>
    <message>
        <location filename="../qml/OpenEntries.qml" line="52"/>
        <source>Delete the earlier entries</source>
        <translation>Frühere Einträge löschen</translation>
    </message>
    <message>
        <location filename="../qml/OpenEntries.qml" line="71"/>
        <source>Send again</source>
        <translation>Noch einmal senden</translation>
    </message>
    <message>
        <location filename="../qml/OpenEntries.qml" line="71"/>
        <source>Send</source>
        <translation>Senden</translation>
    </message>
    <message>
        <location filename="../qml/OpenEntries.qml" line="78"/>
        <source>Take back</source>
        <translation>Zurücknehmen</translation>
    </message>
    <message>
        <location filename="../qml/OpenEntries.qml" line="78"/>
        <source>Discard</source>
        <translation>Verwerfen</translation>
    </message>
</context>
<context>
    <name>SetupPage</name>
    <message>
        <location filename="../qml/SetupPage.qml" line="12"/>
        <source>Connect HealthLog</source>
        <translation>HealthLog verbinden</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="31"/>
        <source>Server</source>
        <translation>Server</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="45"/>
        <source>Server address</source>
        <translation>Serveradresse</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="50"/>
        <source>Check</source>
        <translation>Prüfen</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="64"/>
        <source>HealthLog</source>
        <translation>HealthLog</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="65"/>
        <source>Version %1</source>
        <translation>Version %1</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="66"/>
        <source>Checking …</source>
        <translation>Prüfe …</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="80"/>
        <source>Second factor</source>
        <translation>Zweiter Faktor</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="80"/>
        <source>Account</source>
        <translation>Konto</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="86"/>
        <source>E-mail or user name</source>
        <translation>E-Mail oder Benutzername</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="94"/>
        <source>Password</source>
        <translation>Passwort</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="103"/>
        <source>Recovery code</source>
        <translation>Wiederherstellungscode</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="103"/>
        <source>Code from the authenticator app</source>
        <translation>Code aus der Authenticator-App</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="111"/>
        <source>Use a recovery code</source>
        <translation>Wiederherstellungscode verwenden</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="116"/>
        <source>Confirm</source>
        <translation>Bestätigen</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="116"/>
        <source>Sign in</source>
        <translation>Anmelden</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="136"/>
        <source>Sign in with %1</source>
        <translation>Mit %1 anmelden</translation>
    </message>
    <message>
        <location filename="../qml/SetupPage.qml" line="151"/>
        <source>Kladde keeps only a renewable sign-in in the system keychain, never the password. On Android the upload in the background uses this sign-in too.</source>
        <translation>Kladde behält nur eine erneuerbare Anmeldung im Schlüsselbund des Systems, nie das Passwort. Unter Android lädt der Abgleich im Hintergrund mit derselben Anmeldung hoch.</translation>
    </message>
</context>
<context>
    <name>SyncBridge</name>
    <message>
        <location filename="../syncbridge_none.cpp" line="18"/>
        <source>Health Connect exists only on Android. On Linux the watch will connect directly (planned).</source>
        <translation>Health Connect gibt es nur unter Android. Unter Linux verbindet sich die Uhr künftig direkt (geplant).</translation>
    </message>
    <message>
        <location filename="../syncbridge_android.cpp" line="50"/>
        <source>Health Connect is not installed or not up to date on this phone.</source>
        <translation>Health Connect ist auf diesem Telefon nicht installiert oder nicht aktuell.</translation>
    </message>
</context>
</TS>
