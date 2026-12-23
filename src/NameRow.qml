import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A name on the page of names. At rest it shows the day it is remembered next, and
// opened, all that can be written about it.
Item {
    id: root
    required property var winRoot
    required property string listName // "living", "in_need" or "departed"
    required property int key
    required property var entry // as Intercessions describes it
    required property bool opened
    property bool fresh: false // it was just added, so it asks for its day
    property bool forDay: false // it is opened to be given its day
    signal openRequested(bool forDay)
    signal closeRequested()
    signal moveRequested(string target)

    // The day it could have: the usual one for the name, a click away.
    readonly property var suggested: entry.suggested || null
    readonly property bool asks: !entry.next && (fresh || hover.hovered || resting.activeFocus)

    readonly property NameFields writing: fields.item as NameFields

    // Saves what is being written. A day that can't be saved is asked for again.
    function settle() {
        winRoot.putDownPen()
        if (!writing || !writing.unsettled)
            return true
        writing.focusDay()
        return false
    }

    // The keyboard goes on from the name it was on.
    function close(byKeyboard) {
        closeRequested()
        if (byKeyboard)
            resting.forceActiveFocus()
    }

    function keepInSight() {
        if (visible && (opened || resting.activeFocus))
            winRoot.ensureCursorVisible(root, Qt.rect(0, 0, width, height))
    }
    onHeightChanged: Qt.callLater(keepInSight)

    implicitHeight: opened ? fields.implicitHeight : resting.implicitHeight

    // The mark in the margin: the name that is open, or that the keyboard is on.
    Rectangle {
        objectName: "nameMark"
        anchors.left: parent.left
        anchors.leftMargin: -root.winRoot.px(14)
        width: 2
        height: parent.height
        visible: root.opened || resting.activeFocus
        color: theme.accent
    }

    ColumnLayout {
        id: resting
        objectName: "nameResting"
        anchors.left: parent.left
        anchors.right: parent.right
        visible: !root.opened
        spacing: 0

        activeFocusOnTab: true
        onActiveFocusChanged: root.keepInSight()
        Keys.onReturnPressed: root.openRequested(false)
        Keys.onEnterPressed: root.openRequested(false)
        Keys.onSpacePressed: root.openRequested(false)

        HoverHandler {
            id: hover
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler { onTapped: root.openRequested(false) }

        RowLayout {
            Layout.fillWidth: true
            spacing: root.winRoot.px(12)

            Label {
                objectName: "commemorationTitle"
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBaseline
                text: root.entry.name || ""
                textFormat: Text.PlainText
                // At the edge where the row begins, in whatever letters it is written.
                horizontalAlignment: Text.AlignLeft
                font.family: root.winRoot.serifFont
                font.pixelSize: root.winRoot.textQuestion
                wrapMode: Text.Wrap
                color: hover.hovered ? theme.accent : theme.foreground
            }
            Label {
                objectName: "commemorationNext"
                Layout.alignment: Qt.AlignBaseline
                visible: text.length > 0
                text: root.entry.next || ""
                font.pixelSize: root.winRoot.px(12)
                color: root.entry.isToday ? root.winRoot.goldLeaf : root.winRoot.textMuted
            }
            TextLink {
                objectName: "commemorationAsks"
                Layout.alignment: Qt.AlignBaseline
                visible: root.asks
                winRoot: root.winRoot
                font.pixelSize: root.winRoot.px(12)
                text: root.listName === "departed" ? qsTr("Date of repose?")
                    : root.suggested ? qsTr("Name day %1?").arg(root.suggested.words) : qsTr("Name day?")
                onClicked: {
                    if (root.suggested)
                        backend.intercessions.setNameDay(root.key, root.suggested.day)
                    else
                        root.openRequested(true)
                }
                ToolTip.visible: suggestionHover.hovered && ToolTip.text.length > 0
                ToolTip.delay: 500
                ToolTip.text: root.suggested ? root.suggested.whose : ""
                HoverHandler { id: suggestionHover }
            }
        }

        Label {
            Layout.fillWidth: true
            visible: text.length > 0
            text: root.entry.note || ""
            textFormat: Text.PlainText
            horizontalAlignment: Text.AlignLeft
            font.family: root.winRoot.serifFont
            font.pixelSize: root.winRoot.px(16)
            font.italic: true
            wrapMode: Text.Wrap
            color: root.winRoot.textMuted
        }
    }

    Loader {
        id: fields
        anchors.left: parent.left
        anchors.right: parent.right
        active: root.opened
        sourceComponent: NameFields {
            winRoot: root.winRoot
            listName: root.listName
            key: root.key
            entry: root.entry
            onFinished: function(byKeyboard) {
                if (root.settle())
                    root.close(byKeyboard)
            }
            onMoveRequested: function(target) { root.moveRequested(target) }
            onRemoveRequested: {
                root.close(false)
                backend.intercessions.remove(root.key)
            }
        }
        onLoaded: root.forDay ? root.writing.focusDay() : root.writing.focusName()
    }
}
