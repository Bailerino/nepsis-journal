import QtQuick

QtObject {
    objectName: "file"
    property string path: ""
    property bool watchChanges: false
    property bool preload: true
    property bool printErrors: true
    property int watched: 0 // how often it was told to look again
    signal fileChanged()

    function reload() {
        ++watched
    }
}
