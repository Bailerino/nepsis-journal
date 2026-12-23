import QtQuick

// Chips to mark a day with. Resting the pointer on one shows the words it is
// described by, when it has some.
Flow {
    id: root
    required property var winRoot
    required property var choices // each { key, label }, or with words and a reference too
    required property var chosen // the keys of those marked
    property bool small: false
    signal toggled(string key)

    spacing: winRoot.px(small ? 6 : 8)

    Repeater {
        model: root.choices

        delegate: Pill {
            id: chip
            required property var modelData
            objectName: "chip_" + modelData.key
            winRoot: root.winRoot
            small: root.small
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
