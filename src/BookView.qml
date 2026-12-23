import QtQuick
import QtQuick.Layouts

// The journal read like a book: a month, a fast or a year of it on one page, from
// its first day to its last.
ColumnLayout {
    id: root
    required property var winRoot
    required property Flickable sheet // what the page is scrolled in
    signal openDateRequested(string dateIso)

    readonly property string title: {
        void(translator.language)
        return backend.book.title
    }
    readonly property string later: {
        void(translator.language)
        return backend.book.later
    }

    spacing: winRoot.px(26)

    PageHeader {
        objectName: "bookHeader"
        Layout.maximumWidth: words.Layout.maximumWidth
        winRoot: root.winRoot
        eyebrow: qsTr("THE BOOK")
        title: root.title.length > 0 ? root.title
            : backend.book.span === "fast" ? qsTr("Nothing is written in a fast yet.")
            : qsTr("Nothing is written yet.")
    }

    Flow {
        Layout.fillWidth: true
        spacing: root.winRoot.px(20)

        Row {
            spacing: root.winRoot.px(8)

            Repeater {
                model: [
                    { key: "month", label: qsTr("Month") },
                    { key: "fast", label: qsTr("Fast") },
                    { key: "year", label: qsTr("Year") }
                ]
                delegate: Pill {
                    required property var modelData
                    objectName: "span_" + modelData.key
                    winRoot: root.winRoot
                    label: modelData.label
                    role: Accessible.RadioButton
                    active: backend.book.span === modelData.key
                    onClicked: backend.book.span = modelData.key
                }
            }
        }
        Pill {
            objectName: "withExaminations"
            winRoot: root.winRoot
            label: qsTr("Include examinations")
            role: Accessible.CheckBox
            active: backend.book.withExaminations
            onClicked: backend.book.withExaminations = !active
        }
        TextLink {
            objectName: "saveBook"
            visible: root.title.length > 0
            enabled: !backend.bookSaver.busy
            height: root.winRoot.px(30) // of the pills beside it
            verticalAlignment: Text.AlignVCenter
            winRoot: root.winRoot
            text: backend.bookSaver.busy ? qsTr("Saving…") : qsTr("Save as PDF…")
            onClicked: backend.bookSaver.save()
        }
    }

    ReadText {
        id: words
        objectName: "bookText"
        Layout.fillWidth: true
        // Shorter lines than on a page to write on, for reading at length.
        Layout.maximumWidth: root.winRoot.px(580)
        visible: root.title.length > 0
        winRoot: root.winRoot
        text: {
            void(translator.language)
            const px = root.winRoot.px
            const small = "font-family: '" + Application.font.family + "'; font-size: " + px(12) + "px; margin-top: " + px(3) + "px; "
            return "<style>p { margin: 0; line-height: 118% }"
                + " a { color: " + theme.foreground + "; text-decoration: none }"
                + " .part { " + small + "color: " + root.winRoot.goldLeaf + "; font-size: " + root.winRoot.textCaption
                + "px; font-weight: 600; letter-spacing: 1.4px; margin-top: " + px(56) + "px }"
                + " .date { font-size: " + root.winRoot.textHeading + "px; margin-top: " + px(36) + "px }"
                + " .part + .date { margin-top: " + px(14) + "px }"
                + " .feast { " + small + "color: " + root.winRoot.goldLeaf + " }"
                + " .hearts { " + small + "color: " + root.winRoot.textMuted + " }"
                + " .words { margin-top: " + px(9) + "px }"
                + " .question { font-style: italic; color: " + root.winRoot.textSecondary + "; margin-top: " + px(9) + "px }"
                + " .ask { font-style: italic; color: " + root.winRoot.textSecondary + " }</style>"
                + "<body>" + backend.book.text + "</body>" // which gives them neighbors for the "+"
        }
        onLinkActivated: function(link) { root.openDateRequested(link) }
    }

    TextLink {
        objectName: "laterPage"
        visible: root.later.length > 0
        winRoot: root.winRoot
        text: qsTr("Next: %1").arg(root.later)
        onClicked: backend.book.step(1)
    }

    // The reader's place is told by the words a third of the way down the window.
    // So it holds when a narrower page wraps the words anew, and the book opens
    // where it was closed.
    property var held: null
    property var onceLaidOut: null

    function lineRead() {
        return sheet.contentItem.mapToItem(words, 0, sheet.contentY + sheet.height / 3).y
    }
    function topOf(character) {
        return words.positionToRectangle(character).y
    }
    function read(line) {
        const y = words.mapToItem(sheet.contentItem, 0, line).y - sheet.height / 3
        sheet.contentY = Math.max(0, Math.min(y, sheet.contentHeight - sheet.height))
    }

    function openAtPlace() {
        const book = backend.book
        onceLaidOut = function() {
            if (book.placeDay.length === 0)
                sheet.contentY = 0
            else
                read(topOf(book.beginningOf(words.textDocument, book.placeDay)) + book.placeBelow)
        }
    }
    function close() {
        const line = lineRead()
        const day = backend.book.dayAt(words.textDocument, words.positionAt(0, line))
        backend.book.close(day, line - topOf(backend.book.beginningOf(words.textDocument, day)))
    }

    Component.onCompleted: openAtPlace()
    Connections {
        target: backend.book
        function onTurned() { root.openAtPlace() }
    }

    onWidthChanged: {
        if (sheet.contentY === 0 || onceLaidOut)
            return
        // The same words are held for as long as only the width changes.
        if (!held || held.contentY !== sheet.contentY) {
            const line = lineRead()
            const character = words.positionAt(0, line)
            held = { character: character, below: line - topOf(character) }
        }
        onceLaidOut = function() {
            read(topOf(held.character) + held.below)
            held.contentY = sheet.contentY
        }
    }

    Connections {
        target: root.winRoot
        function onLeavingView() {
            root.close()
            backend.bookSaver.forget()
        }
    }
    // After the page is laid out, and before it is drawn.
    Connections {
        target: root.winRoot
        enabled: root.onceLaidOut !== null
        function onAfterAnimating() {
            const then = root.onceLaidOut
            root.onceLaidOut = null
            then()
        }
    }
}
