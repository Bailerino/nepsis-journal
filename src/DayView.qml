import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The Day: what the Church keeps on it, whom it remembers, what may be eaten,
// and the passages read in church, in full.
ColumnLayout {
    id: root
    required property var winRoot
    signal writeRequested(string dateIso)

    readonly property var day: {
        void(translator.language)
        return backend.churchDay.page
    }

    // The passage with words selected in it, to copy into the journal. The
    // passages never take the keyboard themselves: Space and the arrows are for
    // turning the page.
    property TextEdit selection: null

    function select(words) {
        if (words.selectedText.length === 0)
            return
        if (selection && selection !== words)
            selection.deselect()
        selection = words
    }

    spacing: winRoot.px(26)

    Shortcut {
        sequences: [StandardKey.Copy]
        enabled: root.selection !== null && root.selection.selectedText.length > 0
        onActivated: root.selection.copy()
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: root.winRoot.px(10)

        PageHeader {
            objectName: "dayHeader"
            winRoot: root.winRoot
            eyebrow: root.day.eyebrow
            title: root.day.title
        }

        Label {
            objectName: "dayOthers"
            Layout.fillWidth: true
            visible: text.length > 0
            text: root.day.others.join("\n")
            font.family: root.winRoot.serifFont
            font.pixelSize: root.winRoot.textWriting
            lineHeight: 1.15
            wrapMode: Text.Wrap
            color: root.winRoot.textSecondary
        }

        Label {
            objectName: "dayChurchDate"
            Layout.fillWidth: true
            visible: text.length > 0
            text: root.day.churchDate
            font.pixelSize: root.winRoot.textUi
            wrapMode: Text.Wrap
            color: root.winRoot.textMuted
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: root.day.fast !== undefined
        spacing: root.winRoot.px(4)

        Eyebrow {
            Layout.fillWidth: true
            winRoot: root.winRoot
            text: qsTr("THE FAST")
        }
        Label {
            objectName: "dayFast"
            Layout.fillWidth: true
            text: root.day.fast || ""
            font.family: root.winRoot.serifFont
            font.pixelSize: root.winRoot.textHeading
            wrapMode: Text.Wrap
            color: theme.foreground
        }
        Label {
            objectName: "dayFastNote"
            Layout.fillWidth: true
            visible: text.length > 0
            text: {
                const note = root.day.fastNote || ""
                return root.day.isFast ? note + "\n" + qsTr("This is the general rule: ask your priest how to keep it.") : note
            }
            font.pixelSize: root.winRoot.textUi
            lineHeight: 1.2
            wrapMode: Text.Wrap
            color: root.winRoot.textMuted
        }
    }

    Repeater {
        model: root.day.readings

        delegate: ColumnLayout {
            id: passage
            required property var modelData
            required property int index
            Layout.fillWidth: true
            spacing: root.winRoot.px(4)

            Hairline {
                winRoot: root.winRoot
                Layout.bottomMargin: root.winRoot.px(20)
            }
            Eyebrow {
                Layout.fillWidth: true
                winRoot: root.winRoot
                text: passage.modelData.kind
            }
            Label {
                objectName: "readingReference_" + passage.index
                Layout.fillWidth: true
                text: passage.modelData.reference
                font.family: root.winRoot.serifFont
                font.pixelSize: root.winRoot.textHeading
                wrapMode: Text.Wrap
                color: theme.foreground
            }
            TextEdit {
                id: words
                objectName: "readingText_" + passage.index
                onSelectedTextChanged: root.select(words)
                Layout.fillWidth: true
                Layout.topMargin: root.winRoot.px(6)
                // The words are English, so they run from the left in any language.
                LayoutMirroring.enabled: false
                horizontalAlignment: TextEdit.AlignLeft
                readOnly: true
                selectByMouse: true
                activeFocusOnPress: false
                textFormat: TextEdit.RichText
                wrapMode: TextEdit.Wrap
                font.family: root.winRoot.serifFont
                font.pixelSize: root.winRoot.px(19)
                color: theme.foreground
                selectionColor: theme.accent
                selectedTextColor: theme.accentForeground
                text: "<style>p { margin: 0; line-height: 116%; text-indent: " + root.winRoot.px(18) + "px }"
                      + " .verse { color: " + root.winRoot.textMuted + "; vertical-align: super }</style>"
                      + passage.modelData.text.replace("<p>", "<p style=\"text-indent: 0px\">")
                HoverHandler { cursorShape: Qt.IBeamCursor }
            }
            Label {
                Layout.fillWidth: true
                Layout.topMargin: root.winRoot.px(6)
                text: passage.modelData.translation
                font.pixelSize: root.winRoot.textCaption
                wrapMode: Text.Wrap
                color: root.winRoot.textMuted
            }
        }
    }

    TextLink {
        objectName: "writeOnThisDay"
        visible: backend.churchDay.canWrite
        winRoot: root.winRoot
        text: qsTr("Write on this day")
        onClicked: root.writeRequested(backend.churchDay.dateIso)
    }
}
