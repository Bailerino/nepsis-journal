import QtQuick
import QtQuick.Controls

// Takes a line out of a list; red under the pointer, since it takes something away.
Label {
    id: root
    required property var winRoot
    // What is taken out, for those who hear it.
    required property string what
    signal clicked()

    text: "✕"
    font.pixelSize: winRoot.textCaption
    color: hover.hovered ? (theme.colors.red || "#d05050") : winRoot.textMuted

    HoverHandler { id: hover }
    Press {
        anchors.margins: -4
        outside: 0
        winRoot: root.winRoot
        name: qsTr("Remove “%1”").arg(root.what)
        onClicked: root.clicked()
    }
}
