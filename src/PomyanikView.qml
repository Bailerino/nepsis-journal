import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var winRoot
    signal backRequested()

    spacing: 20

    // Header banner.
    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            Label {
                text: qsTr("COMMEMORATION BOOK · POMYANIK")
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
                color: root.winRoot.goldLeaf
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Remember, O Lord, Thy servants in quiet prayer.")
                font.family: root.winRoot.serifFont
                font.pixelSize: 20
                font.italic: true
                wrapMode: Text.Wrap
                color: theme.foreground
            }
        }

        Rectangle {
            Layout.preferredWidth: backLabel.implicitWidth + 24
            Layout.preferredHeight: 34
            radius: theme.radius
            color: backHover.hovered ? Qt.alpha(theme.foreground, 0.08) : "transparent"
            border.color: root.winRoot.borderStrong
            border.width: 1

            Label {
                id: backLabel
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

    // Reusable section component for Living, In Need, and Departed.
    component CommemorationSection: Rectangle {
        id: sec
        required property string categoryKey
        required property string eyebrow
        required property string subtitle
        required property var items
        required property string moveTargetKey
        required property string moveTargetLabel

        Layout.fillWidth: true
        color: root.winRoot.surfaceCard
        border.color: root.winRoot.borderSubtle
        border.width: 1
        radius: theme.radius
        implicitHeight: secCol.implicitHeight + 36

        function submitEntry() {
            const trimmed = nameField.text.trim()
            if (trimmed.length === 0)
                return
            backend.addCommemoration(sec.categoryKey, trimmed, noteField.text.trim())
            nameField.text = ""
            noteField.text = ""
            nameField.forceActiveFocus()
        }

        ColumnLayout {
            id: secCol
            anchors.fill: parent
            anchors.margins: 18
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: sec.eyebrow
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                    font.letterSpacing: 1.4
                    color: root.winRoot.goldLeaf
                }

                Label {
                    text: "·"
                    font.pixelSize: 11
                    color: root.winRoot.textMuted
                }

                Label {
                    Layout.fillWidth: true
                    text: sec.subtitle
                    font.pixelSize: 11
                    color: root.winRoot.textMuted
                    elide: Text.ElideRight
                }
            }

            // Existing commemorations.
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                visible: sec.items.length > 0

                Repeater {
                    model: sec.items

                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        implicitHeight: rowLayout.implicitHeight + 14
                        radius: Math.min(4, theme.radius)
                        color: itemHover.hovered ? Qt.alpha(theme.foreground, 0.045) : "transparent"
                        border.color: root.winRoot.borderSubtle
                        border.width: 1

                        RowLayout {
                            id: rowLayout
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 10
                            anchors.topMargin: 7
                            anchors.bottomMargin: 7
                            spacing: 10

                            Label {
                                text: "✦"
                                font.pixelSize: 10
                                color: root.winRoot.goldLeaf
                            }

                            Label {
                                text: modelData.name
                                font.family: root.winRoot.serifFont
                                font.pixelSize: 15
                                font.weight: Font.Medium
                                color: theme.foreground
                            }

                            Label {
                                Layout.fillWidth: true
                                visible: modelData.note && modelData.note.length > 0
                                text: qsTr("— %1").arg(modelData.note)
                                font.pixelSize: 13
                                font.italic: true
                                color: root.winRoot.textSecondary
                                elide: Text.ElideRight
                            }

                            Item {
                                Layout.fillWidth: true
                                visible: !(modelData.note && modelData.note.length > 0)
                            }

                            Label {
                                visible: itemHover.hovered
                                text: sec.moveTargetLabel
                                font.pixelSize: 11
                                color: moveHover.hovered ? theme.accent : root.winRoot.textMuted
                                HoverHandler { id: moveHover }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.moveCommemoration(sec.categoryKey, index, sec.moveTargetKey)
                                }
                            }

                            Label {
                                visible: itemHover.hovered
                                text: "✕"
                                font.pixelSize: 11
                                color: delHover.hovered ? (theme.colors.red || "#d05050") : root.winRoot.textMuted
                                HoverHandler { id: delHover }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.removeCommemoration(sec.categoryKey, index)
                                }
                            }
                        }

                        HoverHandler { id: itemHover }
                    }
                }
            }

            Label {
                visible: sec.items.length === 0
                text: qsTr("No names added yet.")
                font.pixelSize: 12
                font.italic: true
                color: root.winRoot.textMuted
            }

            // Inline add row.
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    Layout.preferredWidth: 180
                    Layout.preferredHeight: 34
                    color: root.winRoot.surfaceInput
                    border.color: nameField.activeFocus ? theme.accent : root.winRoot.borderSubtle
                    border.width: 1
                    radius: Math.min(4, theme.radius)

                    TextInput {
                        id: nameField
                        objectName: "pomyanikName_" + sec.categoryKey
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        verticalAlignment: TextInput.AlignVCenter
                        color: theme.foreground
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        font.pixelSize: 13
                        clip: true
                        Keys.onReturnPressed: sec.submitEntry()
                        Keys.onEnterPressed: sec.submitEntry()

                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            visible: nameField.text.length === 0
                            text: qsTr("Name…")
                            font.pixelSize: 13
                            color: root.winRoot.textMuted
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 34
                    color: root.winRoot.surfaceInput
                    border.color: noteField.activeFocus ? theme.accent : root.winRoot.borderSubtle
                    border.width: 1
                    radius: Math.min(4, theme.radius)

                    TextInput {
                        id: noteField
                        objectName: "pomyanikNote_" + sec.categoryKey
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        verticalAlignment: TextInput.AlignVCenter
                        color: theme.foreground
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        font.pixelSize: 13
                        clip: true
                        Keys.onReturnPressed: sec.submitEntry()
                        Keys.onEnterPressed: sec.submitEntry()

                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            visible: noteField.text.length === 0
                            text: qsTr("Intention or note (optional)…")
                            font.pixelSize: 13
                            color: root.winRoot.textMuted
                        }
                    }
                }

                Rectangle {
                    Layout.preferredWidth: addLbl.implicitWidth + 24
                    Layout.preferredHeight: 34
                    radius: Math.min(4, theme.radius)
                    color: nameField.text.trim().length > 0 ? theme.accent : "transparent"
                    border.color: nameField.text.trim().length > 0 ? theme.accent : root.winRoot.borderStrong
                    border.width: 1

                    Label {
                        id: addLbl
                        anchors.centerIn: parent
                        text: qsTr("Add")
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: nameField.text.trim().length > 0 ? theme.accentForeground : root.winRoot.textMuted
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: sec.submitEntry()
                    }
                }
            }
        }
    }

    CommemorationSection {
        categoryKey: "living"
        eyebrow: qsTr("FOR THE LIVING")
        subtitle: qsTr("Health, peace, and salvation")
        items: backend.livingList
        moveTargetKey: "in_need"
        moveTargetLabel: qsTr("Move to In Need")
    }

    CommemorationSection {
        categoryKey: "in_need"
        eyebrow: qsTr("FOR THOSE IN NEED")
        subtitle: qsTr("Healing, trials, travel, or quiet struggle")
        items: backend.inNeedList
        moveTargetKey: "living"
        moveTargetLabel: qsTr("Move to Living")
    }

    CommemorationSection {
        categoryKey: "departed"
        eyebrow: qsTr("FOR THE DEPARTED")
        subtitle: qsTr("Memory eternal")
        items: backend.departedList
        moveTargetKey: "living"
        moveTargetLabel: qsTr("Move to Living")
    }
}
