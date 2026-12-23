import QtQuick
import QtQuick.Controls

// Chips to mark a day with. Resting the pointer on one shows the words it is
// described by, when it has some. Tab reaches them as one, and the arrows go from
// chip to chip.
Flow {
    id: root
    required property var winRoot
    required property var choices // each { key, label }, or with words and a reference too
    required property var chosen // the keys of those marked
    property bool small: false
    signal toggled(string key)

    spacing: winRoot.px(small ? 6 : 8)

    Steps {
        id: chipSteps
        buttons: chips
    }

    Repeater {
        id: chips
        model: root.choices

        delegate: Pill {
            id: chip
            required property var modelData
            required property int index
            objectName: "chip_" + modelData.key
            winRoot: root.winRoot
            small: root.small
            role: Accessible.CheckBox
            steps: chipSteps
            place: index
            label: modelData.label
            active: root.chosen.indexOf(modelData.key) !== -1
            onClicked: root.toggled(modelData.key)

            HoverHandler { id: pointer }
            Loader {
                active: pointer.hovered && (chip.modelData.words || "").length > 0
                sourceComponent: HoverWords {
                    parent: chip
                    winRoot: root.winRoot
                    words: chip.modelData.words
                    reference: chip.modelData.reference
                    visible: true
                }
            }
        }
    }
}
