import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante
import Kladde.Core

// First start (and after signing out): the HealthLog address, then the sign-in, then the
// second factor if the account has one.
Kirigami.ScrollablePage {
    id: page
    title: qsTr("Connect HealthLog")

    readonly property bool needsMfa: account.state === Session.NeedsMfa
    readonly property bool working: account.state === Session.SigningIn || account.state === Session.Restoring

    // The way through the server's page comes first, where it finds back (passkeys work there).
    readonly property bool inBrowser: account.hasBrowser && !needsMfa

    // A server for SSO alone takes no password.
    readonly property bool withPassword: !needsMfa && !(inBrowser && account.ssoOnly)

    function openBrowser(way) {
        account.server = serverField.text
        account.loginInBrowser(way)
    }

    // A known server is checked at once: the SSO button shows only after the check.
    Component.onCompleted: checkNewServer()

    function checkNewServer() {
        if (account.server.length > 0 && account.probe === Account.Unknown) {
            account.checkServer()
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        SetupSteps {
            Layout.fillWidth: true
            current: page.needsMfa || account.probe === Account.Reachable ? 1 : 0
        }
        KanteHeading {
            level: 4
            text: qsTr("Server")
        }
        KanteTextField {
            id: serverField
            Layout.fillWidth: true
            placeholderText: "https://hl.example.org"
            text: account.server
            enabled: !page.needsMfa && !page.working
            inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase
            // Checked right away: a server too old is named before the sign-in.
            onEditingFinished: {
                account.server = text
                page.checkNewServer()
            }
            Accessible.name: qsTr("Server address")
        }
        RowLayout {
            Layout.fillWidth: true
            KanteButton {
                text: qsTr("Check")
                busy: account.probe === Account.Checking
                enabled: serverField.text.length > 0 && !busy && !page.needsMfa
                onClicked: {
                    account.server = serverField.text
                    account.checkServer()
                }
            }
            KanteStatusLight {
                Layout.fillWidth: true
                visible: account.probe !== Account.Unknown
                status: account.probe === Account.Reachable ? KanteStatusLight.State.Ok
                      : account.probe === Account.Checking ? KanteStatusLight.State.Warn
                      : KanteStatusLight.State.Bad
                name: qsTr("HealthLog")
                detail: account.probe === Account.Reachable ? qsTr("Version %1").arg(account.serverVersion)
                      : account.probe === Account.Checking ? qsTr("Checking …")
                      : account.probeError
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            type: Kirigami.MessageType.Warning
            visible: account.serverTooOld.length > 0
            text: account.serverTooOld
        }

        KanteHeading {
            level: 4
            text: page.needsMfa ? qsTr("Second factor") : qsTr("Account")
        }
        KanteButton {
            Layout.fillWidth: true
            visible: page.inBrowser && !account.ssoOnly
            text: qsTr("Sign in on the server's page")
            emphasis: KanteButton.Emphasis.Primary
            enabled: account.probe === Account.Reachable && !page.working
            onClicked: page.openBrowser(Session.Page)
        }
        QQC2.Label {
            Layout.fillWidth: true
            visible: page.inBrowser && !account.ssoOnly
            wrapMode: Text.Wrap
            font: KanteStyle.smallFont
            color: KanteStyle.mutedTextColor
            text: qsTr("Opens the browser: with password or passkey, then back to Kladde.")
        }
        KanteButton {
            Layout.fillWidth: true
            visible: page.inBrowser && account.ssoLabel.length > 0
            text: qsTr("Sign in with %1").arg(account.ssoLabel)
            emphasis: account.ssoOnly ? KanteButton.Emphasis.Primary : KanteButton.Emphasis.Normal
            enabled: !page.working
            onClicked: page.openBrowser(Session.Sso)
        }
        KanteSectionLabel {
            Layout.topMargin: Kirigami.Units.largeSpacing
            visible: page.inBrowser && !account.ssoOnly
            text: qsTr("Or here with the password")
        }
        KanteTextField {
            id: emailField
            Layout.fillWidth: true
            visible: page.withPassword
            placeholderText: qsTr("E-mail or user name")
            inputMethodHints: Qt.ImhEmailCharactersOnly | Qt.ImhNoAutoUppercase
            Accessible.name: placeholderText
        }
        KanteTextField {
            id: passwordField
            Layout.fillWidth: true
            visible: page.withPassword
            placeholderText: qsTr("Password")
            echoMode: TextInput.Password
            Accessible.name: placeholderText
            onAccepted: signIn.clicked()
        }
        KanteTextField {
            id: codeField
            Layout.fillWidth: true
            visible: page.needsMfa
            placeholderText: recovery.checked ? qsTr("Recovery code") : qsTr("Code from the authenticator app")
            inputMethodHints: recovery.checked ? Qt.ImhNoAutoUppercase : Qt.ImhDigitsOnly
            Accessible.name: placeholderText
            onAccepted: signIn.clicked()
        }
        KanteSwitch {
            id: recovery
            visible: page.needsMfa && account.recoveryAllowed
            text: qsTr("Use a recovery code")
        }
        KanteButton {
            id: signIn
            Layout.fillWidth: true
            visible: page.needsMfa || page.withPassword
            text: page.needsMfa ? qsTr("Confirm") : qsTr("Sign in")
            emphasis: page.inBrowser ? KanteButton.Emphasis.Normal : KanteButton.Emphasis.Primary
            busy: page.working
            enabled: !busy && (page.needsMfa ? codeField.text.length > 0
                                             : serverField.text.length > 0 && emailField.text.length > 0
                                               && passwordField.text.length > 0)
            onClicked: {
                if (page.needsMfa) {
                    account.verifyMfa(codeField.text, recovery.checked)
                    codeField.text = ""
                } else {
                    account.server = serverField.text
                    account.login(emailField.text, passwordField.text)
                    passwordField.text = ""
                }
            }
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            type: Kirigami.MessageType.Error
            visible: account.error.length > 0
            text: account.error
        }
        QQC2.Label {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.largeSpacing
            wrapMode: Text.Wrap
            color: KanteStyle.mutedTextColor
            text: qsTr("Kladde keeps only a renewable sign-in in the system keychain, never the password. On Android the upload in the background uses this sign-in too.")
        }
    }
}
