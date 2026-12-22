import QtQuick
import QtQuick.Controls

// A quiet action written as text, in the accent under the pointer.
Label {
    id: root
    required property var winRoot
    signal clicked()

    font.pixelSize: winRoot.textUi
    color: hover.hovered && enabled ? theme.accent : winRoot.textMuted
    opacity: enabled ? 1 : 0.5

    HoverHandler { id: hover }
    MouseArea {
        anchors.fill: parent
        anchors.margins: -4
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
