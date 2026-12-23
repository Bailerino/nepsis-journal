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
    // saying steps back while the user writes, if it is in view at all.
    property bool writing: false
    function beginWriting() {
        if (mainFlick.contentY < quoteCard.height)
            writing = true
    }

    // Gold marks what is sacred (icons, feasts, rubrics); the theme's accent
    // marks what the user acts on. Nothing takes both.
    readonly property color goldLeaf: theme.light ? "#8C6820" : "#D4AF5A"
    readonly property color surfaceSidebar: theme.light
        ? Qt.rgba(0, 0, 0, 0.028)
        : Qt.rgba(1, 1, 1, 0.028)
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
    // "journal" | "day" | "book" | "intercessions" | "confession" | "patterns" | "settings"
    property string activeView: typeof initialView !== "undefined" ? initialView : "journal"
    // The journal and the Church's day are each open on a date of their own.
    readonly property bool onTheDay: activeView === "day"
    readonly property bool onTheJournalsDay: activeView === "journal"
                                             || (onTheDay && backend.churchDay.dateIso === backend.currentDateIso)
    readonly property bool onTheBook: activeView === "book"
    readonly property string bookTitle: {
        void(translator.language)
        return onTheBook ? backend.book.title : ""
    }
    readonly property bool confessionCovered: activeView === "confession" && confessionView.covered
    // What a search found may be part of an examination.
    onConfessionCoveredChanged: if (confessionCovered) sidebar.closeSearch()
    readonly property date shownDate: onTheDay ? backend.churchDay.date : backend.currentDate
    // Beside the page when there is room for both. In a narrow window it is a
    // drawer over the page instead, closed until asked for.
    readonly property int sidebarWidth: px(264)
    readonly property bool narrow: width < sidebarWidth + px(600)
    property bool sidebarOpen: true
    property bool drawerOpen: false
    readonly property bool sidebarShown: narrow ? drawerOpen : sidebarOpen
    onNarrowChanged: drawerOpen = false
    // Out of sight, the drawer's search would still take what is typed.
    onDrawerOpenChanged: if (!drawerOpen && sidebar.typing) putDownPen()
    // How far the drawer is out of the window: 0 is open, 1 is gone.
    property real drawerSlide: drawerOpen ? 0 : 1
    Behavior on drawerSlide { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

    // The page takes the keyboard: an editor out of sight would still take what
    // is typed.
    function putDownPen() {
        mainFlick.forceActiveFocus()
    }
    // So it does when an editor lets go of it, or a button that had it is gone.
    onActiveFocusItemChanged: Qt.callLater(keepTheKeyboard)
    function keepTheKeyboard() {
        if (activeFocusItem === contentItem)
            putDownPen()
    }

    // What the keyboard has reached is brought into view, when it is on the page.
    function keepInSight(reached) {
        for (let item = reached; item; item = item.parent) {
            if (item === mainFlick.contentItem)
                return ensureCursorVisible(reached, Qt.rect(0, 0, reached.width, reached.height))
        }
    }

    // Tab starts at the first question of the day, and Shift+Tab goes back from it
    // to the chips and the headings above. The other pages start at their head.
    function enterPage() {
        const first = activeView === "journal" && promptSection.enabled ? promptSection.firstCard.input
                                                                        : mainFlick.nextItemInFocusChain(true)
        first.forceActiveFocus(Qt.TabFocusReason)
    }

    // A new page fades in, so a change of day or view doesn't flash.
    onActiveViewChanged: {
        putDownPen()
        pageFade.restart()
    }
    onModeChanged: pageFade.restart()
    NumberAnimation {
        id: pageFade
        target: mainFlick.contentItem
        property: "opacity"
        from: 0
        to: 1
        duration: 180
        easing.type: Easing.OutCubic
    }

    function toggleSidebar() {
        if (narrow)
            drawerOpen = !drawerOpen
        else
            sidebarOpen = !sidebarOpen
    }

    // The view that is open makes way for another.
    signal leavingView()

    // The Church's day opens on the journal's date, and the book where it was left.
    function showView(name) {
        if (name !== activeView)
            leavingView()
        if (name === "day" && !onTheDay)
            backend.churchDay.show(backend.currentDateIso)
        activeView = name
        drawerOpen = false
        mainFlick.contentY = 0
    }

    function toggleSecondaryView(name) {
        showView(activeView === name ? "journal" : name)
    }

    function openJournalView() {
        showView("journal")
    }

    // The page is left before the day changes, so the book keeps the reader's place.
    function openJournalOn(iso) {
        openJournalView()
        backend.selectDate(iso)
    }

    function openTab(index) {
        if (activeView !== "journal")
            openJournalView()
        mode = index
    }

    // An earlier day from the list, and in it the words that were looked for. A
    // search that has the keyboard keeps it, to go on to the next day found.
    function openEntry(entry) {
        const searching = sidebar.typing && !narrow
        openJournalOn(entry.dateIso)
        if (searching)
            sidebar.focusSearch()
        // A day that couldn't be saved stays open.
        if (backend.currentDateIso !== entry.dateIso)
            return
        if (entry.page >= 0)
            mode = entry.page
        onceLaidOut = function() {
            const cards = Object.assign({ throughTheFast: fastCard, otherText: otherWriting }, promptSection.cards)
            const words = cards[entry.answer]
            if (!words)
                return
            const place = words.input.mapToItem(mainFlick.contentItem, words.input.positionToRectangle(entry.at))
            if (place.y + 2 * place.height > mainFlick.height)
                jumpTo(place.y - mainFlick.height / 3)
        }
    }

    // The Day, where one of the Fathers is read through the fast.
    function openFastReading() {
        showView("day")
        onceLaidOut = function() {
            jumpTo(dayView.item.fastReading.mapToItem(mainFlick.contentItem, 0, 0).y - 28)
        }
    }

    // Finds a place on a page once it is laid out, and before it is drawn.
    property var onceLaidOut: null
    Connections {
        target: win
        enabled: win.onceLaidOut !== null
        function onAfterAnimating() {
            const find = win.onceLaidOut
            win.onceLaidOut = null
            find()
        }
    }

    // A date picked in the month: The Day goes there if it is open, and every
    // other view makes way for the journal.
    function openDate(iso) {
        if (!onTheDay)
            return openJournalOn(iso)
        backend.churchDay.show(iso)
        drawerOpen = false
    }

    function stepDay(days) {
        if (onTheDay)
            return backend.churchDay.step(days)
        if (onTheBook)
            return backend.book.step(days)
        if (activeView !== "journal")
            openJournalView()
        days < 0 ? backend.previousDay() : backend.nextDay()
    }

    function goToToday() {
        if (onTheDay)
            return backend.churchDay.showToday()
        if (activeView !== "journal")
            openJournalView()
        backend.goToToday()
    }

    function jumpTo(y) {
        mainFlick.contentY = Math.max(0, Math.min(y, mainFlick.contentHeight - mainFlick.height))
    }
    function scrollTo(y) {
        pageScroll.to = Math.max(0, Math.min(y, mainFlick.contentHeight - mainFlick.height))
        pageScroll.restart()
    }
    // From where the page is going, so keys pressed quickly all count.
    function scrollBy(distance) {
        scrollTo((pageScroll.running ? pageScroll.to : mainFlick.contentY) + distance)
    }
    NumberAnimation {
        id: pageScroll
        target: mainFlick
        property: "contentY"
        duration: 160
        easing.type: Easing.OutCubic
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

    function formatShortDate(dateObj, withYear) {
        void(translator.language)
        return backend.formatShortDate(dateObj, withYear === true)
    }

    // The chips, named in the desktop's language.
    readonly property var heartStates: {
        void(translator.language)
        return backend.heartStates
    }
    readonly property var eightThoughts: {
        void(translator.language)
        return backend.eightThoughts
    }

    // A word of the user's own, put in a file by hand, is its own label.
    function stateLabel(key) {
        const known = heartStates.find(function(state) { return state.key === key })
        return known ? known.label : key
    }

    // Nepsis was started again while this window is open: show what was asked
    // for there, and come forward. The Church's day is today unless a date is
    // named, whatever page the journal is on.
    function openRequest(request) {
        if (request.mode >= 0)
            mode = request.mode
        if (request.view.length > 0)
            showView(request.view)
        if (request.view === "day" && request.date.length === 0)
            backend.churchDay.showToday()
        else if (request.date.length > 0)
            onTheDay ? backend.churchDay.show(request.date) : backend.selectDate(request.date)
        requestActivate()
    }

    // Closing waits for the day to be safe. When it can't be saved, the user
    // decides what happens to it.
    property bool quitting: false
    onClosing: function(close) {
        putDownPen() // a field saves what is typed in it when it is left
        if (quitting || backend.settle())
            return
        close.accepted = false
        unsavedDialog.open()
    }

    Connections {
        target: backend
        enabled: win.activeView === "journal"
        function onEntryReloaded() {
            mainFlick.contentY = 0
            pageFade.restart()
        }
    }
    Connections {
        target: backend.book
        enabled: win.onTheBook
        function onTurned() {
            pageScroll.stop()
            pageFade.restart()
        }
    }
    Connections {
        target: backend.churchDay
        enabled: win.onTheDay
        function onTurned() {
            if (!sidebar.typing)
                win.putDownPen()
            pageScroll.stop()
            mainFlick.contentY = 0
            pageFade.restart()
        }
    }
    Binding {
        target: backend.churchDay
        property: "held"
        value: win.writingOnTheDay
    }

    // Typing-safe shortcuts: every global shortcut uses Ctrl, Alt, or F1 so bare
    // letters always go cleanly into the journal editors.
    Shortcut { sequence: "Ctrl+1"; onActivated: win.openTab(0) }
    Shortcut { sequence: "Ctrl+2"; onActivated: win.openTab(1) }
    Shortcut { sequence: "Ctrl+3"; onActivated: win.openTab(2) }
    Shortcut { sequence: "Alt+Left"; onActivated: win.stepDay(-1) }
    Shortcut { sequence: "Alt+Right"; onActivated: win.stepDay(1) }
    Shortcut { sequence: "Ctrl+T"; onActivated: win.goToToday() }
    Shortcut { sequence: "Ctrl+G"; onActivated: win.toggleSecondaryView("day") }
    Shortcut { sequence: "Ctrl+L"; onActivated: win.toggleSecondaryView("book") }
    Shortcut { sequence: "Ctrl+P"; onActivated: win.toggleSecondaryView("intercessions") }
    Shortcut { sequence: "Ctrl+K"; onActivated: win.toggleSecondaryView("confession") }
    Shortcut { sequence: "Ctrl+M"; onActivated: win.toggleSecondaryView("patterns") }
    Shortcut { sequence: "Ctrl+,"; onActivated: win.toggleSecondaryView("settings") }
    Shortcut {
        sequence: "Escape"
        // The sidebar's search closes first, by its own key.
        enabled: (win.activeView !== "journal" || win.drawerOpen) && !sidebar.typing && win.inFront
        onActivated: {
            if (win.drawerOpen)
                win.drawerOpen = false
            else if (intercessionsView.nameOpen)
                intercessionsView.close()
            else if (win.writingOnTheDay)
                win.putDownPen()
            else
                win.openJournalView()
        }
    }
    Shortcut { sequence: "Ctrl+B"; onActivated: win.toggleSidebar() }
    Shortcut {
        sequence: "Ctrl+F"
        onActivated: {
            if (win.narrow)
                win.drawerOpen = true
            else
                win.sidebarOpen = true
            sidebar.focusSearch()
        }
    }
    Shortcut { sequence: "Ctrl+R"; onActivated: backend.cycleQuote() }
    Shortcut { sequence: "Ctrl+I"; onActivated: iconLightbox.opened ? iconLightbox.close() : iconLightbox.open() }
    Shortcut { sequence: "Ctrl+S"; onActivated: backend.saveNow() }
    Shortcut { sequence: "Ctrl+E"; enabled: win.onTheBook; onActivated: backend.bookSaver.save() }
    Shortcut { sequence: "F1"; onActivated: helpOverlay.opened ? helpOverlay.close() : helpOverlay.open() }
    Shortcut { sequence: "Ctrl+?"; onActivated: helpOverlay.opened ? helpOverlay.close() : helpOverlay.open() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }

    // Nothing lies over the page: no icon, list of shortcuts, or question.
    readonly property bool inFront: !iconLightbox.opened && !helpOverlay.opened && !unsavedDialog.opened

    Shortcut { sequence: "Space"; enabled: win.confessionCovered && win.inFront; onActivated: confessionView.covered = false }

    // The Day and the book are for reading, so there the bare keys turn the page. The
    // sidebar's search, while it is typed in, keeps them for itself, and so does the
    // one place on The Day that is written on.
    readonly property bool writingOnTheDay: onTheDay && dayView.item !== null && dayView.item.writing
    readonly property bool reading: (onTheDay || onTheBook) && !writingOnTheDay && inFront
    Shortcut { sequences: ["Space", "PgDown"]; enabled: win.reading; onActivated: win.scrollBy(mainFlick.height * 0.85) }
    Shortcut { sequences: ["Shift+Space", "PgUp"]; enabled: win.reading; onActivated: win.scrollBy(-mainFlick.height * 0.85) }
    Shortcut { sequence: "Down"; enabled: win.reading; onActivated: win.scrollBy(win.px(72)) }
    Shortcut { sequence: "Up"; enabled: win.reading; onActivated: win.scrollBy(-win.px(72)) }
    Shortcut { sequence: "Home"; enabled: win.reading; onActivated: win.scrollTo(0) }
    Shortcut { sequence: "End"; enabled: win.reading; onActivated: win.scrollTo(mainFlick.contentHeight) }

    // A button at the head of the window, which says what it does under the pointer
    // and to those who hear it.
    component HeaderButton: ToolButton {
        id: headerButton
        required property string hint
        focusPolicy: Qt.TabFocus
        Material.roundedScale: theme.radius
        ToolTip.visible: (hovered || visualFocus) && enabled
        ToolTip.text: hint
        Accessible.name: hint
        Keys.onShortcutOverride: function(event) { event.accepted = event.key === Qt.Key_Space }
        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()

        Rectangle {
            anchors.fill: parent
            anchors.margins: win.px(5)
            visible: headerButton.visualFocus
            color: "transparent"
            radius: Math.min(4, theme.radius)
            border.width: 2
            border.color: theme.foreground
        }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        Keys.onEscapePressed: win.putDownPen()
        LayoutMirroring.childrenInherit: true

        Item {
            anchors.fill: parent

            HistorySidebar {
                id: sidebar
                objectName: "historySidebar"
                z: 2
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: win.sidebarWidth
                visible: win.narrow ? win.drawerOpen || win.drawerSlide < 1 : win.sidebarOpen
                transform: Translate {
                    x: win.narrow ? win.drawerSlide * win.sidebarWidth * (win.rightToLeft ? 1 : -1) : 0
                }
                winRoot: win
                onDayPicked: function(iso) { win.openDate(iso) }
                onEntrySelected: function(entry) { win.openEntry(entry) }
                onViewSelected: function(key) { win.showView(key) }

                Rectangle {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: 1
                    color: win.borderSubtle
                }
            }

            // Dims the page under the drawer; a click there closes it.
            Rectangle {
                z: 1
                anchors.fill: parent
                visible: win.narrow && win.drawerSlide < 1
                opacity: 1 - win.drawerSlide
                color: Qt.rgba(0, 0, 0, theme.light ? 0.30 : 0.60)
                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: win.drawerOpen = false
                    onWheel: function(wheel) { wheel.accepted = true }
                }
            }

            // Main reading and writing pane.
            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: win.sidebarShown && !win.narrow ? win.sidebarWidth : 0
                spacing: 0

                // The day being read, and the way to its neighbors.
                Item {
                    id: header
                    Layout.fillWidth: true
                    Layout.preferredHeight: win.px(56)

                    // What the buttons at both ends leave between them.
                    readonly property real roomStart: win.rightToLeft ? endButtons.x + endButtons.width
                                                                      : sidebarButton.x + sidebarButton.width
                    readonly property real roomEnd: win.rightToLeft ? sidebarButton.x : endButtons.x

                    TextMetrics {
                        id: longDate
                        font.family: win.serifFont
                        font.pixelSize: win.textQuestion
                        text: win.formatLongDate(win.shownDate)
                    }

                    HeaderButton {
                        id: sidebarButton
                        objectName: "sidebarButton"
                        anchors.left: parent.left
                        anchors.leftMargin: win.px(12)
                        anchors.verticalCenter: parent.verticalCenter
                        hint: qsTr("Toggle sidebar (Ctrl+B)")
                        onClicked: win.toggleSidebar()
                        contentItem: Item {
                            implicitWidth: win.px(16)
                            implicitHeight: win.px(16)
                            Column {
                                anchors.centerIn: parent
                                spacing: win.px(4)
                                Repeater {
                                    model: 3
                                    Rectangle { width: win.px(15); height: 1; color: win.textSecondary }
                                }
                            }
                        }
                    }

                    Row {
                        id: dayRow
                        // In the middle of the page, or as near it as the buttons allow.
                        x: Math.max(header.roomStart, Math.min((parent.width - width) / 2, header.roomEnd - width))
                        anchors.verticalCenter: parent.verticalCenter
                        visible: win.activeView === "journal" || win.onTheDay || win.bookTitle.length > 0
                        spacing: win.px(4)

                        HeaderButton {
                            id: prevDay
                            objectName: "prevDayButton"
                            anchors.verticalCenter: parent.verticalCenter
                            enabled: !win.onTheBook || backend.book.earlier.length > 0
                            opacity: enabled ? 1.0 : 0.32
                            hint: win.onTheBook ? qsTr("%1 (Alt+Left)").arg(backend.book.earlier) : qsTr("Previous day (Alt+Left)")
                            onClicked: win.stepDay(-1)
                            contentItem: Label {
                                text: win.rightToLeft ? "›" : "‹"
                                font.pixelSize: win.px(20)
                                color: win.textSecondary
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }

                        Label {
                            objectName: "dateHeading"
                            anchors.verticalCenter: parent.verticalCenter
                            text: win.onTheBook ? win.bookTitle
                                : longDate.advanceWidth + prevDay.width + nextDay.width + 2 * dayRow.spacing
                                  <= header.roomEnd - header.roomStart
                                ? longDate.text : win.formatShortDate(win.shownDate, true)
                            font: longDate.font
                            color: theme.foreground
                            // The page of the book has its title at its own head.
                            opacity: win.onTheBook && mainFlick.contentY < win.px(60) ? 0 : 1
                            Behavior on opacity { NumberAnimation { duration: 180 } }
                        }

                        HeaderButton {
                            id: nextDay
                            objectName: "nextDayButton"
                            anchors.verticalCenter: parent.verticalCenter
                            enabled: win.onTheDay || (win.onTheBook ? backend.book.later.length > 0 : backend.canGoNext)
                            opacity: enabled ? 1.0 : 0.32
                            hint: win.onTheBook ? qsTr("%1 (Alt+Right)").arg(backend.book.later) : qsTr("Next day (Alt+Right)")
                            onClicked: win.stepDay(1)
                            contentItem: Label {
                                text: win.rightToLeft ? "‹" : "›"
                                font.pixelSize: win.px(20)
                                color: win.textSecondary
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }

                    Row {
                        id: endButtons
                        anchors.right: parent.right
                        anchors.rightMargin: win.px(12)
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: win.px(8)

                        TextLink {
                            objectName: "todayButton"
                            anchors.verticalCenter: parent.verticalCenter
                            visible: win.onTheDay ? !backend.churchDay.isToday
                                                  : win.activeView === "journal" && !backend.isToday
                            winRoot: win
                            text: qsTr("Today")
                            onClicked: win.goToToday()
                        }

                        HeaderButton {
                            objectName: "helpButton"
                            anchors.verticalCenter: parent.verticalCenter
                            hint: qsTr("Keyboard shortcuts (F1)")
                            onClicked: helpOverlay.open()
                            contentItem: Label {
                                text: "?"
                                font.pixelSize: win.px(14)
                                color: win.textSecondary
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }

                // The calendar and the fasts are only a guess until the user has
                // seen which they are. Asked once.
                Banner {
                    objectName: "practiceBanner"
                    visible: !backend.practiceConfirmed && (win.activeView === "journal" || win.onTheDay)
                    winRoot: win
                    text: {
                        void(translator.language)
                        const old = backend.calendarStyle === "julian"
                        return backend.archdiocese === "greek"
                            ? (old ? qsTr("Showing the Old Calendar and the fasts of the Greek Archdiocese.")
                                   : qsTr("Showing the New Calendar and the fasts of the Greek Archdiocese."))
                            : (old ? qsTr("Showing the Old Calendar and the fasts of the Antiochian Archdiocese.")
                                   : qsTr("Showing the New Calendar and the fasts of the Antiochian Archdiocese."))
                    }
                    Pill {
                        objectName: "changePractice"
                        winRoot: win
                        outline: win.textMuted
                        label: qsTr("Change")
                        active: false
                        onClicked: {
                            win.showView("settings")
                            backend.confirmPractice()
                        }
                    }
                    Pill {
                        objectName: "keepPractice"
                        winRoot: win
                        label: qsTr("Keep")
                        active: true
                        onClicked: backend.confirmPractice()
                    }
                }

                Banner {
                    objectName: "saveErrorBanner"
                    visible: backend.saveStatus === "error" && backend.errorMessage.length > 0
                    winRoot: win
                    tint: theme.colors.red || "#b04040"
                    text: qsTr("This day couldn't be saved, so it stays open: %1").arg(backend.errorMessage)
                }

                // The day changed on disk (Syncthing, Git, another editor) while
                // being written: the user picks which to keep.
                Banner {
                    objectName: "externalConflictBanner"
                    visible: backend.externalConflict && win.onTheJournalsDay
                    winRoot: win
                    text: qsTr("This day was also changed outside Nepsis. The version you don't choose is kept in backups/replaced.")
                    Pill {
                        winRoot: win
                        outline: win.textMuted
                        label: qsTr("Use the other one")
                        active: false
                        onClicked: backend.reloadFromDisk()
                    }
                    Pill {
                        winRoot: win
                        label: qsTr("Keep mine")
                        active: true
                        onClicked: backend.dismissExternalConflict()
                    }
                }

                Banner {
                    objectName: "fileProblemBanner"
                    visible: backend.fileProblem.length > 0 && win.onTheJournalsDay
                    winRoot: win
                    tint: theme.colors.red || "#b04040"
                    text: qsTr("%1 can't be read, so Nepsis is leaving it alone: %2").arg(backend.currentDateIso + ".md").arg(backend.fileProblem)
                    Pill {
                        winRoot: win
                        outline: win.textMuted
                        label: qsTr("Try again")
                        active: false
                        onClicked: backend.reloadFromDisk()
                    }
                }

                // Writing set aside on another day must not be forgotten there.
                Banner {
                    objectName: "waitingDayBanner"
                    readonly property bool some: !isNaN(backend.waitingDay)
                    visible: some
                    winRoot: win
                    text: some ? qsTr("%1 has two versions and waits for you to choose one.").arg(win.formatLongDate(backend.waitingDay)) : ""
                    Pill {
                        winRoot: win
                        outline: win.textMuted
                        label: qsTr("Open day")
                        active: false
                        onClicked: {
                            win.openJournalView()
                            backend.openWaitingDay()
                        }
                    }
                }

                Banner {
                    objectName: "noticeBanner"
                    visible: backend.notice.length > 0
                    winRoot: win
                    tint: theme.colors.red || "#b04040"
                    text: backend.notice
                    Pill {
                        winRoot: win
                        outline: win.textMuted
                        label: qsTr("Close")
                        active: false
                        onClicked: backend.dismissNotice()
                    }
                }

                Banner {
                    objectName: "bookSavedBanner"
                    visible: win.onTheBook && backend.bookSaver.savedAs.length > 0
                    winRoot: win
                    text: qsTr("Saved as %1").arg(backend.bookSaver.savedAs)
                    Pill {
                        objectName: "openSavedBook"
                        winRoot: win
                        label: qsTr("Open")
                        active: true
                        onClicked: backend.bookSaver.show()
                    }
                    Pill {
                        objectName: "closeSavedBook"
                        winRoot: win
                        outline: win.textMuted
                        label: qsTr("Close")
                        active: false
                        onClicked: backend.bookSaver.forget()
                    }
                }
                Banner {
                    objectName: "bookProblemBanner"
                    visible: win.onTheBook && backend.bookSaver.problem.length > 0
                    winRoot: win
                    tint: theme.colors.red || "#b04040"
                    text: backend.bookSaver.problem
                    Pill {
                        winRoot: win
                        outline: win.textMuted
                        label: qsTr("Close")
                        active: false
                        onClicked: backend.bookSaver.forget()
                    }
                }

                // Scrollable editorial sanctuary column.
                Flickable {
                    id: mainFlick
                    objectName: "mainFlick"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: width
                    focus: true
                    Keys.onTabPressed: function(event) {
                        event.accepted = activeFocus
                        if (activeFocus)
                            win.enterPage()
                    }
                    Keys.onBacktabPressed: function(event) {
                        event.accepted = activeFocus
                        if (activeFocus)
                            nextItemInFocusChain(false).forceActiveFocus(Qt.BacktabFocusReason)
                    }
                    // As tall as the view that is showing.
                    readonly property var views: ({
                        journal: mainColumn,
                        day: dayView,
                        book: bookView,
                        intercessions: intercessionsView,
                        confession: confessionView,
                        patterns: patternsView,
                        settings: settingsView
                    })
                    contentHeight: views[win.activeView].implicitHeight + 56
                    boundsBehavior: Flickable.StopAtBounds

                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                    }

                    // A click on the bare page puts the pen down, and one on the
                    // cover of the confession lifts it.
                    MouseArea {
                        objectName: "barePage"
                        width: mainFlick.width
                        height: Math.max(mainFlick.height, mainFlick.contentHeight)
                        enabled: win.activeView === "journal" || win.writingOnTheDay || win.confessionCovered
                        onClicked: win.confessionCovered ? confessionView.covered = false : win.putDownPen()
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
                            onDayRequested: win.showView("day")
                            onFastRequested: win.openFastReading()
                            onNamesRequested: win.showView("intercessions")

                            // Resizing above the visible part would move the
                            // text being read, so scroll by the same amount. The
                            // other views, in the same place, have none of it above.
                            property real lastHeight: 0
                            onHeightChanged: {
                                const delta = height - lastHeight
                                lastHeight = height
                                if (win.activeView === "journal" && mainFlick.contentY > height)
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

                                Steps {
                                    id: tabSteps
                                    buttons: tabs
                                }
                                Repeater {
                                    id: tabs
                                    model: [
                                        { idx: 0, objName: "tabMorning", title: qsTr("Morning"), done: backend.hasMorning },
                                        { idx: 1, objName: "tabEvening", title: qsTr("Evening"), done: backend.hasEvening },
                                        { idx: 2, objName: "tabReflection", title: qsTr("Reflection"), done: backend.hasReflection }
                                    ]

                                    delegate: Item {
                                        id: tab
                                        required property var modelData
                                        readonly property alias press: tabPress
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
                                        Press {
                                            id: tabPress
                                            winRoot: win
                                            name: tab.modelData.title
                                            role: Accessible.PageTab
                                            on: tab.selected
                                            steps: tabSteps
                                            place: tab.modelData.idx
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
                            // A file that can't be read can't be saved to either.
                            enabled: backend.fileProblem.length === 0
                            opacity: enabled ? 1 : 0.35
                            onWritingStarted: win.beginWriting()
                            onWritingEnded: win.writing = false
                            onCursorViewportRequested: function(ed, rect) {
                                win.ensureCursorVisible(ed, rect)
                            }
                        }

                        // What was written on The Day beside the Fathers' words. It
                        // isn't taken away under the pen when it is emptied.
                        PromptCard {
                            id: fastCard
                            objectName: "throughTheFast"
                            Layout.fillWidth: true
                            // As far from the last question as they are from each other.
                            Layout.topMargin: win.px(30) - mainColumn.spacing
                            visible: backend.throughTheFast.trim().length > 0 || input.activeFocus
                            winRoot: win
                            eyebrow: qsTr("THROUGH THE FAST")
                            question: ""
                            placeholder: qsTr("Write what stays with you…")
                            answer: backend.throughTheFast
                            editorObjectName: "throughTheFastEditor"
                            actionLabel: backend.fastReadingFrom.length > 0 ? qsTr("The reading") : ""
                            onActionClicked: win.openFastReading()
                            onEdited: function(v) { backend.setThroughTheFast(v) }
                            onWritingStarted: win.beginWriting()
                            onWritingEnded: win.writing = false
                            onCursorViewportRequested: function(ed, rect) { win.ensureCursorVisible(ed, rect) }
                        }

                        OtherWriting {
                            id: otherWriting
                            Layout.fillWidth: true
                            winRoot: win
                        }
                    }

                    // The Church's day. It is made when it is opened, so the text
                    // of the readings isn't loaded before anyone reads it.
                    Loader {
                        id: dayView
                        active: win.onTheDay
                        visible: active
                        width: Math.min(parent.width - 64, win.pageWidth)
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 28
                        sourceComponent: DayView {
                            objectName: "dayView"
                            winRoot: win
                            onWriteRequested: function(iso) { win.openJournalOn(iso) }
                            onNamesRequested: win.showView("intercessions")
                        }
                    }

                    // The journal as a book, likewise made when it is opened.
                    Loader {
                        id: bookView
                        active: win.onTheBook
                        visible: active
                        width: Math.min(parent.width - 64, win.pageWidth)
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 28
                        sourceComponent: BookView {
                            objectName: "bookView"
                            winRoot: win
                            sheet: mainFlick
                            onOpenDateRequested: function(iso) { win.openJournalOn(iso) }
                        }
                    }

                    // Intercessions canvas.
                    IntercessionsView {
                        id: intercessionsView
                        objectName: "intercessionsView"
                        visible: win.activeView === "intercessions"
                        width: Math.min(parent.width - 64, win.pageWidth)
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 28
                        winRoot: win
                    }

                    // Personal Rule & Settings canvas.
                    SettingsView {
                        id: settingsView
                        objectName: "settingsView"
                        visible: win.activeView === "settings"
                        width: Math.min(parent.width - 64, win.pageWidth)
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 28
                        winRoot: win
                    }

                    // Confession Preparation canvas.
                    ConfessionPrepView {
                        id: confessionView
                        objectName: "confessionView"
                        visible: win.activeView === "confession"
                        width: Math.min(parent.width - 64, win.pageWidth)
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 28
                        winRoot: win
                        onOpenDateRequested: win.openJournalView()
                    }

                    // Looking Back Patterns canvas.
                    PatternsView {
                        id: patternsView
                        objectName: "patternsView"
                        visible: win.activeView === "patterns"
                        width: Math.min(parent.width - 64, win.pageWidth)
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 28
                        winRoot: win
                        onOpenDateRequested: win.openJournalView()
                    }
                }

                // Quiet status footer.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: win.px(34)
                    color: "transparent"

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
                                if (backend.saveStatus === "waiting")
                                    return qsTr("Set aside until you choose")
                                return qsTr("Ready")
                            }
                            font.pixelSize: win.textCaption
                            color: backend.saveStatus === "error"
                                ? (theme.colors.red || "#d05050")
                                : win.textMuted
                        }

                        Label {
                            visible: wordCount.visible
                            text: "·"
                            font.pixelSize: win.textCaption
                            color: win.textMuted
                        }

                        Label {
                            id: wordCount
                            objectName: "wordCountLabel"
                            visible: win.activeView === "journal"
                            text: qsTr("%Ln words", "", backend.wordCount)
                            font.pixelSize: win.textCaption
                            color: win.textMuted
                        }

                        Item { Layout.fillWidth: true }

                        Label {
                            objectName: "footerHint"
                            text: win.writingOnTheDay ? qsTr("Esc Back to Reading  ·  F1 Shortcuts")
                                : win.onTheDay || win.onTheBook ? qsTr("Space Read On  ·  F1 Shortcuts")
                                : win.confessionCovered ? qsTr("Space Uncover  ·  F1 Shortcuts")
                                : qsTr("Ctrl+I Contemplate Icon  ·  F1 Shortcuts")
                            font.pixelSize: win.textCaption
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

    UnsavedDialog {
        id: unsavedDialog
        objectName: "unsavedDialog"
        winRoot: win
        onQuitAnyway: {
            win.quitting = true
            win.close()
        }
    }
}
