import QtQuick

Item {
    id: root
    property color strokeColor: "#D4AF5A"
    implicitWidth: 20
    implicitHeight: 24

    readonly property real barThickness: Math.max(1.6, Math.min(width, height) * 0.11)

    // Vertical beam
    Rectangle {
        width: root.barThickness
        height: root.height * 0.92
        anchors.centerIn: parent
        radius: width / 2
        color: root.strokeColor
    }

    // Upper titulus bar
    Rectangle {
        width: root.width * 0.48
        height: root.barThickness
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.height * 0.19
        radius: height / 2
        color: root.strokeColor
    }

    // Main horizontal crossbar
    Rectangle {
        width: root.width * 0.88
        height: root.barThickness
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.height * 0.39
        radius: height / 2
        color: root.strokeColor
    }

    // Slanted lower footrest bar (rising to viewer's left / Christ's right)
    Rectangle {
        width: root.width * 0.52
        height: root.barThickness
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.height * 0.72
        radius: height / 2
        rotation: 18
        antialiasing: true
        color: root.strokeColor
    }
}
