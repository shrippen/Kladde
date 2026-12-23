import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kante

// The four tabs, as the iOS app's tab bar (without medication, which Kladde does not do):
// Home, Log, History, More.
Kirigami.Page {
    id: page
    title: tabs.model[tabs.currentIndex]
    padding: 0

    // Home's tiles open the history of their kind; one without a history (BMI) opens nothing.
    function showHistory(kind) {
        if (history.kinds.indexOf(kind) < 0) {
            return
        }
        history.kind = kind
        applicationWindow().tab = 2
    }

    function showEntries(kind) {
        const pages = applicationWindow().pageStack
        entries.open(kind)
        // Beside this page on a wide window: the same kind of page is there already.
        if (pages.depth === 1) {
            pages.push(Qt.resolvedUrl("EntriesPage.qml"))
        }
    }

    // Android's Back key: an open form or arranging goes first; false: neither was on.
    function back() {
        const tab = applicationWindow().tab
        return tab === 0 && home.back() || tab === 1 && log.back()
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: tabs.currentIndex

        HomeView {
            id: home
            onOpen: kind => page.showHistory(kind)
            onOpenLog: applicationWindow().tab = 1
        }
        LogView {
            id: log
            onSaved: applicationWindow().tab = 0
            onOpenEntries: kind => page.showEntries(kind)
        }
        HistoryView {
            onOpenEntries: kind => page.showEntries(kind)
        }
        MoreView {}
    }

    footer: KanteTabBar {
        id: tabs
        model: [qsTr("Home"), qsTr("Log"), qsTr("History"), qsTr("More")]
        icons: ["go-home", "list-add", "office-chart-line", "application-menu"]
        currentIndex: applicationWindow().tab
        onActivated: index => applicationWindow().tab = index
    }
}
