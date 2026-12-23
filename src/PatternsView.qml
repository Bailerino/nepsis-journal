import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var winRoot
    signal openDateRequested(string dateIso)

    // Each looks through the whole journal, so only while the page is open.
    readonly property var summary: visible ? backend.patternsData : ({})
    readonly property bool empty: !root.summary.daysPracticed
    readonly property var thoughts: {
        void(translator.language)
        return visible ? backend.thoughtPatterns : { marked: false, rhythms: [] }
    }
    readonly property var memories: {
        void(translator.language)
        return visible ? backend.memories : []
    }

    spacing: winRoot.px(30)

    PageHeader {
        winRoot: root.winRoot
        eyebrow: qsTr("LOOKING BACK")
        title: qsTr("Quiet rhythms of watchfulness and inner peace.")
    }

    Flow {
        Layout.fillWidth: true
        spacing: root.winRoot.px(8)

        Repeater {
            model: [
                { key: "month", label: qsTr("This month") },
                { key: "30d", label: qsTr("30 days") },
                { key: "all", label: qsTr("All time") }
            ]
            delegate: Pill {
                required property var modelData
                winRoot: root.winRoot
                label: modelData.label
                role: Accessible.RadioButton
                active: backend.patternsRange === modelData.key
                onClicked: backend.setPatternsRange(modelData.key)
            }
        }
    }

    // What the days have settled into, said in a sentence.
    Label {
        Layout.fillWidth: true
        visible: (root.summary.unsettledDays || 0) > 0
        text: qsTr("On %1 of %2 days that began distracted, restless, or heavy, your heart settled toward peace by evening.")
            .arg(root.summary.settledByEvening || 0)
            .arg(root.summary.unsettledDays || 0)
        font.family: root.winRoot.serifFont
        font.pixelSize: root.winRoot.textHeading
        lineHeight: 1.12
        wrapMode: Text.Wrap
        color: theme.foreground
    }

    // Before there is anything to look back on, rows of zeros say nothing.
    Label {
        objectName: "nothingToLookBackOn"
        Layout.fillWidth: true
        visible: root.empty
        text: backend.totalEntries === 0 || backend.patternsRange === "all"
            ? qsTr("Write for a few days and your patterns will appear here.")
            : qsTr("Nothing is written in this period yet. Choose “All time” to look further back.")
        font.family: root.winRoot.serifFont
        font.pixelSize: root.winRoot.textWriting
        wrapMode: Text.Wrap
        color: root.winRoot.textSecondary
    }

    // The figures, plainly.
    GridLayout {
        objectName: "patternFigures"
        Layout.fillWidth: true
        visible: !root.empty
        columns: root.width < root.winRoot.px(520) ? 2 : backend.showStreaks ? 4 : 3
        columnSpacing: root.winRoot.px(16)
        rowSpacing: root.winRoot.px(16)

        component Figure: ColumnLayout {
            id: figure
            required property string value
            required property string caption
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            spacing: 0

            Label {
                text: figure.value
                font.family: root.winRoot.serifFont
                font.pixelSize: root.winRoot.textHeading
                color: theme.foreground
            }
            Label {
                Layout.fillWidth: true
                text: figure.caption
                font.pixelSize: root.winRoot.px(12)
                wrapMode: Text.Wrap
                color: root.winRoot.textMuted
            }
        }

        Figure {
            value: String(root.summary.daysPracticed || 0)
            caption: qsTr("Days practiced")
        }
        Figure {
            value: qsTr("%1 / %2").arg(root.summary.morningCount || 0).arg(root.summary.eveningCount || 0)
            caption: qsTr("Morning / Evening")
        }
        Figure {
            objectName: "longestStreak"
            visible: backend.showStreaks
            value: String(root.summary.longestStreak || 0)
            caption: qsTr("Longest streak")
        }
        Figure {
            value: String(root.summary.averageWords || 0)
            caption: qsTr("Avg. words / day")
        }
    }

    Hairline {
        winRoot: root.winRoot
        visible: !root.empty
    }

    ColumnLayout {
        objectName: "patternStates"
        Layout.fillWidth: true
        visible: !root.empty
        spacing: root.winRoot.px(8)

        Eyebrow {
            winRoot: root.winRoot
            Layout.bottomMargin: root.winRoot.px(4)
            text: qsTr("STATE OF THE HEART PATTERNS")
        }

        Repeater {
            model: root.summary.stateCounts || []

            delegate: RowLayout {
                id: stateRow
                required property var modelData
                Layout.fillWidth: true
                spacing: root.winRoot.px(14)

                Label {
                    Layout.preferredWidth: root.winRoot.px(104)
                    text: root.winRoot.stateLabel(stateRow.modelData.stateKey)
                    font.family: root.winRoot.serifFont
                    font.pixelSize: root.winRoot.px(17)
                    color: stateRow.modelData.count > 0 ? theme.foreground : root.winRoot.textMuted
                    elide: Text.ElideRight
                }

                // One color for every state: the page observes, it doesn't grade.
                Item {
                    Layout.fillWidth: true
                    implicitHeight: 3

                    Rectangle {
                        anchors.left: parent.left
                        width: parent.width * Math.max(0, Math.min(1, stateRow.modelData.ratio || 0))
                        height: parent.height
                        color: root.winRoot.textMuted
                    }
                }

                Label {
                    Layout.preferredWidth: root.winRoot.px(28)
                    horizontalAlignment: Text.AlignRight
                    text: String(stateRow.modelData.count || 0)
                    font.pixelSize: root.winRoot.textUi
                    color: root.winRoot.textMuted
                }
            }
        }
    }

    Hairline {
        winRoot: root.winRoot
        visible: eightThoughts.visible
    }

    // When each of the eight thoughts tends to come: told in words, and in the
    // order the Fathers name them, never ranked.
    ColumnLayout {
        id: eightThoughts
        objectName: "thoughtRhythms"
        Layout.fillWidth: true
        visible: root.thoughts.marked
        spacing: root.winRoot.px(12)

        Eyebrow {
            winRoot: root.winRoot
            text: qsTr("THE EIGHT THOUGHTS")
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.bottomMargin: root.winRoot.px(6)
            spacing: root.winRoot.px(4)

            Label {
                Layout.fillWidth: true
                text: backend.thoughtsSaying.text
                font.family: root.winRoot.serifFont
                font.pixelSize: root.winRoot.textWriting
                font.italic: true
                wrapMode: Text.Wrap
                color: root.winRoot.textSecondary
            }
            PageLink {
                Layout.fillWidth: true
                text: qsTr("%1 · %2").arg(backend.thoughtsSaying.author).arg(backend.thoughtsSaying.source)
                link: backend.thoughtsSaying.link
                font.pixelSize: root.winRoot.px(12)
                restingColor: root.winRoot.textMuted
            }
        }

        Repeater {
            model: root.thoughts.rhythms

            delegate: RowLayout {
                id: rhythm
                required property var modelData
                Layout.fillWidth: true
                spacing: root.winRoot.px(14)

                Label {
                    Layout.preferredWidth: root.winRoot.px(104)
                    Layout.alignment: Qt.AlignBaseline
                    text: rhythm.modelData.name
                    font.family: root.winRoot.serifFont
                    font.pixelSize: root.winRoot.px(17)
                    wrapMode: Text.Wrap
                    color: theme.foreground
                }
                Label {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignBaseline
                    text: rhythm.modelData.words
                    font.pixelSize: root.winRoot.textUi
                    lineHeight: 1.25
                    wrapMode: Text.Wrap
                    color: root.winRoot.textSecondary
                }
            }
        }

        Label {
            objectName: "noRhythmYet"
            Layout.fillWidth: true
            visible: root.thoughts.rhythms.length === 0
            text: qsTr("Once a thought has been marked on three days, this page says when it tends to come.")
            font.pixelSize: root.winRoot.textUi
            wrapMode: Text.Wrap
            color: root.winRoot.textMuted
        }
    }

    Hairline {
        winRoot: root.winRoot
        visible: onThisDay.visible
    }

    ColumnLayout {
        id: onThisDay
        Layout.fillWidth: true
        visible: root.memories.length > 0
        spacing: root.winRoot.px(16)

        Eyebrow {
            winRoot: root.winRoot
            text: qsTr("ON THIS DAY · EARLIER MEMORIES")
        }

        Repeater {
            model: root.memories

            delegate: Item {
                id: memory
                required property var modelData
                objectName: "memory_" + modelData.dateIso
                Layout.fillWidth: true
                implicitHeight: memoryRow.implicitHeight

                RowLayout {
                    id: memoryRow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: root.winRoot.px(16)

                    Rectangle {
                        Layout.preferredWidth: root.winRoot.px(44)
                        Layout.preferredHeight: root.winRoot.px(57)
                        color: "transparent"
                        border.color: Qt.alpha(root.winRoot.goldLeaf, memoryHover.hovered ? 1.0 : 0.6)
                        border.width: 1

                        Image {
                            anchors.fill: parent
                            anchors.margins: 2
                            source: memory.modelData.iconPath
                            fillMode: Image.PreserveAspectCrop
                            // A tall icon loses its foot, never the face.
                            verticalAlignment: Image.AlignTop
                            mipmap: true
                            smooth: true
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: root.winRoot.px(2)

                        Label {
                            objectName: "memoryTold"
                            Layout.fillWidth: true
                            text: qsTr("%1 · %2").arg(memory.modelData.why).arg(root.winRoot.formatLongDate(memory.modelData.date))
                            font.pixelSize: root.winRoot.px(12)
                            wrapMode: Text.Wrap
                            color: memory.modelData.inChurchYear ? root.winRoot.goldLeaf : root.winRoot.textMuted
                        }
                        Label {
                            Layout.fillWidth: true
                            text: memory.modelData.excerpt || qsTr("Recorded reflection")
                            textFormat: Text.PlainText
                            font.family: root.winRoot.serifFont
                            font.pixelSize: root.winRoot.textWriting
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            color: memoryHover.hovered ? theme.accent : theme.foreground
                        }
                    }
                }

                HoverHandler { id: memoryHover }
                Press {
                    winRoot: root.winRoot
                    name: root.winRoot.formatLongDate(memory.modelData.date)
                    onClicked: {
                        backend.selectDate(memory.modelData.dateIso)
                        root.openDateRequested(memory.modelData.dateIso)
                    }
                }
            }
        }
    }
}
