import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root
    required property var winRoot
    signal contemplateRequested()

    color: root.winRoot.surfaceCard
    border.color: root.winRoot.borderSubtle
    border.width: 1
    radius: theme.radius
    implicitHeight: cardRow.implicitHeight + 40

    RowLayout {
        id: cardRow
        anchors.fill: parent
        anchors.margins: 20
        spacing: 22

        // Kovcheg-inspired double-hairline frame around the real historical icon.
        Rectangle {
            id: iconFrame
            objectName: "iconFrame"
            Layout.preferredWidth: 132
            Layout.preferredHeight: 168
            Layout.alignment: Qt.AlignTop
            color: theme.background
            border.color: Qt.alpha(root.winRoot.goldLeaf, iconHover.hovered ? 0.90 : 0.55)
            border.width: 1
            radius: Math.min(4, theme.radius)

            // Recessed inner mat border (kovcheg).
            Rectangle {
                anchors.fill: parent
                anchors.margins: 5
                color: theme.background
                border.color: Qt.alpha(root.winRoot.goldLeaf, 0.30)
                border.width: 1
                clip: true

                Image {
                    id: iconImage
                    objectName: "dailyIconImage"
                    anchors.fill: parent
                    anchors.margins: 2
                    source: backend.iconPath
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: false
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
            ToolTip.text: qsTr("Contemplate %1 (Ctrl+I)").arg(backend.iconTitle)
        }

        // Patristic saying and attribution column.
        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: qsTr("DAILY SAYING")
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                    font.letterSpacing: 1.4
                    color: root.winRoot.goldLeaf
                }

                Label {
                    text: "·"
                    font.pixelSize: 11
                    color: root.winRoot.textMuted
                }

                Label {
                    Layout.fillWidth: true
                    text: backend.iconTitle
                    font.pixelSize: 11
                    color: root.winRoot.textMuted
                    elide: Text.ElideRight
                }

                Rectangle {
                    objectName: "calendarStylePill"
                    implicitWidth: calStyleLbl.implicitWidth + 12
                    implicitHeight: 20
                    radius: Math.min(4, theme.radius)
                    color: calHover.hovered ? root.winRoot.goldSoft : "transparent"
                    border.color: root.winRoot.borderSubtle
                    border.width: 1

                    Label {
                        id: calStyleLbl
                        anchors.centerIn: parent
                        text: backend.calendarStyle === "julian" ? qsTr("Old Cal") : qsTr("New Cal")
                        font.pixelSize: 10
                        color: calHover.hovered ? root.winRoot.goldLeaf : root.winRoot.textMuted
                    }

                    HoverHandler { id: calHover }
                    ToolTip.visible: calHover.hovered
                    ToolTip.text: qsTr("Switch Orthodox calendar (Revised Julian / Old Calendar)")
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.toggleCalendarStyle()
                    }
                }
            }

            // Subtle Orthodox liturgical season / feast / fasting indicator.
            Label {
                objectName: "liturgicalSummaryLabel"
                Layout.fillWidth: true
                visible: backend.liturgicalSummary.length > 0
                text: backend.liturgicalSummary
                font.pixelSize: 12
                font.weight: Font.Medium
                color: root.winRoot.goldLeaf
                elide: Text.ElideRight
            }

            Label {
                objectName: "quoteTextLabel"
                Layout.fillWidth: true
                text: qsTr("“%1”").arg(backend.quoteText)
                font.family: root.winRoot.serifFont
                font.pixelSize: 18
                lineHeight: 1.48
                wrapMode: Text.Wrap
                color: theme.foreground
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Label {
                    objectName: "quoteAuthorLabel"
                    Layout.fillWidth: true
                    text: qsTr("— %1").arg(backend.quoteAuthor)
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    color: root.winRoot.textSecondary
                    elide: Text.ElideRight
                }

                Label {
                    Layout.fillWidth: true
                    text: backend.quoteSource
                    font.pixelSize: 11
                    font.italic: true
                    color: root.winRoot.textMuted
                    elide: Text.ElideRight
                }
            }

            // Quiet action links below attribution.
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 16

                Label {
                    text: qsTr("Contemplate icon")
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    color: viewHover.hovered ? root.winRoot.goldLeaf : root.winRoot.textMuted

                    HoverHandler { id: viewHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.contemplateRequested()
                    }
                }

                Label {
                    text: "·"
                    font.pixelSize: 12
                    color: root.winRoot.textMuted
                }

                Label {
                    objectName: "cycleQuoteLink"
                    text: qsTr("Another saying")
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    color: nextHover.hovered ? theme.accent : root.winRoot.textMuted

                    HoverHandler { id: nextHover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: backend.cycleQuote()
                    }
                }

                Item { Layout.fillWidth: true }
            }
        }
    }
}
