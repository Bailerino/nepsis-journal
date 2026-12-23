import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The icon corner: the day's icon, its place in the Church year, and a saying.
// Compact while the user writes: a small icon and one line of the saying.
Item {
    id: root
    required property var winRoot
    property bool compact: false
    signal contemplateRequested()
    signal dayRequested()
    signal fastRequested()
    signal namesRequested()

    readonly property int iconWidth: compact ? winRoot.px(34) : winRoot.px(116)
    readonly property int iconHeight: compact ? winRoot.px(44) : winRoot.px(150)

    implicitHeight: Math.max(iconHeight, saying.implicitHeight)
    clip: true

    Behavior on implicitHeight { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

    // The real icon in a single gold line, its panel edge trimmed away.
    Rectangle {
        id: iconFrame
        objectName: "iconFrame"
        anchors.left: parent.left
        anchors.top: parent.top
        width: root.iconWidth
        height: root.iconHeight
        color: "transparent"
        border.color: Qt.alpha(root.winRoot.goldLeaf, iconHover.hovered ? 1.0 : 0.6)
        border.width: 1

        Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
        Behavior on height { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

        Item {
            anchors.fill: parent
            anchors.margins: root.compact ? 2 : 4
            clip: true

            Image {
                objectName: "dailyIconImage"
                anchors.centerIn: parent
                width: parent.width * 1.08
                height: parent.height * 1.08
                source: backend.iconPath
                fillMode: Image.PreserveAspectCrop
                // A tall icon loses its foot, never the face.
                verticalAlignment: Image.AlignTop
                asynchronous: false
                // Read at about the size it is shown, so it is smooth on any display.
                sourceSize.width: root.winRoot.px(116) * 3
                mipmap: true
                smooth: true
            }
        }

        HoverHandler { id: iconHover }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: root.contemplateRequested()
        }
        ToolTip.visible: iconHover.hovered
        ToolTip.text: {
            void(translator.language)
            return qsTr("Contemplate %1 (Ctrl+I)").arg(backend.iconTitle)
        }
    }

    ColumnLayout {
        id: saying
        anchors.left: iconFrame.right
        anchors.leftMargin: root.winRoot.px(root.compact ? 14 : 24)
        anchors.right: parent.right
        y: Math.max(0, (root.height - implicitHeight) / 2)
        spacing: root.winRoot.px(8)

        // What the Church keeps today and what it reads. Either opens the day.
        ColumnLayout {
            Layout.fillWidth: true
            visible: !root.compact
            spacing: root.winRoot.px(3)

            LinkWords {
                objectName: "liturgicalSummaryLabel"
                Layout.fillWidth: true
                visible: text.length > 0
                text: {
                    void(translator.language)
                    return backend.liturgicalSummary
                }
                font.pixelSize: root.winRoot.textUi
                restingColor: root.winRoot.goldLeaf
                // What may be eaten today, and why.
                hint: {
                    void(translator.language)
                    return backend.fastNote
                }
                onOpened: root.dayRequested()
            }
            LinkWords {
                objectName: "appointedReadingsLabel"
                Layout.fillWidth: true
                visible: text.length > 0
                text: {
                    void(translator.language)
                    return backend.appointedReadings
                }
                font.pixelSize: root.winRoot.px(12)
                restingColor: root.winRoot.textMuted
                hint: qsTr("Read them in full (Ctrl+G)")
                onOpened: root.dayRequested()
            }
            // Which of the Fathers is read on a day of the fast.
            LinkWords {
                objectName: "fastReadingLabel"
                Layout.fillWidth: true
                visible: backend.fastReadingFrom.length > 0
                text: qsTr("Through the fast: %1").arg(backend.fastReadingFrom)
                font.pixelSize: root.winRoot.px(12)
                restingColor: root.winRoot.textMuted
                hint: qsTr("Read his words, and write beside them")
                onOpened: root.fastRequested()
            }
            // Whom the user prays for today.
            LinkWords {
                objectName: "rememberedLabel"
                Layout.fillWidth: true
                visible: text.length > 0
                text: {
                    void(translator.language)
                    return backend.remembered
                }
                font.pixelSize: root.winRoot.textUi
                restingColor: root.winRoot.textSecondary
                hint: qsTr("Open the names you pray for (Ctrl+P)")
                onOpened: root.namesRequested()
            }
        }

        Label {
            objectName: "quoteTextLabel"
            Layout.fillWidth: true
            text: qsTr("“%1”").arg(backend.quoteText)
            textFormat: Text.PlainText
            font.family: root.winRoot.serifFont
            // A long one is set smaller too, or it would push the page away.
            font.pixelSize: root.compact || saying.width < root.winRoot.px(360) || backend.quoteText.length > 240
                ? root.winRoot.textWriting : root.winRoot.textHeading
            font.italic: root.compact
            lineHeight: root.compact ? 1.0 : 1.12
            wrapMode: root.compact ? Text.NoWrap : Text.Wrap
            elide: root.compact ? Text.ElideRight : Text.ElideNone
            color: root.compact ? root.winRoot.textMuted : theme.foreground
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: !root.compact
            spacing: root.winRoot.px(2)

            RowLayout {
                Layout.fillWidth: true
                spacing: root.winRoot.px(16)

                Label {
                    objectName: "quoteAuthorLabel"
                    Layout.fillWidth: true
                    text: qsTr("— %1").arg(backend.quoteAuthor)
                    textFormat: Text.PlainText
                    font.pixelSize: root.winRoot.textUi
                    color: root.winRoot.textSecondary
                    elide: Text.ElideRight
                }
                TextLink {
                    objectName: "cycleQuoteLink"
                    winRoot: root.winRoot
                    text: qsTr("Another saying")
                    onClicked: backend.cycleQuote()
                }
            }

            // Where it is written, with the page itself a click away.
            PageLink {
                objectName: "quoteSourceLabel"
                Layout.fillWidth: true
                visible: text.length > 0
                text: backend.quoteSource
                link: backend.quoteLink
                font.family: root.winRoot.serifFont
                font.pixelSize: root.winRoot.px(15)
                font.italic: true
                restingColor: root.winRoot.textMuted
            }
        }
    }
}
