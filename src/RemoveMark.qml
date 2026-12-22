import QtQuick
import QtQuick.Controls

// Takes a line out of a list; red under the pointer, since it cannot be undone.
Label {
    id: root
    required property var winRoot
    signal clicked()

    text: "✕"
    font.pixelSize: winRoot.textCaption
    color: hover.hovered ? (theme.colors.red || "#d05050") : winRoot.textMuted

    HoverHandler { id: hover }
    MouseArea {
        anchors.fill: parent
        anchors.margins: -4
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
