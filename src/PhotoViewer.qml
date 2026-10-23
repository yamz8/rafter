import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One of the day's photos, large, with its caption to write.
Popup {
    id: viewer
    property int index: 0
    readonly property var photo: visible && index < backend.photos.count ? backend.photos.get(index) : ({})

    function show(i) { index = i; open() }
    function move(delta) {
        caption.commit()
        index = Math.max(0, Math.min(backend.photos.count - 1, index + delta))
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: parent ? parent.width - 80 : 800
    height: parent ? parent.height - 80 : 600
    modal: true
    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.62) }
    padding: 0
    background: Rectangle { color: "#0b0b0d"; radius: theme.radius }
    onClosed: { caption.commit(); win.settle() }

    // A photo deleted from here closes the viewer when it was the last one.
    Connections {
        target: backend.photos
        function onCountChanged() {
            if (backend.photos.count === 0) viewer.close()
            else viewer.index = Math.min(viewer.index, backend.photos.count - 1)
        }
    }

    contentItem: ColumnLayout {
        spacing: 0
        Image {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 12
            fillMode: Image.PreserveAspectFit
            source: viewer.photo.id ? "image://photo/" + backend.generation + "/" + viewer.photo.id : ""
            MouseArea { anchors.fill: parent; onClicked: viewer.close() }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 12
            spacing: 10
            ToolButton { text: "‹"; font.pixelSize: 20; enabled: viewer.index > 0; onClicked: viewer.move(-1) }
            Label {
                text: (viewer.index + 1).toLocaleString(Qt.locale(), 'f', 0) + " / "
                      + backend.photos.count.toLocaleString(Qt.locale(), 'f', 0)
            }
            ToolButton { text: "›"; font.pixelSize: 20; enabled: viewer.index < backend.photos.count - 1; onClicked: viewer.move(1) }
            Label {
                text: [win.time(viewer.photo.taken), viewer.photo.name].filter(s => s).join(" · ")
                color: win.muted
                elide: Text.ElideMiddle
                Layout.maximumWidth: 260
            }
            TextField {
                id: caption
                Layout.fillWidth: true
                placeholderText: qsTr("Caption")
                property int photoId: viewer.photo.id ?? 0
                onPhotoIdChanged: text = viewer.photo.caption ?? ""
                function commit() {
                    if (photoId && text.trim() !== (viewer.photo.caption ?? "")) backend.setPhotoCaption(photoId, text)
                }
                onAccepted: { commit(); win.settle() }
            }
            Button {
                text: qsTr("Delete")
                flat: true
                Material.foreground: theme.open
                onClicked: backend.removePhoto(viewer.photo.id)
            }
            ToolButton { text: "×"; font.pixelSize: 18; onClicked: viewer.close() }
        }
    }

    Shortcut { sequences: ["Right", "L"]; enabled: viewer.visible && !win.typing; onActivated: viewer.move(1) }
    Shortcut { sequences: ["Left", "H"]; enabled: viewer.visible && !win.typing; onActivated: viewer.move(-1) }
    Shortcut { sequences: [StandardKey.Delete]; enabled: viewer.visible && !win.typing; onActivated: backend.removePhoto(viewer.photo.id) }
    Shortcut { sequence: "Return"; enabled: viewer.visible && !win.typing; onActivated: caption.forceActiveFocus() }
}
