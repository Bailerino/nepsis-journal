import QtQuick

// Words to be read, and to be copied from. They never take the keyboard: on a page
// that is read, Space and the arrows turn it.
TextEdit {
    id: root
    required property var winRoot

    readOnly: true
    selectByMouse: true
    activeFocusOnPress: false
    textFormat: TextEdit.RichText
    wrapMode: TextEdit.Wrap
    font.family: winRoot.serifFont
    font.pixelSize: winRoot.px(19)
    color: theme.foreground
    selectionColor: theme.accent
    selectedTextColor: theme.accentForeground

    HoverHandler { cursorShape: root.hoveredLink.length > 0 ? Qt.PointingHandCursor : Qt.IBeamCursor }

    Shortcut {
        sequences: [StandardKey.Copy]
        enabled: root.visible && root.selectedText.length > 0
        onActivated: root.copy()
    }
}
