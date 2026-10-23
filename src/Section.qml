import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One part of the day's entry: a title, a few actions on the right, and
// what it holds below.
Rectangle {
    id: section
    property string title
    property string summary
    default property alias content: body.data
    property alias actions: actionRow.data

    Layout.fillWidth: true
    implicitHeight: column.implicitHeight + 32
    color: win.panel
    radius: theme.radius
    border.color: win.line

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 16
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            spacing: 10
            Label {
                text: section.title
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Label {
                Layout.fillWidth: true
                text: section.summary
                color: win.muted
                elide: Text.ElideRight
            }
            RowLayout { id: actionRow; spacing: 4 }
        }
        ColumnLayout {
            id: body
            Layout.fillWidth: true
            spacing: 6
        }
    }
}
