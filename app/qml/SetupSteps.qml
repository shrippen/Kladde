import QtQuick
import Kante

// Where the setup stands (Lastenheft LF-04). What a phone alone needs comes after the sign-in
// and may be skipped.
KanteSteps {
    model: [qsTr("Server"), qsTr("Sign-in")].concat(Qt.platform.os === "android" || sync.available
        ? [qsTr("Health Connect"), qsTr("Notifications"), qsTr("Look back")] : [])
    stepText: qsTr("Step %1 of %2")
    stateNames: ({
        done: qsTr("done"),
        current: qsTr("current"),
        upcoming: qsTr("still to come"),
        skipped: qsTr("skipped"),
        error: qsTr("error")
    })
}
