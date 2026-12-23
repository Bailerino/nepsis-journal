import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The Day: what the Church keeps on it, whom it remembers, what may be eaten,
// and the passages read in church, in full. On a day of the fast one of the
// Fathers is read too, with room to write beside his words.
ColumnLayout {
    id: root
    required property var winRoot
    signal writeRequested(string dateIso)
    signal namesRequested()

    readonly property var day: {
        void(translator.language)
        return backend.churchDay.page
    }

    readonly property bool writing: fastWriting.input.activeFocus
    readonly property Item fastReading: fastEyebrow

    // The passage with words selected in it, to copy into the journal.
    property TextEdit selection: null

    function select(words) {
        if (words.selectedText.length === 0)
            return
        if (writing) // the pen would answer Ctrl+C itself
            winRoot.putDownPen()
        if (selection && selection !== words)
            selection.deselect()
        selection = words
    }

    spacing: winRoot.px(26)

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

    // Whom the user prays for on this day.
    ColumnLayout {
        objectName: "dayRemembered"
        Layout.fillWidth: true
        visible: remembered.count > 0
        spacing: root.winRoot.px(4)

        Eyebrow {
            Layout.fillWidth: true
            winRoot: root.winRoot
            text: qsTr("IN YOUR PRAYERS")
        }
        Repeater {
            id: remembered
            model: root.day.remembered

            delegate: LinkWords {
                required property string modelData
                required property int index
                objectName: "dayRemembered_" + index
                Layout.fillWidth: true
                text: modelData
                font.family: root.winRoot.serifFont
                font.pixelSize: root.winRoot.textQuestion
                restingColor: theme.foreground
                hint: qsTr("Open the names you pray for (Ctrl+P)")
                onOpened: root.namesRequested()
            }
        }
        Label {
            objectName: "dayRememberedNote"
            Layout.fillWidth: true
            visible: text.length > 0
            text: root.day.rememberedNote || ""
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
            ReadText {
                id: words
                objectName: "readingText_" + passage.index
                onSelectedTextChanged: root.select(words)
                Layout.fillWidth: true
                Layout.topMargin: root.winRoot.px(6)
                winRoot: root.winRoot
                // The words are English, so they run from the left in any language.
                LayoutMirroring.enabled: false
                horizontalAlignment: TextEdit.AlignLeft
                text: "<style>p { margin: 0; line-height: 116%; text-indent: " + root.winRoot.px(18) + "px }"
                      + " .verse { color: " + root.winRoot.textMuted + "; vertical-align: super }</style>"
                      + passage.modelData.text.replace("<p>", "<p style=\"text-indent: 0px\">")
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

    ColumnLayout {
        id: fast
        readonly property var reading: root.day.throughTheFast || null
        Layout.fillWidth: true
        visible: reading !== null
        spacing: root.winRoot.px(4)

        Hairline {
            winRoot: root.winRoot
            Layout.bottomMargin: root.winRoot.px(20)
        }
        Eyebrow {
            id: fastEyebrow
            objectName: "fastReadingEyebrow"
            Layout.fillWidth: true
            winRoot: root.winRoot
            text: fast.reading ? fast.reading.eyebrow : ""
        }
        Label {
            objectName: "fastReadingFrom"
            Layout.fillWidth: true
            text: fast.reading ? fast.reading.from : ""
            font.family: root.winRoot.serifFont
            font.pixelSize: root.winRoot.textHeading
            wrapMode: Text.Wrap
            color: theme.foreground
        }
        ReadText {
            id: fastWords
            objectName: "fastReadingText"
            onSelectedTextChanged: root.select(fastWords)
            Layout.fillWidth: true
            Layout.topMargin: root.winRoot.px(6)
            winRoot: root.winRoot
            LayoutMirroring.enabled: false
            horizontalAlignment: TextEdit.AlignLeft
            text: fast.reading ? "<p style=\"margin: 0; line-height: 116%\">" + fast.reading.text + "</p>" : ""
        }
        PageLink {
            objectName: "fastReadingReference"
            Layout.fillWidth: true
            Layout.topMargin: root.winRoot.px(6)
            text: fast.reading ? fast.reading.reference : ""
            link: fast.reading ? fast.reading.link : ""
            font.pixelSize: root.winRoot.textCaption
            restingColor: root.winRoot.textMuted
        }
        PromptCard {
            id: fastWriting
            Layout.fillWidth: true
            Layout.topMargin: root.winRoot.px(18)
            visible: backend.churchDay.canWrite
            // A file that can't be read can't be saved to either.
            enabled: !root.winRoot.onTheJournalsDay || backend.fileProblem.length === 0
            opacity: enabled ? 1 : 0.35
            winRoot: root.winRoot
            eyebrow: ""
            question: qsTr("What do these words ask of you today?")
            placeholder: qsTr("Write what stays with you…")
            answer: backend.fastWriting
            editorObjectName: "fastWritingEditor"
            onEdited: function(text) {
                if (!backend.writeThroughTheFast(text))
                    syncText(answer)
            }
            onCursorViewportRequested: function(editor, rect) { root.winRoot.ensureCursorVisible(editor, rect) }
        }
    }

    TextLink {
        objectName: "writeOnThisDay"
        visible: backend.churchDay.canWrite
        winRoot: root.winRoot
        byKeyboard: true
        text: qsTr("Write on this day")
        onClicked: root.writeRequested(backend.churchDay.dateIso)
    }
}
