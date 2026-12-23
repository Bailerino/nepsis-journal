import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A commemoration book: the living and the departed on facing pages, and
// those in need beneath them.
ColumnLayout {
    id: root
    required property var winRoot

    // The one name that is open, whether it was opened to be given its day, and the
    // one that was just added, by their keys.
    property int openKey: 0
    property bool forDay: false
    property int freshKey: 0
    readonly property bool nameOpen: openKey > 0

    function openRow() {
        for (const list of [livingList, departedList, inNeedList]) {
            const row = list.rowOf(openKey)
            if (row)
                return row
        }
        return null
    }

    // What is being written about another name is saved first.
    function open(key, askForDay) {
        const row = openRow()
        if (row && !row.settle())
            return
        forDay = askForDay
        openKey = key
        freshKey = 0
    }

    // Escape saves what is written too, and leaves a day that can't be.
    function close() {
        const row = openRow()
        if (row) {
            row.settle()
            row.close(true)
        }
    }

    // Whoever has reposed is asked for the day.
    function moveTo(key, target) {
        winRoot.putDownPen()
        forDay = target === "departed"
        openKey = forDay ? key : 0
        backend.intercessions.move(key, target)
    }

    onVisibleChanged: {
        openKey = 0
        freshKey = 0
    }

    spacing: winRoot.px(30)

    // Where words of the Church's own stand, with their page a click away.
    component Source: PageLink {
        Layout.fillWidth: true
        font.family: root.winRoot.serifFont
        font.pixelSize: root.winRoot.px(15)
        font.italic: true
        restingColor: root.winRoot.textMuted
    }

    // What is said at each name: the names beneath complete it.
    PageHeader {
        objectName: "namesHeader"
        winRoot: root.winRoot
        eyebrow: qsTr("INTERCESSIONS")
        title: backend.intercessions.atEachName.text
        italic: true

        Source {
            objectName: "atEachNameSource"
            text: backend.intercessions.atEachName.reference
            link: backend.intercessions.atEachName.link
        }
    }

    component NameList: ColumnLayout {
        id: list
        required property string listName
        required property string eyebrow
        required property string subtitle
        required property var items

        spacing: root.winRoot.px(10)

        function submitEntry() {
            const name = nameField.text.trim()
            if (name.length === 0)
                return
            root.freshKey = backend.intercessions.add(listName, name, noteField.text)
            nameField.text = ""
            noteField.text = ""
            nameField.focusInput()
        }

        function rowOf(key) {
            for (let i = 0; i < rows.count; ++i) {
                const row = rows.itemAt(i) as NameRow
                if (row && row.key === key)
                    return row
            }
            return null
        }

        // A name keeps its row while others come and go, and with it the field that
        // is being written in.
        readonly property var byKey: {
            const found = {}
            for (const item of items)
                found[item.key] = item
            return found
        }
        onByKeyChanged: {
            for (let i = keys.count - 1; i >= 0; --i) {
                if (!byKey[keys.get(i).key])
                    keys.remove(i)
            }
            for (let i = 0; i < items.length; ++i) {
                let at = i
                while (at < keys.count && keys.get(at).key !== items[i].key)
                    ++at
                if (at === keys.count)
                    keys.insert(i, { key: items[i].key })
                else if (at !== i)
                    keys.move(at, i, 1)
            }
        }
        ListModel { id: keys }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            Eyebrow {
                Layout.fillWidth: true
                winRoot: root.winRoot
                text: list.eyebrow
                wrapMode: Text.Wrap
            }
            Label {
                Layout.fillWidth: true
                text: list.subtitle
                font.family: root.winRoot.serifFont
                font.pixelSize: root.winRoot.px(15)
                font.italic: true
                wrapMode: Text.Wrap
                color: root.winRoot.textMuted
            }
        }

        Repeater {
            id: rows
            model: keys

            delegate: NameRow {
                id: row
                required property int index
                objectName: "nameRow_" + list.listName + "_" + index
                Layout.fillWidth: true
                winRoot: root.winRoot
                listName: list.listName
                entry: list.byKey[key] || ({})
                opened: root.openKey === key
                fresh: root.freshKey === key
                forDay: root.forDay
                onOpenRequested: function(forDay) { root.open(key, forDay) }
                onCloseRequested: root.openKey = 0
                onMoveRequested: function(target) { root.moveTo(key, target) }
            }
        }

        LineField {
            id: nameField
            Layout.fillWidth: true
            winRoot: root.winRoot
            inputName: "intercessionName_" + list.listName
            placeholder: list.items.length === 0 ? qsTr("No names added yet.") : qsTr("Name…")
            onAccepted: list.submitEntry()
        }

        // The note is offered once there is a name for it.
        RowLayout {
            Layout.fillWidth: true
            visible: nameField.text.trim().length > 0
            spacing: root.winRoot.px(12)

            LineField {
                id: noteField
                Layout.fillWidth: true
                winRoot: root.winRoot
                inputName: "intercessionNote_" + list.listName
                placeholder: qsTr("Intention or note (optional)…")
                onAccepted: list.submitEntry()
            }
            TextLink {
                winRoot: root.winRoot
                color: theme.accent
                text: qsTr("Add")
                onClicked: list.submitEntry()
            }
        }
    }

    // Worked out only while the page is open.
    readonly property var living: names("living")
    readonly property var inNeed: names("inNeed")
    readonly property var departed: names("departed")
    function names(list) {
        void(translator.language)
        return visible ? backend.intercessions[list] : []
    }

    GridLayout {
        id: pages
        readonly property bool facing: root.width >= root.winRoot.px(520)
        Layout.fillWidth: true
        columns: facing ? 3 : 1
        columnSpacing: root.winRoot.px(28)
        rowSpacing: root.winRoot.px(28)

        NameList {
            id: livingList
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            listName: "living"
            eyebrow: qsTr("FOR THE LIVING")
            subtitle: qsTr("Health, peace, and salvation")
            items: root.living
        }

        // The fold between the pages.
        Rectangle {
            Layout.fillWidth: !pages.facing
            Layout.fillHeight: pages.facing
            implicitWidth: 1
            implicitHeight: 1
            color: root.winRoot.borderSubtle
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            spacing: root.winRoot.px(14)

            NameList {
                id: departedList
                Layout.fillWidth: true
                listName: "departed"
                eyebrow: qsTr("FOR THE DEPARTED")
                subtitle: qsTr("Memory eternal")
                items: root.departed
            }
            Label {
                objectName: "saturdayOfSouls"
                Layout.fillWidth: true
                visible: root.departed.length > 0
                text: {
                    void(translator.language)
                    return qsTr("Next Saturday of Souls: %1").arg(backend.intercessions.saturdayOfSouls)
                }
                font.pixelSize: root.winRoot.px(12)
                wrapMode: Text.Wrap
                color: root.winRoot.textMuted
            }
        }
    }

    Hairline { winRoot: root.winRoot }

    NameList {
        id: inNeedList
        Layout.fillWidth: true
        listName: "in_need"
        eyebrow: qsTr("FOR THOSE IN NEED")
        subtitle: qsTr("Healing, trials, travel, or quiet struggle")
        items: root.inNeed
    }

    Hairline { winRoot: root.winRoot }

    // And for whoever isn't written here.
    ColumnLayout {
        id: forgotten
        readonly property var prayer: backend.intercessions.forTheForgotten
        Layout.fillWidth: true
        spacing: root.winRoot.px(6)

        Label {
            objectName: "forTheForgotten"
            Layout.fillWidth: true
            text: forgotten.prayer.text
            font.family: root.winRoot.serifFont
            font.pixelSize: root.winRoot.textWriting
            font.italic: true
            wrapMode: Text.Wrap
            color: theme.foreground
        }
        Label {
            Layout.fillWidth: true
            text: qsTr("— %1").arg(forgotten.prayer.from)
            font.pixelSize: root.winRoot.textUi
            wrapMode: Text.Wrap
            color: root.winRoot.textSecondary
        }
        Source {
            objectName: "forTheForgottenSource"
            text: forgotten.prayer.reference
            link: forgotten.prayer.link
        }
    }
}
