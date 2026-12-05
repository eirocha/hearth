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

    TextEdit { id: clipHelper; visible: false }
    function copyText(t) {
        clipHelper.text = t
        clipHelper.selectAll()
        clipHelper.copy()
        backend.notify(qsTr("Copied to clipboard"))
    }

    function formatTime(iso) {
        if (!iso) return ""
        const d = new Date(iso)
        return isNaN(d.getTime()) ? "" : Qt.formatDateTime(d, "HH:mm")
    }

    Connections {
        target: backend
        function onVoiceTranscriptionReady(text) {
            if (composer.text.length > 0 && !composer.text.endsWith(" "))
                composer.text += " "
            composer.text += text
        }
        function onImpersonationReady(text) {
            if (text.length > 0)
                composer.text = text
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
                            height: 42
                            radius: Math.min(4, theme.radius)
                            readonly property bool active: modelData.id === backend.activeChatId
                            color: active ? theme.surfaceAlt : (chatMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.04) : "transparent")

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 4
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0
                                    Label {
                                        Layout.fillWidth: true
                                        text: ((modelData.parentChatId || "") !== "" ? "↳ " : "") + modelData.title
                                        color: active ? theme.accent : theme.foreground
                                        elide: Text.ElideRight
                                        font.pixelSize: 12
                                        font.bold: active
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("%1 messages").arg(modelData.messageCount)
                                        color: theme.muted
                                        elide: Text.ElideRight
                                        font.pixelSize: 10
                                    }
                                }
                                ToolButton {
                                    visible: chatMouse.containsMouse || active
                                    text: "×"
                                    font.pixelSize: 12
                                    implicitWidth: 26
                                    implicitHeight: 26
                                    onClicked: backend.deleteChat(modelData.id)
                                }
                            }

                            MouseArea {
                                id: chatMouse
                                anchors.fill: parent
                                anchors.rightMargin: 30
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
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

                        Image {
                            visible: backend.detectedSpriteUrl.length > 0
                            source: backend.detectedSpriteUrl
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            fillMode: Image.PreserveAspectFit
                        }

                        Label {
                            visible: backend.detectedMood.length > 0 && backend.detectedSpriteUrl.length === 0
                            text: backend.detectedMood
                            font.pixelSize: 16
                        }

                        Repeater {
                            model: backend.isGroupActive ? backend.activeGroupMembers : []
                            delegate: Button {
                                required property var modelData
                                text: (modelData.muted ? "🔇 " : "") + modelData.name
                                flat: true
                                font.pixelSize: 11
                                opacity: modelData.muted ? 0.5 : 1.0
                                onClicked: backend.toggleGroupMemberMute(modelData.id)
                            }
                        }

                        Item { Layout.fillWidth: true }

                        // Generation activity indicator
                        Rectangle {
                            visible: backend.streaming
                            width: 8; height: 8; radius: 4
                            color: theme.accent
                            SequentialAnimation on opacity {
                                running: backend.streaming
                                loops: Animation.Infinite
                                NumberAnimation { from: 1.0; to: 0.25; duration: 600 }
                                NumberAnimation { from: 0.25; to: 1.0; duration: 600 }
                            }
                        }

                        Rectangle {
                            visible: backend.foldedBlockCount > 0
                            radius: Math.min(4, theme.radius)
                            color: theme.surfaceAlt
                            implicitWidth: foldBadge.implicitWidth + 14
                            implicitHeight: 24
                            Label {
                                id: foldBadge
                                anchors.centerIn: parent
                                text: qsTr("%1 folded").arg(backend.foldedBlockCount)
                                font.pixelSize: 11
                                color: theme.accent
                            }
                        }

                        Rectangle {
                            id: ctxBadge
                            readonly property real limit: {
                                const list = backend.presets || []
                                const id = backend.config.activePresetId || "default"
                                for (let i = 0; i < list.length; ++i)
                                    if (list[i].id === id && list[i].contextLimit)
                                        return list[i].contextLimit
                                return 8192
                            }
                            readonly property real ratio: Math.min(1, backend.estimatedContextTokens / limit)
                            radius: Math.min(4, theme.radius)
                            color: theme.surfaceAlt
                            implicitWidth: ctxLabel.implicitWidth + 14
                            implicitHeight: 24
                            Label {
                                id: ctxLabel
                                anchors.centerIn: parent
                                text: "~" + backend.estimatedContextTokens + " tok"
                                font.pixelSize: 11
                                color: ctxBadge.ratio > 0.85 ? "#fb7185" : (ctxBadge.ratio > 0.65 ? "#fbbf24" : theme.muted)
                            }
                            ToolTip.visible: ctxHover.hovered
                            ToolTip.text: qsTr("Estimated context usage")
                            HoverHandler { id: ctxHover }
                        }

                        Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: theme.surfaceAlt
                            Layout.maximumWidth: 260
                            implicitWidth: Math.min(260, modelLabel.implicitWidth + 14)
                            implicitHeight: 24
                            Label {
                                id: modelLabel
                                anchors.fill: parent
                                anchors.leftMargin: 7
                                anchors.rightMargin: 7
                                verticalAlignment: Text.AlignVCenter
                                text: (backend.config.provider || "ollama") + " · " + (backend.config.model || "")
                                font.pixelSize: 11
                                color: theme.muted
                                elide: Text.ElideMiddle
                            }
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
                            text: qsTr("Settings")
                            flat: true
                            onClicked: win.settingsVisible = true
                        }

                        ToolButton {
                            id: moreBtn
                            text: "⋯"
                            font.pixelSize: 18
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("More")
                            onClicked: moreMenu.open()

                            Menu {
                                id: moreMenu
                                y: moreBtn.height
                                MenuItem {
                                    text: qsTr("Summarize")
                                    enabled: !backend.streaming && backend.messages.length > 0
                                    onTriggered: backend.summarizeChat()
                                }
                                MenuItem {
                                    text: qsTr("Lorebooks")
                                    onTriggered: win.loreVisible = true
                                }
                                MenuSeparator {}
                                MenuItem {
                                    text: qsTr("Shortcuts (F1)")
                                    onTriggered: win.helpVisible = true
                                }
                            }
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

                // Summary Banner
                Rectangle {
                    visible: backend.chatSummary.length > 0
                    Layout.fillWidth: true
                    implicitHeight: summaryRow.implicitHeight + 12
                    color: Qt.rgba(1, 1, 1, 0.03)
                    RowLayout {
                        id: summaryRow
                        anchors.fill: parent
                        anchors.margins: 6
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        spacing: 8
                        Label {
                            text: qsTr("Summary:")
                            color: theme.accent
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Label {
                            Layout.fillWidth: true
                            text: backend.chatSummary
                            color: theme.muted
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                        ToolButton {
                            text: "×"
                            onClicked: backend.setChatSummary("")
                        }
                    }
                }

                // Message Feed
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    Image {
                        anchors.fill: parent
                        visible: backend.chatBackgroundUrl.length > 0
                        source: backend.chatBackgroundUrl
                        fillMode: Image.PreserveAspectCrop
                        opacity: 0.16
                    }

                    ListView {
                        id: msgList
                        anchors.fill: parent
                        clip: true
                    spacing: 12
                    topMargin: 16
                    bottomMargin: 16
                    model: backend.messages

                    property bool followBottom: true
                    function scrollToBottom() {
                        if (!followBottom)
                            return
                        const maxY = originY + contentHeight + bottomMargin - height
                        const minY = originY - topMargin
                        if (maxY > minY)
                            contentY = maxY
                    }
                    onContentYChanged: {
                        if (moving || dragging || flicking)
                            followBottom = atYEnd
                    }
                    onCountChanged: {
                        followBottom = true
                        Qt.callLater(scrollToBottom)
                    }
                    onContentHeightChanged: Qt.callLater(scrollToBottom)

                    delegate: Item {
                        id: msgItem
                        required property var modelData
                        readonly property bool isUser: modelData.role === "user"
                        readonly property bool isSystem: modelData.role === "system"
                        readonly property bool isStreamingThis: backend.streaming && modelData.index === backend.streamingIndex
                        readonly property string displayText: isStreamingThis ? backend.streamingText : (modelData.text || "")
                        readonly property string displayReasoning: isStreamingThis ? backend.streamingReasoning : (modelData.reasoning || "")
                        readonly property real colW: Math.min(840, width - 40)
                        readonly property real sideX: (width - colW) / 2
                        width: msgList.width
                        height: isSystem ? sysPill.height : bubble.implicitHeight

                        // System / narrator notes: centered muted pill
                        Rectangle {
                            id: sysPill
                            visible: msgItem.isSystem
                            width: Math.min(msgItem.colW, 560)
                            height: sysText.implicitHeight + 14
                            x: (msgItem.width - width) / 2
                            radius: Math.max(6, theme.radius)
                            color: Qt.rgba(1, 1, 1, 0.05)
                            border.width: 1
                            border.color: Qt.rgba(1, 1, 1, 0.06)
                            Label {
                                id: sysText
                                width: parent.width - 28
                                x: 14
                                y: 7
                                text: msgItem.displayText
                                wrapMode: Text.Wrap
                                horizontalAlignment: Text.AlignHCenter
                                color: theme.muted
                                font.italic: true
                                font.pixelSize: 12
                            }
                            ToolButton {
                                anchors.right: parent.right
                                anchors.top: parent.top
                                visible: sysHover.hovered
                                text: "×"
                                implicitWidth: 22; implicitHeight: 22
                                onClicked: backend.deleteMessage(modelData.index)
                            }
                            HoverHandler { id: sysHover }
                        }

                        // Avatar
                        Rectangle {
                            id: avatar
                            visible: !msgItem.isSystem
                            width: 34; height: 34; radius: 17
                            y: 2
                            x: msgItem.isUser ? msgItem.sideX + msgItem.colW - width : msgItem.sideX
                            color: msgItem.isUser ? theme.surfaceAlt : theme.accent
                            clip: true
                            Image {
                                anchors.fill: parent
                                visible: !msgItem.isUser && !backend.isGroupActive && (backend.activeCharacter.avatarUrl || "") !== ""
                                source: visible ? backend.activeCharacter.avatarUrl : ""
                                fillMode: Image.PreserveAspectCrop
                            }
                            Label {
                                anchors.centerIn: parent
                                visible: msgItem.isUser || backend.isGroupActive || (backend.activeCharacter.avatarUrl || "") === ""
                                text: (modelData.name || "?").charAt(0).toUpperCase()
                                color: msgItem.isUser ? theme.foreground : theme.accentForeground
                                font.bold: true
                                font.pixelSize: 14
                            }
                        }

                        Rectangle {
                            id: bubble
                            visible: !msgItem.isSystem
                            width: msgItem.colW - avatar.width - 10
                            x: msgItem.isUser ? msgItem.sideX : msgItem.sideX + avatar.width + 10
                            implicitHeight: msgCol.implicitHeight + 24
                            radius: Math.max(8, theme.radius)
                            color: msgItem.isUser ? Qt.alpha(theme.accent, 0.10) : theme.surface
                            border.width: 1
                            border.color: msgItem.isUser ? Qt.alpha(theme.accent, 0.30) : Qt.rgba(1, 1, 1, 0.05)

                            HoverHandler { id: bubbleHover }

                            ColumnLayout {
                                id: msgCol
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Label {
                                        text: modelData.name || (msgItem.isUser ? qsTr("You") : qsTr("Assistant"))
                                        font.bold: true
                                        font.pixelSize: 13
                                        color: msgItem.isUser ? theme.accent : theme.foreground
                                    }
                                    Label {
                                        text: win.formatTime(modelData.timestamp)
                                        font.pixelSize: 10
                                        color: theme.muted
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

                                    // Hover-only action toolbar
                                    RowLayout {
                                        spacing: 0
                                        opacity: (bubbleHover.hovered || win.editingMsgIndex === modelData.index) ? 1.0 : 0.0
                                        enabled: opacity > 0.5
                                        Behavior on opacity { NumberAnimation { duration: 120 } }

                                        ToolButton {
                                            text: "⧉"
                                            ToolTip.visible: hovered
                                            ToolTip.text: qsTr("Copy")
                                            implicitWidth: 26; implicitHeight: 26
                                            onClicked: win.copyText(msgItem.displayText)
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
                                }

                                // Typing indicator (before first token arrives)
                                Row {
                                    id: typingRow
                                    visible: msgItem.isStreamingThis && msgItem.displayText === "" && msgItem.displayReasoning === ""
                                    spacing: 5
                                    Repeater {
                                        model: 3
                                        delegate: Rectangle {
                                            required property int index
                                            width: 7; height: 7; radius: 3.5
                                            color: theme.accent
                                            SequentialAnimation on opacity {
                                                running: typingRow.visible
                                                loops: Animation.Infinite
                                                PauseAnimation { duration: index * 160 }
                                                NumberAnimation { from: 0.25; to: 1.0; duration: 320 }
                                                NumberAnimation { from: 1.0; to: 0.25; duration: 320 }
                                                PauseAnimation { duration: (2 - index) * 160 }
                                            }
                                        }
                                    }
                                }

                                Image {
                                    visible: (modelData.imageUrl || "") !== ""
                                    source: modelData.imageUrl || ""
                                    Layout.fillWidth: true
                                    Layout.maximumHeight: 420
                                    fillMode: Image.PreserveAspectFit
                                }

                                Rectangle {
                                    id: reasoningBox
                                    property bool userToggled: false
                                    property bool manualExpanded: false
                                    readonly property bool isThinkingNow: isStreamingThis && displayText === ""
                                    readonly property bool expanded: userToggled ? manualExpanded : isThinkingNow

                                    visible: win.editingMsgIndex !== modelData.index && displayReasoning !== ""
                                    Layout.fillWidth: true
                                    implicitHeight: reasoningCol.implicitHeight + 14
                                    color: Qt.rgba(1, 1, 1, 0.04)
                                    border.color: Qt.rgba(1, 1, 1, 0.08)
                                    border.width: 1
                                    radius: Math.max(4, theme.radius - 2)

                                    ColumnLayout {
                                        id: reasoningCol
                                        anchors.fill: parent
                                        anchors.margins: 7
                                        spacing: 4

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6
                                            Label {
                                                text: (reasoningBox.expanded ? "▾ " : "▸ ")
                                                      + (reasoningBox.isThinkingNow ? qsTr("Thinking…") : qsTr("Reasoning"))
                                                color: theme.accent
                                                font.pixelSize: 12
                                                font.bold: true
                                            }
                                            Item { Layout.fillWidth: true }
                                            MouseArea {
                                                Layout.fillWidth: true
                                                Layout.fillHeight: true
                                            }
                                        }

                                        TextEdit {
                                            visible: reasoningBox.expanded
                                            Layout.fillWidth: true
                                            readOnly: true
                                            selectByMouse: true
                                            wrapMode: Text.Wrap
                                            text: displayReasoning
                                            color: theme.foreground
                                            opacity: 0.78
                                            font.pixelSize: 12
                                        }
                                    }

                                    MouseArea {
                                        anchors.top: parent.top
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        height: 28
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            reasoningBox.manualExpanded = !reasoningBox.expanded
                                            reasoningBox.userToggled = true
                                        }
                                    }
                                }

                                TextEdit {
                                    visible: win.editingMsgIndex !== modelData.index
                                    Layout.fillWidth: true
                                    readOnly: true
                                    selectByMouse: true
                                    wrapMode: Text.Wrap
                                    textFormat: Text.MarkdownText
                                    text: displayText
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
                    } // end ListView

                    // Empty state
                    ColumnLayout {
                        visible: backend.messages.length === 0
                        anchors.centerIn: parent
                        spacing: 10
                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: "🔥"
                            font.pixelSize: 42
                            opacity: 0.8
                        }
                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: backend.activeOwnerId.length > 0 ? qsTr("Say something to begin") : qsTr("Pick a character to start")
                            font.pixelSize: 16
                            font.bold: true
                            color: theme.foreground
                        }
                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("Ctrl+I imports a card · Ctrl+K filters · /help lists commands")
                            font.pixelSize: 12
                            color: theme.muted
                        }
                    }

                    // Jump to latest
                    RoundButton {
                        visible: !msgList.followBottom && backend.messages.length > 0
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: 18
                        text: "↓"
                        font.pixelSize: 16
                        highlighted: true
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Jump to latest")
                        onClicked: {
                            msgList.followBottom = true
                            msgList.scrollToBottom()
                        }
                    }
                } // end Message Feed Item

                // Bottom Composer
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(260, Math.max(96, composerCol.implicitHeight + 20))
                    color: theme.surface

                    ColumnLayout {
                        id: composerCol
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 6

                        Flow {
                            visible: backend.quickReplies.length > 0
                            Layout.fillWidth: true
                            spacing: 6
                            Repeater {
                                model: backend.quickReplies
                                delegate: Button {
                                    required property var modelData
                                    text: modelData.label
                                    flat: true
                                    font.pixelSize: 11
                                    implicitHeight: 26
                                    enabled: !backend.streaming
                                    onClicked: backend.runQuickReply(modelData.command)
                                }
                            }
                        }

                        RowLayout {
                            visible: backend.pendingAttachment.length > 0
                            Layout.fillWidth: true
                            Label {
                                text: "📎 " + backend.pendingAttachment
                                color: theme.accent
                                font.pixelSize: 11
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }
                            ToolButton { text: "×"; onClicked: backend.clearAttachment() }
                        }

                        // Quick actions
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            Button {
                                text: "✦ " + qsTr("Impersonate")
                                flat: true
                                font.pixelSize: 12
                                implicitHeight: 28
                                enabled: !backend.streaming
                                onClicked: backend.impersonateUser()
                            }
                            Button {
                                text: "↪ " + qsTr("Continue")
                                flat: true
                                font.pixelSize: 12
                                implicitHeight: 28
                                enabled: !backend.streaming && backend.messages.length > 0
                                onClicked: backend.continueLast()
                            }
                            Button {
                                text: "↻ " + qsTr("Regenerate")
                                flat: true
                                font.pixelSize: 12
                                implicitHeight: 28
                                enabled: !backend.streaming && backend.messages.length > 0
                                onClicked: backend.regenerateLast()
                            }
                            Item { Layout.fillWidth: true }
                            Label {
                                visible: composer.text.length > 0
                                text: qsTr("%1 chars · ~%2 tok").arg(composer.text.length).arg(Math.ceil(composer.text.length / 4))
                                font.pixelSize: 11
                                color: theme.muted
                            }
                        }

                        // Input row
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            ToolButton {
                                text: "📎"
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Attach Image (Vision)")
                                onClicked: backend.pickAttachment()
                            }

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

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: Math.min(120, Math.max(42, composer.implicitHeight + 6))
                                radius: Math.max(10, theme.radius)
                                color: theme.background
                                border.width: 1
                                border.color: composer.activeFocus ? theme.accent : Qt.rgba(1, 1, 1, 0.10)
                                Behavior on border.color { ColorAnimation { duration: 120 } }

                                ScrollView {
                                    anchors.fill: parent
                                    anchors.leftMargin: 6
                                    anchors.rightMargin: 6
                                    TextArea {
                                        id: composer
                                        placeholderText: qsTr("Write a message or /help…")
                                        wrapMode: TextEdit.Wrap
                                        background: Item {}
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
                            }

                            RoundButton {
                                text: backend.streaming ? "■" : "➤"
                                font.pixelSize: 16
                                highlighted: true
                                enabled: backend.streaming || composer.text.trim().length > 0
                                ToolTip.visible: hovered
                                ToolTip.text: backend.streaming ? qsTr("Stop") : qsTr("Send")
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
