import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    required property var winRoot
    required property string promptText
    required property var selectedStates
    signal stateToggled(string stateKey)

    color: root.winRoot.surfaceCard
    border.color: root.winRoot.borderSubtle
    border.width: 1
    radius: theme.radius
    implicitHeight: innerCol.implicitHeight + 36

    ColumnLayout {
        id: innerCol
        anchors.fill: parent
        anchors.margins: 18
        spacing: 12

        Label {
            text: qsTr("STATE OF THE HEART")
            font.pixelSize: 10
            font.weight: Font.DemiBold
            font.letterSpacing: 1.4
            color: root.winRoot.goldLeaf
        }

        Label {
            Layout.fillWidth: true
            text: root.promptText
            font.family: root.winRoot.serifFont
            font.pixelSize: 15
            wrapMode: Text.Wrap
            color: theme.foreground
        }

        Flow {
            Layout.fillWidth: true
            spacing: 8

            Repeater {
                model: ["peaceful", "grateful", "watchful", "hopeful", "distracted", "restless", "heavy"]

                delegate: Rectangle {
                    required property string modelData
                    readonly property bool active: root.selectedStates.indexOf(modelData) !== -1
                    objectName: "statePill_" + modelData
                    implicitWidth: pillLabel.implicitWidth + 24
                    implicitHeight: 32
                    radius: Math.min(4, theme.radius)
                    color: active
                        ? theme.accent
                        : (pillHover.hovered ? Qt.alpha(theme.foreground, 0.06) : "transparent")
                    border.color: active ? theme.accent : root.winRoot.borderStrong
                    border.width: 1

                    Label {
                        id: pillLabel
                        anchors.centerIn: parent
                        text: root.winRoot.stateLabel(modelData)
                        font.pixelSize: 12
                        font.weight: active ? Font.DemiBold : Font.Normal
                        color: active ? theme.accentForeground : root.winRoot.textSecondary
                    }

                    HoverHandler { id: pillHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.stateToggled(modelData)
                    }
                }
            }
        }
    }
}
