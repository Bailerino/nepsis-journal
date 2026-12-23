import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Where everything the app didn't write comes from: the books, the calendars,
// the icons and the typeface. Folded until asked for.
ColumnLayout {
    id: root
    required property var winRoot
    property bool unfolded: false

    spacing: winRoot.px(12)

    // One source: its name, which opens its page, and what there is to know.
    component Source: ColumnLayout {
        id: source
        property alias name: title.text
        property alias link: title.link
        property alias details: details.text

        Layout.fillWidth: true
        spacing: root.winRoot.px(2)

        PageLink {
            id: title
            objectName: "source_" + text
            Layout.fillWidth: true
            font.family: root.winRoot.serifFont
            font.pixelSize: root.winRoot.px(16)
        }
        Label {
            id: details
            Layout.fillWidth: true
            visible: text.length > 0
            font.pixelSize: root.winRoot.px(12)
            wrapMode: Text.Wrap
            color: root.winRoot.textMuted
        }
    }

    component Group: Label {
        Layout.fillWidth: true
        Layout.topMargin: root.winRoot.px(10)
        font.pixelSize: root.winRoot.textUi
        wrapMode: Text.Wrap
        color: root.winRoot.textSecondary
    }

    RowLayout {
        Layout.fillWidth: true

        Eyebrow {
            winRoot: root.winRoot
            text: qsTr("SOURCES")
        }
        Item { Layout.fillWidth: true }
        TextLink {
            objectName: "sourcesToggle"
            winRoot: root.winRoot
            byKeyboard: true
            text: root.unfolded ? qsTr("Hide") : qsTr("Show")
            onClicked: root.unfolded = !root.unfolded
        }
    }

    Label {
        Layout.fillWidth: true
        text: qsTr("Every saying, and every reading for the fasts, stands word for word in the old printed book it names. Click that name to see the page itself.")
        font.pixelSize: root.winRoot.textUi
        wrapMode: Text.Wrap
        color: root.winRoot.textMuted
    }

    Loader {
        Layout.fillWidth: true
        active: root.unfolded
        visible: active
        sourceComponent: ColumnLayout {
            objectName: "sourcesList"
            spacing: root.winRoot.px(12)

            Group { text: qsTr("The sayings and the readings for the fasts are quoted from these books, all in the public domain:") }
            Repeater {
                model: backend.quotedBooks
                delegate: Source {
                    required property var modelData
                    name: modelData.author.length > 0
                        ? qsTr("%1 · %2").arg(modelData.author).arg(modelData.title) : modelData.title
                    link: modelData.link
                    // The series says enough to find a volume by.
                    details: qsTr("%1 · %2, %3").arg(modelData.translation)
                        .arg(modelData.series || modelData.published).arg(modelData.year)
                }
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("The Fifty Spiritual Homilies and the homily read at Pascha are given under the names they have been handed down with, St. Macarius the Great and St. John Chrysostom.")
                font.pixelSize: root.winRoot.px(12)
                wrapMode: Text.Wrap
                color: root.winRoot.textMuted
            }

            Group { text: qsTr("The eight thoughts are described in these words, in the public domain:") }
            Source {
                name: qsTr("%1 · %2").arg(backend.thoughtsBook.author).arg(backend.thoughtsBook.title)
                link: backend.thoughtsBook.link
                details: qsTr("%1 · without the notes in brackets").arg(backend.thoughtsBook.translation)
            }

            Group { text: qsTr("The readings are given in these translations, both in the public domain:") }
            Source {
                name: qsTr("King James Version · The New Testament")
                link: "https://ebible.org/eng-kjv/"
                details: qsTr("The standard text of 1769, from eBible.org")
            }
            Source {
                name: qsTr("Sir Lancelot Brenton · The Septuagint Version of the Old Testament")
                link: "https://archive.org/details/septuagintversio1879bren"
                details: qsTr("London: Samuel Bagster and Sons, 1879 · from the Christian Classics Ethereal Library, corrected from the printed book")
            }

            Group { text: qsTr("The fasts, the readings and the saints of the year:") }
            Source {
                name: qsTr("orthocal, by Brian Glass")
                link: "https://github.com/brianglass/orthocal-python"
                details: qsTr("The reckoning behind the fasts and readings of 2000 to 2099 · MIT License")
            }
            Source {
                name: qsTr("Antiochian Orthodox Christian Archdiocese of North America")
                link: "https://www.antiochian.org/liturgicday"
                details: qsTr("The saints' names · checked against its calendars: the readings of 2018 to 2026, the fasts of 2023 to 2026")
            }
            Source {
                name: qsTr("Greek Orthodox Archdiocese of America")
                link: "https://www.goarch.org/chapel/calendar"
                details: qsTr("Checked against its calendars: the readings of 2018 to 2027, the fasts of 2025 to 2035")
            }
            Source {
                name: qsTr("Orthodox Church in America")
                link: "https://www.oca.org/saints/lives"
                details: qsTr("Its list of saints, which the names are checked against")
            }
            Source {
                name: qsTr("Wikipedia · Eastern Orthodox liturgical calendar")
                link: "https://en.wikipedia.org/wiki/Eastern_Orthodox_liturgical_calendar"
                details: qsTr("Its page for each day, for the names the other lists don't have")
            }

            Group { text: qsTr("The name days and memorials:") }
            Source {
                name: "Greek-namedays"
                link: "https://github.com/alexstyl/Greek-namedays"
                details: qsTr("The name days kept in Greece, which those suggested are checked against · Unlicense")
            }
            Source {
                name: "grecal"
                link: "https://github.com/pasiopou/grecal"
                details: qsTr("Another list of them · MIT License")
            }
            Source {
                name: qsTr("Antiochian Archdiocese · Liturgical Instructions")
                link: "https://antiochianprodsa.blob.core.windows.net/liturgicalinstructions/Liturgical%20Instructions%20Spring%202026.pdf"
                details: qsTr("The days on which no memorial service is held")
            }
            Source {
                name: qsTr("Greek Archdiocese · Special Services and Blessings")
                link: "https://www.goarch.org/-/special-services-and-blessings"
                details: qsTr("The same, for its own parishes")
            }

            Group { text: qsTr("The icons, from photographs in the public domain:") }
            Repeater {
                model: {
                    void(translator.language)
                    return backend.iconSources
                }
                delegate: Source {
                    required property var modelData
                    name: modelData.title
                    link: modelData.link
                    details: modelData.provenance
                }
            }

            Group { text: qsTr("The typeface:") }
            Source {
                name: "EB Garamond"
                link: "https://github.com/octaviopardo/EBGaramond12"
                details: qsTr("By Georg Duffner and Octavio Pardo · SIL Open Font License 1.1")
            }

            Group { text: qsTr("The dialog that asks where to save the book:") }
            Source {
                name: "Omacut"
                link: "https://github.com/omacom/omacut"
                details: qsTr("By David Heinemeier Hansson · MIT License")
            }
        }
    }
}
