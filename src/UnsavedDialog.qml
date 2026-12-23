import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Asked when the window is closing and the day can't be saved. Escape and a
// click outside stay, which loses nothing.
Popup {
    id: root
    required property var winRoot
    signal quitAnyway()

    property bool copied: false
    onOpened: copied = false

    anchors.centerIn: Overlay.overlay
    width: Math.min(winRoot.px(460), winRoot.width - winRoot.px(48))
    modal: true
    focus: true
    padding: winRoot.px(28)
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 160; easing.type: Easing.OutCubic } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 120; easing.type: Easing.InCubic } }

    Overlay.modal: Rectangle {
        color: Qt.rgba(0, 0, 0, theme.light ? 0.30 : 0.60)
    }

    background: Rectangle {
        color: theme.background
        border.color: root.winRoot.borderStrong
        border.width: 1
        radius: theme.radius
    }

    contentItem: ColumnLayout {
        spacing: root.winRoot.px(14)
        LayoutMirroring.enabled: root.winRoot.rightToLeft
        LayoutMirroring.childrenInherit: true

        Label {
            Layout.fillWidth: true
            text: qsTr("Your writing isn't saved")
            font.family: root.winRoot.serifFont
            font.pixelSize: root.winRoot.textHeading
            wrapMode: Text.Wrap
            color: theme.foreground
        }
        Label {
            Layout.fillWidth: true
            text: backend.errorMessage.length > 0 ? backend.errorMessage : backend.notice
            visible: text.length > 0
            font.pixelSize: root.winRoot.textUi
            wrapMode: Text.Wrap
            color: root.winRoot.textSecondary
        }
        Label {
            Layout.fillWidth: true
            text: qsTr("If you quit now, what you wrote since the last save is lost. You can copy it first and paste it somewhere safe.")
            font.family: root.winRoot.serifFont
            font.pixelSize: root.winRoot.textWriting
            wrapMode: Text.Wrap
            color: theme.foreground
        }
        Flow {
            Layout.fillWidth: true
            Layout.topMargin: root.winRoot.px(6)
            spacing: root.winRoot.px(8)

            Pill {
                objectName: "stayOpen"
                winRoot: root.winRoot
                label: qsTr("Stay here")
                active: true
                onClicked: root.close()
            }
            Pill {
                winRoot: root.winRoot
                label: root.copied ? qsTr("Copied") : qsTr("Copy my writing")
                active: false
                onClicked: root.copied = backend.copyWriting()
            }
            Pill {
                objectName: "quitAnyway"
                winRoot: root.winRoot
                label: qsTr("Quit without saving")
                active: false
                onClicked: root.quitAnyway()
            }
        }
    }
}
