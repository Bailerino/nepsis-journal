import QtQuick
import QtQuick.Controls

// One choice among several, tinted with the accent when it is on.
Rectangle {
    id: root
    required property var winRoot
    required property string label
    required property bool active
    property bool small: false
    signal clicked()

    implicitWidth: text.implicitWidth + winRoot.px(small ? 14 : 22)
    implicitHeight: text.implicitHeight + winRoot.px(small ? 8 : 12)
    radius: Math.min(4, theme.radius)
    color: active ? Qt.alpha(theme.accent, 0.22)
                  : (hover.hovered ? Qt.alpha(theme.foreground, 0.06) : "transparent")
    border.color: active ? theme.accent : winRoot.borderSubtle
    border.width: 1

    Behavior on color { ColorAnimation { duration: 120 } }

    Label {
        id: text
        anchors.centerIn: parent
        text: root.label
        font.pixelSize: root.small ? root.winRoot.textCaption : root.winRoot.textUi
        color: root.active ? theme.foreground : root.winRoot.textSecondary
    }

    HoverHandler { id: hover }
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
