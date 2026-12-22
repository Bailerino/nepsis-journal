import QtQuick
import QtQuick.Controls

// A rubric: the small gold heading above a passage.
Label {
    required property var winRoot

    font.pixelSize: winRoot.textCaption
    font.weight: Font.DemiBold
    font.letterSpacing: 1.4
    wrapMode: Text.Wrap
    color: winRoot.goldLeaf
}
