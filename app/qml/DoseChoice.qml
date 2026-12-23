import QtQuick

// Which dose's form is open and the time chosen in it. It lives beside the rows: they are made
// anew with every change of medications, a dose falling due included.
QtObject {
    // The dose by its id and slot; empty: none.
    property string key: ""
    property int hour: 0
    property int minute: 0

    // Dealt with meanwhile, it takes its form along.
    readonly property Connections watch: Connections {
        target: medications
        function onChanged() {
            if (!medications.today.some(d => d.open && d.id + d.slot === key) && !medications.list.some(m => m.takable && m.id === key)) {
                close()
            }
        }
    }

    function toggle(of) {
        const now = new Date()
        hour = now.getHours()
        minute = now.getMinutes()
        key = key === of ? "" : of
    }
    // false: nothing was open.
    function close() {
        const was = key.length > 0
        key = ""
        return was
    }
}
