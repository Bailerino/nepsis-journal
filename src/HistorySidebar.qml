import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root
    required property var winRoot

    color: theme.background

    function focusSearch() {
        searchField.forceActiveFocus()
    }

    // Subtle tonal tint over window background so the sidebar separates gently
    // on both light and dark Omarchy themes.
    Rectangle {
        anchors.fill: parent
        color: root.winRoot.surfaceSidebar
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 14

        // Brand row: crisp geometric Orthodox three-bar cross + serif title.
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            OrthodoxCross {
                Layout.preferredWidth: 18
                Layout.preferredHeight: 24
                strokeColor: root.winRoot.goldLeaf
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                Label {
                    text: qsTr("Nepsis")
                    font.family: root.winRoot.serifFont
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                    color: theme.foreground
                }
                Label {
                    text: qsTr("Daily Watchfulness")
                    font.pixelSize: 11
                    color: root.winRoot.textMuted
                }
            }

            Button {
                id: todayBtn
                objectName: "todayButton"
                visible: !backend.isToday
                text: qsTr("Today")
                flat: true
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                implicitHeight: 30
                onClicked: backend.goToToday()
                contentItem: Label {
                    text: todayBtn.text
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    color: theme.accent
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }

        // Calm consistency card (watchfulness streak & total entries).
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: statsRow.implicitHeight + 20
            color: root.winRoot.surfaceCard
            border.color: root.winRoot.borderSubtle
            border.width: 1
            radius: theme.radius

            RowLayout {
                id: statsRow
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        objectName: "streakLabel"
                        Layout.alignment: Qt.AlignHCenter
                        text: {
                            void(translator.language)
                            return Number(backend.streakDays).toLocaleString(Qt.locale(), 'f', 0)
                        }
                        font.family: root.winRoot.serifFont
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                        color: root.winRoot.goldLeaf
                    }
                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: qsTr("%Ln day streak", "", backend.streakDays)
                        font.pixelSize: 11
                        color: root.winRoot.textMuted
                    }
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.fillHeight: true
                    Layout.topMargin: 4
                    Layout.bottomMargin: 4
                    color: root.winRoot.borderSubtle
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        objectName: "totalEntriesLabel"
                        Layout.alignment: Qt.AlignHCenter
                        text: {
                            void(translator.language)
                            return Number(backend.totalEntries).toLocaleString(Qt.locale(), 'f', 0)
                        }
                        font.family: root.winRoot.serifFont
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                        color: theme.foreground
                    }
                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: qsTr("%Ln reflections", "", backend.totalEntries)
                        font.pixelSize: 11
                        color: root.winRoot.textMuted
                    }
                }
            }
        }

        // Search box.
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 36
            color: root.winRoot.surfaceInput
            border.color: searchField.activeFocus ? theme.accent : root.winRoot.borderSubtle
            border.width: 1
            radius: theme.radius

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 8
                spacing: 6

                TextInput {
                    id: searchField
                    objectName: "searchField"
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    color: theme.foreground
                    selectionColor: theme.accent
                    selectedTextColor: theme.accentForeground
                    font.pixelSize: 13
                    clip: true
                    onTextChanged: backend.setSearchQuery(text)
                    Keys.onEscapePressed: {
                        text = ""
                        focus = false
                    }

                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        visible: searchField.text.length === 0
                        text: qsTr("Search reflections…")
                        font.pixelSize: 13
                        color: root.winRoot.textMuted
                    }
                }

                Label {
                    visible: searchField.text.length > 0
                    text: "✕"
                    font.pixelSize: 11
                    color: root.winRoot.textMuted
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: searchField.text = ""
                    }
                }
            }
        }

        // Filter pills: All / Morning / Evening.
        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Repeater {
                model: [
                    { key: "all", label: qsTr("All") },
                    { key: "morning", label: qsTr("Morning") },
                    { key: "evening", label: qsTr("Evening") }
                ]

                delegate: Rectangle {
                    required property var modelData
                    readonly property bool active: backend.historyFilter === modelData.key
                    Layout.fillWidth: true
                    Layout.preferredHeight: 28
                    radius: Math.min(4, theme.radius)
                    color: active ? root.winRoot.goldSoft : "transparent"
                    border.color: active ? Qt.alpha(root.winRoot.goldLeaf, 0.45) : root.winRoot.borderSubtle
                    border.width: 1

                    Label {
                        anchors.centerIn: parent
                        text: modelData.label
                        font.pixelSize: 11
                        font.weight: active ? Font.DemiBold : Font.Normal
                        color: active ? root.winRoot.goldLeaf : root.winRoot.textSecondary
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.setHistoryFilter(modelData.key)
                    }
                }
            }
        }

        // Timeline of journal days.
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListView {
                id: historyList
                objectName: "historyList"
                anchors.fill: parent
                clip: true
                spacing: 6
                model: backend.entries

                delegate: Rectangle {
                    required property var modelData
                    readonly property bool selected: modelData.dateIso === backend.currentDateIso
                    width: ListView.view.width
                    height: 64
                    radius: theme.radius
                    color: selected
                        ? Qt.alpha(theme.accent, theme.light ? 0.14 : 0.20)
                        : (rowHover.hovered ? Qt.alpha(theme.foreground, 0.045) : "transparent")
                    border.color: selected ? Qt.alpha(theme.accent, 0.55) : "transparent"
                    border.width: 1

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 10

                        // Miniature framed real icon thumbnail from that day.
                        Rectangle {
                            Layout.preferredWidth: 34
                            Layout.preferredHeight: 44
                            radius: Math.min(2, theme.radius)
                            color: theme.background
                            border.color: Qt.alpha(root.winRoot.goldLeaf, 0.45)
                            border.width: 1
                            clip: true

                            Image {
                                anchors.fill: parent
                                anchors.margins: 2
                                source: modelData.iconPath
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: false
                                mipmap: true
                                smooth: true
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.isToday
                                        ? qsTr("%1 · Today").arg(root.winRoot.formatShortDate(modelData.date))
                                        : root.winRoot.formatShortDate(modelData.date)
                                    font.pixelSize: 13
                                    font.weight: selected ? Font.DemiBold : Font.Medium
                                    color: theme.foreground
                                    elide: Text.ElideRight
                                }

                                // Completion dots for Morning & Evening.
                                Rectangle {
                                    Layout.preferredWidth: 6
                                    Layout.preferredHeight: 6
                                    radius: 3
                                    visible: modelData.hasMorning
                                    color: root.winRoot.goldLeaf
                                }
                                Rectangle {
                                    Layout.preferredWidth: 6
                                    Layout.preferredHeight: 6
                                    radius: 3
                                    visible: modelData.hasEvening
                                    color: theme.accent
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                text: {
                                    if (modelData.excerpt && modelData.excerpt.length > 0)
                                        return modelData.excerpt
                                    if (modelData.states && modelData.states.length > 0) {
                                        const names = []
                                        for (let i = 0; i < modelData.states.length; ++i)
                                            names.push(root.winRoot.stateLabel(modelData.states[i]))
                                        return names.join(" · ")
                                    }
                                    return qsTr("Recorded reflection")
                                }
                                font.pixelSize: 12
                                color: root.winRoot.textMuted
                                elide: Text.ElideRight
                            }
                        }
                    }

                    HoverHandler { id: rowHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.selectDate(modelData.dateIso)
                    }
                }
            }

            // Thoughtful empty state message, never a blank pane.
            ColumnLayout {
                anchors.centerIn: parent
                width: parent.width - 24
                spacing: 6
                visible: historyList.count === 0

                OrthodoxCross {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 20
                    Layout.preferredHeight: 26
                    strokeColor: Qt.alpha(root.winRoot.goldLeaf, 0.55)
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: backend.searchQuery.length > 0
                        ? qsTr("No reflections match your search.")
                        : qsTr("Your past days of watchfulness will appear here.")
                    font.pixelSize: 12
                    color: root.winRoot.textMuted
                }
            }
        }
    }
}
