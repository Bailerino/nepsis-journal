import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1140
    height: 800
    minimumWidth: 780
    minimumHeight: 560
    visible: true
    title: qsTr("Nepsis")
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    // EB Garamond, bundled so the page looks the same on every machine.
    FontLoader { id: serifLoader; source: "qrc:/fonts/EBGaramond.ttf" }
    FontLoader { source: "qrc:/fonts/EBGaramond-Italic.ttf" }
    readonly property string serifFont: serifLoader.name

    // Sizes are written for Omarchy's default 12 px text and scale with it.
    function px(size) { return Math.round(size * theme.textSize / 12) }
    // Garamond runs small for its size, so serif steps sit above sans ones.
    readonly property int textCaption: px(11)
    readonly property int textUi: px(13)
    readonly property int textWriting: px(18)
    readonly property int textQuestion: px(20)
    readonly property int textHeading: px(22)
    readonly property int pageWidth: px(680)

    // True from the first keystroke until the editor loses focus, so the
    // saying steps back while the user writes.
    property bool writing: false

    // Gold marks what is sacred (icons, feasts, rubrics); the theme's accent
    // marks what the user acts on. Nothing takes both.
    readonly property color goldLeaf: theme.light ? "#8C6820" : "#D4AF5A"
    readonly property color goldSoft: theme.light ? Qt.rgba(0.55, 0.41, 0.12, 0.14) : Qt.rgba(0.83, 0.69, 0.35, 0.16)
    readonly property color surfaceCard: theme.light
        ? Qt.rgba(1, 1, 1, 0.78)
        : (theme.colors.lighter_background && theme.colors.lighter_background !== theme.background
           ? theme.colors.lighter_background
           : Qt.rgba(1, 1, 1, 0.055))
    readonly property color surfaceSidebar: theme.light
        ? Qt.rgba(0, 0, 0, 0.028)
        : Qt.rgba(1, 1, 1, 0.028)
    readonly property color surfaceInput: theme.light
        ? Qt.rgba(1, 1, 1, 0.92)
        : Qt.rgba(0, 0, 0, 0.28)
    readonly property color borderSubtle: theme.light
        ? Qt.rgba(0, 0, 0, 0.09)
        : Qt.rgba(1, 1, 1, 0.10)
    readonly property color borderStrong: theme.light
        ? Qt.rgba(0, 0, 0, 0.16)
        : Qt.rgba(1, 1, 1, 0.18)
    readonly property color textSecondary: theme.secondaryText
    readonly property color textMuted: theme.mutedText

    // 0 = Morning, 1 = Evening, 2 = Reflection
    property int mode: typeof initialMode !== "undefined" ? initialMode : backend.defaultMode
    // "journal" | "intercessions" | "confession" | "patterns" | "settings"
    property string activeView: typeof initialView !== "undefined" ? initialView : "journal"
    property bool sidebarOpen: true

    function toggleSecondaryView(name) {
        activeView = (activeView === name) ? "journal" : name
        mainFlick.contentY = 0
    }

    function openJournalView() {
        activeView = "journal"
        mainFlick.contentY = 0
    }

    function ensureCursorVisible(editorItem, cursorRect) {
        if (!editorItem || !mainFlick || mainFlick.height <= 0)
            return
        const mapped = editorItem.mapToItem(mainFlick.contentItem, cursorRect.x, cursorRect.y)
        const top = mapped.y - 28
        const bottom = mapped.y + cursorRect.height + 36
        const maxY = Math.max(0, mainFlick.contentHeight - mainFlick.height)
        if (top < mainFlick.contentY) {
            mainFlick.contentY = Math.max(0, top)
        } else if (bottom > mainFlick.contentY + mainFlick.height) {
            mainFlick.contentY = Math.min(maxY, bottom - mainFlick.height)
        }
    }

    function formatLongDate(dateObj) {
        void(translator.language)
        return backend.formatLongDate(dateObj)
    }

    function formatShortDate(dateObj) {
        void(translator.language)
        return backend.formatShortDate(dateObj)
    }

    function stateLabel(key) {
        switch (key) {
        case "peaceful": return qsTr("Peaceful")
        case "grateful": return qsTr("Grateful")
        case "watchful": return qsTr("Watchful")
        case "hopeful": return qsTr("Hopeful")
        case "distracted": return qsTr("Distracted")
        case "restless": return qsTr("Restless")
        case "heavy": return qsTr("Heavy")
        default: return key
        }
    }

    Connections {
        target: backend
        function onEntryReloaded() {
            mainFlick.contentY = 0
        }
    }

    // Typing-safe shortcuts: every global shortcut uses Ctrl, Alt, or F1 so bare
    // letters always go cleanly into the journal editors.
    Shortcut { sequence: "Ctrl+1"; onActivated: { win.activeView = "journal"; win.mode = 0 } }
    Shortcut { sequence: "Ctrl+2"; onActivated: { win.activeView = "journal"; win.mode = 1 } }
    Shortcut { sequence: "Ctrl+3"; onActivated: { win.activeView = "journal"; win.mode = 2 } }
    Shortcut { sequence: "Alt+Left"; onActivated: { win.activeView = "journal"; backend.previousDay() } }
    Shortcut { sequence: "Alt+Right"; onActivated: { win.activeView = "journal"; backend.nextDay() } }
    Shortcut { sequence: "Ctrl+T"; onActivated: { win.activeView = "journal"; backend.goToToday() } }
    Shortcut { sequence: "Ctrl+P"; onActivated: win.toggleSecondaryView("intercessions") }
    Shortcut { sequence: "Ctrl+K"; onActivated: win.toggleSecondaryView("confession") }
    Shortcut { sequence: "Ctrl+M"; onActivated: win.toggleSecondaryView("patterns") }
    Shortcut { sequence: "Ctrl+,"; onActivated: win.toggleSecondaryView("settings") }
    Shortcut {
        sequence: "Escape"
        enabled: win.activeView !== "journal" && !iconLightbox.opened && !helpOverlay.opened
        onActivated: win.openJournalView()
    }
    Shortcut { sequence: "Ctrl+B"; onActivated: win.sidebarOpen = !win.sidebarOpen }
    Shortcut {
        sequence: "Ctrl+F"
        onActivated: {
            win.sidebarOpen = true
            sidebar.focusSearch()
        }
    }
    Shortcut { sequence: "Ctrl+R"; onActivated: backend.cycleQuote() }
    Shortcut { sequence: "Ctrl+I"; onActivated: iconLightbox.opened ? iconLightbox.close() : iconLightbox.open() }
    Shortcut { sequence: "Ctrl+S"; onActivated: backend.saveNow() }
    Shortcut { sequence: "F1"; onActivated: helpOverlay.opened ? helpOverlay.close() : helpOverlay.open() }
    Shortcut { sequence: "Ctrl+?"; onActivated: helpOverlay.opened ? helpOverlay.close() : helpOverlay.open() }
    Shortcut {
        sequence: "Ctrl+Q"
        onActivated: {
            backend.saveNow()
            Qt.quit()
        }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            anchors.fill: parent
            spacing: 0

            HistorySidebar {
                id: sidebar
                objectName: "historySidebar"
                Layout.preferredWidth: 282
                Layout.fillHeight: true
                visible: win.sidebarOpen
                winRoot: win
                onDateSelected: win.openJournalView()
            }

            // Crisp vertical hairline between sidebar and sanctuary canvas.
            Rectangle {
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                visible: win.sidebarOpen
                color: win.borderSubtle
            }

            // Main reading and writing pane.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                // Top header bar: quiet date navigation & secondary sanctuary views.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 58
                    color: "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 20
                        anchors.rightMargin: 20
                        spacing: 8

                        ToolButton {
                            id: sidebarButton
                            objectName: "sidebarButton"
                            focusPolicy: Qt.NoFocus
                            Material.roundedScale: theme.radius
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Toggle sidebar (Ctrl+B)")
                            onClicked: win.sidebarOpen = !win.sidebarOpen
                            contentItem: Label {
                                text: win.sidebarOpen ? "◧" : "☰"
                                font.pixelSize: 16
                                color: win.textSecondary
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }

                        Item { Layout.fillWidth: true }

                        // Date stepper centered cleanly.
                        RowLayout {
                            spacing: 6

                            ToolButton {
                                objectName: "prevDayButton"
                                focusPolicy: Qt.NoFocus
                                Material.roundedScale: theme.radius
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Previous day (Alt+Left)")
                                onClicked: {
                                    win.activeView = "journal"
                                    backend.previousDay()
                                }
                                contentItem: Label {
                                    text: win.rightToLeft ? "›" : "‹"
                                    font.pixelSize: 20
                                    color: win.textSecondary
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }

                            Label {
                                objectName: "dateHeading"
                                text: win.formatLongDate(backend.currentDate)
                                font.family: win.serifFont
                                font.pixelSize: 20
                                font.weight: Font.Medium
                                color: theme.foreground

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: win.activeView !== "journal" ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    onClicked: if (win.activeView !== "journal") win.openJournalView()
                                }
                            }

                            Rectangle {
                                visible: backend.isToday
                                radius: Math.min(4, theme.radius)
                                color: win.goldSoft
                                border.color: Qt.alpha(win.goldLeaf, 0.35)
                                border.width: 1
                                implicitWidth: todayBadgeText.implicitWidth + 14
                                implicitHeight: 22

                                Label {
                                    id: todayBadgeText
                                    anchors.centerIn: parent
                                    text: qsTr("Today")
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    color: win.goldLeaf
                                }
                            }

                            ToolButton {
                                objectName: "nextDayButton"
                                focusPolicy: Qt.NoFocus
                                enabled: backend.canGoNext
                                opacity: enabled ? 1.0 : 0.32
                                Material.roundedScale: theme.radius
                                ToolTip.visible: hovered && enabled
                                ToolTip.text: qsTr("Next day (Alt+Right)")
                                onClicked: {
                                    win.activeView = "journal"
                                    backend.nextDay()
                                }
                                contentItem: Label {
                                    text: win.rightToLeft ? "‹" : "›"
                                    font.pixelSize: 20
                                    color: win.textSecondary
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                        }

                        Item { Layout.fillWidth: true }

                        // Quiet secondary view pills: Intercessions, Confession, Patterns, Rule.
                        Repeater {
                            model: [
                                { key: "intercessions", objName: "navIntercessions", label: qsTr("Intercessions"), tip: qsTr("Intercessions (Ctrl+P)") },
                                { key: "confession", objName: "navConfession", label: qsTr("Confession"), tip: qsTr("Confession preparation (Ctrl+K)") },
                                { key: "patterns", objName: "navPatterns", label: qsTr("Patterns"), tip: qsTr("Looking Back patterns (Ctrl+M)") },
                                { key: "settings", objName: "navSettings", label: qsTr("Rule"), tip: qsTr("Personal rule & settings (Ctrl+,)") }
                            ]

                            delegate: Rectangle {
                                required property var modelData
                                readonly property bool active: win.activeView === modelData.key
                                objectName: modelData.objName
                                implicitWidth: navLbl.implicitWidth + 18
                                implicitHeight: 28
                                radius: Math.min(4, theme.radius)
                                color: active
                                    ? win.goldSoft
                                    : (navHover.hovered ? Qt.alpha(theme.foreground, 0.06) : "transparent")
                                border.color: active ? Qt.alpha(win.goldLeaf, 0.55) : "transparent"
                                border.width: 1

                                Label {
                                    id: navLbl
                                    anchors.centerIn: parent
                                    text: modelData.label
                                    font.pixelSize: 12
                                    font.weight: active ? Font.DemiBold : Font.Medium
                                    color: active ? win.goldLeaf : win.textSecondary
                                }

                                HoverHandler { id: navHover }
                                ToolTip.visible: navHover.hovered
                                ToolTip.text: modelData.tip
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: win.toggleSecondaryView(modelData.key)
                                }
                            }
                        }

                        ToolButton {
                            objectName: "helpButton"
                            focusPolicy: Qt.NoFocus
                            Material.roundedScale: theme.radius
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Keyboard shortcuts (F1)")
                            onClicked: helpOverlay.open()
                            contentItem: Label {
                                text: "?"
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                                color: win.textSecondary
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: 1
                        color: win.borderSubtle
                    }
                }

                // Error banner shown in-window if saving ever fails.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: errorLabel.implicitHeight + 16
                    visible: backend.saveStatus === "error" && backend.errorMessage.length > 0
                    color: Qt.alpha(theme.colors.red || "#b04040", 0.18)

                    Label {
                        id: errorLabel
                        anchors.fill: parent
                        anchors.margins: 8
                        text: qsTr("Could not save reflection: %1").arg(backend.errorMessage)
                        color: theme.foreground
                        wrapMode: Text.Wrap
                        horizontalAlignment: Text.AlignHCenter
                    }
                }

                // Non-destructive external sync conflict banner.
                Rectangle {
                    objectName: "externalConflictBanner"
                    Layout.fillWidth: true
                    Layout.preferredHeight: conflictRow.implicitHeight + 14
                    visible: backend.externalConflict
                    color: win.goldSoft

                    RowLayout {
                        id: conflictRow
                        anchors.fill: parent
                        anchors.leftMargin: 20
                        anchors.rightMargin: 20
                        spacing: 12

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("This entry changed on disk while you were editing.")
                            font.pixelSize: 12
                            color: theme.foreground
                            wrapMode: Text.Wrap
                        }

                        Button {
                            text: qsTr("Reload from disk")
                            flat: true
                            implicitHeight: 28
                            onClicked: backend.reloadFromDisk()
                        }

                        Button {
                            text: qsTr("Keep mine")
                            flat: true
                            implicitHeight: 28
                            onClicked: backend.dismissExternalConflict()
                        }
                    }
                }

                // Scrollable editorial sanctuary column.
                Flickable {
                    id: mainFlick
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: width
                    contentHeight: {
                        if (win.activeView === "intercessions")
                            return intercessionsView.implicitHeight + 56
                        if (win.activeView === "confession")
                            return confessionView.implicitHeight + 56
                        if (win.activeView === "patterns")
                            return patternsView.implicitHeight + 56
                        if (win.activeView === "settings")
                            return settingsView.implicitHeight + 56
                        return mainColumn.implicitHeight + 56
                    }
                    boundsBehavior: Flickable.StopAtBounds

                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                    }

                    // A click on the bare page puts the pen down.
                    MouseArea {
                        width: mainFlick.width
                        height: Math.max(mainFlick.height, mainFlick.contentHeight)
                        enabled: win.activeView === "journal"
                        onClicked: mainFlick.forceActiveFocus()
                    }

                    // The day's page.
                    ColumnLayout {
                        id: mainColumn
                        visible: win.activeView === "journal"
                        width: Math.min(parent.width - 64, win.pageWidth)
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 28
                        spacing: win.px(24)

                        // The daily icon and saying.
                        IconQuoteCard {
                            id: quoteCard
                            objectName: "quoteCard"
                            Layout.fillWidth: true
                            winRoot: win
                            compact: win.writing
                            onContemplateRequested: iconLightbox.open()

                            // Resizing above the visible part would move the
                            // text being read, so scroll by the same amount.
                            property real lastHeight: 0
                            onHeightChanged: {
                                const delta = height - lastHeight
                                lastHeight = height
                                if (mainFlick.contentY > height)
                                    mainFlick.contentY = Math.max(0, mainFlick.contentY + delta)
                            }
                        }

                        // Morning / Evening / Reflection, as headings on the page.
                        Item {
                            Layout.fillWidth: true
                            implicitHeight: tabRow.implicitHeight

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 1
                                color: win.borderSubtle
                            }

                            Row {
                                id: tabRow
                                anchors.left: parent.left
                                spacing: win.px(28)

                                Repeater {
                                    model: [
                                        { idx: 0, objName: "tabMorning", title: qsTr("Morning"), done: backend.hasMorning },
                                        { idx: 1, objName: "tabEvening", title: qsTr("Evening"), done: backend.hasEvening },
                                        { idx: 2, objName: "tabReflection", title: qsTr("Reflection"), done: backend.hasReflection }
                                    ]

                                    delegate: Item {
                                        id: tab
                                        required property var modelData
                                        readonly property bool selected: win.mode === modelData.idx
                                        objectName: modelData.objName
                                        implicitWidth: tabContent.implicitWidth
                                        implicitHeight: tabContent.implicitHeight + win.px(16)

                                        Row {
                                            id: tabContent
                                            spacing: win.px(7)

                                            Label {
                                                text: tab.modelData.title
                                                font.family: win.serifFont
                                                font.pixelSize: win.textHeading
                                                color: tab.selected || tabHover.hovered ? theme.foreground : win.textMuted
                                            }

                                            // Written today.
                                            Rectangle {
                                                anchors.verticalCenter: parent.verticalCenter
                                                width: 5
                                                height: 5
                                                radius: 2.5
                                                visible: tab.modelData.done
                                                color: win.textMuted
                                            }
                                        }

                                        Rectangle {
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.bottom: parent.bottom
                                            height: 2
                                            visible: tab.selected
                                            color: theme.accent
                                        }

                                        HoverHandler { id: tabHover }
                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: win.mode = tab.modelData.idx
                                        }
                                    }
                                }
                            }
                        }

                        // Active mode content (Morning, Evening, or Reflection).
                        PromptSection {
                            id: promptSection
                            objectName: "promptSection"
                            Layout.fillWidth: true
                            winRoot: win
                            mode: win.mode
                            onWritingStarted: {
                                if (mainFlick.contentY < quoteCard.height)
                                    win.writing = true
                            }
                            onWritingEnded: win.writing = false
                            onCursorViewportRequested: function(ed, rect) {
                                win.ensureCursorVisible(ed, rect)
                            }
                        }
                    }

                    // Intercessions canvas.
                    IntercessionsView {
                        id: intercessionsView
                        objectName: "intercessionsView"
                        visible: win.activeView === "intercessions"
                        width: Math.min(parent.width - 48, 700)
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 28
                        winRoot: win
                        onBackRequested: win.openJournalView()
                    }

                    // Personal Rule & Settings canvas.
                    SettingsView {
                        id: settingsView
                        objectName: "settingsView"
                        visible: win.activeView === "settings"
                        width: Math.min(parent.width - 48, 700)
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 28
                        winRoot: win
                        onBackRequested: win.openJournalView()
                    }

                    // Confession Preparation canvas.
                    ConfessionPrepView {
                        id: confessionView
                        objectName: "confessionView"
                        visible: win.activeView === "confession"
                        width: Math.min(parent.width - 48, 700)
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 28
                        winRoot: win
                        onBackRequested: win.openJournalView()
                        onOpenDateRequested: win.openJournalView()
                    }

                    // Looking Back Patterns canvas.
                    PatternsView {
                        id: patternsView
                        objectName: "patternsView"
                        visible: win.activeView === "patterns"
                        width: Math.min(parent.width - 48, 700)
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 28
                        winRoot: win
                        onBackRequested: win.openJournalView()
                        onOpenDateRequested: win.openJournalView()
                    }
                }

                // Quiet status footer.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 36
                    color: "transparent"

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: 1
                        color: win.borderSubtle
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 24
                        anchors.rightMargin: 24
                        spacing: 14

                        Label {
                            objectName: "saveStatusLabel"
                            text: {
                                if (backend.saveStatus === "saving")
                                    return qsTr("Saving…")
                                if (backend.saveStatus === "saved")
                                    return qsTr("Saved")
                                if (backend.saveStatus === "error")
                                    return qsTr("Save failed")
                                return qsTr("Ready")
                            }
                            font.pixelSize: 12
                            color: backend.saveStatus === "error"
                                ? (theme.colors.red || "#d05050")
                                : win.textMuted
                        }

                        Label {
                            text: "·"
                            font.pixelSize: 12
                            color: win.textMuted
                        }

                        Label {
                            objectName: "wordCountLabel"
                            text: qsTr("%Ln words", "", backend.wordCount)
                            font.pixelSize: 12
                            color: win.textMuted
                        }

                        Item { Layout.fillWidth: true }

                        Label {
                            text: qsTr("Ctrl+I Contemplate Icon  ·  F1 Shortcuts")
                            font.pixelSize: 11
                            color: win.textMuted
                        }
                    }
                }
            }
        }
    }

    IconLightbox {
        id: iconLightbox
        objectName: "iconLightbox"
        winRoot: win
    }

    ShortcutsOverlay {
        id: helpOverlay
        objectName: "help"
        winRoot: win
    }
}
