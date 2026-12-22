import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var winRoot
    signal backRequested()
    signal openDateRequested(string dateIso)

    readonly property var summary: backend.patternsData

    spacing: 20

    // Header row.
    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            Label {
                text: qsTr("LOOKING BACK")
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
                color: root.winRoot.goldLeaf
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Quiet rhythms of watchfulness and inner peace.")
                font.family: root.winRoot.serifFont
                font.pixelSize: 20
                wrapMode: Text.Wrap
                color: theme.foreground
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

    // Range pills.
    RowLayout {
        Layout.fillWidth: true
        spacing: 8

        Repeater {
            model: [
                { key: "month", label: qsTr("This month") },
                { key: "30d", label: qsTr("30 days") },
                { key: "all", label: qsTr("All time") }
            ]

            delegate: Rectangle {
                required property var modelData
                readonly property bool active: backend.patternsRange === modelData.key
                Layout.preferredWidth: rLbl.implicitWidth + 22
                Layout.preferredHeight: 30
                radius: Math.min(4, theme.radius)
                color: active ? root.winRoot.goldSoft : "transparent"
                border.color: active ? Qt.alpha(root.winRoot.goldLeaf, 0.55) : root.winRoot.borderSubtle
                border.width: 1

                Label {
                    id: rLbl
                    anchors.centerIn: parent
                    text: modelData.label
                    font.pixelSize: 12
                    font.weight: active ? Font.DemiBold : Font.Normal
                    color: active ? root.winRoot.goldLeaf : root.winRoot.textSecondary
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: backend.setPatternsRange(modelData.key)
                }
            }
        }

        Item { Layout.fillWidth: true }
    }

    // Rhythm metrics row.
    GridLayout {
        Layout.fillWidth: true
        columns: 4
        columnSpacing: 12
        rowSpacing: 12

        component MetricTile: Rectangle {
            required property string valueText
            required property string caption
            property color valueColor: theme.foreground

            Layout.fillWidth: true
            implicitHeight: 82
            color: root.winRoot.surfaceCard
            border.color: root.winRoot.borderSubtle
            border.width: 1
            radius: theme.radius

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 4

                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: parent.parent.valueText
                    font.family: root.winRoot.serifFont
                    font.pixelSize: 22
                    font.weight: Font.DemiBold
                    color: parent.parent.valueColor
                }

                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: parent.parent.caption
                    font.pixelSize: 11
                    color: root.winRoot.textMuted
                }
            }
        }

        MetricTile {
            valueText: String(root.summary.daysPracticed || 0)
            caption: qsTr("Days practiced")
            valueColor: root.winRoot.goldLeaf
        }
        MetricTile {
            valueText: qsTr("%1 / %2").arg(root.summary.morningCount || 0).arg(root.summary.eveningCount || 0)
            caption: qsTr("Morning / Evening")
        }
        MetricTile {
            valueText: String(root.summary.longestStreak || 0)
            caption: qsTr("Longest streak")
        }
        MetricTile {
            valueText: String(root.summary.averageWords || 0)
            caption: qsTr("Avg. words / day")
        }
    }

    // State of the Heart distribution.
    Rectangle {
        Layout.fillWidth: true
        color: root.winRoot.surfaceCard
        border.color: root.winRoot.borderSubtle
        border.width: 1
        radius: theme.radius
        implicitHeight: barsCol.implicitHeight + 36

        ColumnLayout {
            id: barsCol
            anchors.fill: parent
            anchors.margins: 18
            spacing: 12

            Label {
                text: qsTr("STATE OF THE HEART PATTERNS")
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
                color: root.winRoot.goldLeaf
            }

            Repeater {
                model: root.summary.stateCounts || []

                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 12

                    Label {
                        Layout.preferredWidth: 96
                        text: root.winRoot.stateLabel(modelData.stateKey)
                        font.pixelSize: 13
                        color: modelData.count > 0 ? theme.foreground : root.winRoot.textMuted
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 8
                        radius: 4
                        color: root.winRoot.borderSubtle

                        Rectangle {
                            width: parent.width * Math.max(0, Math.min(1, modelData.ratio || 0))
                            height: parent.height
                            radius: 4
                            color: (modelData.stateKey === "distracted"
                                    || modelData.stateKey === "restless"
                                    || modelData.stateKey === "heavy")
                                ? root.winRoot.goldLeaf
                                : theme.accent
                        }
                    }

                    Label {
                        Layout.preferredWidth: 32
                        horizontalAlignment: Text.AlignRight
                        text: String(modelData.count || 0)
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        color: root.winRoot.textSecondary
                    }
                }
            }
        }
    }

    // Morning -> Evening settling insight.
    Rectangle {
        Layout.fillWidth: true
        visible: (root.summary.unsettledDays || 0) > 0
        color: root.winRoot.surfaceCard
        border.color: Qt.alpha(root.winRoot.goldLeaf, 0.35)
        border.width: 1
        radius: theme.radius
        implicitHeight: shiftCol.implicitHeight + 32

        ColumnLayout {
            id: shiftCol
            anchors.fill: parent
            anchors.margins: 16
            spacing: 6

            Label {
                text: qsTr("MORNING TO EVENING STILLNESS")
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
                color: root.winRoot.goldLeaf
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("On %1 of %2 days that began distracted, restless, or heavy, your heart settled toward peace by evening.")
                    .arg(root.summary.settledByEvening || 0)
                    .arg(root.summary.unsettledDays || 0)
                font.family: root.winRoot.serifFont
                font.pixelSize: 15
                lineHeight: 1.4
                wrapMode: Text.Wrap
                color: theme.foreground
            }
        }
    }

    // On This Day / Earlier Memories.
    Rectangle {
        Layout.fillWidth: true
        visible: (root.summary.memories || []).length > 0
        color: root.winRoot.surfaceCard
        border.color: root.winRoot.borderSubtle
        border.width: 1
        radius: theme.radius
        implicitHeight: memCol.implicitHeight + 32

        ColumnLayout {
            id: memCol
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12

            Label {
                text: qsTr("ON THIS DAY · EARLIER MEMORIES")
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
                color: root.winRoot.goldLeaf
            }

            Repeater {
                model: root.summary.memories || []

                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: memRow.implicitHeight + 16
                    radius: Math.min(4, theme.radius)
                    color: memHover.hovered ? Qt.alpha(theme.foreground, 0.05) : "transparent"
                    border.color: root.winRoot.borderSubtle
                    border.width: 1

                    RowLayout {
                        id: memRow
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 12

                        Rectangle {
                            Layout.preferredWidth: 34
                            Layout.preferredHeight: 44
                            radius: 2
                            color: theme.background
                            border.color: Qt.alpha(root.winRoot.goldLeaf, 0.45)
                            border.width: 1
                            clip: true

                            Image {
                                anchors.fill: parent
                                anchors.margins: 2
                                source: modelData.iconPath
                                fillMode: Image.PreserveAspectCrop
                                mipmap: true
                                smooth: true
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3

                            Label {
                                text: qsTr("%1 · %2").arg(modelData.horizon).arg(root.winRoot.formatLongDate(modelData.date))
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                color: root.winRoot.goldLeaf
                            }

                            Label {
                                Layout.fillWidth: true
                                text: modelData.excerpt || qsTr("Recorded reflection")
                                font.pixelSize: 13
                                color: theme.foreground
                                elide: Text.ElideRight
                            }
                        }
                    }

                    HoverHandler { id: memHover }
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
    }
}
