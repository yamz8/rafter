import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The Corbel punch list, to tick off which items the day was about.
Popup {
    id: picker
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - 80 : 640, 640)
    height: Math.min(parent ? parent.height - 80 : 600, 620)
    modal: true
    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.62) }
    padding: 20
    background: Rectangle { color: win.panel; radius: theme.radius; border.color: win.line }

    readonly property var items: {
        const typed = filter.text.trim().toLowerCase()
        return backend.punchItems.filter(item => typed === ""
            || ("#" + item.number + " " + item.title + " " + item.trade + " " + item.assignee + " " + item.floor)
                .toLowerCase().indexOf(typed) >= 0)
    }

    onOpened: { win.settle(); filter.text = ""; filter.forceActiveFocus() }
    onClosed: win.settle()

    contentItem: ColumnLayout {
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: qsTr("Punch items in %1").arg(backend.corbelName)
                font.pixelSize: 18
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Button { flat: true; text: qsTr("Change project"); onClicked: { picker.close(); backend.chooseCorbel() } }
        }
        TextField {
            id: filter
            Layout.fillWidth: true
            placeholderText: qsTr("Filter by number, title, trade, or floor")
            Keys.onDownPressed: list.forceActiveFocus()
            onAccepted: if (picker.items.length === 1) backend.linkPunch(picker.items[0].number)
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: picker.items
            keyNavigationEnabled: true
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: row
                required property var modelData
                width: list.width
                highlighted: ListView.isCurrentItem && list.activeFocus
                function toggle() {
                    modelData.linked ? backend.unlinkPunch(modelData.number) : backend.linkPunch(modelData.number)
                }
                onClicked: toggle()
                Keys.onSpacePressed: toggle()
                Keys.onReturnPressed: toggle()
                contentItem: RowLayout {
                    spacing: 10
                    CheckBox {
                        checked: row.modelData.linked
                        focusPolicy: Qt.NoFocus
                        onClicked: row.toggle()
                    }
                    Rectangle {
                        width: 10; height: 10; radius: 5
                        color: win.statusColor(row.modelData.status)
                    }
                    Label { text: "#" + row.modelData.number; font.weight: Font.DemiBold }
                    Label {
                        Layout.fillWidth: true
                        text: row.modelData.title || qsTr("Untitled")
                        elide: Text.ElideRight
                    }
                    Label {
                        text: [row.modelData.trade, row.modelData.floor].filter(s => s).join(" · ")
                        color: win.muted
                        elide: Text.ElideRight
                        Layout.maximumWidth: 220
                    }
                }
            }
            Label {
                anchors.centerIn: parent
                visible: list.count === 0
                color: win.muted
                text: backend.corbelError !== "" ? backend.corbelError
                      : backend.punchItems.length ? qsTr("Nothing matches.") : qsTr("The punch list is empty.")
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                color: win.muted
                text: qsTr("%n linked to this day", "", backend.links.count)
            }
            Button { text: qsTr("Done"); highlighted: true; onClicked: picker.close() }
        }
    }
}
