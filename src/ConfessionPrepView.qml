import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var winRoot
    signal openDateRequested(string dateIso)

    property bool copiedFeedback: false
    property bool confirmCopyOpen: false
    property bool confirmMarkOpen: false
    // Erasing the notes is chosen anew each time it is asked.
    property bool clearNotesOnMark: false
    onConfirmMarkOpenChanged: clearNotesOnMark = false
    // Past failings stay folded until asked for, and fold again on leaving.
    property bool gatheredShown: false

    // The page is covered on arriving, on leaving, and once the window has been
    // out of use for a while, so nobody nearby reads what is on it.
    property bool covered: true
    property int coverAfter: 60000

    onVisibleChanged: {
        covered = true
        if (!visible) {
            gatheredShown = false
            confirmMarkOpen = false
        }
    }
    onCoveredChanged: {
        if (covered) {
            confirmCopyOpen = false
            confirmMarkOpen = false
            gatheredShown = false
            winRoot.putDownPen()
        }
    }

    Timer {
        interval: root.coverAfter
        running: root.visible && !root.covered && !root.winRoot.active
        onTriggered: root.covered = true
    }

    // Under the cover there is nothing to read them for.
    readonly property var days: {
        void(translator.language)
        return covered ? [] : backend.confessionItems
    }
    readonly property var thoughtCounts: {
        void(translator.language)
        return covered ? [] : backend.confessionThoughtCounts
    }

    Timer {
        id: copiedTimer
        interval: 2200
        onTriggered: root.copiedFeedback = false
    }

    // How often each came, in one line of words and numbers.
    component Tally: Label {
        required property var counts // each { label, count }

        Layout.fillWidth: true
        visible: counts.length > 0
        text: counts.map(function(one) { return qsTr("%1 · %2").arg(one.label).arg(one.count) }).join("     ")
        textFormat: Text.PlainText // a word of the user's own is told as it is
        font.pixelSize: root.winRoot.textUi
        lineHeight: 1.3
        wrapMode: Text.Wrap
        color: root.winRoot.textSecondary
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
            visible: !root.covered && backend.lastConfessionDate.length > 0
            text: qsTr("Last marked confession: %1").arg(backend.lastConfessionDate)
            font.pixelSize: root.winRoot.textUi
            wrapMode: Text.Wrap
            color: root.winRoot.textMuted
        }
        Label {
            objectName: "confessionCover"
            Layout.fillWidth: true
            visible: root.covered
            text: qsTr("This page is covered. Press Space or click to uncover it.")
            font.pixelSize: root.winRoot.textUi
            wrapMode: Text.Wrap
            color: root.winRoot.textMuted
        }
    }

    ColumnLayout {
        objectName: "confessionPage"
        Layout.fillWidth: true
        visible: !root.covered
        spacing: root.spacing

        // The user's own distilled notes (saved to confession-prep.md).
        PromptCard {
            Layout.fillWidth: true
            winRoot: root.winRoot
            eyebrow: qsTr("PERSONAL NOTES FOR CONFESSION")
            question: qsTr("Distill the patterns you wish to bring quietly to confession.")
            placeholder: qsTr("Write honest, brief notes for yourself—saved privately in confession-prep.md…")
            answer: backend.confessionNotes
            editorObjectName: "confessionNotesEditor"
            minEditorHeight: root.winRoot.px(130)
            enabled: !backend.confessionNotesLocked
            opacity: enabled ? 1 : 0.35
            onEdited: function(v) { backend.setConfessionNotes(v) }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: root.winRoot.px(14)

            RowLayout {
                Layout.fillWidth: true

                Eyebrow {
                    winRoot: root.winRoot
                    text: qsTr("GATHERED EXAMINATIONS (%1)").arg(root.days.length)
                }
                Item { Layout.fillWidth: true }
                TextLink {
                    objectName: "gatheredToggle"
                    winRoot: root.winRoot
                    byKeyboard: true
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
                            role: Accessible.RadioButton
                            active: backend.confessionRange === modelData.key
                            onClicked: backend.setConfessionRange(modelData.key)
                        }
                    }
                    Pill {
                        winRoot: root.winRoot
                        label: qsTr("Include morning watchfulness")
                        role: Accessible.CheckBox
                        active: backend.includeMorningWatchfulness
                        onClicked: backend.setIncludeMorningWatchfulness(!backend.includeMorningWatchfulness)
                    }
                }

                Tally {
                    objectName: "thoughtsTally"
                    counts: root.thoughtCounts
                }
                Tally {
                    objectName: "statesTally"
                    counts: backend.confessionStateCounts.map(function(state) {
                        return { label: root.winRoot.stateLabel(state.stateKey), count: state.count }
                    })
                }

                Repeater {
                    model: root.days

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
                                text: entry.modelData.thoughts.join(" · ")
                                textFormat: Text.PlainText
                                font.pixelSize: root.winRoot.textUi
                                wrapMode: Text.Wrap
                                color: root.winRoot.textSecondary
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: text.length > 0
                                text: entry.modelData.examination || ""
                                textFormat: Text.PlainText
                                font.family: root.winRoot.serifFont
                                font.pixelSize: root.winRoot.textWriting
                                wrapMode: Text.Wrap
                                color: theme.foreground
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: (entry.modelData.watchfulness || "").length > 0
                                text: qsTr("Morning watchfulness: %1").arg(entry.modelData.watchfulness || "")
                                textFormat: Text.PlainText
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
                    visible: root.days.length === 0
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
            visible: !root.confirmMarkOpen && !root.confirmCopyOpen

            TextLink {
                objectName: "openSummary"
                winRoot: root.winRoot
                byKeyboard: true
                text: root.copiedFeedback ? qsTr("Copied summary") : qsTr("Copy summary")
                onClicked: root.confirmCopyOpen = true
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

        ColumnLayout {
            Layout.fillWidth: true
            visible: root.confirmCopyOpen
            spacing: root.winRoot.px(10)
            onVisibleChanged: {
                if (!visible) {
                    includeNotes.checked = false
                    includeDays.checked = false
                }
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Copy the date range and counts of states and thoughts. Clipboard history may keep a copy.")
                font.pixelSize: root.winRoot.textUi
                wrapMode: Text.Wrap
                color: theme.foreground
            }
            CheckBox {
                id: includeNotes
                objectName: "includeSummaryNotes"
                text: qsTr("Include personal confession notes")
                font.pixelSize: root.winRoot.textUi
            }
            CheckBox {
                id: includeDays
                objectName: "includeSummaryDays"
                text: qsTr("Include daily examinations and selected reflections")
                font.pixelSize: root.winRoot.textUi
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: root.winRoot.px(16)
                Item { Layout.fillWidth: true }
                TextLink {
                    objectName: "cancelSummary"
                    winRoot: root.winRoot
                    byKeyboard: true
                    text: qsTr("Cancel")
                    onClicked: root.confirmCopyOpen = false
                }
                TextLink {
                    objectName: "confirmSummary"
                    winRoot: root.winRoot
                    byKeyboard: true
                    text: qsTr("Copy")
                    onClicked: {
                        if (backend.copyConfessionSummary(includeNotes.checked, includeDays.checked)) {
                            root.confirmCopyOpen = false
                            root.copiedFeedback = true
                            copiedTimer.restart()
                        }
                    }
                }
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
                objectName: "eraseNotesBox"
                Layout.fillWidth: true
                checked: root.clearNotesOnMark
                text: qsTr("Also erase my confession notes (no copy is kept)")
                font.pixelSize: root.winRoot.textUi
                onToggled: root.clearNotesOnMark = checked
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: root.winRoot.px(16)

                Item { Layout.fillWidth: true }
                TextLink {
                    objectName: "cancelMark"
                    winRoot: root.winRoot
                    byKeyboard: true
                    text: qsTr("Cancel")
                    onClicked: root.confirmMarkOpen = false
                }
                Pill {
                    objectName: "confirmMark"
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
}
