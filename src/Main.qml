import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1180
    height: 760
    minimumWidth: 760
    minimumHeight: 520
    visible: true
    title: "Hearth"
    color: theme.background

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    property bool settingsVisible: false
    property bool loreVisible: false
    property bool charEditorVisible: false
    property bool groupDialogVisible: false
    property bool quitConfirmVisible: false
    property string searchQuery: ""
    property int editingMsgIndex: -1

    function requestQuit() {
        if (backend.streaming)
            win.quitConfirmVisible = true
        else
            Qt.quit()
    }

    Shortcut { sequence: "F1"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Ctrl+?"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Ctrl+Q"; context: Qt.ApplicationShortcut; onActivated: win.requestQuit() }
    Shortcut { sequence: "Ctrl+N"; context: Qt.ApplicationShortcut; onActivated: backend.newChat() }
    Shortcut { sequence: "Ctrl+R"; context: Qt.ApplicationShortcut; onActivated: backend.regenerateLast() }
    Shortcut { sequence: "Ctrl+I"; context: Qt.ApplicationShortcut; onActivated: backend.importCharacterDialog() }
    Shortcut { sequence: "Ctrl+,"; context: Qt.ApplicationShortcut; onActivated: win.settingsVisible = !win.settingsVisible }
    Shortcut { sequence: "Ctrl+K"; context: Qt.ApplicationShortcut; onActivated: searchBox.forceActiveFocus() }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.helpVisible) win.helpVisible = false
            else if (win.settingsVisible) win.settingsVisible = false
            else if (win.loreVisible) win.loreVisible = false
            else if (win.charEditorVisible) win.charEditorVisible = false
            else if (win.groupDialogVisible) win.groupDialogVisible = false
            else if (win.quitConfirmVisible) win.quitConfirmVisible = false
            else if (backend.streaming) backend.stopGeneration()
        }
    }

    Connections {
        target: backend
        function onVoiceTranscriptionReady(text) {
            if (composer.text.length > 0 && !composer.text.endsWith(" "))
                composer.text += " "
            composer.text += text
        }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            anchors.fill: parent
            spacing: 0

            // Left Sidebar: Characters, Groups & Chat Sessions
            Rectangle {
                Layout.preferredWidth: 272
                Layout.fillHeight: true
                color: theme.surface

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Label {
                            text: "Hearth"
                            font.pixelSize: 18
                            font.bold: true
                            color: theme.foreground
                            Layout.fillWidth: true
                        }
                        ToolButton {
                            text: "+"
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("New Character")
                            onClicked: {
                                charDrawer.openNew()
                                win.charEditorVisible = true
                            }
                        }
                        ToolButton {
                            text: "↓"
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Import Card (Ctrl+I)")
                            onClicked: backend.importCharacterDialog()
                        }
                        ToolButton {
                            text: "⊕"
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("New Group Chat")
                            onClicked: win.groupDialogVisible = true
                        }
                    }

                    Button {
                        visible: backend.sillyTavernDetected
                        Layout.fillWidth: true
                        text: qsTr("Import from SillyTavern")
                        highlighted: true
                        Material.roundedScale: theme.radius
                        onClicked: backend.importFromSillyTavern("")
                    }

                    TextField {
                        id: searchBox
                        Layout.fillWidth: true
                        placeholderText: qsTr("Filter characters (Ctrl+K)")
                        text: win.searchQuery
                        onTextChanged: win.searchQuery = text
                    }

                    Label {
                        text: qsTr("Characters & Groups")
                        font.pixelSize: 11
                        font.bold: true
                        color: theme.muted
                    }

                    ListView {
                        id: charList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 160
                        clip: true
                        spacing: 4
                        model: {
                            var items = []
                            var q = win.searchQuery.toLowerCase()
                            var chars = backend.characters
                            for (var i = 0; i < chars.length; i++) {
                                if (!q || chars[i].name.toLowerCase().indexOf(q) !== -1) {
                                    items.push({ isGroup: false, item: chars[i] })
                                }
                            }
                            var grps = backend.groups
                            for (var j = 0; j < grps.length; j++) {
                                if (!q || grps[j].name.toLowerCase().indexOf(q) !== -1) {
                                    items.push({ isGroup: true, item: grps[j] })
                                }
                            }
                            return items
                        }
                        delegate: Rectangle {
                            required property var modelData
                            width: charList.width
                            height: 46
                            radius: Math.min(4, theme.radius)
                            readonly property bool active: modelData.item.id === backend.activeOwnerId
                            color: active ? theme.surfaceAlt : (charMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.04) : "transparent")

                            Rectangle {
                                visible: active
                                width: 3
                                height: parent.height - 12
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.left: parent.left
                                color: theme.accent
                                radius: Math.min(2, theme.radius)
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 8
                                spacing: 10

                                Rectangle {
                                    width: 30
                                    height: 30
                                    radius: 15
                                    color: theme.accent
                                    clip: true
                                    Image {
                                        anchors.fill: parent
                                        visible: !modelData.isGroup && (modelData.item.avatarUrl || "") !== ""
                                        source: modelData.item.avatarUrl || ""
                                        fillMode: Image.PreserveAspectCrop
                                    }
                                    Label {
                                        anchors.centerIn: parent
                                        visible: modelData.isGroup || (modelData.item.avatarUrl || "") === ""
                                        text: modelData.isGroup ? "G" : (modelData.item.name ? modelData.item.name.charAt(0).toUpperCase() : "?")
                                        color: theme.accentForeground
                                        font.bold: true
                                        font.pixelSize: 13
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.item.name
                                    color: theme.foreground
                                    elide: Text.ElideRight
                                    font.pixelSize: 13
                                    font.bold: active
                                }
                            }

                            MouseArea {
                                id: charMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: {
                                    if (modelData.isGroup)
                                        backend.selectGroup(modelData.item.id)
                                    else
                                        backend.selectCharacter(modelData.item.id)
                                }
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: theme.surfaceAlt }

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("Chats")
                            font.pixelSize: 11
                            font.bold: true
                            color: theme.muted
                            Layout.fillWidth: true
                        }
                        ToolButton {
                            text: "+"
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("New Chat (Ctrl+N)")
                            onClicked: backend.newChat()
                        }
                    }

                    ListView {
                        id: chatList
                        Layout.fillWidth: true
                        Layout.preferredHeight: 150
                        clip: true
                        spacing: 3
                        model: backend.chats
                        delegate: Rectangle {
                            required property var modelData
                            width: chatList.width
                            height: 34
                            radius: Math.min(4, theme.radius)
                            readonly property bool active: modelData.id === backend.activeChatId
                            color: active ? theme.surfaceAlt : "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 4
                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.title
                                    color: active ? theme.accent : theme.foreground
                                    elide: Text.ElideRight
                                    font.pixelSize: 12
                                }
                                ToolButton {
                                    text: "×"
                                    font.pixelSize: 12
                                    implicitWidth: 26
                                    implicitHeight: 26
                                    onClicked: backend.deleteChat(modelData.id)
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                anchors.rightMargin: 30
                                onClicked: backend.selectChat(modelData.id)
                            }
                        }
                    }
                }
            }

            Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: theme.surfaceAlt }

            // Right Main Workspace
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                // Top Header Bar
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 54
                    color: theme.surface

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 12
                        spacing: 10

                        Label {
                            text: backend.isGroupActive
                                  ? qsTr("Group Chat")
                                  : (backend.activeCharacter.name || "Hearth")
                            font.pixelSize: 16
                            font.bold: true
                            color: theme.foreground
                        }

                        Rectangle {
                            visible: backend.activeLoreHits.length > 0
                            radius: Math.min(4, theme.radius)
                            color: theme.surfaceAlt
                            implicitWidth: loreBadge.implicitWidth + 14
                            implicitHeight: 24
                            Label {
                                id: loreBadge
                                anchors.centerIn: parent
                                text: qsTr("%n lore hits", "", backend.activeLoreHits.length)
                                font.pixelSize: 11
                                color: theme.accent
                            }
                        }

                        Rectangle {
                            visible: backend.ragChunkCount > 0
                            radius: Math.min(4, theme.radius)
                            color: theme.surfaceAlt
                            implicitWidth: ragBadge.implicitWidth + 14
                            implicitHeight: 24
                            Label {
                                id: ragBadge
                                anchors.centerIn: parent
                                text: qsTr("%n memories", "", backend.ragChunkCount)
                                font.pixelSize: 11
                                color: theme.muted
                            }
                        }

                        Item { Layout.fillWidth: true }

                        Label {
                            text: (backend.config.provider || "ollama") + " · " + (backend.config.model || "")
                            font.pixelSize: 12
                            color: theme.muted
                        }

                        Button {
                            visible: !backend.isGroupActive
                            text: qsTr("Character")
                            flat: true
                            onClicked: {
                                charDrawer.openEdit(backend.activeCharacter)
                                win.charEditorVisible = true
                            }
                        }

                        Button {
                            text: qsTr("Lorebooks")
                            flat: true
                            onClicked: win.loreVisible = true
                        }

                        Button {
                            text: qsTr("Settings")
                            flat: true
                            onClicked: win.settingsVisible = true
                        }

                        ToolButton {
                            text: "?"
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Shortcuts (F1)")
                            onClicked: win.helpVisible = !win.helpVisible
                        }
                    }
                }

                // Error Banner
                Rectangle {
                    visible: backend.errorMessage.length > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: 40
                    color: "#4c1d24"
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 12
                        Label {
                            Layout.fillWidth: true
                            text: backend.errorMessage
                            color: "#fecdd3"
                            elide: Text.ElideRight
                            font.pixelSize: 13
                        }
                        ToolButton {
                            text: "×"
                            onClicked: backend.clearError()
                        }
                    }
                }

                // Message Feed
                ListView {
                    id: msgList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 12
                    topMargin: 16
                    bottomMargin: 16
                    model: backend.messages
                    onCountChanged: Qt.callLater(msgList.positionViewAtEnd)

                    delegate: Item {
                        required property var modelData
                        width: msgList.width
                        height: bubble.implicitHeight

                        Rectangle {
                            id: bubble
                            width: Math.min(760, parent.width - 40)
                            anchors.horizontalCenter: parent.horizontalCenter
                            implicitHeight: msgCol.implicitHeight + 24
                            radius: theme.radius
                            color: modelData.role === "user" ? theme.surfaceAlt : theme.surface
                            border.width: 1
                            border.color: modelData.role === "user" ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(1, 1, 1, 0.04)

                            ColumnLayout {
                                id: msgCol
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Label {
                                        text: modelData.name || (modelData.role === "user" ? qsTr("You") : qsTr("Assistant"))
                                        font.bold: true
                                        font.pixelSize: 13
                                        color: modelData.role === "user" ? theme.accent : theme.foreground
                                    }
                                    Item { Layout.fillWidth: true }

                                    // Swipes
                                    RowLayout {
                                        visible: modelData.swipeCount > 1 || (modelData.role === "assistant" && modelData.index === backend.messages.length - 1)
                                        spacing: 2
                                        ToolButton {
                                            text: "‹"
                                            enabled: modelData.swipeIndex > 0
                                            implicitWidth: 24; implicitHeight: 24
                                            onClicked: backend.swipeMessage(modelData.index, -1)
                                        }
                                        Label {
                                            text: (modelData.swipeIndex + 1) + "/" + modelData.swipeCount
                                            font.pixelSize: 11
                                            color: theme.muted
                                        }
                                        ToolButton {
                                            text: "›"
                                            implicitWidth: 24; implicitHeight: 24
                                            onClicked: backend.swipeMessage(modelData.index, 1)
                                        }
                                    }

                                    ToolButton {
                                        text: "🔊"
                                        ToolTip.visible: hovered
                                        ToolTip.text: qsTr("Speak")
                                        implicitWidth: 26; implicitHeight: 26
                                        onClicked: backend.speaking ? backend.stopSpeaking() : backend.speakMessage(modelData.index)
                                    }
                                    ToolButton {
                                        text: "✎"
                                        ToolTip.visible: hovered
                                        ToolTip.text: qsTr("Edit")
                                        implicitWidth: 26; implicitHeight: 26
                                        onClicked: {
                                            if (win.editingMsgIndex === modelData.index) {
                                                win.editingMsgIndex = -1
                                            } else {
                                                editArea.text = modelData.text
                                                win.editingMsgIndex = modelData.index
                                            }
                                        }
                                    }
                                    ToolButton {
                                        text: "⑂"
                                        ToolTip.visible: hovered
                                        ToolTip.text: qsTr("Fork Branch")
                                        implicitWidth: 26; implicitHeight: 26
                                        onClicked: backend.forkChatFrom(modelData.index)
                                    }
                                    ToolButton {
                                        text: "×"
                                        ToolTip.visible: hovered
                                        ToolTip.text: qsTr("Delete")
                                        implicitWidth: 26; implicitHeight: 26
                                        onClicked: backend.deleteMessage(modelData.index)
                                    }
                                }

                                Image {
                                    visible: (modelData.imageUrl || "") !== ""
                                    source: modelData.imageUrl || ""
                                    Layout.fillWidth: true
                                    Layout.maximumHeight: 420
                                    fillMode: Image.PreserveAspectFit
                                }

                                TextEdit {
                                    visible: win.editingMsgIndex !== modelData.index
                                    Layout.fillWidth: true
                                    readOnly: true
                                    selectByMouse: true
                                    wrapMode: Text.Wrap
                                    textFormat: Text.MarkdownText
                                    text: modelData.text
                                    color: theme.foreground
                                    font.pixelSize: 14
                                }

                                ColumnLayout {
                                    visible: win.editingMsgIndex === modelData.index
                                    Layout.fillWidth: true
                                    spacing: 6
                                    TextArea {
                                        id: editArea
                                        Layout.fillWidth: true
                                        wrapMode: TextEdit.Wrap
                                    }
                                    RowLayout {
                                        Layout.alignment: Qt.AlignRight
                                        Button {
                                            text: qsTr("Cancel")
                                            flat: true
                                            onClicked: win.editingMsgIndex = -1
                                        }
                                        Button {
                                            text: qsTr("Save")
                                            highlighted: true
                                            onClicked: {
                                                backend.editMessage(modelData.index, editArea.text)
                                                win.editingMsgIndex = -1
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Bottom Composer
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(180, Math.max(76, composerCol.implicitHeight + 20))
                    color: theme.surface

                    ColumnLayout {
                        id: composerCol
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            ToolButton {
                                text: backend.recording ? "■" : "🎤"
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Voice Input")
                                onClicked: backend.toggleVoiceInput()
                            }

                            ToolButton {
                                text: backend.generatingImage ? "…" : "🖼"
                                enabled: !backend.generatingImage
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Generate Scene Image")
                                onClicked: {
                                    var p = composer.text.trim()
                                    if (!p && backend.activeCharacter.name)
                                        p = backend.activeCharacter.name + ", " + (backend.activeCharacter.scenario || "portrait")
                                    if (p)
                                        backend.generateSceneImage(p)
                                }
                            }

                            ScrollView {
                                Layout.fillWidth: true
                                Layout.maximumHeight: 110
                                TextArea {
                                    id: composer
                                    placeholderText: qsTr("Write a message or /imagine <prompt>…")
                                    wrapMode: TextEdit.Wrap
                                    Keys.onPressed: function(event) {
                                        if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) &&
                                            !(event.modifiers & Qt.ShiftModifier)) {
                                            event.accepted = true
                                            if (composer.text.trim().length > 0 && !backend.streaming) {
                                                backend.sendMessage(composer.text)
                                                composer.text = ""
                                            }
                                        }
                                    }
                                }
                            }

                            Button {
                                text: qsTr("Regenerate")
                                flat: true
                                enabled: !backend.streaming && backend.messages.length > 0
                                onClicked: backend.regenerateLast()
                            }

                            Button {
                                text: backend.streaming ? qsTr("Stop") : qsTr("Send")
                                highlighted: true
                                Material.roundedScale: theme.radius
                                onClicked: {
                                    if (backend.streaming) {
                                        backend.stopGeneration()
                                    } else if (composer.text.trim().length > 0) {
                                        backend.sendMessage(composer.text)
                                        composer.text = ""
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: backend.statusMessage.length > 0 ? backend.statusMessage : qsTr("Ready")
                                font.pixelSize: 11
                                color: theme.muted
                                Layout.fillWidth: true
                            }
                            Label {
                                text: qsTr("Enter to send · Shift+Enter newline · F1 shortcuts")
                                font.pixelSize: 11
                                color: theme.muted
                            }
                        }
                    }
                }
            }
        }

        CharDrawer {
            id: charDrawer
            visible: win.charEditorVisible
            onClosed: win.charEditorVisible = false
        }

        SettingsModal {
            visible: win.settingsVisible
            onClosed: win.settingsVisible = false
        }

        LorebookModal {
            visible: win.loreVisible
            onClosed: win.loreVisible = false
        }

        ShortcutsOverlay {
            visible: win.helpVisible
            onClosed: win.helpVisible = false
        }

        // Group Creation Dialog
        Rectangle {
            visible: win.groupDialogVisible
            anchors.fill: parent
            color: Qt.rgba(0, 0, 0, 0.65)
            z: 50
            MouseArea { anchors.fill: parent; onClicked: win.groupDialogVisible = false }
            Rectangle {
                width: 440
                height: 400
                anchors.centerIn: parent
                color: theme.surface
                radius: theme.radius
                MouseArea { anchors.fill: parent }
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 12
                    Label { text: qsTr("Create Group Chat"); font.pixelSize: 16; font.bold: true; color: theme.foreground }
                    TextField { id: grpName; Layout.fillWidth: true; placeholderText: qsTr("Group Name") }
                    ComboBox {
                        id: grpMode
                        Layout.fillWidth: true
                        model: ["round_robin", "natural", "manual"]
                    }
                    ListView {
                        id: grpMembers
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: backend.characters
                        property var selectedIds: []
                        delegate: CheckBox {
                            required property var modelData
                            text: modelData.name
                            onToggled: {
                                var list = grpMembers.selectedIds.slice()
                                var idx = list.indexOf(modelData.id)
                                if (checked && idx === -1) list.push(modelData.id)
                                else if (!checked && idx !== -1) list.splice(idx, 1)
                                grpMembers.selectedIds = list
                            }
                        }
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignRight
                        Button { text: qsTr("Cancel"); flat: true; onClicked: win.groupDialogVisible = false }
                        Button {
                            text: qsTr("Create")
                            highlighted: true
                            onClicked: {
                                backend.createGroup(grpName.text, grpMembers.selectedIds, grpMode.currentText)
                                grpName.text = ""
                                grpMembers.selectedIds = []
                                win.groupDialogVisible = false
                            }
                        }
                    }
                }
            }
        }

        // Quit Confirmation while streaming
        Rectangle {
            visible: win.quitConfirmVisible
            anchors.fill: parent
            color: Qt.rgba(0, 0, 0, 0.7)
            z: 60
            Rectangle {
                width: 380
                height: 160
                anchors.centerIn: parent
                color: theme.surface
                radius: theme.radius
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 14
                    Label {
                        text: qsTr("Generation in progress. Quit anyway?")
                        font.pixelSize: 14
                        color: theme.foreground
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignRight
                        Button { text: qsTr("Cancel"); flat: true; onClicked: win.quitConfirmVisible = false }
                        Button {
                            text: qsTr("Quit")
                            highlighted: true
                            onClicked: {
                                backend.stopGeneration()
                                Qt.quit()
                            }
                        }
                    }
                }
            }
        }
    }
}
