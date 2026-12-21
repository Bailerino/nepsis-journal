import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1120
    height: 780
    minimumWidth: 740
    minimumHeight: 540
    visible: true
    title: qsTr("Nepsis")
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property string serifFont: "Noto Serif"

    // Subtle tonal hierarchy derived from the live Omarchy palette, paired with
    // restrained Byzantine gold-leaf hairlines for iconographic framing.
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
    readonly property color textSecondary: Qt.alpha(theme.foreground, 0.70)
    readonly property color textMuted: Qt.alpha(theme.foreground, 0.48)

    // 0 = Morning, 1 = Evening, 2 = Reflection
    property int mode: backend.defaultMode
    property bool sidebarOpen: true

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

    // Typing-safe shortcuts: every global shortcut uses Ctrl or F1 so bare
    // letters always go cleanly into the journal editors.
    Shortcut { sequence: "Ctrl+1"; onActivated: win.mode = 0 }
    Shortcut { sequence: "Ctrl+2"; onActivated: win.mode = 1 }
    Shortcut { sequence: "Ctrl+3"; onActivated: win.mode = 2 }
    Shortcut { sequence: "Alt+Left"; onActivated: backend.previousDay() }
    Shortcut { sequence: "Alt+Right"; onActivated: backend.nextDay() }
    Shortcut { sequence: "Ctrl+T"; onActivated: backend.goToToday() }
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
                Layout.preferredWidth: 276
                Layout.fillHeight: true
                visible: win.sidebarOpen
                winRoot: win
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

                // Top header bar: quiet date navigation & controls.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 58
                    color: "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 20
                        anchors.rightMargin: 20
                        spacing: 10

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
                                onClicked: backend.previousDay()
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
                                font.pixelSize: 17
                                font.weight: Font.Medium
                                color: theme.foreground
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
                                onClicked: backend.nextDay()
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

                // Scrollable editorial sanctuary column.
                Flickable {
                    id: mainFlick
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: width
                    contentHeight: mainColumn.implicitHeight + 56
                    boundsBehavior: Flickable.StopAtBounds

                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                    }

                    ColumnLayout {
                        id: mainColumn
                        width: Math.min(parent.width - 48, 700)
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 28
                        spacing: 24

                        // Daily real Orthodox icon + Patristic saying card.
                        IconQuoteCard {
                            id: quoteCard
                            objectName: "quoteCard"
                            Layout.fillWidth: true
                            winRoot: win
                            onContemplateRequested: iconLightbox.open()
                        }

                        // Segmented mode bar: Morning / Evening / Reflection.
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 44
                            color: win.surfaceCard
                            border.color: win.borderSubtle
                            border.width: 1
                            radius: theme.radius

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 4
                                spacing: 4

                                Repeater {
                                    model: [
                                        { idx: 0, objName: "tabMorning", title: qsTr("Morning"), done: backend.hasMorning },
                                        { idx: 1, objName: "tabEvening", title: qsTr("Evening"), done: backend.hasEvening },
                                        { idx: 2, objName: "tabReflection", title: qsTr("Reflection"), done: backend.hasReflection }
                                    ]

                                    delegate: Rectangle {
                                        required property var modelData
                                        readonly property bool selected: win.mode === modelData.idx
                                        objectName: modelData.objName
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        radius: Math.max(0, theme.radius - 2)
                                        color: selected ? theme.accent : (tabHover.hovered ? Qt.alpha(theme.foreground, 0.05) : "transparent")

                                        RowLayout {
                                            anchors.centerIn: parent
                                            spacing: 7

                                            Label {
                                                text: modelData.title
                                                font.pixelSize: 13
                                                font.weight: selected ? Font.DemiBold : Font.Medium
                                                color: selected ? theme.accentForeground : win.textSecondary
                                            }

                                            Rectangle {
                                                Layout.preferredWidth: 6
                                                Layout.preferredHeight: 6
                                                radius: 3
                                                visible: modelData.done
                                                color: selected ? theme.accentForeground : win.goldLeaf
                                            }
                                        }

                                        HoverHandler { id: tabHover }
                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: win.mode = modelData.idx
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
                        }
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
