import QtQuick

Item {
    property QtObject bar: null
    property string moduleName: ""
    property var settings: ({})
    readonly property bool vertical: bar ? bar.vertical : false

    function setting(name, fallback) {
        const value = settings ? settings[name] : undefined
        return value === undefined || value === null ? fallback : value
    }
}
