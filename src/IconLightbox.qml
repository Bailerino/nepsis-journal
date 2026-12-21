import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: root
    required property var winRoot

    anchors.centerIn: Overlay.overlay
    modal: true
    focus: true
    padding: 26
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.modal: Rectangle {
        color: theme.light ? Qt.rgba(0, 0, 0, 0.38) : Qt.rgba(0, 0, 0, 0.76)
    }

    background: Rectangle {
        color: theme.background
        border.color: Qt.alpha(root.winRoot.goldLeaf, 0.55)
        border.width: 1
        radius: theme.radius
    }

    ColumnLayout {
        implicitWidth: Math.min(root.winRoot.width - 120, 520)
        spacing: 16
        LayoutMirroring.enabled: root.winRoot.rightToLeft
        LayoutMirroring.childrenInherit: true

        // Full historical icon displayed cleanly inside a kovcheg gold border.
        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 320
            Layout.preferredHeight: 396
            color: theme.background
            border.color: Qt.alpha(root.winRoot.goldLeaf, 0.65)
            border.width: 1
            radius: Math.min(4, theme.radius)

            Rectangle {
                anchors.fill: parent
                anchors.margins: 6
                color: theme.background
                border.color: Qt.alpha(root.winRoot.goldLeaf, 0.30)
                border.width: 1

                Image {
                    anchors.fill: parent
                    anchors.margins: 4
                    source: backend.iconPath
                    fillMode: Image.PreserveAspectFit
                    asynchronous: false
                    mipmap: true
                    smooth: true
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: backend.iconTitle
                font.family: root.winRoot.serifFont
                font.pixelSize: 20
                font.weight: Font.Medium
                color: theme.foreground
            }

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: backend.iconProvenance
                font.pixelSize: 12
                color: root.winRoot.goldLeaf
            }
        }

        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: qsTr("“%1” — %2").arg(backend.quoteText).arg(backend.quoteAuthor)
            font.family: root.winRoot.serifFont
            font.pixelSize: 14
            font.italic: true
            lineHeight: 1.45
            color: root.winRoot.textSecondary
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 12

            Rectangle {
                Layout.preferredWidth: nextLabel.implicitWidth + 28
                Layout.preferredHeight: 36
                radius: theme.radius
                color: nextHover.hovered ? root.winRoot.goldSoft : "transparent"
                border.color: Qt.alpha(root.winRoot.goldLeaf, 0.50)
                border.width: 1

                Label {
                    id: nextLabel
                    anchors.centerIn: parent
                    text: qsTr("Next icon")
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    color: root.winRoot.goldLeaf
                }

                HoverHandler { id: nextHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: backend.cycleIcon()
                }
            }

            Item { Layout.fillWidth: true }

            Rectangle {
                objectName: "closeLightboxButton"
                Layout.preferredWidth: closeLabel.implicitWidth + 32
                Layout.preferredHeight: 36
                radius: theme.radius
                color: closeHover.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent

                Label {
                    id: closeLabel
                    anchors.centerIn: parent
                    text: qsTr("Close")
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    color: theme.accentForeground
                }

                HoverHandler { id: closeHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.close()
                }
            }
        }
    }
}
