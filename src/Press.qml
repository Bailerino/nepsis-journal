import QtQuick
import QtQuick.Controls

// Laid over something, it makes it a button: for the pointer, for the keyboard,
// which reaches it with Tab and presses it with Space or Enter, and for a screen
// reader, which says its name.
Item {
    id: root
    required property var winRoot
    required property string name
    property int role: Accessible.Button
    // Whether it is on, for a role that can be.
    property bool on: false
    // One of a row that Tab reaches as a whole, and its place there.
    property Steps steps: null
    property int place: 0
    // How far the outline stands from the edge.
    property int outside: 3
    property real radius: Math.min(4, theme.radius)
    signal clicked()

    readonly property bool canBeOn: role === Accessible.CheckBox || role === Accessible.RadioButton

    anchors.fill: parent
    activeFocusOnTab: enabled && (!steps || steps.at === place)
    onActiveFocusChanged: {
        if (!activeFocus)
            return
        if (steps)
            steps.at = place
        winRoot.keepInSight(root)
    }

    // On The Day and in the book the bare keys turn the page, but not from here.
    Keys.onShortcutOverride: function(event) {
        event.accepted = event.key === Qt.Key_Space || (steps !== null && steps.stepOf(event) !== 0)
    }
    Keys.onSpacePressed: clicked()
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    Keys.onPressed: function(event) {
        const by = steps ? steps.stepOf(event) : 0
        if (by === 0)
            return
        steps.go(by)
        event.accepted = true
    }

    Accessible.role: role
    Accessible.name: name
    Accessible.focusable: true
    Accessible.checkable: canBeOn
    Accessible.checked: canBeOn && on
    Accessible.selected: role === Accessible.PageTab && on
    Accessible.onPressAction: clicked()
    Accessible.onToggleAction: clicked()

    // Only the keyboard brings it here, so the outline never follows a click.
    Rectangle {
        objectName: "keyboardOutline"
        anchors.fill: parent
        anchors.margins: -root.outside
        visible: root.activeFocus
        color: "transparent"
        radius: root.radius > 0 ? root.radius + root.outside : 0
        border.width: 2
        border.color: theme.foreground
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.clicked()
    }
}
