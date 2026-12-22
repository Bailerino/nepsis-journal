import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A commemoration book: the living and the departed on facing pages, and
// those in need beneath them.
ColumnLayout {
    id: root
    required property var winRoot

    spacing: winRoot.px(30)

    PageHeader {
        winRoot: root.winRoot
        eyebrow: qsTr("INTERCESSIONS")
        title: qsTr("Remember, O Lord, Thy servants in quiet prayer.")
        italic: true
    }

    component NameList: ColumnLayout {
        id: list
        required property string categoryKey
        required property string eyebrow
        required property string subtitle
        required property var items
        required property string moveTargetKey
        required property string moveTargetLabel

        spacing: root.winRoot.px(10)

        function submitEntry() {
            const name = nameField.text.trim()
            if (name.length === 0)
                return
            backend.addCommemoration(list.categoryKey, name, noteField.text.trim())
            nameField.text = ""
            noteField.text = ""
            nameField.focusInput()
        }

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
            model: list.items

            delegate: Item {
                id: row
                required property var modelData
                required property int index
                Layout.fillWidth: true
                implicitHeight: names.implicitHeight

                ColumnLayout {
                    id: names
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 0

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: root.winRoot.px(10)

                        Label {
                            Layout.fillWidth: true
                            objectName: "commemoration_" + list.categoryKey + "_" + row.index
                            text: row.modelData.name
                            font.family: root.winRoot.serifFont
                            font.pixelSize: root.winRoot.textQuestion
                            color: theme.foreground
                            elide: Text.ElideRight
                        }
                        TextLink {
                            visible: rowHover.hovered
                            winRoot: root.winRoot
                            font.pixelSize: root.winRoot.textCaption
                            text: list.moveTargetLabel
                            onClicked: backend.moveCommemoration(list.categoryKey, row.index, list.moveTargetKey)
                        }
                        RemoveMark {
                            visible: rowHover.hovered
                            winRoot: root.winRoot
                            onClicked: backend.removeCommemoration(list.categoryKey, row.index)
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: text.length > 0
                        text: row.modelData.note || ""
                        font.family: root.winRoot.serifFont
                        font.pixelSize: root.winRoot.px(16)
                        font.italic: true
                        wrapMode: Text.Wrap
                        color: root.winRoot.textMuted
                    }
                }

                HoverHandler { id: rowHover }
            }
        }

        LineField {
            id: nameField
            Layout.fillWidth: true
            winRoot: root.winRoot
            inputName: "intercessionName_" + list.categoryKey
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
                inputName: "intercessionNote_" + list.categoryKey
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

    GridLayout {
        id: pages
        readonly property bool facing: root.width >= root.winRoot.px(520)
        Layout.fillWidth: true
        columns: facing ? 3 : 1
        columnSpacing: root.winRoot.px(28)
        rowSpacing: root.winRoot.px(28)

        NameList {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            categoryKey: "living"
            eyebrow: qsTr("FOR THE LIVING")
            subtitle: qsTr("Health, peace, and salvation")
            items: backend.livingList
            moveTargetKey: "in_need"
            moveTargetLabel: qsTr("Move to In Need")
        }

        // The fold between the pages.
        Rectangle {
            Layout.fillWidth: !pages.facing
            Layout.fillHeight: pages.facing
            implicitWidth: 1
            implicitHeight: 1
            color: root.winRoot.borderSubtle
        }

        NameList {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            categoryKey: "departed"
            eyebrow: qsTr("FOR THE DEPARTED")
            subtitle: qsTr("Memory eternal")
            items: backend.departedList
            moveTargetKey: "living"
            moveTargetLabel: qsTr("Move to Living")
        }
    }

    Hairline { winRoot: root.winRoot }

    NameList {
        Layout.fillWidth: true
        categoryKey: "in_need"
        eyebrow: qsTr("FOR THOSE IN NEED")
        subtitle: qsTr("Healing, trials, travel, or quiet struggle")
        items: backend.inNeedList
        moveTargetKey: "living"
        moveTargetLabel: qsTr("Move to Living")
    }
}
