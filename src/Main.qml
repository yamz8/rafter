import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1320
    height: 880
    minimumWidth: 940
    minimumHeight: 580
    visible: true
    title: backend.isOpen ? backend.projectName + " — Rafter" : "Rafter"
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    // A field still being typed in is saved before the window goes.
    onClosing: settle()

    readonly property color panel: "#16161a"
    readonly property color line: "#2a2a31"
    readonly property color muted: "#9a9aa3"
    property bool helpVisible: false
    // Single-key shortcuts stand aside while a text field has the keyboard.
    readonly property bool typing: activeFocusItem !== null && activeFocusItem.hasOwnProperty("cursorPosition")
    readonly property bool ready: backend.isOpen && !anyPopup
    readonly property bool anyPopup: punchPicker.visible || photoViewer.visible || settings.visible

    function weatherName(index) {
        return [qsTr("Clear"), qsTr("Partly cloudy"), qsTr("Overcast"), qsTr("Rain"), qsTr("Storm"),
                qsTr("Snow"), qsTr("Fog"), qsTr("Wind")][index] ?? ""
    }
    function statusColor(status) { return [theme.open, theme.progress, theme.done][Math.max(0, Math.min(2, status))] }
    function statusName(status) {
        return [qsTr("Open"), qsTr("In progress"), qsTr("Done")][Math.max(0, Math.min(2, status))]
    }
    function formatNumber(value) {
        translator.language
        if (value === undefined || value === null || isNaN(value)) return ""
        return Number(value).toLocaleString(Qt.locale(), 'f', Math.round(value * 10) % 10 ? 1 : 0)
    }
    function shortDate(date) {
        translator.language
        return date && !isNaN(date) ? date.toLocaleDateString(Qt.locale(), Locale.ShortFormat) : ""
    }
    function time(date) {
        translator.language
        return date && !isNaN(date) ? date.toLocaleTimeString(Qt.locale(), Locale.ShortFormat) : ""
    }
    function escapeHtml(text) {
        return String(text).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
    }
    // Every move to another day goes through here: taking the keyboard
    // away from a field first saves what was typed in it to the day it was
    // typed for.
    function settle() { keySink.forceActiveFocus() }
    function goTo(date) {
        settle()
        backend.day = date
    }
    function step(days) { settle(); backend.stepDay(days) }
    function stepMonth(delta) {
        const d = backend.day
        const target = new Date(d.getFullYear(), d.getMonth() + delta, 1)
        const last = new Date(target.getFullYear(), target.getMonth() + 1, 0).getDate()
        goTo(new Date(target.getFullYear(), target.getMonth(), Math.min(d.getDate(), last)))
    }
    function exportDay() { settle(); backend.exportDay() }
    function exportWeek() { settle(); backend.exportWeek() }

    Shortcut { sequences: ["?", "Shift+?"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !win.typing && !win.anyPopup; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; enabled: !win.typing && win.ready; onActivated: entryView.focusWork() }
    Shortcut { sequences: ["Left", "H"]; context: Qt.ApplicationShortcut; enabled: !win.typing && win.ready; onActivated: win.step(-1) }
    Shortcut { sequences: ["Right", "L"]; context: Qt.ApplicationShortcut; enabled: !win.typing && win.ready; onActivated: win.step(1) }
    Shortcut { sequence: "["; context: Qt.ApplicationShortcut; enabled: !win.typing && win.ready; onActivated: win.step(-7) }
    Shortcut { sequence: "]"; context: Qt.ApplicationShortcut; enabled: !win.typing && win.ready; onActivated: win.step(7) }
    Shortcut { sequence: "PgUp"; context: Qt.ApplicationShortcut; enabled: win.ready; onActivated: win.stepMonth(-1) }
    Shortcut { sequence: "PgDown"; context: Qt.ApplicationShortcut; enabled: win.ready; onActivated: win.stepMonth(1) }
    Shortcut { sequence: "T"; context: Qt.ApplicationShortcut; enabled: !win.typing && win.ready; onActivated: win.goTo(backend.today) }
    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; enabled: !win.typing && win.ready; onActivated: backend.addRow("crew") }
    Shortcut { sequence: "Shift+C"; context: Qt.ApplicationShortcut; enabled: !win.typing && win.ready; onActivated: backend.copyCrew() }
    Shortcut { sequence: "D"; context: Qt.ApplicationShortcut; enabled: !win.typing && win.ready; onActivated: backend.addRow("delays") }
    Shortcut { sequence: "V"; context: Qt.ApplicationShortcut; enabled: !win.typing && win.ready; onActivated: backend.addRow("visitors") }
    Shortcut { sequence: "P"; context: Qt.ApplicationShortcut; enabled: !win.typing && win.ready; onActivated: backend.addPhotos() }
    Shortcut {
        sequence: "I"
        context: Qt.ApplicationShortcut
        enabled: !win.typing && win.ready
        onActivated: backend.corbelPath === "" ? backend.chooseCorbel() : punchPicker.open()
    }
    Shortcut { sequence: "/"; context: Qt.ApplicationShortcut; enabled: !win.typing && win.ready; onActivated: calendar.focusSearch() }
    Shortcut { sequences: [StandardKey.Find]; context: Qt.ApplicationShortcut; enabled: win.ready; onActivated: calendar.focusSearch() }
    Shortcut { sequence: "Ctrl+E"; context: Qt.ApplicationShortcut; enabled: backend.isOpen; onActivated: win.exportDay() }
    Shortcut { sequence: "Ctrl+Shift+E"; context: Qt.ApplicationShortcut; enabled: backend.isOpen; onActivated: win.exportWeek() }
    Shortcut { sequences: [StandardKey.New]; context: Qt.ApplicationShortcut; onActivated: { win.settle(); backend.newProject() } }
    Shortcut { sequences: [StandardKey.Open]; context: Qt.ApplicationShortcut; onActivated: { win.settle(); backend.openProject() } }
    Shortcut { sequence: "Ctrl+,"; context: Qt.ApplicationShortcut; enabled: backend.isOpen; onActivated: settings.open() }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: backend.undo() }
    Shortcut { sequences: [StandardKey.Redo, "Ctrl+Shift+Z"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: backend.redo() }
    Repeater {
        model: 8
        delegate: Item {
            required property int index
            Shortcut {
                sequence: String(index + 1)
                context: Qt.ApplicationShortcut
                enabled: !win.typing && win.ready
                onActivated: backend.setField("weather", backend.entry.weather === index ? -1 : index)
            }
        }
    }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.helpVisible) win.helpVisible = false
            else if (punchPicker.visible) punchPicker.close()
            else if (photoViewer.visible) photoViewer.close()
            else if (settings.visible) settings.close()
            else if (win.typing) win.settle()
            else if (calendar.searching) calendar.clearSearch()
        }
    }

    // Holds the keyboard when no field does, so single-key shortcuts work.
    Item { id: keySink; focus: true }

    // Photos dropped anywhere on the window are added, each to its own day.
    DropArea {
        anchors.fill: parent
        enabled: backend.isOpen
        keys: ["text/uri-list"]
        onDropped: (drop) => { if (drop.hasUrls) { backend.addPhotoUrls(drop.urls); drop.accept() } }
        Rectangle {
            anchors.fill: parent
            visible: parent.containsDrag
            color: Qt.alpha(theme.accent, 0.12)
            border.color: theme.accent
            border.width: 2
            z: 10
            Label {
                anchors.centerIn: parent
                text: qsTr("Drop photos to add them to the days they were taken")
                font.pixelSize: 20
            }
        }
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Top bar: the diary, the day, and the reports.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 56
                color: win.panel
                visible: backend.isOpen

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 12
                    spacing: 6

                    ToolButton {
                        text: backend.projectName
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        Layout.maximumWidth: 300
                        onClicked: settings.open()
                    }
                    Rectangle { width: 1; height: 24; color: win.line }
                    ToolButton { text: "‹"; font.pixelSize: 20; onClicked: win.step(-1) }
                    Button {
                        flat: true
                        text: qsTr("Today")
                        enabled: backend.day.getTime() !== backend.today.getTime()
                        onClicked: win.goTo(backend.today)
                    }
                    ToolButton { text: "›"; font.pixelSize: 20; onClicked: win.step(1) }
                    Item { Layout.fillWidth: true }
                    ToolButton {
                        text: qsTr("Undo")
                        enabled: backend.canUndo
                        onClicked: { win.settle(); backend.undo() }
                    }
                    Button {
                        text: qsTr("Weekly report")
                        flat: true
                        onClicked: win.exportWeek()
                    }
                    Button {
                        text: qsTr("Daily report")
                        highlighted: true
                        onClicked: win.exportDay()
                    }
                    ToolButton {
                        text: "?"
                        font.pixelSize: 16
                        onClicked: win.helpVisible = true
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: win.line }
            }

            // Errors are said plainly, in the window.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: errorText.implicitHeight + 20
                visible: backend.error !== ""
                color: Qt.rgba(0.9, 0.28, 0.3, 0.18)
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 8
                    Label {
                        id: errorText
                        Layout.fillWidth: true
                        text: backend.error
                        wrapMode: Text.Wrap
                    }
                    ToolButton { text: "×"; font.pixelSize: 18; onClicked: backend.clearError() }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                visible: backend.notice !== ""
                color: Qt.alpha(theme.accent, 0.16)
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 8
                    Label { Layout.fillWidth: true; text: backend.notice; elide: Text.ElideMiddle }
                    ToolButton { text: qsTr("View"); visible: backend.lastExport !== "" && backend.notice.indexOf(".pdf") >= 0; onClicked: backend.openExport() }
                    ToolButton { text: "×"; font.pixelSize: 18; onClicked: noticeTimer.triggered() }
                }
                Timer { id: noticeTimer; interval: 9000; running: backend.notice !== ""; onTriggered: backend.clearNotice() }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0
                visible: backend.isOpen

                CalendarPanel {
                    id: calendar
                    Layout.preferredWidth: 320
                    Layout.fillHeight: true
                }
                Rectangle { Layout.fillHeight: true; width: 1; color: win.line }
                EntryView {
                    id: entryView
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }
            }

            // No diary open.
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: !backend.isOpen

                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 18
                    width: Math.min(parent.width - 64, 480)

                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: "Rafter"
                        font.pixelSize: 34
                        font.weight: Font.DemiBold
                    }
                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        color: win.muted
                        text: qsTr("A daily site diary. Write down the weather, who was on site, what got done, what held it up, and who came by, with the day's photos, and hand over daily and weekly reports.")
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 12
                        Button { highlighted: true; text: qsTr("New diary"); onClicked: backend.newProject() }
                        Button { text: qsTr("Open diary"); onClicked: backend.openProject() }
                    }
                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        color: win.muted
                        text: qsTr("Press ? for keyboard shortcuts")
                    }
                }
            }
        }

        PunchPicker { id: punchPicker }
        PhotoViewer { id: photoViewer }
        SettingsPopup { id: settings }

        HelpOverlay {
            anchors.fill: parent
            visible: win.helpVisible
        }
    }
}
