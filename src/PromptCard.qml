import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    required property var winRoot
    required property string eyebrow
    required property string question
    required property string placeholder
    required property string initialText
    property string editorObjectName: ""
    property int minEditorHeight: 92
    property string actionLabel: ""
    signal edited(string value)
    signal actionClicked()
    signal cursorViewportRequested(var editorItem, var cursorRect)

    property bool syncing: false

    function syncText(value) {
        if (editor.text === value)
            return
        syncing = true
        editor.text = value
        syncing = false
    }

    Component.onCompleted: syncText(initialText)

    color: root.winRoot.surfaceCard
    border.color: editor.activeFocus ? Qt.alpha(theme.accent, 0.70) : root.winRoot.borderSubtle
    border.width: 1
    radius: theme.radius
    implicitHeight: cardCol.implicitHeight + 36

    ColumnLayout {
        id: cardCol
        anchors.fill: parent
        anchors.margins: 18
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                Layout.fillWidth: true
                text: root.eyebrow
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
                color: root.winRoot.goldLeaf
            }

            Label {
                visible: root.actionLabel.length > 0
                text: root.actionLabel
                font.pixelSize: 12
                font.weight: Font.Medium
                color: actionHover.hovered ? theme.accent : root.winRoot.textMuted

                HoverHandler { id: actionHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.actionClicked()
                }
            }
        }

        Label {
            Layout.fillWidth: true
            text: root.question
            font.family: root.winRoot.serifFont
            font.pixelSize: 15
            lineHeight: 1.4
            wrapMode: Text.Wrap
            color: theme.foreground
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(root.minEditorHeight, editor.contentHeight + 28)
            color: root.winRoot.surfaceInput
            border.color: editor.activeFocus ? Qt.alpha(theme.accent, 0.65) : root.winRoot.borderSubtle
            border.width: 1
            radius: Math.min(4, theme.radius)

            // Click anywhere in the padded box to focus the TextEdit cleanly.
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.IBeamCursor
                onClicked: editor.forceActiveFocus()
            }

            TextEdit {
                id: editor
                objectName: root.editorObjectName
                anchors.fill: parent
                anchors.margins: 12
                wrapMode: TextEdit.Wrap
                selectByMouse: true
                color: theme.foreground
                selectionColor: theme.accent
                selectedTextColor: theme.accentForeground
                font.pixelSize: 14
                onTextChanged: {
                    if (!root.syncing)
                        root.edited(text)
                }
                onCursorRectangleChanged: {
                    if (activeFocus)
                        root.cursorViewportRequested(editor, cursorRectangle)
                }
                onActiveFocusChanged: {
                    if (activeFocus)
                        root.cursorViewportRequested(editor, cursorRectangle)
                }

                Label {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    visible: editor.text.length === 0
                    text: root.placeholder
                    font.pixelSize: 14
                    wrapMode: Text.Wrap
                    color: root.winRoot.textMuted
                }
            }
        }
    }
}
