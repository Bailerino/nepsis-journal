import QtQuick
import QtQuick.Controls

// A single line to write on, ruled like the journal's page.
Item {
    id: root
    required property var winRoot
    property string placeholder: ""
    property string inputName: ""
    property alias text: input.text
    property alias inputFocus: input.activeFocus
    property alias horizontalAlignment: input.horizontalAlignment
    signal accepted()
    signal editingFinished()

    function focusInput() { input.forceActiveFocus() }

    implicitWidth: winRoot.px(120)
    implicitHeight: input.implicitHeight + winRoot.px(10)

    TextInput {
        id: input
        objectName: root.inputName
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        activeFocusOnTab: true
        color: theme.foreground
        selectionColor: theme.accent
        selectedTextColor: theme.accentForeground
        font.family: root.winRoot.serifFont
        font.pixelSize: root.winRoot.px(17)
        selectByMouse: true
        clip: true
        onAccepted: root.accepted()
        onEditingFinished: root.editingFinished()

        Label {
            anchors.fill: parent
            visible: input.text.length === 0
            text: root.placeholder
            font: Qt.font({ family: root.winRoot.serifFont, pixelSize: root.winRoot.px(17), italic: true })
            color: root.winRoot.textMuted
            elide: Text.ElideRight
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: input.activeFocus ? theme.accent : root.winRoot.borderStrong
    }
}
