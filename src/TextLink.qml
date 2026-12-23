import QtQuick
import QtQuick.Controls

// A quiet action written as text, in the accent under the pointer.
Label {
    id: root
    required property var winRoot
    property color hoverColor: theme.accent
    // Whether Tab stops on it, for an action that has no other key.
    property bool byKeyboard: false
    signal clicked()

    font.pixelSize: winRoot.textUi
    font.underline: activeFocus
    color: (hover.hovered || activeFocus) && enabled ? hoverColor : winRoot.textMuted
    opacity: enabled ? 1 : 0.5

    activeFocusOnTab: byKeyboard
    onActiveFocusChanged: if (activeFocus) winRoot.keepInSight(root)
    // On The Day and in the book it would turn the page.
    Keys.onShortcutOverride: function(event) { event.accepted = event.key === Qt.Key_Space }
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    Keys.onSpacePressed: clicked()

    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.focusable: byKeyboard
    Accessible.onPressAction: clicked()

    HoverHandler { id: hover }
    MouseArea {
        anchors.fill: parent
        anchors.margins: -4
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
