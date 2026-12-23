import QtQuick
import QtQuick.Controls

// A button with an outline, or one choice among several, tinted with the accent
// when it is on.
Rectangle {
    id: root
    required property var winRoot
    required property string label
    required property bool active
    property bool small: false
    // Stronger where it lies on a banner's tint.
    property color outline: theme.outline
    // A choice says that it is one, and so whether it is on.
    property alias role: press.role
    property alias steps: press.steps
    property alias place: press.place
    readonly property alias press: press
    signal clicked()

    implicitWidth: text.implicitWidth + winRoot.px(small ? 14 : 22)
    implicitHeight: text.implicitHeight + winRoot.px(small ? 8 : 12)
    radius: Math.min(4, theme.radius)
    color: active ? Qt.alpha(theme.accent, 0.22)
                  : (hover.hovered ? Qt.alpha(theme.foreground, 0.06) : "transparent")
    border.color: active ? theme.accent : outline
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
    Press {
        id: press
        winRoot: root.winRoot
        name: root.label
        on: root.active
        onClicked: root.clicked()
    }
}
