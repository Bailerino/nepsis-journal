import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var winRoot
    required property string promptText
    required property var selectedStates
    signal stateToggled(string stateKey)

    spacing: winRoot.px(12)

    Label {
        Layout.fillWidth: true
        text: root.promptText
        font.family: root.winRoot.serifFont
        font.pixelSize: root.winRoot.textQuestion
        wrapMode: Text.Wrap
        color: theme.foreground
    }

    Flow {
        Layout.fillWidth: true
        spacing: root.winRoot.px(8)

        Repeater {
            model: ["peaceful", "grateful", "watchful", "hopeful", "distracted", "restless", "heavy"]

            delegate: Rectangle {
                id: pill
                required property string modelData
                readonly property bool active: root.selectedStates.indexOf(modelData) !== -1
                objectName: "statePill_" + modelData
                implicitWidth: pillLabel.implicitWidth + root.winRoot.px(22)
                implicitHeight: pillLabel.implicitHeight + root.winRoot.px(12)
                radius: Math.min(4, theme.radius)
                color: active
                    ? Qt.alpha(theme.accent, 0.22)
                    : (pillHover.hovered ? Qt.alpha(theme.foreground, 0.06) : "transparent")
                border.color: active ? theme.accent : root.winRoot.borderSubtle
                border.width: 1

                Label {
                    id: pillLabel
                    anchors.centerIn: parent
                    text: root.winRoot.stateLabel(pill.modelData)
                    font.pixelSize: root.winRoot.textUi
                    color: pill.active ? theme.foreground : root.winRoot.textSecondary
                }

                HoverHandler { id: pillHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.stateToggled(pill.modelData)
                }
            }
        }
    }
}
