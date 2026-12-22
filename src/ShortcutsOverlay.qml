import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: root
    required property var winRoot

    anchors.centerIn: Overlay.overlay
    modal: true
    focus: true
    padding: 24
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.modal: Rectangle {
        color: theme.light ? Qt.rgba(0, 0, 0, 0.38) : Qt.rgba(0, 0, 0, 0.76)
    }

    background: Rectangle {
        color: theme.background
        border.color: Qt.alpha(root.winRoot.goldLeaf, 0.50)
        border.width: 1
        radius: theme.radius
    }

    ColumnLayout {
        implicitWidth: 380
        spacing: 14
        LayoutMirroring.enabled: root.winRoot.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            OrthodoxCross {
                Layout.preferredWidth: 16
                Layout.preferredHeight: 20
                strokeColor: root.winRoot.goldLeaf
            }
            Label {
                text: qsTr("Keyboard Shortcuts")
                font.family: root.winRoot.serifFont
                font.pixelSize: 20
                font.weight: Font.Medium
                color: theme.foreground
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: root.winRoot.borderSubtle
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8

            Repeater {
                model: [
                    { keys: "Ctrl+1 / 2 / 3", action: qsTr("Morning, Evening, or Reflection") },
                    { keys: "Alt+Left / Right", action: qsTr("Previous or next day") },
                    { keys: "Ctrl+T", action: qsTr("Return to today") },
                    { keys: "Ctrl+I", action: qsTr("Contemplate daily icon") },
                    { keys: "Ctrl+R", action: qsTr("Show another Patristic saying") },
                    { keys: "Ctrl+P", action: qsTr("Intercessions") },
                    { keys: "Ctrl+K", action: qsTr("Confession preparation") },
                    { keys: "Ctrl+M", action: qsTr("Looking Back patterns") },
                    { keys: "Ctrl+,", action: qsTr("Personal rule & settings") },
                    { keys: "Ctrl+B", action: qsTr("Toggle history sidebar") },
                    { keys: "Ctrl+F", action: qsTr("Search reflections") },
                    { keys: "Ctrl+S", action: qsTr("Save now") },
                    { keys: "Esc", action: qsTr("Return to daily journal") },
                    { keys: "F1 / Ctrl+?", action: qsTr("Show or hide shortcuts") },
                    { keys: "Ctrl+Q", action: qsTr("Save and quit") }
                ]

                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 16

                    Label {
                        Layout.preferredWidth: 130
                        text: modelData.keys
                        color: root.winRoot.goldLeaf
                        font.pixelSize: 12
                        font.bold: true
                    }
                    Label {
                        Layout.fillWidth: true
                        text: modelData.action
                        font.pixelSize: 13
                        color: theme.foreground
                    }
                }
            }
        }
    }
}
