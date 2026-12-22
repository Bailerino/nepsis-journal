import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Where to go: the app's views, the month, and earlier days.
Rectangle {
    id: root
    required property var winRoot
    signal dateSelected(string dateIso)
    signal viewSelected(string key)

    property bool searchOpen: false

    color: theme.background

    function focusSearch() {
        searchOpen = true
        searchField.forceActiveFocus()
    }

    // Closing the search also clears it, so nothing out of sight keeps
    // hiding days from the list.
    function closeSearch() {
        searchField.text = ""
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

    component FilterPill: Rectangle {
        id: pill
        required property string label
        required property bool active
        signal clicked()

        implicitWidth: pillLabel.implicitWidth + root.winRoot.px(14)
        implicitHeight: pillLabel.implicitHeight + root.winRoot.px(8)
        radius: Math.min(4, theme.radius)
        color: active ? Qt.alpha(theme.accent, 0.22)
                      : (pillHover.hovered ? Qt.alpha(theme.foreground, 0.06) : "transparent")
        border.color: active ? theme.accent : root.winRoot.borderSubtle
        border.width: 1

        Label {
            id: pillLabel
            anchors.centerIn: parent
            text: pill.label
            font.pixelSize: root.winRoot.textCaption
            color: pill.active ? theme.foreground : root.winRoot.textSecondary
        }

        HoverHandler { id: pillHover }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: pill.clicked()
        }
    }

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
                    text: backend.streakDays > 0
                        ? qsTr("%Ln day streak", "", backend.streakDays)
                        : qsTr("Daily Watchfulness")
                    font.pixelSize: root.winRoot.textCaption
                    color: root.winRoot.textMuted
                    elide: Text.ElideRight
                }
            }
        }

        // The app's views.
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            Repeater {
                model: [
                    { key: "journal", objName: "navJournal", label: qsTr("Journal"), keys: "Esc" },
                    { key: "intercessions", objName: "navIntercessions", label: qsTr("Intercessions"), keys: "Ctrl+P" },
                    { key: "confession", objName: "navConfession", label: qsTr("Confession"), keys: "Ctrl+K" },
                    { key: "patterns", objName: "navPatterns", label: qsTr("Patterns"), keys: "Ctrl+M" },
                    { key: "settings", objName: "navSettings", label: qsTr("Rule"), keys: "Ctrl+," }
                ]

                delegate: Item {
                    id: navItem
                    required property var modelData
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
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.viewSelected(navItem.modelData.key)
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
            onDatePicked: function(iso) { root.dateSelected(iso) }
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
                        onTextChanged: backend.setSearchQuery(text)
                        Keys.onEscapePressed: root.closeSearch()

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
                        color: searchField.activeFocus ? theme.accent : root.winRoot.borderStrong
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: root.winRoot.px(5)

                    Repeater {
                        model: [
                            { key: "all", label: qsTr("All") },
                            { key: "morning", label: qsTr("Morning") },
                            { key: "evening", label: qsTr("Evening") },
                            { key: "reflection", label: qsTr("Notes") }
                        ]
                        delegate: FilterPill {
                            required property var modelData
                            label: modelData.label
                            active: backend.historyFilter === modelData.key
                            onClicked: backend.setHistoryFilter(modelData.key)
                        }
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: root.winRoot.px(5)

                    Repeater {
                        model: ["peaceful", "grateful", "watchful", "hopeful", "distracted", "restless", "heavy"]
                        delegate: FilterPill {
                            required property string modelData
                            label: root.winRoot.stateLabel(modelData)
                            active: backend.stateFilter === modelData
                            onClicked: backend.setStateFilter(active ? "" : modelData)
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

                    delegate: Rectangle {
                        id: day
                        required property var modelData
                        readonly property bool selected: root.winRoot.activeView === "journal"
                                                         && modelData.dateIso === backend.currentDateIso
                        width: ListView.view.width
                        height: dayText.implicitHeight + root.winRoot.px(12)
                        radius: Math.min(4, theme.radius)
                        color: selected ? Qt.alpha(theme.accent, theme.light ? 0.14 : 0.20)
                                        : (rowHover.hovered ? Qt.alpha(theme.foreground, 0.05) : "transparent")

                        ColumnLayout {
                            id: dayText
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: root.winRoot.px(10)
                            anchors.rightMargin: root.winRoot.px(8)
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 0

                            Label {
                                Layout.fillWidth: true
                                text: day.modelData.isToday
                                    ? qsTr("%1 · Today").arg(root.winRoot.formatShortDate(day.modelData.date))
                                    : root.winRoot.formatShortDate(day.modelData.date)
                                font.family: root.winRoot.serifFont
                                font.pixelSize: root.winRoot.px(16)
                                color: theme.foreground
                                elide: Text.ElideRight
                            }

                            Label {
                                Layout.fillWidth: true
                                text: {
                                    if (day.modelData.excerpt && day.modelData.excerpt.length > 0)
                                        return day.modelData.excerpt
                                    if (day.modelData.states && day.modelData.states.length > 0) {
                                        const names = []
                                        for (let i = 0; i < day.modelData.states.length; ++i)
                                            names.push(root.winRoot.stateLabel(day.modelData.states[i]))
                                        return names.join(" · ")
                                    }
                                    return qsTr("Recorded reflection")
                                }
                                font.pixelSize: root.winRoot.px(12)
                                color: day.selected ? root.winRoot.textSecondary : root.winRoot.textMuted
                                elide: Text.ElideRight
                            }
                        }

                        HoverHandler { id: rowHover }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                backend.selectDate(day.modelData.dateIso)
                                root.dateSelected(day.modelData.dateIso)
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
