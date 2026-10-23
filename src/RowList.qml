import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Editable rows of one kind (crew, delays, visitors), a field per column.
// Each field is saved when it's done being edited.
ColumnLayout {
    id: list
    property var model
    property string kind
    // [{ field, label, stretch, number, suggestions }]
    property var columns: []
    property string emptyText

    spacing: 10

    function format(value, number) {
        if (!number) return value ?? ""
        if (value === undefined || value === null) return ""
        translator.language
        return Number(value).toLocaleString(Qt.locale(), 'f', Math.round(value * 10) % 10 ? 1 : 0)
    }
    function focusRow(id) {
        const index = list.model.indexOf(id)
        const row = rows.itemAt(index)
        if (row) row.focusFirst()
    }

    Repeater {
        id: rows
        model: list.model
        delegate: RowLayout {
            id: row
            required property var model
            required property int index
            Layout.fillWidth: true
            spacing: 8

            function focusFirst() {
                const first = fields.itemAt(0)
                if (first) first.forceActiveFocus()
            }

            Repeater {
                id: fields
                model: list.columns
                delegate: SuggestField {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.horizontalStretchFactor: modelData.stretch
                    Layout.minimumWidth: modelData.number ? 92 : 120
                    value: list.format(row.model[modelData.field], modelData.number)
                    suggestions: modelData.suggestions ?? []
                    placeholderText: modelData.label
                    horizontalAlignment: modelData.number ? TextInput.AlignRight : TextInput.AlignLeft
                    inputMethodHints: modelData.number ? Qt.ImhFormattedNumbersOnly : Qt.ImhNone
                    onCommitted: (text) => backend.setRow(list.kind, row.model.rowId, modelData.field, text)
                }
            }
            ToolButton {
                Layout.preferredWidth: 32
                text: "×"
                font.pixelSize: 18
                focusPolicy: Qt.NoFocus
                onClicked: backend.removeRow(list.kind, row.model.rowId)
            }
        }
    }

    Label {
        visible: list.model.count === 0
        text: list.emptyText
        color: win.muted
    }

    Connections {
        target: backend
        function onRowAdded(kind, id) { if (kind === list.kind) Qt.callLater(list.focusRow, id) }
    }
}
