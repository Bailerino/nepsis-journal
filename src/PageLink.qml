import QtQuick
import QtQuick.Controls

// Words that open the page they came from in the browser. Without a page they
// are only words.
Label {
    id: root
    property string link: ""
    property color restingColor: theme.foreground

    readonly property bool opens: link.length > 0
    readonly property string site: link.replace(/^https?:\/\/(www\.)?/, "").split("/")[0]

    color: opens && hover.hovered ? theme.accent : restingColor
    wrapMode: Text.Wrap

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
            onTapped: Qt.openUrlExternally(root.link)
        }
    }
    ToolTip.visible: opens && hover.hovered
    ToolTip.text: qsTr("Open its page on %1").arg(site)
}
