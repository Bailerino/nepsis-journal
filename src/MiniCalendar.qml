import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var winRoot
    // False when there is no room for the month, whatever the user prefers.
    property bool roomy: true
    readonly property bool expanded: roomy && backend.miniCalendarExpanded
    // One width for the weekday letters and the days, so they line up.
    readonly property real cellWidth: Math.floor(width / 7)
    // The day of the page that is open. The journal has none for the days to
    // come, but the Church's year does.
    readonly property bool lookingAhead: winRoot.activeView === "day"
    readonly property string selectedIso: lookingAhead ? backend.churchDay.dateIso : backend.currentDateIso
    signal datePicked(string dateIso)

    property int displayYear
    property int displayMonth
    property int refreshTick: 0

    function showSelectedMonth() {
        displayYear = Number(selectedIso.slice(0, 4))
        displayMonth = Number(selectedIso.slice(5, 7))
    }
    onSelectedIsoChanged: showSelectedMonth()
    Component.onCompleted: showSelectedMonth()

    function stepMonth(delta) {
        let m = displayMonth + delta
        let y = displayYear
        while (m < 1) { m += 12; y -= 1 }
        while (m > 12) { m -= 12; y += 1 }
        displayYear = y
        displayMonth = m
    }

    Connections {
        target: backend
        function onHistoryChanged() { root.refreshTick += 1 }
        function onLiturgicalChanged() { root.refreshTick += 1 }
        function onTodayChanged() { root.refreshTick += 1 }
    }

    spacing: root.winRoot.px(6)

    component StepLabel: Label {
        id: step
        signal clicked()
        visible: root.expanded
        font.pixelSize: root.winRoot.px(16)
        color: stepHover.hovered ? theme.foreground : root.winRoot.textMuted
        leftPadding: root.winRoot.px(6)
        rightPadding: root.winRoot.px(6)

        HoverHandler { id: stepHover }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: step.clicked()
        }
    }

    // The month; a click folds the days away.
    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: root.winRoot.px(10)
        spacing: 0

        Label {
            Layout.fillWidth: true
            text: {
                void(translator.language)
                return backend.formatMonthYear(root.displayYear, root.displayMonth)
            }
            font.family: root.winRoot.serifFont
            font.pixelSize: root.winRoot.px(17)
            color: monthHover.hovered ? theme.foreground : root.winRoot.textSecondary

            HoverHandler { id: monthHover; enabled: root.roomy }
            MouseArea {
                anchors.fill: parent
                enabled: root.roomy
                cursorShape: Qt.PointingHandCursor
                onClicked: backend.setMiniCalendarExpanded(!backend.miniCalendarExpanded)
            }
        }

        StepLabel {
            text: root.winRoot.rightToLeft ? "›" : "‹"
            onClicked: root.stepMonth(-1)
        }
        StepLabel {
            text: root.winRoot.rightToLeft ? "‹" : "›"
            onClicked: root.stepMonth(1)
        }
    }

    Grid {
        visible: root.expanded
        columns: 7

        Repeater {
            model: {
                void(translator.language)
                return backend.calendarWeekdayHeaders()
            }
            delegate: Label {
                required property string modelData
                required property int index
                objectName: "weekday_" + index
                width: root.cellWidth
                bottomPadding: root.winRoot.px(4)
                horizontalAlignment: Text.AlignHCenter
                text: modelData
                font.pixelSize: root.winRoot.textCaption
                color: root.winRoot.textMuted
            }
        }

        Repeater {
            model: {
                void(root.refreshTick)
                void(translator.language)
                // Only the weeks that hold a day of this month.
                const days = backend.calendarMonthDays(root.displayYear, root.displayMonth)
                let end = days.length
                while (end > 7 && !days[end - 7].inMonth)
                    end -= 7
                return days.slice(0, end)
            }

            delegate: Item {
                id: cell
                required property var modelData
                required property int index
                readonly property bool selected: modelData.dateIso === root.selectedIso
                readonly property bool reachable: !modelData.isFuture || root.lookingAhead
                objectName: "day_" + index
                width: root.cellWidth
                height: root.winRoot.px(25)

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 1
                    radius: Math.min(4, theme.radius)
                    color: cell.selected
                        ? Qt.alpha(theme.accent, 0.22)
                        : (cellHover.hovered && cell.reachable ? Qt.alpha(theme.foreground, 0.08) : "transparent")
                    border.width: 1
                    border.color: cell.selected ? theme.accent
                        : (cell.modelData.isToday ? root.winRoot.borderStrong : "transparent")
                }

                // Great feasts are written in gold.
                Label {
                    anchors.centerIn: parent
                    text: cell.modelData.day
                    font.pixelSize: root.winRoot.px(12)
                    font.weight: cell.modelData.isGreatFeast ? Font.DemiBold : Font.Normal
                    color: cell.modelData.isGreatFeast ? root.winRoot.goldLeaf : theme.foreground
                    opacity: cell.modelData.inMonth ? (cell.reachable ? 1.0 : 0.55) : 0.35
                }

                // Something was written that day.
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 3
                    width: 3
                    height: 3
                    radius: 1.5
                    visible: cell.modelData.written
                    color: root.winRoot.textMuted
                }

                HoverHandler { id: cellHover }
                ToolTip.visible: cellHover.hovered && cell.modelData.tooltip.length > 0
                ToolTip.text: cell.modelData.tooltip
                MouseArea {
                    anchors.fill: parent
                    enabled: cell.reachable
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: root.datePicked(cell.modelData.dateIso)
                }
            }
        }
    }
}
