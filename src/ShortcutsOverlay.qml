import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: root
    required property var winRoot

    readonly property bool wide: winRoot.width >= winRoot.px(770)

    anchors.centerIn: Overlay.overlay
    modal: true
    focus: true
    padding: winRoot.px(28)
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 160; easing.type: Easing.OutCubic } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 120; easing.type: Easing.InCubic } }

    Overlay.modal: Rectangle {
        color: Qt.rgba(0, 0, 0, theme.light ? 0.30 : 0.60)
    }

    background: Rectangle {
        color: theme.background
        border.color: root.winRoot.borderStrong
        border.width: 1
        radius: theme.radius
    }

    // Scrolls when the window is too short for the whole list.
    contentItem: Flickable {
        implicitWidth: root.winRoot.px(root.wide ? 700 : 340)
        implicitHeight: Math.min(contentHeight, root.winRoot.height - root.winRoot.px(28) * 2 - 48)
        contentWidth: width
        contentHeight: list.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: list
            width: parent.width
            spacing: root.winRoot.px(18)
            LayoutMirroring.enabled: root.winRoot.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.fillWidth: true
                text: qsTr("Keyboard Shortcuts")
                font.family: root.winRoot.serifFont
                font.pixelSize: root.winRoot.textHeading
                color: theme.foreground
            }

            GridLayout {
                Layout.fillWidth: true
                flow: root.wide ? GridLayout.TopToBottom : GridLayout.LeftToRight
                columns: root.wide ? 2 : 1
                rows: root.wide ? 10 : 20
                columnSpacing: root.winRoot.px(24)
                rowSpacing: root.winRoot.px(9)

                Repeater {
                    model: [
                        { keys: "Ctrl+1 / 2 / 3", action: qsTr("Morning, Evening, or Reflection") },
                        { keys: "Tab", action: qsTr("Start writing") },
                        { keys: "Arrows / Space", action: qsTr("Go along the buttons, and press one") },
                        { keys: "Alt+Left / Right", action: qsTr("Previous or next day") },
                        { keys: "Ctrl+T", action: qsTr("Return to today") },
                        { keys: "Ctrl+G", action: qsTr("The Day: feast, fast, and readings") },
                        { keys: "Ctrl+L", action: qsTr("The Book: your days on one page") },
                        { keys: "Ctrl+E", action: qsTr("Save the book's page as a PDF") },
                        { keys: "Ctrl+I", action: qsTr("Contemplate daily icon") },
                        { keys: "Ctrl+R", action: qsTr("Show another Patristic saying") },
                        { keys: "Ctrl+F", action: qsTr("Search reflections") },
                        { keys: "Ctrl+S", action: qsTr("Save now") },
                        { keys: "Ctrl+Q", action: qsTr("Save and quit") },
                        { keys: "Ctrl+P", action: qsTr("Intercessions") },
                        { keys: "Ctrl+K", action: qsTr("Confession preparation") },
                        { keys: "Ctrl+M", action: qsTr("Looking Back patterns") },
                        { keys: "Ctrl+,", action: qsTr("Personal rule & settings") },
                        { keys: "Esc", action: qsTr("Return to daily journal") },
                        { keys: "Ctrl+B", action: qsTr("Toggle history sidebar") },
                        { keys: "F1 / Ctrl+?", action: qsTr("Show or hide shortcuts") }
                    ]

                    delegate: RowLayout {
                        id: row
                        required property var modelData
                        objectName: "shortcut_" + modelData.keys
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.alignment: Qt.AlignTop
                        spacing: root.winRoot.px(12)

                        Label {
                            Layout.preferredWidth: root.winRoot.px(98)
                            Layout.alignment: Qt.AlignBaseline
                            text: row.modelData.keys
                            font.pixelSize: root.winRoot.px(12)
                            color: root.winRoot.textMuted
                        }
                        Label {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignBaseline
                            text: row.modelData.action
                            font.family: root.winRoot.serifFont
                            font.pixelSize: root.winRoot.px(16)
                            wrapMode: Text.Wrap
                            color: theme.foreground
                        }
                    }
                }
            }
        }
    }
}
