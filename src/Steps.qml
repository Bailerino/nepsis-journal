import QtQuick

// A row of buttons that is one stop for Tab. The arrows go from one to the next.
QtObject {
    id: root
    // The Repeater that makes them. Each has its Press as `press`.
    required property Repeater buttons
    // The one that Tab reaches.
    property int at: 0
    // How many stand side by side, when they are in rows like the days of a month.
    property int across: 1

    // How far a key goes, or 0 when it isn't an arrow by itself.
    function stepOf(event) {
        if (event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.ShiftModifier | Qt.MetaModifier))
            return 0
        const on = Qt.application.layoutDirection === Qt.RightToLeft ? -1 : 1
        switch (event.key) {
        case Qt.Key_Right: return on
        case Qt.Key_Left: return -on
        case Qt.Key_Down: return across
        case Qt.Key_Up: return -across
        }
        return 0
    }

    // Past those that can't be pressed, and no further than the last.
    function go(by) {
        for (let i = at + by; i >= 0 && i < buttons.count; i += by) {
            const next = buttons.itemAt(i)
            if (next && next.visible && next.press.enabled) {
                next.press.forceActiveFocus(Qt.TabFocusReason)
                return
            }
        }
    }
}
