import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante

// The tabs, as the iOS app's tab bar: Home, Medication (while HealthLog's module is on), Log,
// History, More.
Kirigami.Page {
    id: main
    title: open.label
    padding: 0

    readonly property var order: ["home", "medicine", "log", "history", "more"]
    readonly property var shown: [
        { key: "home", label: qsTr("Home"), icon: "go-home" },
        { key: "medicine", label: qsTr("Medication"), icon: "view-calendar-list" },
        { key: "log", label: qsTr("Log"), icon: "list-add" },
        { key: "history", label: qsTr("History"), icon: "office-chart-line" },
        { key: "more", label: qsTr("More"), icon: "application-menu" }
    ].filter(t => t.key !== "medicine" || medications.available)
    readonly property var open: shown.find(t => t.key === applicationWindow().tab) ?? shown[0]
    // The open tab went with its module: the window is told which one stands there now.
    onOpenChanged: applicationWindow().tab = open.key

    // Home's tiles open the history of their kind; one without a history (BMI) opens nothing.
    function showHistory(kind) {
        if (history.kinds.indexOf(kind) < 0) {
            return
        }
        history.kind = kind
        applicationWindow().tab = "history"
    }

    function showEntries(kind) {
        entries.open(kind)
        showBeside("EntriesPage.qml")
    }
    function showTakes(id, name) {
        takes.open(id, name)
        showBeside("TakesPage.qml")
    }
    function showWorkouts() {
        workouts.reload()
        showBeside("WorkoutsPage.qml")
    }
    // Beside this page on a wide window: the same page may be there already, or the other.
    property string beside: ""
    function showBeside(file) {
        const pages = applicationWindow().pageStack
        if (pages.depth > 1 && beside === file) {
            return
        }
        if (pages.depth > 1) {
            pages.pop(main)
        }
        beside = file
        pages.push(Qt.resolvedUrl(file))
    }

    // Android's Back key: an open form or arranging goes first; false: neither was on.
    function back() {
        const tab = applicationWindow().tab
        return tab === "home" && home.back() || tab === "log" && log.back() || tab === "medicine" && medicine.back()
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: main.order.indexOf(main.open.key)

        HomeView {
            id: home
            onOpen: kind => main.showHistory(kind)
            onOpenLog: applicationWindow().tab = "log"
            onEnter: kind => {
                log.open(kind)
                applicationWindow().tab = "log"
            }
        }
        MedicineView {
            id: medicine
            onOpenTakes: (id, name) => main.showTakes(id, name)
        }
        LogView {
            id: log
            onSaved: applicationWindow().tab = "home"
            onOpenEntries: kind => main.showEntries(kind)
        }
        HistoryView {
            onOpenEntries: kind => main.showEntries(kind)
            onOpenWorkouts: main.showWorkouts()
        }
        MoreView {}
    }

    footer: KanteTabBar {
        id: tabs
        // Five names do not fit on a phone: there only the open tab has its own.
        readonly property bool narrow: main.width < Kirigami.Units.gridUnit * 30
        model: main.shown.map(t => narrow && t !== main.open ? "" : t.label)
        names: main.shown.map(t => t.label)
        icons: main.shown.map(t => t.icon)
        currentIndex: main.shown.indexOf(main.open)
        onActivated: index => applicationWindow().tab = main.shown[index].key
    }
}
