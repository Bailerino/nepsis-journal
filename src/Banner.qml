import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A line across the page for something the user should know or decide, with
// the answers to it at its end.
Rectangle {
    id: root
    required property var winRoot
    required property string text
    property color tint: theme.accent
    default property alias answers: answerRow.data

    Layout.fillWidth: true
    implicitHeight: row.implicitHeight + winRoot.px(16)
    color: Qt.alpha(tint, 0.16)

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: root.winRoot.borderSubtle
    }

    RowLayout {
        id: row
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.winRoot.px(20)
        anchors.rightMargin: root.winRoot.px(20)
        anchors.verticalCenter: parent.verticalCenter
        spacing: root.winRoot.px(12)

        Label {
            Layout.fillWidth: true
            text: root.text
            textFormat: Text.PlainText // a file's name is told as it is
            font.pixelSize: root.winRoot.textUi
            color: theme.foreground
            wrapMode: Text.Wrap
        }
        RowLayout {
            id: answerRow
            spacing: root.winRoot.px(8)
        }
    }
}
