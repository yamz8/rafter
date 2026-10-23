import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A text field that offers what has been typed before. The text is handed
// over with committed() when it's done being edited: Enter, picking a
// suggestion, or leaving the field.
TextField {
    id: field
    property var suggestions: []
    property string value: ""
    signal committed(string text)

    readonly property var matches: {
        const typed = text.trim().toLowerCase()
        if (!activeFocus || typed === "") return []
        return suggestions.filter(s => s.toLowerCase().indexOf(typed) >= 0 && s.toLowerCase() !== typed).slice(0, 6)
    }
    property int highlighted: -1

    // What is kept shows unless the field is being typed in.
    onValueChanged: if (!activeFocus) text = value
    Component.onCompleted: text = value
    onActiveFocusChanged: {
        if (!activeFocus) {
            popup.close()
            if (text.trim() !== value) committed(text.trim())
            text = Qt.binding(() => field.value)
        }
    }
    onTextEdited: {
        highlighted = -1
        if (matches.length) popup.open(); else popup.close()
    }
    onAccepted: {
        if (popup.visible && highlighted >= 0) text = matches[highlighted]
        popup.close()
        if (text.trim() !== value) committed(text.trim())
    }
    Keys.onDownPressed: (event) => {
        if (!popup.visible && matches.length) popup.open()
        highlighted = Math.min(matches.length - 1, highlighted + 1)
    }
    Keys.onUpPressed: highlighted = Math.max(-1, highlighted - 1)
    Keys.onEscapePressed: (event) => {
        if (popup.visible) { popup.close(); event.accepted = true }
        else event.accepted = false
    }

    Popup {
        id: popup
        y: field.height
        width: Math.max(field.width, 200)
        padding: 4
        visible: false
        background: Rectangle { color: "#202026"; radius: Math.min(4, theme.radius); border.color: win.line }
        contentItem: Column {
            Repeater {
                model: field.matches
                delegate: ItemDelegate {
                    required property string modelData
                    required property int index
                    width: popup.width - 8
                    focusPolicy: Qt.NoFocus
                    text: modelData
                    highlighted: index === field.highlighted
                    onClicked: {
                        field.text = modelData
                        popup.close()
                        field.committed(modelData)
                    }
                }
            }
        }
    }
}
