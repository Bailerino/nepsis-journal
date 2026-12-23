import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A passage from a book, shown over what it speaks of while the pointer rests
// there. It is in English, so it reads from the left in every language.
ToolTip {
    id: root
    required property var winRoot
    required property string words
    required property string reference

    objectName: "hoverWords"
    delay: 500
    y: -height - winRoot.px(6)
    // Kept inside the window, wherever in it the pointer is.
    margins: winRoot.px(8)
    horizontalPadding: winRoot.px(16)
    verticalPadding: winRoot.px(13)

    background: Rectangle {
        color: theme.background
        border.color: root.winRoot.borderStrong
        border.width: 1
        radius: theme.radius
    }

    contentItem: ColumnLayout {
        spacing: root.winRoot.px(8)

        Label {
            Layout.preferredWidth: root.winRoot.px(320)
            text: root.words
            font.family: root.winRoot.serifFont
            font.pixelSize: root.winRoot.px(16)
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignLeft
            color: theme.foreground
        }
        Label {
            Layout.preferredWidth: root.winRoot.px(320)
            text: root.reference
            font.pixelSize: root.winRoot.textCaption
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignLeft
            color: root.winRoot.textMuted
        }
    }
}
