import QtQuick
import QtQuick.Controls

// Words that open something when they are clicked. Without anything to open
// they are only words.
Label {
    id: root
    property bool opens: true
    property color restingColor: theme.foreground
    property string hint: ""
    signal opened()

    color: opens && hover.hovered ? theme.accent : restingColor
    wrapMode: Text.Wrap
    textFormat: Text.PlainText // they may be the user's own

    // Only the words answer, not the empty line after them.
    Item {
        objectName: "words"
        x: root.effectiveHorizontalAlignment === Text.AlignRight ? root.width - width : 0
        width: root.contentWidth
        height: root.contentHeight

        HoverHandler {
            id: hover
            enabled: root.opens
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            enabled: root.opens
            onTapped: root.opened()
        }
    }
    ToolTip.visible: opens && hover.hovered && hint.length > 0
    ToolTip.text: hint
}
