import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var winRoot

    property bool reminderSavedFlash: false
    property bool confirmResetOpen: false

    // What was asked or could be undone here is over once the page is left.
    onVisibleChanged: {
        if (!visible) {
            confirmResetOpen = false
            backend.forgetRemovedQuotes()
        }
    }

    Timer {
        id: savedTimer
        interval: 2200
        onTriggered: root.reminderSavedFlash = false
    }

    spacing: winRoot.px(30)

    component Explanation: Label {
        Layout.fillWidth: true
        font.pixelSize: root.winRoot.textUi
        wrapMode: Text.Wrap
        color: root.winRoot.textMuted
    }

    PageHeader {
        winRoot: root.winRoot
        eyebrow: qsTr("PERSONAL RULE & SETTINGS")
        title: qsTr("Shape your daily rhythm, prompts, sayings, and reminders.")
    }

    // 1. Which calendar the feasts and fasts follow.
    ColumnLayout {
        Layout.fillWidth: true
        spacing: root.winRoot.px(12)

        Eyebrow {
            winRoot: root.winRoot
            text: qsTr("ORTHODOX CALENDAR")
        }
        Flow {
            Layout.fillWidth: true
            spacing: root.winRoot.px(8)

            Repeater {
                model: [
                    { key: "revised_julian", label: qsTr("New Calendar (Revised Julian)") },
                    { key: "julian", label: qsTr("Old Calendar (Julian)") }
                ]
                delegate: Pill {
                    required property var modelData
                    objectName: "calendar_" + modelData.key
                    winRoot: root.winRoot
                    label: modelData.label
                    role: Accessible.RadioButton
                    active: backend.calendarStyle === modelData.key
                    onClicked: backend.setCalendarStyle(modelData.key)
                }
            }
        }

        Label {
            Layout.topMargin: root.winRoot.px(8)
            text: qsTr("The fasts follow")
            font.pixelSize: root.winRoot.px(12)
            color: root.winRoot.textSecondary
        }
        Flow {
            Layout.fillWidth: true
            spacing: root.winRoot.px(8)

            Repeater {
                model: [
                    { key: "antiochian", label: qsTr("Antiochian Archdiocese") },
                    { key: "greek", label: qsTr("Greek Archdiocese") }
                ]
                delegate: Pill {
                    required property var modelData
                    objectName: "fastsOf_" + modelData.key
                    winRoot: root.winRoot
                    label: modelData.label
                    role: Accessible.RadioButton
                    active: backend.archdiocese === modelData.key
                    onClicked: backend.setArchdiocese(modelData.key)
                }
            }
        }
        Explanation { text: qsTr("The two fast differently on some days of the year. What your priest tells you comes first.") }
    }

    Hairline { winRoot: root.winRoot }

    // 2. The questions asked each morning and evening.
    ColumnLayout {
        Layout.fillWidth: true
        spacing: root.winRoot.px(16)

        component PromptFieldRow: ColumnLayout {
            id: pf
            required property string promptKey
            required property string fieldLabel
            required property string defaultPrompt

            Layout.fillWidth: true
            spacing: 0

            Label {
                text: pf.fieldLabel
                font.pixelSize: root.winRoot.px(12)
                color: root.winRoot.textSecondary
            }
            LineField {
                id: promptField
                Layout.fillWidth: true
                winRoot: root.winRoot
                inputName: "customPrompt_" + pf.promptKey
                placeholder: pf.defaultPrompt
                onEditingFinished: backend.setCustomPrompt(pf.promptKey, text)

                // Typing would break a plain binding, and Reset defaults
                // would then leave the old words in the field.
                function load() { text = backend.customPrompts[pf.promptKey] || "" }
                Component.onCompleted: load()
                Connections {
                    target: backend
                    function onSettingsChanged() {
                        if (!promptField.inputFocus)
                            promptField.load()
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true

            Eyebrow {
                winRoot: root.winRoot
                text: qsTr("DAILY PROMPTS")
            }
            Item { Layout.fillWidth: true }
            TextLink {
                objectName: "resetPrompts"
                winRoot: root.winRoot
                visible: backend.hasCustomPrompts && !root.confirmResetOpen
                byKeyboard: true
                text: qsTr("Reset defaults")
                onClicked: root.confirmResetOpen = true
            }
        }

        // Asked in place, before the user's own questions are gone.
        ColumnLayout {
            objectName: "resetQuestion"
            Layout.fillWidth: true
            visible: root.confirmResetOpen
            spacing: root.winRoot.px(10)

            Label {
                Layout.fillWidth: true
                text: qsTr("Replace your questions with the built-in ones?")
                font.family: root.winRoot.serifFont
                font.pixelSize: root.winRoot.textWriting
                wrapMode: Text.Wrap
                color: theme.foreground
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: root.winRoot.px(16)

                Item { Layout.fillWidth: true }
                TextLink {
                    objectName: "cancelReset"
                    winRoot: root.winRoot
                    byKeyboard: true
                    text: qsTr("Cancel")
                    onClicked: root.confirmResetOpen = false
                }
                Pill {
                    objectName: "confirmReset"
                    winRoot: root.winRoot
                    label: qsTr("Replace")
                    active: true
                    onClicked: {
                        // A field left later would save its old words again.
                        root.winRoot.putDownPen()
                        backend.resetCustomPrompts()
                        root.confirmResetOpen = false
                    }
                }
            }
        }

        Explanation { text: qsTr("Leave any prompt blank to use its built-in question.") }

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

    Hairline { winRoot: root.winRoot }

    // 3. The user's own sayings (custom-quotes.md).
    ColumnLayout {
        id: sayings
        Layout.fillWidth: true
        spacing: root.winRoot.px(14)

        function submitQuote() {
            const quote = quoteTextField.text.trim()
            if (quote.length === 0)
                return
            backend.addCustomQuote(quote, quoteAuthorField.text.trim(), quoteSourceField.text.trim())
            quoteTextField.text = ""
            quoteAuthorField.text = ""
            quoteSourceField.text = ""
            quoteTextField.focusInput()
        }

        // Stands where the saying stood. Its action keeps clear of the ✕ on the
        // line that moves up, so a double click doesn't undo what it did.
        component RemovedSaying: RowLayout {
            spacing: root.winRoot.px(12)

            Label {
                Layout.fillWidth: true
                Layout.maximumWidth: Math.ceil(implicitWidth)
                text: qsTr("Removed “%1”").arg(backend.removedQuote.text || "")
                textFormat: Text.PlainText
                font.pixelSize: root.winRoot.textUi
                color: root.winRoot.textMuted
                elide: Text.ElideRight
            }
            TextLink {
                objectName: "undoRemove"
                winRoot: root.winRoot
                color: theme.accent
                byKeyboard: true
                text: qsTr("Undo")
                onClicked: backend.restoreCustomQuote()
            }
            Item {
                Layout.fillWidth: true
                Layout.minimumWidth: root.winRoot.px(40)
            }
        }

        Eyebrow {
            winRoot: root.winRoot
            text: qsTr("CUSTOM SAYINGS")
        }

        Explanation { text: qsTr("Add sayings from readings or your parish—saved in custom-quotes.md and rotated with Ctrl+R.") }

        Repeater {
            model: backend.customQuotes

            delegate: ColumnLayout {
                id: quote
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: sayings.spacing

                RemovedSaying {
                    Layout.fillWidth: true
                    visible: backend.removedQuote.index === quote.index
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: root.winRoot.px(12)

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: root.winRoot.px(2)

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("“%1”").arg(quote.modelData.text)
                            textFormat: Text.PlainText
                            font.family: root.winRoot.serifFont
                            font.pixelSize: root.winRoot.textWriting
                            wrapMode: Text.Wrap
                            color: theme.foreground
                        }
                        Label {
                            Layout.fillWidth: true
                            text: quote.modelData.source && quote.modelData.source.length > 0
                                ? qsTr("— %1 · %2").arg(quote.modelData.author).arg(quote.modelData.source)
                                : qsTr("— %1").arg(quote.modelData.author)
                            textFormat: Text.PlainText
                            font.pixelSize: root.winRoot.px(12)
                            color: root.winRoot.textMuted
                            elide: Text.ElideRight
                        }
                    }
                    RemoveMark {
                        objectName: "removeQuote_" + quote.index
                        what: quote.modelData.text
                        winRoot: root.winRoot
                        onClicked: backend.removeCustomQuote(quote.index)
                    }
                }
            }
        }
        RemovedSaying {
            Layout.fillWidth: true
            visible: backend.removedQuote.index >= backend.customQuotes.length
        }

        LineField {
            id: quoteTextField
            Layout.fillWidth: true
            winRoot: root.winRoot
            inputName: "customQuoteText"
            placeholder: qsTr("Saying or quote…")
            onAccepted: sayings.submitQuote()
        }

        // Who said it is asked once there is a saying.
        RowLayout {
            Layout.fillWidth: true
            visible: quoteTextField.text.trim().length > 0
            spacing: root.winRoot.px(16)

            LineField {
                id: quoteAuthorField
                Layout.fillWidth: true
                winRoot: root.winRoot
                inputName: "customQuoteAuthor"
                placeholder: qsTr("Author or elder…")
                onAccepted: sayings.submitQuote()
            }
            LineField {
                id: quoteSourceField
                Layout.fillWidth: true
                winRoot: root.winRoot
                inputName: "customQuoteSource"
                placeholder: qsTr("Source (optional)…")
                onAccepted: sayings.submitQuote()
            }
            TextLink {
                winRoot: root.winRoot
                color: theme.accent
                text: qsTr("Add")
                onClicked: sayings.submitQuote()
            }
        }
    }

    Hairline { winRoot: root.winRoot }

    // 4. Opt-in desktop reminders (systemd --user timers).
    ColumnLayout {
        id: reminders
        Layout.fillWidth: true
        spacing: root.winRoot.px(12)

        function applyReminders() {
            if (backend.setReminders(morningRow.on, morningRow.time, eveningRow.on, eveningRow.time)) {
                root.reminderSavedFlash = true
                savedTimer.restart()
            }
        }

        component ReminderRow: RowLayout {
            id: reminder
            required property string label
            required property string period
            required property bool savedOn
            required property string savedTime
            property alias on: toggle.checked
            property alias time: timeField.text

            Layout.fillWidth: true
            spacing: root.winRoot.px(16)

            Switch {
                id: toggle
                Layout.fillWidth: true
                checked: reminder.savedOn
                text: reminder.label
                font.pixelSize: root.winRoot.textUi
                onToggled: reminders.applyReminders()
            }
            LineField {
                id: timeField
                Layout.preferredWidth: root.winRoot.px(64)
                winRoot: root.winRoot
                horizontalAlignment: TextInput.AlignHCenter
                text: reminder.savedTime
                onEditingFinished: if (toggle.checked) reminders.applyReminders()
            }
            TextLink {
                winRoot: root.winRoot
                byKeyboard: true
                text: qsTr("Test")
                onClicked: backend.testReminder(reminder.period)
            }
        }

        Eyebrow {
            winRoot: root.winRoot
            text: qsTr("GENTLE DESKTOP REMINDERS")
        }

        Explanation { text: qsTr("Optional systemd user timers that send a quiet desktop notification even when Nepsis is closed (24-hour HH:MM).") }

        ReminderRow {
            id: morningRow
            label: qsTr("Morning reminder")
            period: "morning"
            savedOn: backend.morningReminderEnabled
            savedTime: backend.morningReminderTime
        }
        ReminderRow {
            id: eveningRow
            label: qsTr("Evening reminder")
            period: "evening"
            savedOn: backend.eveningReminderEnabled
            savedTime: backend.eveningReminderTime
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: root.winRoot.px(16)

            Label {
                Layout.fillWidth: true
                text: backend.reminderError.length > 0
                    ? backend.reminderError
                    : (root.reminderSavedFlash ? qsTr("Reminder timers updated.") : "")
                font.pixelSize: root.winRoot.textUi
                color: backend.reminderError.length > 0 ? (theme.colors.red || "#d05050") : root.winRoot.textSecondary
                wrapMode: Text.Wrap
            }
            Pill {
                winRoot: root.winRoot
                label: qsTr("Save schedule")
                active: false
                onClicked: reminders.applyReminders()
            }
        }
    }

    Hairline { winRoot: root.winRoot }

    // 5. Counting the days, for those it helps.
    ColumnLayout {
        Layout.fillWidth: true
        spacing: root.winRoot.px(12)

        Eyebrow {
            winRoot: root.winRoot
            text: qsTr("STREAKS")
        }
        Switch {
            objectName: "showStreaks"
            Layout.fillWidth: true
            checked: backend.showStreaks
            text: qsTr("Show streaks")
            font.pixelSize: root.winRoot.textUi
            onToggled: backend.setShowStreaks(checked)
        }
        Explanation { text: qsTr("How many days in a row you have written. Without them, a missed day is only a missed day.") }
    }

    Hairline { winRoot: root.winRoot }

    // 6. The way back from a mistake.
    BackupsSection {
        objectName: "backupsSection"
        Layout.fillWidth: true
        winRoot: root.winRoot
    }

    Hairline { winRoot: root.winRoot }

    // 7. Whose words, dates and pictures these are.
    SourcesSection {
        objectName: "sourcesSection"
        Layout.fillWidth: true
        winRoot: root.winRoot
    }
}
