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

            delegate: Pill {
                required property string modelData
                objectName: "statePill_" + modelData
                winRoot: root.winRoot
                label: root.winRoot.stateLabel(modelData)
                active: root.selectedStates.indexOf(modelData) !== -1
                onClicked: root.stateToggled(modelData)
            }
        }
    }
}
