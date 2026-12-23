import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What the user wrote into the day's file by hand, outside the headings the
// page has a place for. It is shown so that nothing in the file is hidden.
ColumnLayout {
    id: root
    required property var winRoot
    readonly property alias input: words

    visible: backend.otherText.length > 0
    spacing: winRoot.px(8)

    Eyebrow {
        winRoot: root.winRoot
        Layout.topMargin: root.winRoot.px(8)
        text: qsTr("ALSO IN THIS FILE")
    }
    TextEdit {
        id: words
        objectName: "otherWriting"
        Layout.fillWidth: true
        readOnly: true
        selectByMouse: true
        text: backend.otherText
        wrapMode: TextEdit.Wrap
        color: theme.foreground
        selectionColor: theme.accent
        selectedTextColor: theme.accentForeground
        font.family: root.winRoot.serifFont
        font.pixelSize: root.winRoot.textWriting
    }
    Label {
        Layout.fillWidth: true
        text: qsTr("Written by hand in %1. Nepsis keeps it where it stands.").arg(backend.currentDateIso + ".md")
        font.pixelSize: root.winRoot.textCaption
        wrapMode: Text.Wrap
        color: root.winRoot.textMuted
    }
}
