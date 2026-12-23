import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One question and the space to answer it, written straight onto the page. Without
// a question of its own it stands under the words it answers.
ColumnLayout {
    id: root
    required property var winRoot
    required property string eyebrow
    required property string question
    required property string placeholder
    // As the journal has it. The editor follows when it changes there.
    required property string answer
    property string editorObjectName: ""
    readonly property alias input: editor
    property int minEditorHeight: winRoot.px(64)
    property string actionLabel: ""
    // What can be answered with a chip, before any words.
    property var choices: []
    property var chosen: []
    signal choiceToggled(string key)
    signal edited(string value)
    signal actionClicked()
    signal writingStarted()
    signal writingEnded()
    signal cursorViewportRequested(var editorItem, var cursorRect)

    property bool syncing: false
    property bool complete: false

    function syncText(value) {
        if (editor.text === value)
            return
        syncing = true
        editor.text = value
        syncing = false
    }

    // Text given to an editor that isn't complete yet appears in it later, and
    // would be taken for typing.
    Component.onCompleted: {
        complete = true
        syncText(answer)
    }
    onAnswerChanged: if (complete) syncText(answer)

    spacing: winRoot.px(6)

    RowLayout {
        Layout.fillWidth: true
        visible: root.eyebrow.length > 0 || root.actionLabel.length > 0
        spacing: 8

        Eyebrow {
            Layout.fillWidth: true
            winRoot: root.winRoot
            text: root.eyebrow
        }

        TextLink {
            objectName: root.objectName + "Action"
            winRoot: root.winRoot
            visible: root.actionLabel.length > 0
            byKeyboard: true
            text: root.actionLabel
            onClicked: root.actionClicked()
        }
    }

    Label {
        Layout.fillWidth: true
        visible: root.question.length > 0
        text: root.question
        textFormat: Text.PlainText // it may be the user's own
        font.family: root.winRoot.serifFont
        font.pixelSize: root.winRoot.textQuestion
        wrapMode: Text.Wrap
        // A step quieter than the answer, which is the user's own.
        color: root.winRoot.textSecondary
    }

    Chips {
        Layout.fillWidth: true
        Layout.topMargin: root.winRoot.px(4)
        visible: root.choices.length > 0
        winRoot: root.winRoot
        small: true
        choices: root.choices
        chosen: root.chosen
        onToggled: function(key) { root.choiceToggled(key) }
    }

    Item {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(root.minEditorHeight, editor.contentHeight + root.winRoot.px(22))

        // Click anywhere above the line to write there.
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.IBeamCursor
            onClicked: editor.forceActiveFocus()
        }

        TextEdit {
            id: editor
            objectName: root.editorObjectName
            anchors.fill: parent
            anchors.topMargin: root.winRoot.px(6)
            anchors.bottomMargin: root.winRoot.px(12)
            wrapMode: TextEdit.Wrap
            selectByMouse: true
            activeFocusOnTab: true
            Accessible.name: root.question || root.placeholder
            color: theme.foreground
            selectionColor: theme.accent
            selectedTextColor: theme.accentForeground
            font.family: root.winRoot.serifFont
            font.pixelSize: root.winRoot.textWriting
            Keys.onEscapePressed: root.winRoot.putDownPen()
            onTextChanged: {
                if (!root.syncing) {
                    root.edited(text)
                    root.writingStarted()
                }
            }
            onCursorRectangleChanged: {
                if (activeFocus)
                    root.cursorViewportRequested(editor, cursorRectangle)
            }
            onActiveFocusChanged: {
                if (activeFocus)
                    root.cursorViewportRequested(editor, cursorRectangle)
                else
                    root.writingEnded()
            }

            Label {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                visible: editor.text.length === 0
                text: root.placeholder
                font.family: root.winRoot.serifFont
                font.pixelSize: root.winRoot.textWriting
                font.italic: true
                wrapMode: Text.Wrap
                color: root.winRoot.textMuted
            }
        }

        // The ruled line under the answer, in the accent while writing.
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: editor.activeFocus ? theme.accent : theme.outline
        }
    }
}
