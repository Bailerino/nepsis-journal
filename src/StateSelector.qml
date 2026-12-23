import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How the heart is: a question answered with chips.
ColumnLayout {
    id: root
    required property var winRoot
    required property string promptText
    property alias choices: chips.choices
    property alias chosen: chips.chosen
    signal toggled(string key)

    spacing: winRoot.px(12)

    Label {
        Layout.fillWidth: true
        text: root.promptText
        font.family: root.winRoot.serifFont
        font.pixelSize: root.winRoot.textQuestion
        wrapMode: Text.Wrap
        color: theme.foreground
    }

    Chips {
        id: chips
        Layout.fillWidth: true
        winRoot: root.winRoot
        choices: []
        chosen: []
        onToggled: function(key) { root.toggled(key) }
    }
}
