import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window

    readonly property var current: editor.layouts.find(layout => layout.id === editor.layoutId)
    readonly property bool hasKey: editor.selectionCount > 0
    readonly property real unit: 56
    property bool closing: false
    // The key that was set to type text, before there is any.
    property int textKey: -1
    readonly property int kind: editor.key.layout ? 2 : editor.key.text ? 1 : editor.key.main ? 0 : textKey === editor.key.index ? 1 : 0

    visible: true
    width: 1240
    height: 680
    minimumWidth: 760
    minimumHeight: 520
    title: (editor.dirty ? "● " : "") + editor.name + " – " + qsTr("mosk layout editor")

    // Runs an action that would lose changes, after asking about them.
    function guard(action) {
        if (!editor.dirty) {
            action()
            return
        }
        unsavedDialog.action = action
        unsavedDialog.open()
    }

    onClosing: close => {
        if (closing || !editor.dirty)
            return
        close.accepted = false
        guard(() => {
            window.closing = true
            window.close()
        })
    }

    Connections {
        target: editor
        function onFailed(message) {
            messageDialog.text = message
            messageDialog.open()
        }
    }
    Connections {
        target: recorder
        function onRecorded(codes) {
            editor.setCodes(codes)
        }
    }

    Action { id: saveAction; text: qsTr("Save"); icon.name: "document-save"; shortcut: StandardKey.Save; enabled: editor.dirty; onTriggered: editor.save() }
    Action { id: undoAction; text: qsTr("Undo"); icon.name: "edit-undo"; shortcut: StandardKey.Undo; enabled: editor.canUndo; onTriggered: editor.undo() }
    Action { id: redoAction; text: qsTr("Redo"); icon.name: "edit-redo"; shortcut: StandardKey.Redo; enabled: editor.canRedo; onTriggered: editor.redo() }
    Action { id: addAction; text: qsTr("Add key"); icon.name: "list-add"; shortcut: "Ctrl+N"; onTriggered: editor.addKey() }
    Action { id: duplicateAction; text: qsTr("Duplicate"); icon.name: "edit-duplicate"; shortcut: "Ctrl+D"; enabled: window.hasKey; onTriggered: editor.duplicateSelection() }
    Action { id: deleteAction; text: qsTr("Delete"); icon.name: "edit-delete"; enabled: window.hasKey; onTriggered: editor.removeSelection() }
    Action {
        id: recordAction
        text: recorder.recording ? qsTr("Press a key or shortcut…") : qsTr("Record from keyboard")
        icon.name: "media-record"
        shortcut: "Ctrl+R"
        enabled: window.hasKey && window.kind === 0
        onTriggered: recorder.recording ? recorder.stop() : recorder.start()
    }

    header: ToolBar {
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 6

            ComboBox {
                id: layoutBox
                Layout.preferredWidth: 180
                // A new layout isn't in the list until it's saved.
                readonly property var entries: window.current ? editor.layouts
                    : editor.layouts.concat([{ id: editor.layoutId, name: editor.name }])
                model: entries
                textRole: "name"
                valueRole: "id"
                currentIndex: entries.findIndex(layout => layout.id === editor.layoutId)
                onActivated: index => {
                    const id = entries[index].id
                    currentIndex = Qt.binding(() => entries.findIndex(layout => layout.id === editor.layoutId))
                    if (id !== editor.layoutId)
                        window.guard(() => editor.open(id))
                }
            }
            ToolButton {
                text: qsTr("New…")
                icon.name: "document-new"
                onClicked: window.guard(() => newDialog.open())
            }
            ToolButton {
                readonly property bool resets: window.current?.builtin ?? false
                text: resets ? qsTr("Reset…") : qsTr("Delete layout…")
                icon.name: resets ? "edit-reset" : "edit-delete"
                enabled: window.current?.user ?? false
                onClicked: removeDialog.open()
            }
            ToolSeparator {}
            ToolButton { action: addAction }
            ToolButton { action: duplicateAction }
            ToolButton { action: deleteAction }
            ToolSeparator {}
            ToolButton { action: undoAction; display: AbstractButton.IconOnly }
            ToolButton { action: redoAction; display: AbstractButton.IconOnly }
            Item { Layout.fillWidth: true }
            ToolButton { action: saveAction }
            ToolButton {
                text: qsTr("Show on screen")
                icon.name: "input-keyboard-virtual"
                enabled: !editor.dirty
                onClicked: keyboard.show(editor.layoutId)
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        ColumnLayout {
            spacing: 0

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: themes.current.background

                Flickable {
                    id: view
                    anchors.fill: parent
                    clip: true
                    // The mouse drags keys. The wheel and scroll bars scroll.
                    acceptedButtons: Qt.NoButton
                    contentWidth: Math.max(width, (editor.columns + 2) * window.unit)
                    contentHeight: Math.max(height, (editor.rows + 2) * window.unit)
                    ScrollBar.vertical: ScrollBar {}
                    ScrollBar.horizontal: ScrollBar {}

                    MouseArea {
                        anchors.fill: parent
                        onPressed: {
                            canvasItem.forceActiveFocus()
                            editor.clearSelection()
                        }
                        onDoubleClicked: event => editor.addKeyAt(Math.floor((event.x - canvasItem.x) / window.unit),
                                                                  Math.floor((event.y - canvasItem.y) / window.unit))
                    }

                    Item {
                        id: canvasItem
                        x: 20
                        y: 20
                        focus: true

                        Keys.onPressed: event => {
                            const step = 0.25
                            const moves = {
                                [Qt.Key_Left]: [-step, 0],
                                [Qt.Key_Right]: [step, 0],
                                [Qt.Key_Up]: [0, -step],
                                [Qt.Key_Down]: [0, step]
                            }
                            const move = moves[event.key]
                            if (move && event.modifiers & Qt.ShiftModifier)
                                editor.nudgeSize(...move)
                            else if (move)
                                editor.nudge(...move)
                            else if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace)
                                editor.removeSelection()
                            else if (event.matches(StandardKey.SelectAll))
                                editor.selectAll()
                            else if (event.key === Qt.Key_Escape)
                                editor.clearSelection()
                            else
                                return
                            event.accepted = true
                        }

                        Repeater {
                            model: editor
                            EditorKey {
                                unit: window.unit
                                canvas: canvasItem
                            }
                        }
                    }
                }

                Label {
                    anchors.centerIn: parent
                    visible: editor.columns === 0
                    color: themes.current.mutedText
                    text: qsTr("Double-click anywhere to add a key")
                }
            }

            Label {
                Layout.fillWidth: true
                Layout.margins: 6
                elide: Text.ElideRight
                text: editor.overlapping ? qsTr("Keys outlined in red overlap: only the top one can be clicked there.")
                    : qsTr("Drag to move, drag a corner to resize. Double-click empty space to add a key. Ctrl+click to select more. Arrow keys move, with Shift they resize.")
            }
        }

        ToolSeparator { Layout.fillHeight: true }

        ScrollView {
            id: sidebar
            Layout.preferredWidth: 310
            Layout.maximumWidth: 310
            Layout.fillHeight: true
            contentWidth: availableWidth

            ColumnLayout {
                x: 10
                width: sidebar.availableWidth - 10
                spacing: 8

                Label {
                    Layout.topMargin: 10
                    text: window.hasKey ? qsTr("Key") : qsTr("Select a key to change it")
                    font.bold: true
                }

                GridLayout {
                    Layout.rightMargin: 10
                    visible: window.hasKey
                    columns: 2

                    Label { text: qsTr("Label") }
                    TextField {
                        Layout.fillWidth: true
                        text: editor.key.label ?? ""
                        placeholderText: editor.key.defaultLabel ?? ""
                        onTextEdited: editor.setLabel(text)
                    }
                    Label { text: qsTr("With Shift") }
                    TextField {
                        Layout.fillWidth: true
                        text: editor.key.shiftLabel ?? ""
                        placeholderText: qsTr("same")
                        onTextEdited: editor.setShiftLabel(text)
                    }
                    Label { text: qsTr("Size") }
                    RowLayout {
                        SizeBox {
                            size: editor.key.w ?? 1
                            onEdited: size => editor.setSize(size, editor.key.h)
                        }
                        Label { text: "×" }
                        SizeBox {
                            size: editor.key.h ?? 1
                            onEdited: size => editor.setSize(editor.key.w, size)
                        }
                    }
                }

                ColumnLayout {
                    Layout.rightMargin: 10
                    visible: window.hasKey

                    RowLayout {
                        Label { text: qsTr("When clicked") }
                        ComboBox {
                            id: kindBox
                            Layout.fillWidth: true
                            model: [qsTr("Send a key"), qsTr("Type text"), qsTr("Switch layout")]
                            currentIndex: window.kind
                            onActivated: index => {
                                currentIndex = Qt.binding(() => window.kind)
                                if (index === window.kind)
                                    return
                                window.textKey = index === 1 ? editor.key.index : -1
                                if (index === 2)
                                    editor.setTargetLayout("next")
                                else
                                    editor.clearAction()
                            }
                        }
                    }

                    ComboBox {
                        id: targetBox
                        readonly property var targets: [{ id: "next", name: qsTr("The next layout") }].concat(editor.layouts)
                        visible: window.kind === 2
                        Layout.fillWidth: true
                        model: targets
                        textRole: "name"
                        currentIndex: targets.findIndex(target => target.id === editor.key.layout)
                        onActivated: index => {
                            const id = targets[index].id
                            currentIndex = Qt.binding(() => targets.findIndex(target => target.id === editor.key.layout))
                            editor.setTargetLayout(id)
                        }
                    }

                    TextField {
                        visible: window.kind === 1
                        Layout.fillWidth: true
                        text: editor.key.text ?? ""
                        placeholderText: qsTr("Text to type, such as: code .")
                        maximumLength: 1000
                        onTextEdited: {
                            window.textKey = editor.key.index
                            editor.setText(text)
                        }
                    }
                    CheckBox {
                        visible: window.kind === 1
                        enabled: !!editor.key.text
                        // A layout file can have another key here.
                        text: qsTr("Then press %1").arg(editor.key.sends || "Enter")
                        checked: !!editor.key.sends
                        onToggled: {
                            editor.setEnterAfterText(checked)
                            checked = Qt.binding(() => !!editor.key.sends)
                        }
                    }
                    Label {
                        visible: window.kind === 1
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: qsTr("Saved as plain text, so don't use it for passwords.")
                    }

                    ColumnLayout {
                        visible: window.kind === 0

                        Label {
                            Layout.fillWidth: true
                            text: editor.key.sends || qsTr("Nothing yet")
                            font.pointSize: Application.font.pointSize * 1.3
                            elide: Text.ElideRight
                        }
                        Button {
                            Layout.fillWidth: true
                            action: recordAction
                            highlighted: recorder.recording
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            // KEY_LEFTCTRL, KEY_LEFTSHIFT, KEY_LEFTALT, KEY_LEFTMETA
                            Repeater {
                                model: [{ code: 29, name: "Ctrl" }, { code: 42, name: "Shift" }, { code: 56, name: "Alt" }, { code: 125, name: "Super" }]
                                CheckBox {
                                    required property var modelData
                                    text: modelData.name
                                    enabled: (editor.key.main ?? 0) !== 0
                                    checked: (editor.key.modifiers ?? []).includes(modelData.code)
                                    onToggled: {
                                        editor.setSentModifier(modelData.code, checked)
                                        checked = Qt.binding(() => (editor.key.modifiers ?? []).includes(modelData.code))
                                    }
                                }
                            }
                        }
                        TextField {
                            id: search
                            Layout.fillWidth: true
                            placeholderText: qsTr("Or find a key: volume, f5, left…")
                        }
                        ListView {
                            id: choices
                            Layout.fillWidth: true
                            Layout.preferredHeight: 150
                            clip: true
                            model: {
                                const words = search.text.toLowerCase()
                                return editor.keyChoices.filter(key => key.name.includes(words) || key.label.toLowerCase() === words)
                            }
                            ScrollBar.vertical: ScrollBar {}
                            delegate: ItemDelegate {
                                required property var modelData
                                width: ListView.view.width
                                text: modelData.name === modelData.label.toLowerCase() ? modelData.label
                                    : modelData.label + "  (" + modelData.name + ")"
                                highlighted: modelData.code === editor.key.main
                                onClicked: editor.setMainKey(modelData.code)
                            }
                        }
                    }
                }

                MenuSeparator { Layout.fillWidth: true }

                Label {
                    text: qsTr("Layout")
                    font.bold: true
                }
                GridLayout {
                    Layout.rightMargin: 10
                    Layout.bottomMargin: 10
                    columns: 3

                    Label { text: qsTr("Name") }
                    TextField {
                        Layout.columnSpan: 2
                        Layout.fillWidth: true
                        text: editor.name
                        onTextEdited: editor.setName(text)
                    }
                    Label { text: qsTr("In use") }
                    Slider {
                        Layout.fillWidth: true
                        from: 0.05
                        to: 1
                        value: editor.opacity
                        onMoved: editor.setOpacity(Math.round(value * 100) / 100)
                    }
                    Label { text: Math.round(editor.opacity * 100) + "%" }
                    Label { text: qsTr("Faded") }
                    Slider {
                        Layout.fillWidth: true
                        from: 0
                        to: 1
                        value: editor.idleOpacity
                        onMoved: editor.setIdleOpacity(Math.round(value * 100) / 100)
                    }
                    Label { text: Math.round(editor.idleOpacity * 100) + "%" }
                    Label { text: qsTr("Fade after") }
                    SpinBox {
                        Layout.columnSpan: 2
                        from: 0
                        to: 600000
                        stepSize: 500
                        editable: true
                        value: editor.idleDelayMs
                        textFromValue: value => (value / 1000).toFixed(1) + " s"
                        valueFromText: text => Math.round((parseFloat(text) || 0) * 1000)
                        onValueModified: editor.setIdleDelayMs(value)
                    }
                }
            }
        }
    }

    component SizeBox: SpinBox {
        property real size
        signal edited(real size)
        Layout.fillWidth: true
        from: 25
        to: 10000
        stepSize: 25
        editable: true
        value: Math.round(size * 100)
        textFromValue: value => String(value / 100)
        valueFromText: text => Math.round((parseFloat(text) || 1) * 100)
        onValueModified: edited(value / 100)
    }

    Dialog {
        id: unsavedDialog
        property var action
        anchors.centerIn: parent
        modal: true
        title: qsTr("Save changes to %1?").arg(editor.name)
        standardButtons: Dialog.Save | Dialog.Discard | Dialog.Cancel
        onAccepted: {
            if (editor.save())
                action()
        }
        onDiscarded: {
            close()
            action()
        }
        width: 420
        Label { width: parent.width; wrapMode: Text.Wrap; text: qsTr("Your changes will be lost if you don't save them.") }
    }

    Dialog {
        id: newDialog
        anchors.centerIn: parent
        modal: true
        title: qsTr("New layout")
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: {
            newName.clear()
            newName.forceActiveFocus()
        }
        onAccepted: editor.create(newName.text, copyBox.checked)
        ColumnLayout {
            TextField {
                id: newName
                Layout.preferredWidth: 280
                placeholderText: qsTr("Name")
                onAccepted: newDialog.accept()
            }
            CheckBox {
                id: copyBox
                text: qsTr("Start with a copy of %1").arg(editor.name)
            }
        }
    }

    Dialog {
        id: removeDialog
        readonly property bool resets: window.current?.builtin ?? false
        anchors.centerIn: parent
        modal: true
        title: resets ? qsTr("Reset %1?").arg(editor.name) : qsTr("Delete %1?").arg(editor.name)
        standardButtons: Dialog.Yes | Dialog.Cancel
        width: 420
        onAccepted: editor.removeUserFile()
        Label {
            width: parent.width
            wrapMode: Text.Wrap
            text: removeDialog.resets ? qsTr("The built-in layout comes back. Your version goes to the trash.")
                : qsTr("The layout file goes to the trash.")
        }
    }

    Dialog {
        id: messageDialog
        property alias text: messageLabel.text
        width: 420
        anchors.centerIn: parent
        modal: true
        title: qsTr("Layout editor")
        standardButtons: Dialog.Ok
        Label {
            id: messageLabel
            width: messageDialog.availableWidth
            wrapMode: Text.Wrap
        }
    }
}
