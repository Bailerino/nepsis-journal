import QtQuick

// A test runs it, with ended() or, for a program that isn't there, neverBegan().
QtObject {
    objectName: "process"
    property var command: []
    property bool running: false
    property StdioCollector stdout: null
    signal exited(int exitCode, int exitStatus)

    function ended(exitCode, printed) {
        running = true
        stdout.text = printed
        stdout.streamFinished()
        exited(exitCode, 0)
        running = false
    }
    function neverBegan() {
        running = true
        running = false
    }
}
