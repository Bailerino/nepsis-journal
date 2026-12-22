import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var winRoot
    signal openDateRequested(string dateIso)

    property bool copiedFeedback: false
    property bool confirmMarkOpen: false
    property bool clearNotesOnMark: true
    // Past failings stay folded until asked for, and fold again on leaving,
    // so opening this view never shows them to someone nearby.
    property bool gatheredShown: false

    onVisibleChanged: {
        if (!visible) {
            gatheredShown = false
            confirmMarkOpen = false
        }
    }

    Timer {
        id: copiedTimer
        interval: 2200
        onTriggered: root.copiedFeedback = false
    }

    spacing: winRoot.px(30)

    ColumnLayout {
        Layout.fillWidth: true
        spacing: root.winRoot.px(6)

        PageHeader {
            winRoot: root.winRoot
            eyebrow: qsTr("CONFESSION PREPARATION")
            title: qsTr("Gather your examinations gently before God.")
        }
        Label {
            Layout.fillWidth: true
            visible: backend.lastConfessionDate.length > 0
            text: qsTr("Last marked confession: %1").arg(backend.lastConfessionDate)
            font.pixelSize: root.winRoot.textUi
            wrapMode: Text.Wrap
            color: root.winRoot.textMuted
        }
    }

    // The user's own distilled notes (saved to confession-prep.md).
    PromptCard {
        id: prepNotesCard
        Layout.fillWidth: true
        winRoot: root.winRoot
        eyebrow: qsTr("PERSONAL NOTES FOR CONFESSION")
        question: qsTr("Distill the patterns you wish to bring quietly to confession.")
        placeholder: qsTr("Write honest, brief notes for yourself—saved privately in confession-prep.md…")
        initialText: backend.confessionNotes
        editorObjectName: "confessionNotesEditor"
        minEditorHeight: root.winRoot.px(130)
        enabled: !backend.confessionNotesLocked
        opacity: enabled ? 1 : 0.35
        onEdited: function(v) { backend.setConfessionNotes(v) }

        Connections {
            target: backend
            function onConfessionNotesChanged() {
                prepNotesCard.syncText(backend.confessionNotes)
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: root.winRoot.px(14)

        RowLayout {
            Layout.fillWidth: true

            Eyebrow {
                winRoot: root.winRoot
                text: qsTr("GATHERED EXAMINATIONS (%1)").arg(backend.confessionItems.length)
            }
            Item { Layout.fillWidth: true }
            TextLink {
                objectName: "gatheredToggle"
                winRoot: root.winRoot
                text: root.gatheredShown ? qsTr("Hide") : qsTr("Show")
                onClicked: root.gatheredShown = !root.gatheredShown
            }
        }

        ColumnLayout {
            objectName: "gatheredExaminations"
            Layout.fillWidth: true
            visible: root.gatheredShown
            spacing: root.winRoot.px(18)

            Flow {
                Layout.fillWidth: true
                spacing: root.winRoot.px(8)

                Repeater {
                    model: [
                        { key: "since_last", label: qsTr("Since last") },
                        { key: "30d", label: qsTr("30 days") },
                        { key: "90d", label: qsTr("90 days") },
                        { key: "all", label: qsTr("All") }
                    ]
                    delegate: Pill {
                        required property var modelData
                        winRoot: root.winRoot
                        label: modelData.label
                        active: backend.confessionRange === modelData.key
                        onClicked: backend.setConfessionRange(modelData.key)
                    }
                }
                Pill {
                    winRoot: root.winRoot
                    label: qsTr("Include morning watchfulness")
                    active: backend.includeMorningWatchfulness
                    onClicked: backend.setIncludeMorningWatchfulness(!backend.includeMorningWatchfulness)
                }
            }

            Label {
                Layout.fillWidth: true
                visible: backend.confessionStateCounts.length > 0
                text: {
                    const parts = []
                    for (const state of backend.confessionStateCounts)
                        parts.push(qsTr("%1 · %2").arg(root.winRoot.stateLabel(state.stateKey)).arg(state.count))
                    return parts.join("     ")
                }
                font.pixelSize: root.winRoot.textUi
                lineHeight: 1.3
                wrapMode: Text.Wrap
                color: root.winRoot.textSecondary
            }

            Repeater {
                model: backend.confessionItems

                delegate: Item {
                    id: entry
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: entryCol.implicitHeight

                    ColumnLayout {
                        id: entryCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: root.winRoot.px(4)

                        Hairline {
                            winRoot: root.winRoot
                            Layout.bottomMargin: root.winRoot.px(10)
                        }
                        RowLayout {
                            Layout.fillWidth: true

                            Label {
                                text: root.winRoot.formatLongDate(entry.modelData.date)
                                font.family: root.winRoot.serifFont
                                font.pixelSize: root.winRoot.px(16)
                                font.italic: true
                                color: root.winRoot.textMuted
                            }
                            Item { Layout.fillWidth: true }
                            TextLink {
                                winRoot: root.winRoot
                                opacity: entryHover.hovered ? 1 : 0
                                text: qsTr("Open day")
                                onClicked: {
                                    backend.selectDate(entry.modelData.dateIso)
                                    root.openDateRequested(entry.modelData.dateIso)
                                }
                            }
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: text.length > 0
                            text: entry.modelData.examination || ""
                            font.family: root.winRoot.serifFont
                            font.pixelSize: root.winRoot.textWriting
                            wrapMode: Text.Wrap
                            color: theme.foreground
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: (entry.modelData.watchfulness || "").length > 0
                            text: qsTr("Morning watchfulness: %1").arg(entry.modelData.watchfulness || "")
                            font.family: root.winRoot.serifFont
                            font.pixelSize: root.winRoot.px(16)
                            wrapMode: Text.Wrap
                            color: root.winRoot.textSecondary
                        }
                    }

                    HoverHandler { id: entryHover }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: backend.confessionItems.length === 0
                text: qsTr("No evening examinations recorded in this window yet.")
                font.family: root.winRoot.serifFont
                font.pixelSize: root.winRoot.textWriting
                font.italic: true
                wrapMode: Text.Wrap
                color: root.winRoot.textMuted
            }
        }
    }

    Hairline { winRoot: root.winRoot }

    RowLayout {
        Layout.fillWidth: true
        visible: !root.confirmMarkOpen

        TextLink {
            winRoot: root.winRoot
            text: root.copiedFeedback ? qsTr("Copied summary") : qsTr("Copy summary")
            onClicked: {
                if (backend.copyConfessionSummary()) {
                    root.copiedFeedback = true
                    copiedTimer.restart()
                }
            }
        }
        Item { Layout.fillWidth: true }
        Pill {
            objectName: "markConfessedButton"
            winRoot: root.winRoot
            label: qsTr("Mark confessed today")
            active: true
            onClicked: root.confirmMarkOpen = true
        }
    }

    // Asked in place, before the bookmark moves.
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.confirmMarkOpen
        spacing: root.winRoot.px(10)

        Label {
            Layout.fillWidth: true
            text: qsTr("Advance your confession bookmark to today? Your daily journal entries will never be deleted.")
            font.family: root.winRoot.serifFont
            font.pixelSize: root.winRoot.textWriting
            wrapMode: Text.Wrap
            color: theme.foreground
        }
        CheckBox {
            Layout.fillWidth: true
            checked: root.clearNotesOnMark
            text: qsTr("Also clear personal confession notes")
            font.pixelSize: root.winRoot.textUi
            onToggled: root.clearNotesOnMark = checked
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: root.winRoot.px(16)

            Item { Layout.fillWidth: true }
            TextLink {
                winRoot: root.winRoot
                text: qsTr("Cancel")
                onClicked: root.confirmMarkOpen = false
            }
            Pill {
                winRoot: root.winRoot
                label: qsTr("Confirm")
                active: true
                onClicked: {
                    backend.markConfessedToday(root.clearNotesOnMark)
                    root.confirmMarkOpen = false
                }
            }
        }
    }
}
