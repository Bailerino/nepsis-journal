import QtQuick
import Quickshell.Io
import qs.Commons as Commons
import qs.Ui
import "Day.js" as Day

// The day of the Church's year on the bar: the cross, beside it the feast that
// is kept and what may be eaten, and the rest on hovering. A click opens the
// day in Nepsis. All of it is what `nepsis today --json` prints, which reads
// the calendar and never the journal: nothing that was written, and no one's
// name, can come up here.
BarWidget {
    id: root

    moduleName: "bailerino.nepsis"
    implicitWidth: button.implicitWidth
    implicitHeight: button.implicitHeight

    // Null until Nepsis has told it, and when it can't.
    property var day: null
    property bool failed: false
    // `omarchy bar set bailerino.nepsis words false` keeps a word, not a value.
    readonly property bool hasWords: !vertical && String(setting("words", true)) !== "false"

    // Asked while it is still answering, it answers once more after that.
    function refresh() {
        asking.running = true
    }

    // A timer sleeps while the computer does, and midnight goes by. The screen
    // is locked before that, so the date is looked at again as it is unlocked,
    // and when the pointer comes to ask.
    function catchUp() {
        const now = new Date()
        midnight.interval = Day.untilMidnight(now)
        midnight.restart()
        if (!day || !Day.isFor(day, now))
            refresh()
    }

    Component.onCompleted: catchUp()

    Timer {
        id: midnight
        objectName: "midnight"
        onTriggered: root.catchUp()
    }

    Connections {
        target: root.bar
        function onSessionLockedChanged() {
            if (!root.bar.sessionLocked)
                root.catchUp()
        }
    }

    Connections {
        target: Commons.I18n
        function onLanguageChanged() {
            root.refresh()
        }
    }

    // Which calendar and archdiocese to go by. Saving puts another file in its
    // place, so it is watched anew each time. It is never read here.
    FileView {
        id: settingsFile
        path: root.day ? root.day.settings : ""
        watchChanges: true
        preload: false
        printErrors: false
        onFileChanged: {
            reload()
            root.refresh()
        }
    }

    Process {
        id: asking
        command: ["nepsis", "today", "--json"]
        stdout: StdioCollector { id: printed }

        property bool succeeded: false
        onExited: exitCode => succeeded = exitCode === 0
        // It stops running without ever having exited when there is no nepsis.
        onRunningChanged: {
            if (running) {
                succeeded = false
                return
            }
            root.day = succeeded ? Day.read(printed.text) : null
            root.failed = !root.day
        }
    }

    Commons.Translations {
        id: strings
        directory: Qt.resolvedUrl("i18n")
    }

    BarIconButton {
        id: button
        anchors.fill: parent
        bar: root.bar
        slotSize: Commons.Style.bar.statusSlot
        iconComponent: Component {
            Cross { color: button.foreground }
        }
        labelText: root.day && root.hasWords ? Day.words(root.day) : ""
        dimmed: root.failed
        tooltipText: root.day ? Day.details(root.day) : root.failed ? strings.t("unknown") : ""
        onPressed: root.bar.run("nepsis --mode day")
        onTooltipHoveredChanged: if (tooltipHovered) root.catchUp()
        // The bar was given the text as the pointer came.
        onTooltipTextChanged: if (tooltipHovered) root.bar.showTooltip(button, tooltipText)
    }
}
