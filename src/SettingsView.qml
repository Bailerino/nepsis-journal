import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var winRoot
    signal backRequested()

    property bool reminderSavedFlash: false

    Timer {
        id: savedTimer
        interval: 2200
        onTriggered: root.reminderSavedFlash = false
    }

    spacing: 20

    // Header banner.
    RowLayout {
        Layout.fillWidth: true
        spacing: 12

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            Label {
                text: qsTr("PERSONAL RULE & SETTINGS")
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
                color: root.winRoot.goldLeaf
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Shape your daily rhythm, prompts, sayings, and reminders.")
                font.family: root.winRoot.serifFont
                font.pixelSize: 20
                wrapMode: Text.Wrap
                color: theme.foreground
            }
        }

        Rectangle {
            Layout.preferredWidth: backLbl.implicitWidth + 24
            Layout.preferredHeight: 34
            radius: theme.radius
            color: backHover.hovered ? Qt.alpha(theme.foreground, 0.08) : "transparent"
            border.color: root.winRoot.borderStrong
            border.width: 1

            Label {
                id: backLbl
                anchors.centerIn: parent
                text: qsTr("Back to journal")
                font.pixelSize: 12
                font.weight: Font.Medium
                color: root.winRoot.textSecondary
            }

            HoverHandler { id: backHover }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.backRequested()
            }
        }
    }

    // 1. Orthodox Calendar Style.
    Rectangle {
        Layout.fillWidth: true
        color: root.winRoot.surfaceCard
        border.color: root.winRoot.borderSubtle
        border.width: 1
        radius: theme.radius
        implicitHeight: calCol.implicitHeight + 36

        ColumnLayout {
            id: calCol
            anchors.fill: parent
            anchors.margins: 18
            spacing: 12

            Label {
                text: qsTr("ORTHODOX CALENDAR")
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
                color: root.winRoot.goldLeaf
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Repeater {
                    model: [
                        { key: "revised_julian", label: qsTr("New Calendar (Revised Julian)") },
                        { key: "julian", label: qsTr("Old Calendar (Julian)") }
                    ]

                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool active: backend.calendarStyle === modelData.key
                        Layout.fillWidth: true
                        Layout.preferredHeight: 36
                        radius: Math.min(4, theme.radius)
                        color: active ? root.winRoot.goldSoft : "transparent"
                        border.color: active ? Qt.alpha(root.winRoot.goldLeaf, 0.55) : root.winRoot.borderSubtle
                        border.width: 1

                        Label {
                            anchors.centerIn: parent
                            text: modelData.label
                            font.pixelSize: 12
                            font.weight: active ? Font.DemiBold : Font.Normal
                            color: active ? root.winRoot.goldLeaf : root.winRoot.textSecondary
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.setCalendarStyle(modelData.key)
                        }
                    }
                }
            }
        }
    }

    // 2. Editable Morning & Evening Prompts.
    Rectangle {
        Layout.fillWidth: true
        color: root.winRoot.surfaceCard
        border.color: root.winRoot.borderSubtle
        border.width: 1
        radius: theme.radius
        implicitHeight: promptsCol.implicitHeight + 36

        component PromptFieldRow: ColumnLayout {
            id: pf
            required property string promptKey
            required property string fieldLabel
            required property string defaultPrompt

            Layout.fillWidth: true
            spacing: 5

            Label {
                text: pf.fieldLabel
                font.pixelSize: 11
                font.weight: Font.Medium
                color: root.winRoot.textSecondary
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                color: root.winRoot.surfaceInput
                border.color: promptInput.activeFocus ? theme.accent : root.winRoot.borderSubtle
                border.width: 1
                radius: Math.min(4, theme.radius)

                TextInput {
                    id: promptInput
                    objectName: "customPrompt_" + pf.promptKey
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    verticalAlignment: TextInput.AlignVCenter
                    color: theme.foreground
                    selectionColor: theme.accent
                    selectedTextColor: theme.accentForeground
                    font.pixelSize: 13
                    clip: true
                    text: backend.customPrompts[pf.promptKey] || ""
                    onEditingFinished: backend.setCustomPrompt(pf.promptKey, text)

                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.right: parent.right
                        visible: promptInput.text.length === 0
                        text: pf.defaultPrompt
                        font.pixelSize: 12
                        color: root.winRoot.textMuted
                        elide: Text.ElideRight
                    }
                }
            }
        }

        ColumnLayout {
            id: promptsCol
            anchors.fill: parent
            anchors.margins: 18
            spacing: 12

            RowLayout {
                Layout.fillWidth: true

                Label {
                    Layout.fillWidth: true
                    text: qsTr("DAILY PROMPTS")
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                    font.letterSpacing: 1.4
                    color: root.winRoot.goldLeaf
                }

                Label {
                    visible: backend.hasCustomPrompts
                    text: qsTr("Reset defaults")
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    color: resetHover.hovered ? theme.accent : root.winRoot.textMuted
                    HoverHandler { id: resetHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.resetCustomPrompts()
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Leave any prompt blank to use its built-in question.")
                font.pixelSize: 12
                color: root.winRoot.textMuted
                wrapMode: Text.Wrap
            }

            PromptFieldRow {
                promptKey: "morningGratitude"
                fieldLabel: qsTr("Morning · Gratitude")
                defaultPrompt: qsTr("What gift from God are you thankful for as this day begins?")
            }
            PromptFieldRow {
                promptKey: "morningWatchfulness"
                fieldLabel: qsTr("Morning · Watchfulness")
                defaultPrompt: qsTr("What thought, passion, or distraction do you need to guard your heart against today?")
            }
            PromptFieldRow {
                promptKey: "morningIntention"
                fieldLabel: qsTr("Morning · Service & Intention")
                defaultPrompt: qsTr("How can you show patience, humility, or love to someone God places in your path today?")
            }
            PromptFieldRow {
                promptKey: "eveningThanksgiving"
                fieldLabel: qsTr("Evening · Thanksgiving")
                defaultPrompt: qsTr("Where did you notice God's grace, beauty, or mercy today?")
            }
            PromptFieldRow {
                promptKey: "eveningExamination"
                fieldLabel: qsTr("Evening · Examination of Conscience")
                defaultPrompt: qsTr("Where did you lose watchfulness, speak hastily, or turn away from peace today?")
            }
            PromptFieldRow {
                promptKey: "eveningEntrusting"
                fieldLabel: qsTr("Evening · Entrusting to God")
                defaultPrompt: qsTr("What burden or worry can you lay down in prayer before you rest tonight?")
            }
        }
    }

    // 3. Personal / Custom Sayings (custom-quotes.md).
    Rectangle {
        id: quotesCard
        Layout.fillWidth: true
        color: root.winRoot.surfaceCard
        border.color: root.winRoot.borderSubtle
        border.width: 1
        radius: theme.radius
        implicitHeight: quotesCol.implicitHeight + 36

        function submitQuote() {
            const q = quoteTextField.text.trim()
            if (q.length === 0)
                return
            backend.addCustomQuote(q, quoteAuthorField.text.trim(), quoteSourceField.text.trim())
            quoteTextField.text = ""
            quoteAuthorField.text = ""
            quoteSourceField.text = ""
            quoteTextField.forceActiveFocus()
        }

        ColumnLayout {
            id: quotesCol
            anchors.fill: parent
            anchors.margins: 18
            spacing: 12

            Label {
                text: qsTr("CUSTOM SAYINGS")
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
                color: root.winRoot.goldLeaf
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Add sayings from readings or your parish—saved in custom-quotes.md and rotated with Ctrl+R.")
                font.pixelSize: 12
                color: root.winRoot.textMuted
                wrapMode: Text.Wrap
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                visible: backend.customQuotes.length > 0

                Repeater {
                    model: backend.customQuotes

                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        implicitHeight: qRow.implicitHeight + 16
                        radius: Math.min(4, theme.radius)
                        color: qHover.hovered ? Qt.alpha(theme.foreground, 0.045) : "transparent"
                        border.color: root.winRoot.borderSubtle
                        border.width: 1

                        RowLayout {
                            id: qRow
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("“%1”").arg(modelData.text)
                                    font.family: root.winRoot.serifFont
                                    font.pixelSize: 14
                                    wrapMode: Text.Wrap
                                    color: theme.foreground
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.source && modelData.source.length > 0
                                        ? qsTr("— %1 · %2").arg(modelData.author).arg(modelData.source)
                                        : qsTr("— %1").arg(modelData.author)
                                    font.pixelSize: 11
                                    color: root.winRoot.textMuted
                                    elide: Text.ElideRight
                                }
                            }

                            Label {
                                visible: qHover.hovered
                                text: "✕"
                                font.pixelSize: 11
                                color: qDelHover.hovered ? (theme.colors.red || "#d05050") : root.winRoot.textMuted
                                HoverHandler { id: qDelHover }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.removeCustomQuote(index)
                                }
                            }
                        }

                        HoverHandler { id: qHover }
                    }
                }
            }

            // Inline add custom saying form.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                color: root.winRoot.surfaceInput
                border.color: quoteTextField.activeFocus ? theme.accent : root.winRoot.borderSubtle
                border.width: 1
                radius: Math.min(4, theme.radius)

                TextInput {
                    id: quoteTextField
                    objectName: "customQuoteText"
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    verticalAlignment: TextInput.AlignVCenter
                    color: theme.foreground
                    selectionColor: theme.accent
                    selectedTextColor: theme.accentForeground
                    font.pixelSize: 13
                    clip: true
                    Keys.onReturnPressed: quotesCard.submitQuote()

                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        visible: quoteTextField.text.length === 0
                        text: qsTr("Saying or quote…")
                        font.pixelSize: 13
                        color: root.winRoot.textMuted
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 34
                    color: root.winRoot.surfaceInput
                    border.color: quoteAuthorField.activeFocus ? theme.accent : root.winRoot.borderSubtle
                    border.width: 1
                    radius: Math.min(4, theme.radius)

                    TextInput {
                        id: quoteAuthorField
                        objectName: "customQuoteAuthor"
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        verticalAlignment: TextInput.AlignVCenter
                        color: theme.foreground
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        font.pixelSize: 13
                        clip: true
                        Keys.onReturnPressed: quotesCard.submitQuote()

                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            visible: quoteAuthorField.text.length === 0
                            text: qsTr("Author or elder…")
                            font.pixelSize: 13
                            color: root.winRoot.textMuted
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 34
                    color: root.winRoot.surfaceInput
                    border.color: quoteSourceField.activeFocus ? theme.accent : root.winRoot.borderSubtle
                    border.width: 1
                    radius: Math.min(4, theme.radius)

                    TextInput {
                        id: quoteSourceField
                        objectName: "customQuoteSource"
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        verticalAlignment: TextInput.AlignVCenter
                        color: theme.foreground
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        font.pixelSize: 13
                        clip: true
                        Keys.onReturnPressed: quotesCard.submitQuote()

                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            visible: quoteSourceField.text.length === 0
                            text: qsTr("Source (optional)…")
                            font.pixelSize: 13
                            color: root.winRoot.textMuted
                        }
                    }
                }

                Rectangle {
                    Layout.preferredWidth: addQuoteLbl.implicitWidth + 24
                    Layout.preferredHeight: 34
                    radius: Math.min(4, theme.radius)
                    color: quoteTextField.text.trim().length > 0 ? theme.accent : "transparent"
                    border.color: quoteTextField.text.trim().length > 0 ? theme.accent : root.winRoot.borderStrong
                    border.width: 1

                    Label {
                        id: addQuoteLbl
                        anchors.centerIn: parent
                        text: qsTr("Add")
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: quoteTextField.text.trim().length > 0 ? theme.accentForeground : root.winRoot.textMuted
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: quotesCard.submitQuote()
                    }
                }
            }
        }
    }

    // 4. Opt-In Gentle Desktop Reminders (systemd --user timers).
    Rectangle {
        id: remindersCard
        Layout.fillWidth: true
        color: root.winRoot.surfaceCard
        border.color: root.winRoot.borderSubtle
        border.width: 1
        radius: theme.radius
        implicitHeight: remCol.implicitHeight + 36

        function applyReminders() {
            if (backend.setReminders(morningSwitch.checked, morningTimeInput.text,
                                     eveningSwitch.checked, eveningTimeInput.text)) {
                root.reminderSavedFlash = true
                savedTimer.restart()
            }
        }

        ColumnLayout {
            id: remCol
            anchors.fill: parent
            anchors.margins: 18
            spacing: 12

            Label {
                text: qsTr("GENTLE DESKTOP REMINDERS")
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
                color: root.winRoot.goldLeaf
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Optional systemd user timers that send a quiet desktop notification even when Nepsis is closed (24-hour HH:MM).")
                font.pixelSize: 12
                color: root.winRoot.textMuted
                wrapMode: Text.Wrap
            }

            // Morning reminder row.
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Switch {
                    id: morningSwitch
                    checked: backend.morningReminderEnabled
                    text: qsTr("Morning reminder")
                    Layout.fillWidth: true
                    onToggled: remindersCard.applyReminders()
                }

                Rectangle {
                    Layout.preferredWidth: 74
                    Layout.preferredHeight: 32
                    color: root.winRoot.surfaceInput
                    border.color: morningTimeInput.activeFocus ? theme.accent : root.winRoot.borderSubtle
                    border.width: 1
                    radius: Math.min(4, theme.radius)

                    TextInput {
                        id: morningTimeInput
                        anchors.fill: parent
                        horizontalAlignment: TextInput.AlignHCenter
                        verticalAlignment: TextInput.AlignVCenter
                        color: theme.foreground
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        font.pixelSize: 13
                        text: backend.morningReminderTime
                        onEditingFinished: if (morningSwitch.checked) remindersCard.applyReminders()
                    }
                }

                Button {
                    text: qsTr("Test")
                    flat: true
                    implicitHeight: 32
                    Material.roundedScale: theme.radius
                    onClicked: backend.testReminder("morning")
                }
            }

            // Evening reminder row.
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Switch {
                    id: eveningSwitch
                    checked: backend.eveningReminderEnabled
                    text: qsTr("Evening reminder")
                    Layout.fillWidth: true
                    onToggled: remindersCard.applyReminders()
                }

                Rectangle {
                    Layout.preferredWidth: 74
                    Layout.preferredHeight: 32
                    color: root.winRoot.surfaceInput
                    border.color: eveningTimeInput.activeFocus ? theme.accent : root.winRoot.borderSubtle
                    border.width: 1
                    radius: Math.min(4, theme.radius)

                    TextInput {
                        id: eveningTimeInput
                        anchors.fill: parent
                        horizontalAlignment: TextInput.AlignHCenter
                        verticalAlignment: TextInput.AlignVCenter
                        color: theme.foreground
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        font.pixelSize: 13
                        text: backend.eveningReminderTime
                        onEditingFinished: if (eveningSwitch.checked) remindersCard.applyReminders()
                    }
                }

                Button {
                    text: qsTr("Test")
                    flat: true
                    implicitHeight: 32
                    Material.roundedScale: theme.radius
                    onClicked: backend.testReminder("evening")
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Label {
                    Layout.fillWidth: true
                    visible: backend.reminderError.length > 0 || root.reminderSavedFlash
                    text: backend.reminderError.length > 0
                        ? backend.reminderError
                        : qsTr("Reminder timers updated.")
                    font.pixelSize: 12
                    color: backend.reminderError.length > 0
                        ? (theme.colors.red || "#d05050")
                        : root.winRoot.goldLeaf
                    wrapMode: Text.Wrap
                }

                Item {
                    Layout.fillWidth: true
                    visible: backend.reminderError.length === 0 && !root.reminderSavedFlash
                }

                Rectangle {
                    Layout.preferredWidth: applyRemLbl.implicitWidth + 24
                    Layout.preferredHeight: 32
                    radius: Math.min(4, theme.radius)
                    color: applyRemHover.hovered ? root.winRoot.goldSoft : "transparent"
                    border.color: Qt.alpha(root.winRoot.goldLeaf, 0.50)
                    border.width: 1

                    Label {
                        id: applyRemLbl
                        anchors.centerIn: parent
                        text: qsTr("Save schedule")
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        color: root.winRoot.goldLeaf
                    }

                    HoverHandler { id: applyRemHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: remindersCard.applyReminders()
                    }
                }
            }
        }
    }
}
