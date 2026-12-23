import QtQuick
import QtQuick.Layouts

Item {
    id: root
    required property var winRoot
    required property int mode
    signal cursorViewportRequested(var editorItem, var cursorRect)
    signal writingStarted()
    signal writingEnded()

    // A StackLayout is as tall as its tallest page, and measures the hidden
    // ones without a width, which left blank space at the foot of the day.
    implicitHeight: [morningCol, eveningCol, reflectionCol][mode].implicitHeight

    // By the names the backend has for their answers.
    readonly property var cards: ({
        morningGratitude: morningGratitudeCard,
        morningWatchfulness: morningWatchfulnessCard,
        morningIntention: morningIntentionCard,
        eveningThanksgiving: eveningThanksgivingCard,
        eveningExamination: eveningExaminationCard,
        eveningEntrusting: eveningEntrustingCard,
        reflectionBody: reflectionCard
    })

    function syncAll() {
        for (const answer in cards)
            cards[answer].syncText(backend[answer])
    }

    Connections {
        target: backend
        function onEntryReloaded() {
            root.syncAll()
        }
    }

    StackLayout {
        id: stack
        anchors.fill: parent
        currentIndex: root.mode

        // Mode 0: Morning Watchfulness & Offering.
        Item {
            implicitHeight: morningCol.implicitHeight
            ColumnLayout {
                id: morningCol
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: root.winRoot.px(30)

                StateSelector {
                    objectName: "morningStateSelector"
                    Layout.fillWidth: true
                    winRoot: root.winRoot
                    promptText: qsTr("How is your heart as this day begins?")
                    choices: root.winRoot.heartStates
                    chosen: backend.morningStates
                    onToggled: function(key) { backend.toggleMorningState(key) }
                }

                PromptCard {
                    id: morningGratitudeCard
                    Layout.fillWidth: true
                    winRoot: root.winRoot
                    eyebrow: qsTr("GRATITUDE")
                    question: backend.customPrompts.morningGratitude || qsTr("What gift from God are you thankful for as this day begins?")
                    placeholder: qsTr("Name a blessing, small or large, with a thankful heart…")
                    initialText: backend.morningGratitude
                    editorObjectName: "morningGratitudeEditor"
                    onEdited: function(v) { backend.setMorningGratitude(v) }
                    onCursorViewportRequested: function(ed, rect) { root.cursorViewportRequested(ed, rect) }
                    onWritingStarted: root.writingStarted()
                    onWritingEnded: root.writingEnded()
                }

                PromptCard {
                    id: morningWatchfulnessCard
                    objectName: "morningWatchfulness"
                    Layout.fillWidth: true
                    winRoot: root.winRoot
                    eyebrow: qsTr("WATCHFULNESS · NEPSIS")
                    question: backend.customPrompts.morningWatchfulness || qsTr("What thought, passion, or distraction do you need to guard your heart against today?")
                    placeholder: qsTr("Notice where impatience, anxiety, or pride may knock…")
                    initialText: backend.morningWatchfulness
                    editorObjectName: "morningWatchfulnessEditor"
                    choices: root.winRoot.eightThoughts
                    chosen: backend.morningThoughts
                    onChoiceToggled: function(key) { backend.toggleMorningThought(key) }
                    onEdited: function(v) { backend.setMorningWatchfulness(v) }
                    onCursorViewportRequested: function(ed, rect) { root.cursorViewportRequested(ed, rect) }
                    onWritingStarted: root.writingStarted()
                    onWritingEnded: root.writingEnded()
                }

                PromptCard {
                    id: morningIntentionCard
                    Layout.fillWidth: true
                    winRoot: root.winRoot
                    eyebrow: qsTr("SERVICE & INTENTION")
                    question: backend.customPrompts.morningIntention || qsTr("How can you show patience, humility, or love to someone God places in your path today?")
                    placeholder: qsTr("Set one quiet, concrete intention for the day ahead…")
                    initialText: backend.morningIntention
                    editorObjectName: "morningIntentionEditor"
                    onEdited: function(v) { backend.setMorningIntention(v) }
                    onCursorViewportRequested: function(ed, rect) { root.cursorViewportRequested(ed, rect) }
                    onWritingStarted: root.writingStarted()
                    onWritingEnded: root.writingEnded()
                }
            }
        }

        // Mode 1: Evening Examination of Conscience & Thanksgiving.
        Item {
            implicitHeight: eveningCol.implicitHeight
            ColumnLayout {
                id: eveningCol
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: root.winRoot.px(30)

                StateSelector {
                    objectName: "eveningStateSelector"
                    Layout.fillWidth: true
                    winRoot: root.winRoot
                    promptText: qsTr("How does your heart rest tonight?")
                    choices: root.winRoot.heartStates
                    chosen: backend.eveningStates
                    onToggled: function(key) { backend.toggleEveningState(key) }
                }

                PromptCard {
                    id: eveningThanksgivingCard
                    Layout.fillWidth: true
                    winRoot: root.winRoot
                    eyebrow: qsTr("THANKSGIVING")
                    question: backend.customPrompts.eveningThanksgiving || qsTr("Where did you notice God's grace, beauty, or mercy today?")
                    placeholder: qsTr("Recall the quiet mercies of this day…")
                    initialText: backend.eveningThanksgiving
                    editorObjectName: "eveningThanksgivingEditor"
                    onEdited: function(v) { backend.setEveningThanksgiving(v) }
                    onCursorViewportRequested: function(ed, rect) { root.cursorViewportRequested(ed, rect) }
                    onWritingStarted: root.writingStarted()
                    onWritingEnded: root.writingEnded()
                }

                PromptCard {
                    id: eveningExaminationCard
                    objectName: "eveningExamination"
                    Layout.fillWidth: true
                    winRoot: root.winRoot
                    eyebrow: qsTr("EXAMINATION OF CONSCIENCE")
                    question: backend.customPrompts.eveningExamination || qsTr("Where did you lose watchfulness, speak hastily, or turn away from peace today?")
                    placeholder: qsTr("Be honest and gentle—bring each failing quietly before God…")
                    initialText: backend.eveningExamination
                    editorObjectName: "eveningExaminationEditor"
                    choices: root.winRoot.eightThoughts
                    chosen: backend.eveningThoughts
                    onChoiceToggled: function(key) { backend.toggleEveningThought(key) }
                    onEdited: function(v) { backend.setEveningExamination(v) }
                    onCursorViewportRequested: function(ed, rect) { root.cursorViewportRequested(ed, rect) }
                    onWritingStarted: root.writingStarted()
                    onWritingEnded: root.writingEnded()
                }

                PromptCard {
                    id: eveningEntrustingCard
                    Layout.fillWidth: true
                    winRoot: root.winRoot
                    eyebrow: qsTr("ENTRUSTING TO GOD")
                    question: backend.customPrompts.eveningEntrusting || qsTr("What burden or worry can you lay down in prayer before you rest tonight?")
                    placeholder: qsTr("Release what you cannot carry and commend the night to Christ…")
                    initialText: backend.eveningEntrusting
                    editorObjectName: "eveningEntrustingEditor"
                    onEdited: function(v) { backend.setEveningEntrusting(v) }
                    onCursorViewportRequested: function(ed, rect) { root.cursorViewportRequested(ed, rect) }
                    onWritingStarted: root.writingStarted()
                    onWritingEnded: root.writingEnded()
                }
            }
        }

        // Mode 2: Freeform Quiet Reflection.
        Item {
            implicitHeight: reflectionCol.implicitHeight
            ColumnLayout {
                id: reflectionCol
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: root.winRoot.px(30)

                PromptCard {
                    id: reflectionCard
                    Layout.fillWidth: true
                    winRoot: root.winRoot
                    eyebrow: qsTr("QUIET REFLECTION")
                    question: {
                        void(translator.language)
                        return backend.reflectionPrompt
                    }
                    placeholder: qsTr("Write freely in stillness…")
                    initialText: backend.reflectionBody
                    editorObjectName: "reflectionEditor"
                    minEditorHeight: root.winRoot.px(260)
                    actionLabel: qsTr("New prompt")
                    onActionClicked: backend.cycleReflectionPrompt()
                    onEdited: function(v) { backend.setReflectionBody(v) }
                    onCursorViewportRequested: function(ed, rect) { root.cursorViewportRequested(ed, rect) }
                    onWritingStarted: root.writingStarted()
                    onWritingEnded: root.writingEnded()
                }
            }
        }
    }
}
