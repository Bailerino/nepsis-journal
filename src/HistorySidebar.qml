import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Where to go: the app's views, the month, and earlier days.
Rectangle {
    id: root
    required property var winRoot
    signal dayPicked(string dateIso)   // in the month, for the page that is open
    signal entrySelected(var entry)    // an earlier day, to read what was written
    signal viewSelected(string key)

    property bool searchOpen: false
    readonly property bool typing: searchField.activeFocus

    color: theme.background

    function focusSearch() {
        searchOpen = true
        searchField.forceActiveFocus()
    }

    // With no row picked yet, Enter opens the first.
    function openPicked() {
        if (historyList.count === 0)
            return
        historyList.currentIndex = Math.max(0, historyList.currentIndex)
        entrySelected(historyList.model[historyList.currentIndex])
    }

    // Closing the search also clears it and lets go of the keyboard, so
    // nothing out of sight keeps hiding days from the list.
    function closeSearch() {
        searchField.text = ""
        if (typing)
            winRoot.putDownPen()
        backend.setHistoryFilter("all")
        backend.setStateFilter("")
        searchOpen = false
    }

    // Opaque underneath, since in a narrow window this lies over the page.
    Rectangle {
        anchors.fill: parent
        color: root.winRoot.surfaceSidebar
    }
    MouseArea { anchors.fill: parent }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: root.winRoot.px(16)
        anchors.bottomMargin: 0
        spacing: root.winRoot.px(18)

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: root.winRoot.px(8)
            spacing: root.winRoot.px(12)

            OrthodoxCross {
                Layout.preferredWidth: root.winRoot.px(18)
                Layout.preferredHeight: root.winRoot.px(24)
                strokeColor: root.winRoot.goldLeaf
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                Label {
                    text: qsTr("Nepsis")
                    font.family: root.winRoot.serifFont
                    font.pixelSize: root.winRoot.textHeading
                    color: theme.foreground
                }
                Label {
                    objectName: "streakLabel"
                    Layout.maximumWidth: root.width - root.winRoot.px(80)
                    text: backend.showStreaks && backend.streakDays > 0
                        ? qsTr("%Ln day streak", "", backend.streakDays)
                        : qsTr("Daily Watchfulness")
                    font.pixelSize: root.winRoot.textCaption
                    color: root.winRoot.textMuted
                    elide: Text.ElideRight
                }
            }
        }

        // The app's views. In a short window they make way for what was found.
        ColumnLayout {
            Layout.fillWidth: true
            visible: !root.searchOpen || root.height >= root.winRoot.px(760)
            spacing: 0

            Steps {
                id: navSteps
                buttons: navItems
            }
            Repeater {
                id: navItems
                model: [
                    { key: "journal", objName: "navJournal", label: qsTr("Journal"), keys: "Esc" },
                    { key: "day", objName: "navDay", label: qsTr("The Day"), keys: "Ctrl+G" },
                    { key: "book", objName: "navBook", label: qsTr("The Book"), keys: "Ctrl+L" },
                    { key: "intercessions", objName: "navIntercessions", label: qsTr("Intercessions"), keys: "Ctrl+P" },
                    { key: "confession", objName: "navConfession", label: qsTr("Confession"), keys: "Ctrl+K" },
                    { key: "patterns", objName: "navPatterns", label: qsTr("Patterns"), keys: "Ctrl+M" },
                    { key: "settings", objName: "navSettings", label: qsTr("Rule & Settings"), keys: "Ctrl+," }
                ]

                delegate: Item {
                    id: navItem
                    required property var modelData
                    required property int index
                    readonly property alias press: navPress
                    readonly property bool active: root.winRoot.activeView === modelData.key
                    objectName: modelData.objName
                    Layout.fillWidth: true
                    implicitHeight: navLabel.implicitHeight + root.winRoot.px(6)

                    Rectangle {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        width: 2
                        height: parent.height - root.winRoot.px(8)
                        visible: navItem.active
                        color: theme.accent
                    }

                    Label {
                        id: navLabel
                        anchors.left: parent.left
                        anchors.leftMargin: root.winRoot.px(10)
                        anchors.verticalCenter: parent.verticalCenter
                        // As wide as its text, so it keeps to the edge in
                        // either direction.
                        width: Math.min(implicitWidth, navKeys.visible ? parent.width - navKeys.width - root.winRoot.px(24)
                                                                       : parent.width - root.winRoot.px(18))
                        text: navItem.modelData.label
                        font.family: root.winRoot.serifFont
                        font.pixelSize: root.winRoot.textWriting
                        color: navItem.active || navHover.hovered ? theme.foreground : root.winRoot.textSecondary
                        elide: Text.ElideRight
                    }

                    // The shortcut, taught where it is needed.
                    Label {
                        id: navKeys
                        anchors.right: parent.right
                        anchors.rightMargin: root.winRoot.px(8)
                        anchors.verticalCenter: parent.verticalCenter
                        visible: navHover.hovered && !navItem.active
                        text: navItem.modelData.keys
                        font.pixelSize: root.winRoot.textCaption
                        color: root.winRoot.textMuted
                    }

                    HoverHandler { id: navHover }
                    Press {
                        id: navPress
                        winRoot: root.winRoot
                        outside: 0
                        name: navItem.modelData.label
                        role: Accessible.PageTab
                        on: navItem.active
                        steps: navSteps
                        place: navItem.index
                        onClicked: {
                            // The keyboard goes on to the page, also when it is
                            // open already.
                            if (activeFocus)
                                root.winRoot.putDownPen()
                            root.viewSelected(navItem.modelData.key)
                        }
                    }
                }
            }
        }

        MiniCalendar {
            objectName: "miniCalendar"
            Layout.fillWidth: true
            winRoot: root.winRoot
            // A short window keeps the list of days instead.
            roomy: root.height >= root.winRoot.px(620) && !root.searchOpen
            onDatePicked: function(iso) { root.dayPicked(iso) }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: root.winRoot.px(8)

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: root.winRoot.px(10)
                Layout.rightMargin: root.winRoot.px(8)

                Label {
                    text: qsTr("Earlier days")
                    font.pixelSize: root.winRoot.px(12)
                    color: root.winRoot.textMuted
                }
                Item { Layout.fillWidth: true }
                TextLink {
                    objectName: "searchToggle"
                    winRoot: root.winRoot
                    font.pixelSize: root.winRoot.px(12)
                    text: root.searchOpen ? qsTr("Close") : qsTr("Search")
                    onClicked: root.searchOpen ? root.closeSearch() : root.focusSearch()
                    ToolTip.visible: searchHover.hovered && !root.searchOpen
                    ToolTip.text: "Ctrl+F"
                    HoverHandler { id: searchHover }
                }
            }

            // Search and filters, out of the way until asked for.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: root.winRoot.px(10)
                Layout.rightMargin: root.winRoot.px(8)
                Layout.bottomMargin: root.winRoot.px(6)
                visible: root.searchOpen
                spacing: root.winRoot.px(10)

                Item {
                    Layout.fillWidth: true
                    implicitHeight: searchField.implicitHeight + root.winRoot.px(12)

                    TextInput {
                        id: searchField
                        objectName: "searchField"
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        color: theme.foreground
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        font.pixelSize: root.winRoot.textUi
                        clip: true
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Search reflections…")
                        onTextChanged: {
                            backend.setSearchQuery(text)
                            historyList.currentIndex = -1
                        }
                        Keys.onEscapePressed: root.closeSearch()
                        // The arrows are for the list here, also over The Day,
                        // where they would turn the page.
                        Keys.onShortcutOverride: function(event) {
                            if (event.key === Qt.Key_Down || event.key === Qt.Key_Up)
                                event.accepted = true
                        }
                        Keys.onDownPressed: historyList.incrementCurrentIndex()
                        Keys.onUpPressed: historyList.decrementCurrentIndex()
                        onAccepted: root.openPicked()

                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            visible: searchField.text.length === 0
                            text: qsTr("Search reflections…")
                            font.pixelSize: root.winRoot.textUi
                            color: root.winRoot.textMuted
                        }
                    }

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: 1
                        color: searchField.activeFocus ? theme.accent : theme.outline
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: root.winRoot.px(5)

                    Steps {
                        id: filterSteps
                        buttons: filters
                    }
                    Repeater {
                        id: filters
                        model: [
                            { key: "all", label: qsTr("All") },
                            { key: "morning", label: qsTr("Morning") },
                            { key: "evening", label: qsTr("Evening") },
                            { key: "reflection", label: qsTr("Notes") }
                        ]
                        delegate: Pill {
                            winRoot: root.winRoot
                            small: true
                            required property var modelData
                            label: modelData.label
                            required property int index
                            role: Accessible.RadioButton
                            steps: filterSteps
                            place: index
                            active: backend.historyFilter === modelData.key
                            onClicked: backend.setHistoryFilter(modelData.key)
                        }
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: root.winRoot.px(5)

                    Steps {
                        id: stateSteps
                        buttons: states
                    }
                    Repeater {
                        id: states
                        model: root.winRoot.heartStates
                        delegate: Pill {
                            winRoot: root.winRoot
                            small: true
                            required property var modelData
                            label: modelData.label
                            required property int index
                            role: Accessible.CheckBox
                            steps: stateSteps
                            place: index
                            active: backend.stateFilter === modelData.key
                            onClicked: backend.setStateFilter(active ? "" : modelData.key)
                        }
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                ListView {
                    id: historyList
                    objectName: "historyList"
                    anchors.fill: parent
                    clip: true
                    spacing: 2
                    bottomMargin: root.winRoot.px(16)
                    model: backend.entries
                    currentIndex: -1

                    // Tab reaches the list as one, and the arrows go from day to
                    // day. Left again, it has no day picked.
                    activeFocusOnTab: count > 0
                    onActiveFocusChanged: currentIndex = activeFocus ? Math.max(0, currentIndex) : -1
                    Keys.onShortcutOverride: function(event) {
                        event.accepted = [Qt.Key_Space, Qt.Key_Up, Qt.Key_Down].includes(event.key) && event.modifiers === Qt.NoModifier
                    }
                    Keys.onReturnPressed: openFromKeyboard()
                    Keys.onEnterPressed: openFromKeyboard()
                    Keys.onSpacePressed: openFromKeyboard()
                    function openFromKeyboard() {
                        const entry = model[currentIndex]
                        root.winRoot.putDownPen()
                        root.entrySelected(entry)
                    }

                    delegate: Column {
                        id: entry
                        required property var modelData
                        // What a search shows: the words where they stand.
                        readonly property string passage: modelData.passage || ""
                        readonly property bool open: root.winRoot.activeView === "journal"
                                                     && modelData.dateIso === backend.currentDateIso
                        readonly property bool picked: ListView.isCurrentItem && (root.typing || ListView.view.activeFocus)
                        width: ListView.view.width
                        Accessible.role: Accessible.ListItem
                        Accessible.name: dayLabel.text + ", " + (passage.replace(/<[^>]*>/g, "") || excerpt.text)
                        Accessible.focusable: true
                        Accessible.selected: open
                        Accessible.onPressAction: root.entrySelected(modelData)

                        Label {
                            objectName: "opensSayings"
                            width: parent.width
                            leftPadding: root.winRoot.px(10)
                            topPadding: root.winRoot.px(12)
                            bottomPadding: root.winRoot.px(4)
                            visible: entry.modelData.opensSayings === true
                            text: qsTr("In the day's saying")
                            font.pixelSize: root.winRoot.px(12)
                            color: root.winRoot.textMuted
                        }

                        Rectangle {
                            objectName: "entry_" + entry.modelData.dateIso
                            width: parent.width
                            height: dayText.implicitHeight + root.winRoot.px(12)
                            radius: Math.min(4, theme.radius)
                            color: entry.open ? Qt.alpha(theme.accent, theme.light ? 0.14 : 0.20)
                                              : (rowHover.hovered || entry.picked ? Qt.alpha(theme.foreground, 0.05) : "transparent")
                            border.width: entry.picked ? 1 : 0
                            border.color: theme.accent

                            ColumnLayout {
                                id: dayText
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.leftMargin: root.winRoot.px(10)
                                anchors.rightMargin: root.winRoot.px(8)
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 0

                                Label {
                                    id: dayLabel
                                    Layout.fillWidth: true
                                    text: entry.modelData.isToday
                                        ? qsTr("%1 · Today").arg(root.winRoot.formatShortDate(entry.modelData.date))
                                        : root.winRoot.formatShortDate(entry.modelData.date)
                                    font.family: root.winRoot.serifFont
                                    font.pixelSize: root.winRoot.px(16)
                                    color: theme.foreground
                                    elide: Text.ElideRight
                                }

                                Label {
                                    objectName: "passage"
                                    Layout.fillWidth: true
                                    visible: entry.passage.length > 0
                                    text: entry.passage.replace(/<b>/g, "<b><font color=\"" + theme.foreground + "\">")
                                                       .replace(/<\/b>/g, "</font></b>")
                                    textFormat: Text.StyledText
                                    font.pixelSize: root.winRoot.px(12)
                                    color: entry.open ? root.winRoot.textSecondary : root.winRoot.textMuted
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 3
                                    elide: Text.ElideRight
                                }

                                Label {
                                    id: excerpt
                                    Layout.fillWidth: true
                                    visible: entry.passage.length === 0
                                    text: {
                                        if (entry.modelData.excerpt.length > 0)
                                            return entry.modelData.excerpt
                                        if (entry.modelData.states.length > 0)
                                            return entry.modelData.states.map(root.winRoot.stateLabel).join(" · ")
                                        return qsTr("Recorded reflection")
                                    }
                                    textFormat: Text.PlainText
                                    font.pixelSize: root.winRoot.px(12)
                                    color: entry.open ? root.winRoot.textSecondary : root.winRoot.textMuted
                                    elide: Text.ElideRight
                                }
                            }

                            HoverHandler { id: rowHover }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.entrySelected(entry.modelData)
                            }
                        }
                    }
                }

                Label {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: root.winRoot.px(10)
                    anchors.rightMargin: root.winRoot.px(8)
                    visible: historyList.count === 0
                    wrapMode: Text.Wrap
                    // A filter can empty the list as well as a search.
                    text: root.searchOpen
                        ? qsTr("No reflections match your search.")
                        : qsTr("Your past days of watchfulness will appear here.")
                    font.family: root.winRoot.serifFont
                    font.pixelSize: root.winRoot.px(16)
                    font.italic: true
                    color: root.winRoot.textMuted
                }
            }
        }
    }
}
