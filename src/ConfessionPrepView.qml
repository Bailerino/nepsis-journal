import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var winRoot
    signal backRequested()
    signal openDateRequested(string dateIso)

    property bool copiedFeedback: false
    property bool confirmMarkOpen: false
    property bool clearNotesOnMark: true

    Timer {
        id: copiedTimer
        interval: 2200
        onTriggered: root.copiedFeedback = false
    }

    spacing: 20

    // Header row.
    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            Label {
                text: qsTr("CONFESSION PREPARATION")
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
                color: root.winRoot.goldLeaf
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Gather your examinations gently before God.")
                font.family: root.winRoot.serifFont
                font.pixelSize: 23
                wrapMode: Text.Wrap
                color: theme.foreground
            }

            Label {
                visible: backend.lastConfessionDate.length > 0
                text: qsTr("Last marked confession: %1").arg(backend.lastConfessionDate)
                font.pixelSize: 12
                color: root.winRoot.textMuted
            }
        }

        Rectangle {
            Layout.preferredWidth: backLbl.implicitWidth + 24
            Layout.preferredHeight: 34
            radius: theme.radius
            color: backHover.hovered ? Qt.alpha(theme.foreground, 0.08) : "transparent"
            border.color: root.winRoot.borderStrong
            border.width: 1

            Label {
                id: backLbl
                anchors.centerIn: parent
                text: qsTr("Back to journal")
                font.pixelSize: 12
                font.weight: Font.Medium
                color: root.winRoot.textSecondary
            }

            HoverHandler { id: backHover }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.backRequested()
            }
        }
    }

    // Window selector & options.
    RowLayout {
        Layout.fillWidth: true
        spacing: 8

        Repeater {
            model: [
                { key: "since_last", label: qsTr("Since last") },
                { key: "30d", label: qsTr("30 days") },
                { key: "90d", label: qsTr("90 days") },
                { key: "all", label: qsTr("All") }
            ]

            delegate: Rectangle {
                required property var modelData
                readonly property bool active: backend.confessionRange === modelData.key
                Layout.preferredWidth: pillLbl.implicitWidth + 22
                Layout.preferredHeight: 30
                radius: Math.min(4, theme.radius)
                color: active ? root.winRoot.goldSoft : "transparent"
                border.color: active ? Qt.alpha(root.winRoot.goldLeaf, 0.55) : root.winRoot.borderSubtle
                border.width: 1

                Label {
                    id: pillLbl
                    anchors.centerIn: parent
                    text: modelData.label
                    font.pixelSize: 12
                    font.weight: active ? Font.DemiBold : Font.Normal
                    color: active ? root.winRoot.goldLeaf : root.winRoot.textSecondary
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: backend.setConfessionRange(modelData.key)
                }
            }
        }

        Item { Layout.fillWidth: true }

        // Toggle morning watchfulness inclusion.
        Rectangle {
            Layout.preferredWidth: watchToggleLbl.implicitWidth + 20
            Layout.preferredHeight: 30
            radius: Math.min(4, theme.radius)
            color: backend.includeMorningWatchfulness ? Qt.alpha(theme.accent, 0.16) : "transparent"
            border.color: backend.includeMorningWatchfulness ? Qt.alpha(theme.accent, 0.55) : root.winRoot.borderSubtle
            border.width: 1

            Label {
                id: watchToggleLbl
                anchors.centerIn: parent
                text: qsTr("Include morning watchfulness")
                font.pixelSize: 11
                color: backend.includeMorningWatchfulness ? theme.accent : root.winRoot.textSecondary
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: backend.setIncludeMorningWatchfulness(!backend.includeMorningWatchfulness)
            }
        }
    }

    // Recurring states of the heart in this window.
    Rectangle {
        Layout.fillWidth: true
        visible: backend.confessionStateCounts.length > 0
        color: root.winRoot.surfaceCard
        border.color: root.winRoot.borderSubtle
        border.width: 1
        radius: theme.radius
        implicitHeight: statesCol.implicitHeight + 32

        ColumnLayout {
            id: statesCol
            anchors.fill: parent
            anchors.margins: 16
            spacing: 10

            Label {
                text: qsTr("RECURRING STATES OF THE HEART")
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
                color: root.winRoot.goldLeaf
            }

            Flow {
                Layout.fillWidth: true
                spacing: 8

                Repeater {
                    model: backend.confessionStateCounts
                    delegate: Rectangle {
                        required property var modelData
                        implicitWidth: stateChipLbl.implicitWidth + 20
                        implicitHeight: 28
                        radius: Math.min(4, theme.radius)
                        color: root.winRoot.goldSoft
                        border.color: Qt.alpha(root.winRoot.goldLeaf, 0.35)
                        border.width: 1

                        Label {
                            id: stateChipLbl
                            anchors.centerIn: parent
                            text: qsTr("%1 · %2").arg(root.winRoot.stateLabel(modelData.stateKey)).arg(modelData.count)
                            font.pixelSize: 12
                            color: theme.foreground
                        }
                    }
                }
            }
        }
    }

    // Personal distilled notes scratchpad (saved to confession-prep.md).
    PromptCard {
        id: prepNotesCard
        Layout.fillWidth: true
        winRoot: root.winRoot
        eyebrow: qsTr("PERSONAL NOTES FOR CONFESSION")
        question: qsTr("Distill the patterns you wish to bring quietly to confession.")
        placeholder: qsTr("Write honest, brief notes for yourself—saved privately in confession-prep.md…")
        initialText: backend.confessionNotes
        editorObjectName: "confessionNotesEditor"
        minEditorHeight: 110
        onEdited: function(v) { backend.setConfessionNotes(v) }

        Connections {
            target: backend
            function onConfessionNotesChanged() {
                prepNotesCard.syncText(backend.confessionNotes)
            }
        }
    }

    // Action row: copy summary & mark confessed.
    RowLayout {
        Layout.fillWidth: true
        spacing: 10

        Rectangle {
            Layout.preferredWidth: copyLbl.implicitWidth + 24
            Layout.preferredHeight: 34
            radius: theme.radius
            color: copyHover.hovered ? root.winRoot.goldSoft : "transparent"
            border.color: Qt.alpha(root.winRoot.goldLeaf, 0.50)
            border.width: 1

            Label {
                id: copyLbl
                anchors.centerIn: parent
                text: root.copiedFeedback ? qsTr("Copied summary") : qsTr("Copy summary")
                font.pixelSize: 12
                font.weight: Font.Medium
                color: root.winRoot.goldLeaf
            }

            HoverHandler { id: copyHover }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    if (backend.copyConfessionSummary()) {
                        root.copiedFeedback = true
                        copiedTimer.restart()
                    }
                }
            }
        }

        Item { Layout.fillWidth: true }

        Rectangle {
            objectName: "markConfessedButton"
            Layout.preferredWidth: markLbl.implicitWidth + 24
            Layout.preferredHeight: 34
            radius: theme.radius
            color: markHover.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent

            Label {
                id: markLbl
                anchors.centerIn: parent
                text: qsTr("Mark confessed today")
                font.pixelSize: 12
                font.weight: Font.DemiBold
                color: theme.accentForeground
            }

            HoverHandler { id: markHover }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.confirmMarkOpen = !root.confirmMarkOpen
            }
        }
    }

    // Gentle inline confirmation card before advancing the confession bookmark.
    Rectangle {
        Layout.fillWidth: true
        visible: root.confirmMarkOpen
        color: root.winRoot.surfaceCard
        border.color: Qt.alpha(root.winRoot.goldLeaf, 0.55)
        border.width: 1
        radius: theme.radius
        implicitHeight: confirmCol.implicitHeight + 28

        ColumnLayout {
            id: confirmCol
            anchors.fill: parent
            anchors.margins: 14
            spacing: 10

            Label {
                Layout.fillWidth: true
                text: qsTr("Advance your confession bookmark to today? Your daily journal entries will never be deleted.")
                font.pixelSize: 13
                wrapMode: Text.Wrap
                color: theme.foreground
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                CheckBox {
                    checked: root.clearNotesOnMark
                    text: qsTr("Also clear personal confession notes")
                    onToggled: root.clearNotesOnMark = checked
                }

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Cancel")
                    flat: true
                    onClicked: root.confirmMarkOpen = false
                }

                Button {
                    text: qsTr("Confirm")
                    highlighted: true
                    onClicked: {
                        backend.markConfessedToday(root.clearNotesOnMark)
                        root.confirmMarkOpen = false
                    }
                }
            }
        }
    }

    // Gathered Examination of Conscience entries.
    Label {
        text: qsTr("GATHERED EXAMINATIONS (%1)").arg(backend.confessionItems.length)
        font.pixelSize: 10
        font.weight: Font.DemiBold
        font.letterSpacing: 1.4
        color: root.winRoot.goldLeaf
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 12
        visible: backend.confessionItems.length > 0

        Repeater {
            model: backend.confessionItems
            delegate: Rectangle {
                required property var modelData
                Layout.fillWidth: true
                color: root.winRoot.surfaceCard
                border.color: cardHover.hovered ? Qt.alpha(root.winRoot.goldLeaf, 0.45) : root.winRoot.borderSubtle
                border.width: 1
                radius: theme.radius
                implicitHeight: entryCol.implicitHeight + 28

                ColumnLayout {
                    id: entryCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Label {
                            text: root.winRoot.formatLongDate(modelData.date)
                            font.family: root.winRoot.serifFont
                            font.pixelSize: 17
                            font.weight: Font.DemiBold
                            color: root.winRoot.goldLeaf
                        }

                        Item { Layout.fillWidth: true }

                        Label {
                            text: qsTr("Open day")
                            font.pixelSize: 11
                            color: cardHover.hovered ? theme.accent : root.winRoot.textMuted
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: modelData.examination && modelData.examination.length > 0
                        text: modelData.examination
                        font.pixelSize: 14
                        lineHeight: 1.45
                        wrapMode: Text.Wrap
                        color: theme.foreground
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: modelData.watchfulness && modelData.watchfulness.length > 0
                        text: qsTr("Morning watchfulness: %1").arg(modelData.watchfulness)
                        font.pixelSize: 13
                        font.italic: true
                        lineHeight: 1.4
                        wrapMode: Text.Wrap
                        color: root.winRoot.textSecondary
                    }
                }

                HoverHandler { id: cardHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        backend.selectDate(modelData.dateIso)
                        root.openDateRequested(modelData.dateIso)
                    }
                }
            }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        visible: backend.confessionItems.length === 0
        color: root.winRoot.surfaceCard
        border.color: root.winRoot.borderSubtle
        border.width: 1
        radius: theme.radius
        implicitHeight: 92

        Label {
            anchors.centerIn: parent
            width: parent.width - 36
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: qsTr("No evening examinations recorded in this window yet.")
            font.pixelSize: 13
            color: root.winRoot.textMuted
        }
    }
}
