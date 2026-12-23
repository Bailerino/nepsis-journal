import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// All that can be written about a name. Leaving a field saves it.
ColumnLayout {
    id: root
    required property var winRoot
    required property string listName // "living", "in_need" or "departed"
    required property int key
    required property var entry // as Intercessions describes it
    signal finished(bool byKeyboard)
    signal moveRequested(string target)
    signal removeRequested()

    readonly property var names: backend.intercessions
    readonly property bool departed: listName === "departed"
    // One by one, so that a change elsewhere in the file leaves the field alone
    // that is being written in.
    readonly property string name: entry.name || ""
    readonly property string note: entry.note || ""
    readonly property string day: (departed ? entry.reposed : entry.nameDay) || ""

    // Whether what stands in the field of the day could not be saved, and what is
    // wrong with it when it is a date of repose.
    property bool unsettled: false
    property string problem: ""

    function focusName() { nameField.focusInput() }
    function focusDay() { dayField.focusInput() }

    // From the keyboard the first of the days found is taken. Otherwise only one
    // that leaves no doubt.
    function saveDay(entered) {
        const typed = dayField.text
        if (typed === day)
            return
        if (departed) {
            problem = names.setRepose(key, typed)
            unsettled = problem.length > 0
        } else if (typed.trim().length === 0) {
            names.setNameDay(key, "")
        } else {
            const found = names.nameDaysFor(typed, name)
            unsettled = found.length === 0 || (found.length > 1 && !entered)
            if (!unsettled)
                names.setNameDay(key, found[0].day)
        }
        if (!unsettled)
            dayField.text = Qt.binding(function() { return root.day })
    }

    function chooseDay(chosen) {
        dayField.text = Qt.binding(function() { return root.day })
        winRoot.putDownPen()
        names.setNameDay(key, chosen)
    }

    spacing: winRoot.px(4)

    LineField {
        id: nameField
        Layout.fillWidth: true
        winRoot: root.winRoot
        inputName: "commemorationName"
        placeholder: qsTr("Name…")
        text: root.name
        onAccepted: root.finished(true)
        onEditingFinished: {
            root.names.rename(root.key, text)
            text = Qt.binding(function() { return root.name })
        }
    }
    LineField {
        id: noteField
        Layout.fillWidth: true
        winRoot: root.winRoot
        inputName: "commemorationNote"
        placeholder: qsTr("Intention or note (optional)…")
        text: root.note
        onAccepted: root.finished(true)
        onEditingFinished: {
            root.names.setNote(root.key, text)
            text = Qt.binding(function() { return root.note })
        }
    }

    Label {
        objectName: "commemorationDayLabel"
        Layout.fillWidth: true
        Layout.topMargin: root.winRoot.px(8)
        text: root.departed ? qsTr("Date of repose")
            : backend.calendarStyle === "julian" ? qsTr("Name day, on the Old Calendar") : qsTr("Name day")
        font.pixelSize: root.winRoot.textCaption
        color: root.winRoot.textMuted
    }
    LineField {
        id: dayField
        Layout.fillWidth: true
        winRoot: root.winRoot
        inputName: "commemorationDay"
        placeholder: {
            void(translator.language)
            return root.departed ? qsTr("A date, such as %1").arg(root.names.dateExample) : qsTr("A date, or a saint's name")
        }
        text: root.day
        onTextChanged: {
            root.unsettled = false
            root.problem = ""
        }
        // Enter saves the day and shows what comes of it, and again closes the name.
        // It counts as the end of the editing too, before it is accepted.
        onAccepted: text === root.day ? root.finished(true) : root.saveDay(true)
        onEditingFinished: if (!inputFocus) root.saveDay(false)
    }
    Label {
        objectName: "commemorationProblem"
        Layout.fillWidth: true
        visible: text.length > 0
        text: root.problem
        font.pixelSize: root.winRoot.textCaption
        wrapMode: Text.Wrap
        color: theme.colors.red || "#d05050"
    }
    Label {
        objectName: "commemorationWhose"
        Layout.fillWidth: true
        visible: text.length > 0 && days.typed.length === 0
        text: root.entry.whose || ""
        font.pixelSize: root.winRoot.textUi
        wrapMode: Text.Wrap
        color: root.winRoot.textMuted
    }

    // The days that answer to what is typed, or before that the other usual ones.
    Repeater {
        id: days
        readonly property string typed: dayField.text === root.day ? "" : dayField.text
        readonly property bool shown: !root.departed && (dayField.inputFocus || root.unsettled)
        model: {
            void(translator.language)
            const found = shown ? root.names.nameDaysFor(typed, root.name) : []
            return found.filter(function(day) { return typed.length > 0 || day.words !== root.day })
        }

        delegate: Item {
            id: day
            required property var modelData
            required property int index
            objectName: "nameDay_" + index
            Layout.fillWidth: true
            implicitHeight: words.implicitHeight + root.winRoot.px(6)

            Label {
                id: words
                objectName: "words"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: day.modelData.whose.length > 0
                    ? qsTr("%1 · %2").arg(day.modelData.words).arg(day.modelData.whose) : day.modelData.words
                horizontalAlignment: Text.AlignLeft
                font.pixelSize: root.winRoot.textUi
                wrapMode: Text.Wrap
                // The one that Enter takes stands out.
                color: dayHover.hovered || day.index === 0 && days.typed.length > 0 ? theme.accent : root.winRoot.textSecondary
            }
            HoverHandler { id: dayHover }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.chooseDay(day.modelData.day)
            }
        }
    }
    Label {
        objectName: "commemorationNoMatch"
        Layout.fillWidth: true
        visible: days.shown && days.count === 0 && days.typed.trim().length > 0
        text: qsTr("No saint or feast in the calendar begins like this. You can also write a date.")
        font.pixelSize: root.winRoot.textUi
        wrapMode: Text.Wrap
        color: root.winRoot.textMuted
    }

    // The memorials that come.
    Repeater {
        model: root.entry.memorials || []

        delegate: ColumnLayout {
            id: memorial
            required property var modelData
            required property int index
            objectName: "memorial_" + index
            Layout.fillWidth: true
            Layout.topMargin: root.winRoot.px(2)
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Label {
                    objectName: "memorialWords"
                    Layout.fillWidth: true
                    text: memorial.modelData.words
                    font.pixelSize: root.winRoot.textUi
                    color: root.winRoot.textSecondary
                }
                Label {
                    objectName: "memorialDate"
                    text: memorial.modelData.date
                    font.pixelSize: root.winRoot.textUi
                    color: root.winRoot.textSecondary
                }
            }
            Label {
                objectName: "memorialNote"
                Layout.fillWidth: true
                visible: !memorial.modelData.served
                text: qsTr("No memorial service is held on this day. Ask your priest which day to keep instead.")
                font.pixelSize: root.winRoot.textCaption
                wrapMode: Text.Wrap
                color: root.winRoot.textMuted
            }
        }
    }

    Flow {
        Layout.fillWidth: true
        Layout.topMargin: root.winRoot.px(10)
        Layout.bottomMargin: root.winRoot.px(6)
        spacing: root.winRoot.px(16)

        TextLink {
            objectName: "commemorationDone"
            winRoot: root.winRoot
            byKeyboard: true
            color: theme.accent
            text: qsTr("Done")
            onClicked: root.finished(activeFocus)
        }
        Repeater {
            model: [
                { list: "living", label: qsTr("Move to Living") },
                { list: "in_need", label: qsTr("Move to In Need") },
                { list: "departed", label: qsTr("Move to Departed") }
            ].filter(function(target) { return target.list !== root.listName })

            delegate: TextLink {
                required property var modelData
                objectName: "commemorationMove_" + modelData.list
                winRoot: root.winRoot
                byKeyboard: true
                text: modelData.label
                onClicked: root.moveRequested(modelData.list)
            }
        }
        TextLink {
            objectName: "commemorationRemove"
            winRoot: root.winRoot
            byKeyboard: true
            hoverColor: theme.colors.red || "#d05050"
            text: qsTr("Remove")
            onClicked: root.removeRequested()
        }
    }
}
