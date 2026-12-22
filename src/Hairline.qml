import QtQuick
import QtQuick.Layouts

// Separates one passage of a page from the next.
Rectangle {
    required property var winRoot
    Layout.fillWidth: true
    implicitHeight: 1
    color: winRoot.borderSubtle
}
