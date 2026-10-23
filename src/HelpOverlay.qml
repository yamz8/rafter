import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Every shortcut, shown with ?.
Rectangle {
    id: overlay
    color: Qt.rgba(0, 0, 0, 0.72)

    readonly property var shortcuts: [
        ["Space", qsTr("Write the work done")],
        ["← →  H L", qsTr("Previous or next day")],
        ["[  ]", qsTr("A week back or ahead")],
        ["PgUp PgDn", qsTr("A month back or ahead")],
        ["T", qsTr("Today")],
        ["1 – 8", qsTr("Set the weather")],
        ["C", qsTr("Add a crew")],
        ["Shift + C", qsTr("Same crew as the last day")],
        ["D", qsTr("Add a delay")],
        ["V", qsTr("Add a visitor")],
        ["P", qsTr("Add photos")],
        ["I", qsTr("Link punch items")],
        ["/  Ctrl + F", qsTr("Search every day")],
        ["Esc", qsTr("Stop editing, then close search")],
        ["Ctrl + E", qsTr("Export the daily report")],
        ["Ctrl + Shift + E", qsTr("Export the weekly report")],
        ["Ctrl + N", qsTr("New diary")],
        ["Ctrl + O", qsTr("Open diary")],
        ["Ctrl + ,", qsTr("Diary settings")],
        ["Ctrl + Z", qsTr("Undo")],
        ["Ctrl + Shift + Z", qsTr("Redo")],
        ["?", qsTr("Show or hide this help")],
        ["Q", qsTr("Quit")],
    ]

    MouseArea { anchors.fill: parent; onClicked: win.helpVisible = false }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 580)
        height: Math.min(parent.height - 48, content.implicitHeight + 48)
        color: win.panel
        radius: theme.radius
        border.color: win.line

        ColumnLayout {
            id: content
            anchors.fill: parent
            anchors.margins: 24
            spacing: 14
            Label {
                text: qsTr("Keyboard shortcuts")
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }
            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 24
                rowSpacing: 6
                Repeater {
                    model: overlay.shortcuts.length * 2
                    delegate: Label {
                        required property int index
                        readonly property var entry: overlay.shortcuts[Math.floor(index / 2)]
                        Layout.fillWidth: index % 2 === 1
                        text: entry[index % 2]
                        color: index % 2 === 0 ? theme.accent : Material.foreground
                        font.family: index % 2 === 0 ? "monospace" : Qt.application.font.family
                        wrapMode: Text.Wrap
                    }
                }
            }
            Label {
                Layout.fillWidth: true
                color: win.muted
                wrapMode: Text.Wrap
                text: qsTr("Everything is saved as you write it.")
            }
        }
    }
}
