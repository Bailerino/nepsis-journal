import QtQuick

Item {
    objectName: "button"
    property var bar: null
    property color foreground: "white"
    property string text: ""
    property Component iconComponent: null
    property string labelText: ""
    property string tooltipText: ""
    property real slotSize: 0
    property bool dimmed: false
    property bool tooltipHovered: false
    signal pressed(int button)
}
