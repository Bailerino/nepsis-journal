import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    required property var winRoot
    signal datePicked(string dateIso)

    property int displayYear: backend.currentDate.getFullYear()
    property int displayMonth: backend.currentDate.getMonth() + 1
    property int refreshTick: 0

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
        function onEntryChanged() {
            const d = backend.currentDate
            if (d && d.getFullYear) {
                root.displayYear = d.getFullYear()
                root.displayMonth = d.getMonth() + 1
            }
            root.refreshTick += 1
        }
        function onHistoryChanged() { root.refreshTick += 1 }
        function onLiturgicalChanged() { root.refreshTick += 1 }
        function onTodayChanged() { root.refreshTick += 1 }
    }

    color: root.winRoot.surfaceCard
    border.color: root.winRoot.borderSubtle
    border.width: 1
    radius: theme.radius
    implicitHeight: calCol.implicitHeight + 18

    ColumnLayout {
        id: calCol
        anchors.fill: parent
        anchors.margins: 9
        spacing: 6

        // Month header + collapse toggle.
        RowLayout {
            Layout.fillWidth: true
            spacing: 4

            Label {
                text: backend.miniCalendarExpanded ? "▾" : "▸"
                font.pixelSize: 11
                color: root.winRoot.textMuted
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -4
                    cursorShape: Qt.PointingHandCursor
                    onClicked: backend.setMiniCalendarExpanded(!backend.miniCalendarExpanded)
                }
            }

            Label {
                Layout.fillWidth: true
                text: {
                    void(translator.language)
                    return backend.formatMonthYear(root.displayYear, root.displayMonth)
                }
                font.pixelSize: 12
                font.weight: Font.DemiBold
                color: theme.foreground

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: backend.setMiniCalendarExpanded(!backend.miniCalendarExpanded)
                }
            }

            Label {
                visible: backend.miniCalendarExpanded
                text: root.winRoot.rightToLeft ? "›" : "‹"
                font.pixelSize: 15
                color: prevHover.hovered ? theme.foreground : root.winRoot.textMuted
                leftPadding: 4
                rightPadding: 4

                HoverHandler { id: prevHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.stepMonth(-1)
                }
            }

            Label {
                visible: backend.miniCalendarExpanded
                text: root.winRoot.rightToLeft ? "‹" : "›"
                font.pixelSize: 15
                color: nextHover.hovered ? theme.foreground : root.winRoot.textMuted
                leftPadding: 4
                rightPadding: 4

                HoverHandler { id: nextHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.stepMonth(1)
                }
            }
        }

        // Weekday headers.
        GridLayout {
            visible: backend.miniCalendarExpanded
            Layout.fillWidth: true
            columns: 7
            columnSpacing: 2
            rowSpacing: 2

            Repeater {
                model: {
                    void(translator.language)
                    return backend.calendarWeekdayHeaders()
                }
                delegate: Label {
                    required property string modelData
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: modelData
                    font.pixelSize: 10
                    font.weight: Font.Medium
                    color: root.winRoot.textMuted
                }
            }
        }

        // 6x7 day cells.
        GridLayout {
            visible: backend.miniCalendarExpanded
            Layout.fillWidth: true
            columns: 7
            columnSpacing: 2
            rowSpacing: 2

            Repeater {
                model: {
                    void(root.refreshTick)
                    void(translator.language)
                    return backend.calendarMonthDays(root.displayYear, root.displayMonth)
                }

                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredHeight: 27
                    radius: Math.min(4, theme.radius)
                    color: modelData.isSelected
                        ? theme.accent
                        : (cellHover.hovered && !modelData.isFuture
                           ? Qt.alpha(theme.foreground, 0.08)
                           : "transparent")
                    border.color: modelData.isToday && !modelData.isSelected
                        ? Qt.alpha(root.winRoot.goldLeaf, 0.85)
                        : "transparent"
                    border.width: 1
                    opacity: modelData.isFuture ? 0.28 : (modelData.inMonth ? 1.0 : 0.42)

                    // Tiny liturgical feast dot in upper corner.
                    Rectangle {
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.topMargin: 3
                        anchors.rightMargin: 3
                        width: 3
                        height: 3
                        radius: 1.5
                        visible: modelData.isGreatFeast && !modelData.isSelected
                        color: root.winRoot.goldLeaf
                    }

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 1

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: modelData.day
                            font.pixelSize: 11
                            font.weight: (modelData.isSelected || modelData.isToday) ? Font.DemiBold : Font.Normal
                            color: modelData.isSelected ? theme.accentForeground : theme.foreground
                        }

                        RowLayout {
                            Layout.alignment: Qt.AlignHCenter
                            spacing: 2
                            visible: modelData.hasMorning || modelData.hasEvening || modelData.hasReflection

                            Rectangle {
                                Layout.preferredWidth: 3
                                Layout.preferredHeight: 3
                                radius: 1.5
                                visible: modelData.hasMorning
                                color: modelData.isSelected ? theme.accentForeground : root.winRoot.goldLeaf
                            }
                            Rectangle {
                                Layout.preferredWidth: 3
                                Layout.preferredHeight: 3
                                radius: 1.5
                                visible: modelData.hasEvening
                                color: modelData.isSelected ? theme.accentForeground : theme.accent
                            }
                            Rectangle {
                                Layout.preferredWidth: 3
                                Layout.preferredHeight: 3
                                radius: 1.5
                                visible: modelData.hasReflection && !modelData.hasMorning && !modelData.hasEvening
                                color: modelData.isSelected ? theme.accentForeground : root.winRoot.textSecondary
                            }
                        }
                    }

                    HoverHandler { id: cellHover }
                    ToolTip.visible: cellHover.hovered && modelData.tooltip.length > 0
                    ToolTip.text: modelData.tooltip
                    MouseArea {
                        anchors.fill: parent
                        enabled: !modelData.isFuture
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: {
                            backend.selectDate(modelData.dateIso)
                            root.datePicked(modelData.dateIso)
                        }
                    }
                }
            }
        }
    }
}
