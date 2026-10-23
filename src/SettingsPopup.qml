import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The diary's name, its temperature unit, and the Corbel project it links to.
Popup {
    id: settings
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - 80 : 520, 520)
    modal: true
    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.62) }
    padding: 24
    background: Rectangle { color: win.panel; radius: theme.radius; border.color: win.line }
    onOpened: { win.settle(); nameField.text = backend.projectName; nameField.forceActiveFocus(); nameField.selectAll() }
    onClosed: { backend.renameProject(nameField.text); win.settle() }

    contentItem: ColumnLayout {
        spacing: 14
        Label { text: qsTr("Diary"); font.pixelSize: 18; font.weight: Font.DemiBold }
        TextField {
            id: nameField
            Layout.fillWidth: true
            placeholderText: qsTr("Project name")
            onAccepted: settings.close()
        }
        RowLayout {
            Layout.fillWidth: true
            Label { Layout.fillWidth: true; text: qsTr("Temperatures in") }
            Button { text: "°C"; checkable: true; checked: !backend.imperial; onClicked: backend.imperial = false }
            Button { text: "°F"; checkable: true; checked: backend.imperial; onClicked: backend.imperial = true }
        }
        Label { text: qsTr("Corbel punch list"); font.weight: Font.DemiBold }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.WrapAnywhere
            color: win.muted
            text: backend.corbelPath === "" ? qsTr("None linked") : backend.corbelPath
        }
        RowLayout {
            Button { text: backend.corbelPath === "" ? qsTr("Link a Corbel project") : qsTr("Change"); onClicked: { settings.close(); backend.chooseCorbel() } }
            Button { flat: true; visible: backend.corbelPath !== ""; text: qsTr("Unlink"); onClicked: backend.clearCorbel() }
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.WrapAnywhere
            color: win.muted
            font.pixelSize: 12
            text: backend.projectPath
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            Button { flat: true; text: qsTr("Open another diary"); onClicked: { settings.close(); backend.openProject() } }
            Button { text: qsTr("Done"); highlighted: true; onClicked: settings.close() }
        }
    }
}
