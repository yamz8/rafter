import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The month to move between days in, with every written day marked, the
// week's totals, and search across all entries.
Rectangle {
    id: panel
    color: win.panel

    property int month: backend.day.getMonth()
    property int year: backend.day.getFullYear()
    readonly property bool searching: searchField.text.trim() !== ""
    property var results: []

    function step(delta) {
        const next = new Date(year, month + delta, 1)
        month = next.getMonth()
        year = next.getFullYear()
    }
    function focusSearch() { searchField.forceActiveFocus(); searchField.selectAll() }
    function clearSearch() { searchField.text = "" }
    function runSearch() { results = backend.search(searchField.text) }

    // The month follows the day when it is moved from the keyboard.
    Connections {
        target: backend
        function onDayChanged() { panel.month = backend.day.getMonth(); panel.year = backend.day.getFullYear() }
        function onEntryChanged() { if (panel.searching) searchTimer.restart() }
    }
    Timer { id: searchTimer; interval: 150; onTriggered: panel.runSearch() }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 8

        TextField {
            id: searchField
            Layout.fillWidth: true
            placeholderText: qsTr("Search every day")
            onTextChanged: searchTimer.restart()
            onAccepted: if (panel.results.length) win.goTo(panel.results[0].day)
            Keys.onDownPressed: resultList.forceActiveFocus()
        }

        // Search results replace the calendar while there is something to find.
        ListView {
            id: resultList
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: panel.searching
            clip: true
            model: panel.results
            spacing: 2
            keyNavigationEnabled: true
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: hit
                required property var modelData
                required property int index
                width: resultList.width
                highlighted: ListView.isCurrentItem && resultList.activeFocus
                onClicked: win.goTo(modelData.day)
                Keys.onReturnPressed: win.goTo(modelData.day)
                contentItem: ColumnLayout {
                    spacing: 2
                    Label {
                        Layout.fillWidth: true
                        text: { translator.language; return hit.modelData.day.toLocaleDateString(Qt.locale(), Locale.ShortFormat) + " · " + hit.modelData.field }
                        color: win.muted
                        font.pixelSize: 12
                    }
                    Label {
                        Layout.fillWidth: true
                        textFormat: Text.StyledText
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                        text: win.escapeHtml(hit.modelData.before) + "<font color='" + theme.accent + "'><b>"
                              + win.escapeHtml(hit.modelData.match) + "</b></font>" + win.escapeHtml(hit.modelData.after)
                    }
                }
            }
            Label {
                anchors.centerIn: parent
                visible: resultList.count === 0
                color: win.muted
                text: qsTr("Nothing found")
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: !panel.searching
            spacing: 4

            RowLayout {
                Layout.fillWidth: true
                ToolButton { text: "‹"; font.pixelSize: 20; focusPolicy: Qt.NoFocus; onClicked: panel.step(-1) }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    font.weight: Font.DemiBold
                    text: { translator.language; return new Date(panel.year, panel.month, 1).toLocaleDateString(Qt.locale(), "MMMM yyyy") }
                }
                ToolButton { text: "›"; font.pixelSize: 20; focusPolicy: Qt.NoFocus; onClicked: panel.step(1) }
            }
            DayOfWeekRow {
                Layout.fillWidth: true
                locale: { translator.language; return Qt.locale() }
                delegate: Label {
                    required property string shortName
                    text: shortName
                    color: win.muted
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                }
            }
            MonthGrid {
                Layout.fillWidth: true
                Layout.preferredHeight: 6 * 38 + 5 * 2
                month: panel.month
                year: panel.year
                spacing: 2
                locale: { translator.language; return Qt.locale() }
                delegate: Rectangle {
                    id: cell
                    required property var model
                    readonly property int flags: backend.marks[Qt.formatDate(model.date, "yyyy-MM-dd")] ?? 0
                    readonly property bool chosen: Qt.formatDate(model.date, "yyyy-MM-dd") === Qt.formatDate(backend.day, "yyyy-MM-dd")
                    implicitHeight: 38
                    radius: Math.min(4, theme.radius)
                    color: chosen ? theme.accent : cellArea.containsMouse ? "#24242a" : "transparent"
                    border.color: model.today && !chosen ? theme.accent : "transparent"
                    opacity: model.month === panel.month ? 1 : 0.35
                    Label {
                        anchors.centerIn: parent
                        anchors.verticalCenterOffset: -3
                        text: cell.model.day.toLocaleString(Qt.locale(), 'f', 0)
                        color: cell.chosen ? theme.accentForeground : Material.foreground
                        font.weight: cell.flags & 1 ? Font.DemiBold : Font.Normal
                    }
                    // A dot for an entry, red when it had delays, and a
                    // square for photos.
                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 5
                        spacing: 3
                        Rectangle {
                            visible: cell.flags & 1
                            width: 5; height: 5; radius: 2.5
                            color: cell.chosen ? theme.accentForeground : (cell.flags & 2) ? theme.open : theme.accent
                        }
                        Rectangle {
                            visible: cell.flags & 4
                            width: 5; height: 5
                            color: cell.chosen ? theme.accentForeground : win.muted
                        }
                    }
                    MouseArea {
                        id: cellArea
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: win.goTo(cell.model.date)
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Button {
                    flat: true
                    text: qsTr("Today")
                    onClicked: win.goTo(backend.today)
                }
                Item { Layout.fillWidth: true }
                Label {
                    color: win.muted
                    text: qsTr("%n days written", "", backend.entryCount)
                }
            }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: win.line; visible: !panel.searching }

        // The week the day is in.
        ColumnLayout {
            id: weekBox
            Layout.fillWidth: true
            visible: !panel.searching
            spacing: 6
            readonly property var week: backend.week
            Label {
                text: {
                    translator.language
                    const w = weekBox.week
                    return w.start ? qsTr("Week of %1").arg(win.shortDate(w.start)) : ""
                }
                font.weight: Font.DemiBold
            }
            GridLayout {
                columns: 2
                columnSpacing: 16
                rowSpacing: 4
                Label { text: qsTr("Days written"); color: win.muted }
                Label { text: (weekBox.week.days ?? 0).toLocaleString(Qt.locale(), 'f', 0) }
                Label { text: qsTr("Worker-hours"); color: win.muted }
                Label { text: win.formatNumber(weekBox.week.hours ?? 0) }
                Label { text: qsTr("Delay hours"); color: win.muted }
                Label {
                    text: win.formatNumber(weekBox.week.delayHours ?? 0)
                    color: (weekBox.week.delayHours ?? 0) > 0 ? theme.open : Material.foreground
                }
                Label { text: qsTr("Photos"); color: win.muted }
                Label { text: (weekBox.week.photos ?? 0).toLocaleString(Qt.locale(), 'f', 0) }
            }
            Button {
                Layout.fillWidth: true
                flat: true
                text: qsTr("Weekly report")
                onClicked: win.exportWeek()
            }
        }
        Item { Layout.fillHeight: true; visible: !panel.searching }
    }
}
