import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The weekly copies in backups/, and the way back to one of them.
ColumnLayout {
    id: root
    required property var winRoot

    // The copy the user is being asked about, if any.
    property string asking: ""
    readonly property var copies: backend.backups.copies

    // The folder may have changed since the page was last shown.
    function look() {
        asking = ""
        if (visible)
            backend.backups.refresh()
    }
    Component.onCompleted: look()
    onVisibleChanged: look()

    spacing: winRoot.px(12)

    function dayOf(copy) { return root.winRoot.formatLongDate(copy.date) }

    RowLayout {
        Layout.fillWidth: true

        Eyebrow {
            winRoot: root.winRoot
            text: qsTr("BACKUPS")
        }
        Item { Layout.fillWidth: true }
        TextLink {
            objectName: "backUpNow"
            winRoot: root.winRoot
            enabled: !backend.backups.busy
            byKeyboard: true
            text: qsTr("Back up now")
            onClicked: backend.backUpNow()
        }
    }

    Label {
        Layout.fillWidth: true
        text: qsTr("Every week your journal is copied to the backups folder beside it, and the last eight copies are kept. They guard against mistakes, not a failed disk, so keep a copy somewhere else too. Confession notes are never copied.")
        font.pixelSize: root.winRoot.textUi
        wrapMode: Text.Wrap
        color: root.winRoot.textMuted
    }

    Repeater {
        model: root.copies

        delegate: ColumnLayout {
            id: copy
            required property var modelData
            required property int index
            Layout.fillWidth: true
            spacing: root.winRoot.px(8)

            RowLayout {
                Layout.fillWidth: true
                spacing: root.winRoot.px(12)

                Label {
                    text: root.dayOf(copy.modelData)
                    font.family: root.winRoot.serifFont
                    font.pixelSize: root.winRoot.px(16)
                    color: theme.foreground
                }
                Label {
                    Layout.fillWidth: true
                    text: {
                        const time = copy.modelData.made.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
                        const days = qsTr("%Ln days", "", copy.modelData.days)
                        return copy.modelData.beforeRestore
                            ? qsTr("%1 · %2 · before an earlier copy was put back").arg(time).arg(days)
                            : qsTr("%1 · %2").arg(time).arg(days)
                    }
                    font.pixelSize: root.winRoot.px(12)
                    elide: Text.ElideRight
                    color: root.winRoot.textMuted
                }
                TextLink {
                    objectName: "putBack_" + copy.index
                    winRoot: root.winRoot
                    enabled: !backend.backups.busy
                    byKeyboard: true
                    text: qsTr("Put back")
                    onClicked: root.asking = root.asking === copy.modelData.name ? "" : copy.modelData.name
                }
            }

            // Asked in place, before anything is written over.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.bottomMargin: root.winRoot.px(10)
                visible: root.asking === copy.modelData.name
                spacing: root.winRoot.px(10)

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Put your journal back as it was on %1? Days you have written since are kept, and today's journal is copied first, so you can undo this too.").arg(root.dayOf(copy.modelData))
                    font.family: root.winRoot.serifFont
                    font.pixelSize: root.winRoot.textWriting
                    wrapMode: Text.Wrap
                    color: theme.foreground
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: root.winRoot.px(16)

                    Item { Layout.fillWidth: true }
                    TextLink {
                        winRoot: root.winRoot
                        byKeyboard: true
                        text: qsTr("Cancel")
                        onClicked: root.asking = ""
                    }
                    Pill {
                        objectName: "confirmPutBack_" + copy.index
                        winRoot: root.winRoot
                        label: qsTr("Put it back")
                        active: true
                        onClicked: {
                            root.asking = ""
                            backend.restoreBackup(copy.modelData.name)
                        }
                    }
                }
            }
        }
    }

    Label {
        objectName: "backupOutcome"
        Layout.fillWidth: true
        visible: text.length > 0
        text: {
            const lines = []
            switch (backend.backups.outcome) {
            case "made": lines.push(qsTr("A copy was made.")); break
            case "unchanged":
                lines.push(root.copies.length > 0 ? qsTr("Nothing has changed since the newest copy.")
                                                  : qsTr("There is nothing to copy yet."))
                break
            case "restored": lines.push(qsTr("Your journal was put back.")); break
            case "failed": lines.push(qsTr("That didn't work: %1").arg(backend.backups.problem)); break
            }
            if (backend.backups.leftOut.length > 0)
                lines.push(qsTr("Left out, because they can't be read: %1").arg(backend.backups.leftOut.join(", ")))
            return lines.join("\n")
        }
        font.pixelSize: root.winRoot.textUi
        wrapMode: Text.Wrap
        color: backend.backups.outcome === "failed" ? (theme.colors.red || "#d05050") : root.winRoot.textSecondary
    }
}
