import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The day being looked at, every part of its entry in one column. Each
// field is saved as soon as it's done being edited, and a day springs into
// being with the first thing written about it.
Flickable {
    id: view
    clip: true
    contentWidth: width
    contentHeight: content.implicitHeight + 64
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    readonly property var entry: backend.entry
    readonly property bool isToday: backend.day.getTime() === backend.today.getTime()

    function focusWork() { workArea.forceActiveFocus(); workArea.cursorPosition = workArea.length }
    function relativeDay() {
        translator.language
        const days = Math.round((backend.day - backend.today) / 86400000)
        if (days === 0) return qsTr("Today")
        if (days === -1) return qsTr("Yesterday")
        if (days === 1) return qsTr("Tomorrow")
        return days < 0 ? qsTr("%n days ago", "", -days) : qsTr("in %n days", "", days)
    }
    // Back to the top whenever another day comes up.
    Connections {
        target: backend
        function onDayChanged() { view.contentY = 0 }
    }

    ColumnLayout {
        id: content
        width: Math.min(view.width - 48, 920)
        x: (view.width - width) / 2
        y: 24
        spacing: 14

        // The day.
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Label {
                Layout.fillWidth: true
                text: { translator.language; return backend.day.toLocaleDateString(Qt.locale(), Locale.LongFormat) }
                font.pixelSize: 28
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                color: win.muted
                text: {
                    translator.language
                    const updated = view.entry.updated
                    const state = view.entry.exists && updated && !isNaN(updated)
                                  ? qsTr("Last edited %1").arg(updated.toLocaleString(Qt.locale(), Locale.ShortFormat))
                                  : backend.photos.count ? qsTr("Photos only") : qsTr("Nothing written yet")
                    return view.relativeDay() + " · " + state
                }
            }
        }

        Section {
            title: qsTr("Weather")
            summary: view.entry.weather >= 0 ? win.weatherName(view.entry.weather) : ""

            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: 8
                    delegate: ToolButton {
                        required property int index
                        readonly property bool current: view.entry.weather === index
                        Layout.preferredWidth: 46
                        Layout.preferredHeight: 46
                        focusPolicy: Qt.NoFocus
                        icon.source: "image://weather/" + index + "/ffffff"
                        icon.width: 26
                        icon.height: 26
                        icon.color: current ? theme.accentForeground : Material.foreground
                        ToolTip.visible: hovered
                        ToolTip.delay: 400
                        ToolTip.text: win.weatherName(index) + "  (" + (index + 1) + ")"
                        background: Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: parent.current ? theme.accent : parent.hovered ? "#24242a" : "transparent"
                        }
                        // Picking the sky that is already chosen clears it.
                        onClicked: backend.setField("weather", current ? -1 : index)
                    }
                }
                Item { Layout.fillWidth: true }
                SuggestField {
                    Layout.preferredWidth: 96
                    placeholderText: qsTr("High %1").arg(backend.unit)
                    horizontalAlignment: TextInput.AlignRight
                    value: win.formatNumber(view.entry.high)
                    onCommitted: (text) => backend.setField("high", text)
                }
                SuggestField {
                    Layout.preferredWidth: 96
                    placeholderText: qsTr("Low %1").arg(backend.unit)
                    horizontalAlignment: TextInput.AlignRight
                    value: win.formatNumber(view.entry.low)
                    onCommitted: (text) => backend.setField("low", text)
                }
            }
            SuggestField {
                Layout.fillWidth: true
                placeholderText: qsTr("Notes on the weather, e.g. showers until noon")
                value: view.entry.weatherNote ?? ""
                onCommitted: (text) => backend.setField("weatherNote", text)
            }
        }

        Section {
            title: qsTr("Crew on site")
            summary: backend.crew.count
                     ? qsTr("%n workers", "", view.entry.workers ?? 0) + " · "
                       + qsTr("%1 worker-hours").arg(win.formatNumber(view.entry.crewHours))
                     : ""
            actions: [
                Button {
                    flat: true
                    visible: !isNaN(backend.previousCrewDay)
                    text: { translator.language; return qsTr("Same as %1").arg(win.shortDate(backend.previousCrewDay)) }
                    onClicked: backend.copyCrew()
                },
                Button { flat: true; text: qsTr("Add crew"); onClicked: backend.addRow("crew") }
            ]
            RowList {
                Layout.fillWidth: true
                model: backend.crew
                kind: "crew"
                emptyText: qsTr("Who was on site? Add a crew for each trade or company.")
                columns: [
                    { field: "trade", label: qsTr("Trade"), stretch: 3, suggestions: backend.trades },
                    { field: "company", label: qsTr("Company"), stretch: 3, suggestions: backend.companies },
                    { field: "workers", label: qsTr("Workers"), stretch: 1, number: true },
                    { field: "hours", label: qsTr("Hours"), stretch: 1, number: true },
                ]
            }
        }

        Section {
            title: qsTr("Work done")
            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(140, Math.min(360, workArea.implicitHeight))
                TextArea {
                    id: workArea
                    property string value: view.entry.work ?? ""
                    placeholderText: qsTr("What got done today, where, and by whom")
                    wrapMode: TextEdit.Wrap
                    Component.onCompleted: text = value
                    onValueChanged: if (!activeFocus) text = value
                    onActiveFocusChanged: if (!activeFocus && text !== value) backend.setField("work", text)
                }
            }
        }

        Section {
            title: qsTr("Delays")
            summary: backend.delays.count
                     ? qsTr("%1 h lost").arg(win.formatNumber(view.entry.delayHours)) : ""
            actions: Button { flat: true; text: qsTr("Add delay"); onClicked: backend.addRow("delays") }
            RowList {
                Layout.fillWidth: true
                model: backend.delays
                kind: "delays"
                emptyText: qsTr("No delays.")
                columns: [
                    { field: "cause", label: qsTr("Cause"), stretch: 3, suggestions: backend.causes },
                    { field: "hours", label: qsTr("Hours lost"), stretch: 2, number: true },
                    { field: "description", label: qsTr("What happened"), stretch: 8 },
                ]
            }
        }

        Section {
            title: qsTr("Visitors")
            actions: Button { flat: true; text: qsTr("Add visitor"); onClicked: backend.addRow("visitors") }
            RowList {
                Layout.fillWidth: true
                model: backend.visitors
                kind: "visitors"
                emptyText: qsTr("No visitors.")
                columns: [
                    { field: "name", label: qsTr("Name"), stretch: 2 },
                    { field: "company", label: qsTr("Company"), stretch: 2, suggestions: backend.companies },
                    { field: "purpose", label: qsTr("Purpose"), stretch: 3 },
                ]
            }
        }

        Section {
            title: qsTr("Punch items")
            summary: backend.corbelName
            actions: [
                Button {
                    flat: true
                    visible: backend.corbelPath !== "" && backend.corbelInstalled
                    text: qsTr("Open Corbel")
                    onClicked: backend.openCorbel()
                },
                Button {
                    flat: true
                    text: backend.corbelPath === "" ? qsTr("Link a Corbel project") : qsTr("Link items")
                    onClicked: backend.corbelPath === "" ? backend.chooseCorbel() : punchPicker.open()
                }
            ]
            Label {
                Layout.fillWidth: true
                visible: backend.corbelError !== ""
                text: backend.corbelError
                color: theme.open
                wrapMode: Text.Wrap
            }
            Repeater {
                model: backend.links
                delegate: RowLayout {
                    required property var model
                    Layout.fillWidth: true
                    spacing: 10
                    Rectangle {
                        width: 10; height: 10; radius: 5
                        color: win.statusColor(model.status)
                    }
                    Label {
                        text: "#" + model.number
                        font.weight: Font.DemiBold
                    }
                    Label {
                        Layout.fillWidth: true
                        text: model.title || qsTr("Untitled")
                        elide: Text.ElideRight
                    }
                    Label {
                        text: model.missing ? qsTr("No longer in Corbel")
                                            : [model.trade, model.floor, win.statusName(model.status)].filter(s => s).join(" · ")
                        color: model.missing ? theme.open : win.muted
                    }
                    ToolButton {
                        text: "×"
                        font.pixelSize: 18
                        focusPolicy: Qt.NoFocus
                        onClicked: backend.unlinkPunch(model.number)
                    }
                }
            }
            Label {
                visible: backend.links.count === 0
                color: win.muted
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                text: backend.corbelPath === ""
                      ? qsTr("Link the project's Corbel punch list to note which items were worked on.")
                      : qsTr("No punch items linked to this day.")
            }
        }

        Section {
            id: photoSection
            title: qsTr("Photos")
            summary: backend.photos.count ? qsTr("%n photos", "", backend.photos.count) : ""
            actions: Button { flat: true; text: qsTr("Add photos"); onClicked: backend.addPhotos() }

            Flow {
                Layout.fillWidth: true
                spacing: 8
                Repeater {
                    model: backend.photos
                    delegate: Rectangle {
                        id: tile
                        required property var model
                        required property int index
                        width: 208
                        height: 168
                        radius: Math.min(4, theme.radius)
                        color: "#0b0b0d"
                        clip: true
                        Image {
                            anchors.fill: parent
                            fillMode: Image.PreserveAspectCrop
                            source: "image://photo/" + backend.generation + "/" + tile.model.rowId
                            sourceSize: Qt.size(416, 336)
                        }
                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 30
                            color: Qt.rgba(0, 0, 0, 0.6)
                            Label {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                                font.pixelSize: 12
                                text: [win.time(tile.model.taken), tile.model.caption].filter(s => s).join(" · ")
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: photoViewer.show(tile.index)
                        }
                    }
                }
            }
            Label {
                visible: backend.photos.count === 0
                color: win.muted
                text: qsTr("Drop photos here, or press P. Each goes to the day it was taken.")
            }
        }
    }
}
