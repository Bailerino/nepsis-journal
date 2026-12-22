import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The day's icon, with the whole window to itself. A click anywhere or
// Escape returns to the page; Space shows the next icon.
Popup {
    id: root
    required property var winRoot

    parent: Overlay.overlay
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    margins: 0
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape

    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 260; easing.type: Easing.OutCubic } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 180; easing.type: Easing.InCubic } }

    Overlay.modal: Item {}
    background: Rectangle { color: theme.background }

    contentItem: Item {
        focus: true
        LayoutMirroring.enabled: root.winRoot.rightToLeft
        LayoutMirroring.childrenInherit: true
        Keys.onSpacePressed: backend.cycleIcon()

        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: root.winRoot.px(20)
            spacing: root.winRoot.px(14)

            Item {
                id: space
                Layout.fillWidth: true
                Layout.fillHeight: true

                Image {
                    id: icon
                    objectName: "contemplatedIcon"
                    // A small scan is shown smaller rather than stretched
                    // until it blurs.
                    readonly property real fit: Math.min(space.width / implicitWidth, space.height / implicitHeight, 1.6)
                    anchors.centerIn: parent
                    width: implicitWidth > 0 ? Math.floor(implicitWidth * fit) : 0
                    height: implicitHeight > 0 ? Math.floor(implicitHeight * fit) : 0
                    source: backend.iconPath
                    asynchronous: false
                    mipmap: true
                    smooth: true
                }

                Rectangle {
                    anchors.fill: icon
                    anchors.margins: -root.winRoot.px(5)
                    color: "transparent"
                    border.color: Qt.alpha(root.winRoot.goldLeaf, 0.6)
                    border.width: 1
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: root.winRoot.px(4)
                spacing: root.winRoot.px(16)

                TextLink {
                    id: nextLink
                    objectName: "nextIconLink"
                    Layout.preferredWidth: Math.max(implicitWidth, closeLink.implicitWidth)
                    winRoot: root.winRoot
                    text: qsTr("Next icon")
                    onClicked: backend.cycleIcon()
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: {
                            void(translator.language)
                            return backend.iconTitle
                        }
                        font.family: root.winRoot.serifFont
                        font.pixelSize: root.winRoot.textHeading
                        wrapMode: Text.Wrap
                        color: theme.foreground
                    }
                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: {
                            void(translator.language)
                            return backend.iconProvenance
                        }
                        font.pixelSize: root.winRoot.px(12)
                        wrapMode: Text.Wrap
                        color: root.winRoot.textMuted
                    }
                }

                TextLink {
                    id: closeLink
                    objectName: "closeLightboxButton"
                    Layout.preferredWidth: Math.max(implicitWidth, nextLink.implicitWidth)
                    horizontalAlignment: Text.AlignRight
                    winRoot: root.winRoot
                    text: qsTr("Close")
                    onClicked: root.close()
                }
            }
        }
    }
}
