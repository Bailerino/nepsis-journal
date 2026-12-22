import QtQuick

// The name of a source, which opens its page in the browser.
LinkWords {
    property string link: ""
    readonly property string site: link.replace(/^https?:\/\/(www\.)?/, "").split("/")[0]

    opens: link.length > 0
    hint: qsTr("Open its page on %1").arg(site)
    onOpened: Qt.openUrlExternally(link)
}
