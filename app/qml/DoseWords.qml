import QtQuick
import Kladde.Core

// What the pages say of how a planned dose stands.
QtObject {
    function word(state) {
        switch (state) {
        case EntryKind.Due: return qsTr("due")
        case EntryKind.Overdue: return qsTr("late")
        case EntryKind.Taken: return qsTr("taken")
        case EntryKind.Skipped: return qsTr("skipped")
        case EntryKind.Missed: return qsTr("missed")
        case EntryKind.Unsure: return qsTr("being corrected")
        }
        return qsTr("later")
    }
    // `at`: when it was taken, in words; empty: it was not.
    function taken(at, late) {
        return at.length === 0 ? "" : late ? qsTr("taken late, %1").arg(at) : qsTr("taken %1").arg(at)
    }
}
