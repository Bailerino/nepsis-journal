import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The heading every view but the journal opens with.
ColumnLayout {
    id: root
    required property var winRoot
    required property string eyebrow
    required property string title
    property bool italic: false

    Layout.fillWidth: true
    spacing: winRoot.px(4)

    Eyebrow {
        Layout.fillWidth: true
        winRoot: root.winRoot
        text: root.eyebrow
    }
    Label {
        Layout.fillWidth: true
        text: root.title
        font.family: root.winRoot.serifFont
        font.pixelSize: root.winRoot.px(26)
        font.italic: root.italic
        wrapMode: Text.Wrap
        color: theme.foreground
    }
}
