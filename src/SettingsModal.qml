import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root
    anchors.fill: parent
    color: Qt.rgba(0, 0, 0, 0.65)
    z: 40

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    signal closed()

    function loadActivePresetFields() {
        const list = backend.presets || []
        const activeId = backend.config.activePresetId || "default"
        let p = list.length > 0 ? list[0] : {}
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === activeId) {
                p = list[i]
                presetBox.currentIndex = i
                break
            }
        }
        presetNameField.text = p.name || "Balanced (Default)"
        tempField.text = String(p.temperature !== undefined ? p.temperature : 0.75)
        topPField.text = String(p.topP !== undefined ? p.topP : 0.95)
        topKField.text = String(p.topK !== undefined ? p.topK : 40)
        minPField.text = String(p.minP !== undefined ? p.minP : 0.05)
        repeatField.text = String(p.repeatPenalty !== undefined ? p.repeatPenalty : 1.08)
        maxTokensField.text = String(p.maxTokens !== undefined ? p.maxTokens : 4096)
        ctxLimitField.text = String(p.contextLimit !== undefined ? p.contextLimit : 8192)
        thinkingCheck.checked = p.enableThinking !== false
        stopsField.text = (p.stopSequences || []).join(", ")
        sysPromptArea.text = p.systemPrompt || ""
        authorsNoteArea.text = p.authorsNote || ""
        authorsDepthField.text = String(p.authorsNoteDepth !== undefined ? p.authorsNoteDepth : 2)
        promptOrderField.text = p.promptOrder || "system,persona,world,char,summary,rag,examples,post"
        instructBox.currentIndex = Math.max(0, instructBox.model.indexOf(p.instructTemplate || "none"))
        prefillField.text = p.assistantPrefill || ""
        logitBiasField.text = p.logitBias || ""
    }

    function loadActivePersonaFields() {
        const list = backend.personas || []
        const activeId = backend.activePersonaId || "default"
        let p = list.length > 0 ? list[0] : { id: "default", name: backend.config.userName || "User", description: "" }
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === activeId) {
                p = list[i]
                personaBox.currentIndex = i
                break
            }
        }
        userNameField.text = p.name || "User"
        personaDescArea.text = p.description || ""
    }

    onVisibleChanged: {
        if (visible) {
            const cfg = backend.config
            providerBox.currentIndex = Math.max(0, providerBox.model.indexOf(cfg.provider || "ollama"))
            baseUrlField.text = cfg.baseUrl || "http://127.0.0.1:11434"
            apiKeyField.text = cfg.apiKey || ""
            modelField.text = cfg.model || "llama3.2"
            ragCheck.checked = cfg.ragEnabled !== false
            embeddingModelField.text = cfg.embeddingModel || ""
            auxProviderBox.currentIndex = Math.max(0, auxProviderBox.model.indexOf(cfg.auxProvider || "llamacpp"))
            auxUrlField.text = cfg.auxBaseUrl || ""
            auxModelField.text = cfg.auxModel || ""
            ttsProviderBox.currentIndex = Math.max(0, ttsProviderBox.model.indexOf(cfg.ttsProvider || "local"))
            ttsUrlField.text = cfg.ttsUrl || ""
            imgProviderBox.currentIndex = Math.max(0, imgProviderBox.model.indexOf(cfg.imageProvider || "ovms"))
            imgUrlField.text = cfg.imageUrl || "http://127.0.0.1:9000/v3/images/generations"
            imgModelField.text = cfg.imageModel || "Juggernaut-XL-v9"
            autoTranslateField.text = cfg.autoTranslateLang || ""
            loadActivePersonaFields()
            loadActivePresetFields()
        }
    }

    MouseArea { anchors.fill: parent; onClicked: root.closed() }

    Rectangle {
        width: Math.min(640, parent.width - 48)
        height: Math.min(640, parent.height - 48)
        anchors.centerIn: parent
        color: theme.surface
        radius: theme.radius

        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 12

            Label { text: qsTr("Settings & Connections"); font.pixelSize: 18; font.bold: true; color: theme.foreground }

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                ColumnLayout {
                    width: parent.width - 16
                    spacing: 10

                    Label { text: qsTr("LLM Backend"); font.pixelSize: 12; font.bold: true; color: theme.accent }
                    ComboBox {
                        id: providerBox
                        Layout.fillWidth: true
                        model: ["ollama", "openai", "llamacpp", "openrouter", "anthropic", "gemini"]
                    }
                    TextField { id: baseUrlField; Layout.fillWidth: true; placeholderText: qsTr("Base URL") }
                    TextField { id: apiKeyField; Layout.fillWidth: true; placeholderText: qsTr("API Key (optional for local)"); echoMode: TextInput.Password }

                    RowLayout {
                        Layout.fillWidth: true
                        TextField { id: modelField; Layout.fillWidth: true; placeholderText: qsTr("Model ID") }
                        Button { text: qsTr("Fetch Models"); onClicked: backend.refreshModels() }
                    }

                    ComboBox {
                        visible: backend.availableModels.length > 0
                        Layout.fillWidth: true
                        model: backend.availableModels
                        onActivated: modelField.text = currentText
                    }

                    Label { text: qsTr("User Personas"); font.pixelSize: 12; font.bold: true; color: theme.accent }
                    RowLayout {
                        Layout.fillWidth: true
                        ComboBox {
                            id: personaBox
                            Layout.fillWidth: true
                            model: backend.personas
                            textRole: "name"
                            onActivated: function(idx) {
                                backend.selectPersona(backend.personas[idx].id)
                                loadActivePersonaFields()
                            }
                        }
                        Button {
                            text: qsTr("New")
                            flat: true
                            onClicked: {
                                backend.savePersona({ name: "New Persona", description: "" })
                                loadActivePersonaFields()
                            }
                        }
                        Button {
                            text: qsTr("Save Persona")
                            onClicked: backend.savePersona({
                                id: backend.activePersonaId,
                                name: userNameField.text,
                                description: personaDescArea.text
                            })
                        }
                    }
                    TextField { id: userNameField; Layout.fillWidth: true; placeholderText: qsTr("Your Persona Name ({{user}})") }
                    TextArea {
                        id: personaDescArea
                        Layout.fillWidth: true
                        Layout.preferredHeight: 56
                        wrapMode: TextEdit.Wrap
                        placeholderText: qsTr("Persona description (appearance, background…)")
                    }

                    Label { text: qsTr("Presets & Sampling"); font.pixelSize: 12; font.bold: true; color: theme.accent }
                    RowLayout {
                        Layout.fillWidth: true
                        ComboBox {
                            id: presetBox
                            Layout.fillWidth: true
                            model: backend.presets
                            textRole: "name"
                            onActivated: function(idx) {
                                backend.selectPreset(backend.presets[idx].id)
                                loadActivePresetFields()
                            }
                        }
                        Button {
                            text: qsTr("Save Preset")
                            onClicked: {
                                const stops = stopsField.text.split(",").map(s => s.trim()).filter(s => s.length > 0)
                                backend.savePreset({
                                    id: backend.config.activePresetId || "default",
                                    name: presetNameField.text,
                                    temperature: parseFloat(tempField.text) || 0.75,
                                    topP: parseFloat(topPField.text) || 0.95,
                                    topK: parseInt(topKField.text) || 40,
                                    minP: parseFloat(minPField.text) || 0.05,
                                    repeatPenalty: parseFloat(repeatField.text) || 1.08,
                                    maxTokens: parseInt(maxTokensField.text) || 4096,
                                    contextLimit: parseInt(ctxLimitField.text) || 8192,
                                    enableThinking: thinkingCheck.checked,
                                    stopSequences: stops,
                                    systemPrompt: sysPromptArea.text,
                                    authorsNote: authorsNoteArea.text,
                                    authorsNoteDepth: parseInt(authorsDepthField.text) || 2,
                                    promptOrder: promptOrderField.text,
                                    instructTemplate: instructBox.currentText,
                                    assistantPrefill: prefillField.text,
                                    logitBias: logitBiasField.text
                                })
                            }
                        }
                    }
                    TextField { id: presetNameField; Layout.fillWidth: true; placeholderText: qsTr("Preset Name") }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: 4
                        columnSpacing: 8
                        rowSpacing: 6
                        Label { text: "Temp"; color: theme.muted; font.pixelSize: 11 }
                        TextField { id: tempField; Layout.fillWidth: true }
                        Label { text: "Top P"; color: theme.muted; font.pixelSize: 11 }
                        TextField { id: topPField; Layout.fillWidth: true }
                        Label { text: "Top K"; color: theme.muted; font.pixelSize: 11 }
                        TextField { id: topKField; Layout.fillWidth: true }
                        Label { text: "Min P"; color: theme.muted; font.pixelSize: 11 }
                        TextField { id: minPField; Layout.fillWidth: true }
                        Label { text: "Repeat"; color: theme.muted; font.pixelSize: 11 }
                        TextField { id: repeatField; Layout.fillWidth: true }
                        Label { text: "Max Tok"; color: theme.muted; font.pixelSize: 11 }
                        TextField { id: maxTokensField; Layout.fillWidth: true }
                        Label { text: "Context"; color: theme.muted; font.pixelSize: 11 }
                        TextField { id: ctxLimitField; Layout.fillWidth: true }
                        Label { text: qsTr("AN Depth"); color: theme.muted; font.pixelSize: 11 }
                        TextField { id: authorsDepthField; Layout.fillWidth: true }
                    }
                    CheckBox { id: thinkingCheck; text: qsTr("Enable Reasoning / Thinking") }
                    TextField { id: stopsField; Layout.fillWidth: true; placeholderText: qsTr("Stop sequences (comma-sep)") }
                    TextArea {
                        id: sysPromptArea
                        Layout.fillWidth: true
                        Layout.preferredHeight: 68
                        wrapMode: TextEdit.Wrap
                        placeholderText: qsTr("System Prompt ({{char}}, {{user}}, {{time}}, {{random:a,b}})")
                    }
                    TextArea {
                        id: authorsNoteArea
                        Layout.fillWidth: true
                        Layout.preferredHeight: 54
                        wrapMode: TextEdit.Wrap
                        placeholderText: qsTr("Author's Note (injected at AN Depth)")
                    }
                    TextField { id: promptOrderField; Layout.fillWidth: true; placeholderText: qsTr("Prompt Order (system,persona,world,char,summary,rag,examples,post)") }
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: qsTr("Instruct"); color: theme.muted; font.pixelSize: 11 }
                        ComboBox { id: instructBox; Layout.fillWidth: true; model: ["none", "chatml", "llama3", "gemma", "alpaca"] }
                    }
                    TextField { id: prefillField; Layout.fillWidth: true; placeholderText: qsTr("Assistant Prefill (optional)") }
                    TextField { id: logitBiasField; Layout.fillWidth: true; placeholderText: qsTr("Logit Bias (e.g. 1234:-5, 5678:2)") }

                    Label { text: qsTr("Memory & Data Bank (RAG)"); font.pixelSize: 12; font.bold: true; color: theme.accent }
                    CheckBox { id: ragCheck; text: qsTr("Enable Local Vector Memory (RAG)") }
                    TextField { id: embeddingModelField; Layout.fillWidth: true; placeholderText: qsTr("Embedding Model (optional, e.g. embed)") }

                    Label { text: qsTr("Auxiliary Model (NPU / Local Fold & Summary)"); font.pixelSize: 12; font.bold: true; color: theme.accent }
                    ComboBox { id: auxProviderBox; Layout.fillWidth: true; model: ["llamacpp", "openai", "ollama"] }
                    TextField { id: auxUrlField; Layout.fillWidth: true; placeholderText: qsTr("Auxiliary Base URL (optional, e.g. http://127.0.0.1:8080)") }
                    TextField { id: auxModelField; Layout.fillWidth: true; placeholderText: qsTr("Auxiliary Model ID (e.g. LFM3-1.7B)") }
                    RowLayout {
                        Layout.fillWidth: true
                        Button { text: qsTr("Import Document to RAG"); onClicked: backend.importRagDocument() }
                        Button { text: qsTr("Reindex RAG"); flat: true; onClicked: backend.reindexActiveMemory() }
                        Button { text: qsTr("Clear RAG Memory"); flat: true; onClicked: backend.purgeActiveMemory() }
                        Label { text: qsTr("%1 chunks").arg(backend.ragChunkCount); color: theme.muted; font.pixelSize: 11 }
                    }

                    Label { text: qsTr("RegEx Post-Processing"); font.pixelSize: 12; font.bold: true; color: theme.accent }
                    RowLayout {
                        Layout.fillWidth: true
                        TextField { id: rxPatternField; Layout.fillWidth: true; placeholderText: qsTr("Pattern (regex)") }
                        TextField { id: rxReplaceField; Layout.fillWidth: true; placeholderText: qsTr("Replacement") }
                        ComboBox { id: rxPlaceBox; model: ["output", "input", "prompt"] }
                        Button {
                            text: qsTr("Add")
                            onClicked: {
                                if (rxPatternField.text.trim().length > 0) {
                                    backend.saveRegexRule({
                                        pattern: rxPatternField.text,
                                        replacement: rxReplaceField.text,
                                        placement: rxPlaceBox.currentText,
                                        enabled: true
                                    })
                                    rxPatternField.text = ""
                                    rxReplaceField.text = ""
                                }
                            }
                        }
                    }
                    Repeater {
                        model: backend.regexRules
                        delegate: RowLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            Label {
                                Layout.fillWidth: true
                                text: "[" + modelData.placement + "] /" + modelData.pattern + "/ → \"" + modelData.replacement + "\""
                                color: theme.foreground
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                            ToolButton {
                                text: "×"
                                onClicked: backend.deleteRegexRule(modelData.id)
                            }
                        }
                    }

                    Label { text: qsTr("Quick Replies (STscript)"); font.pixelSize: 12; font.bold: true; color: theme.accent }
                    RowLayout {
                        Layout.fillWidth: true
                        TextField { id: qrLabelField; Layout.preferredWidth: 120; placeholderText: qsTr("Label") }
                        TextField { id: qrScriptField; Layout.fillWidth: true; placeholderText: qsTr("Text or commands separated by |") }
                        Button {
                            text: qsTr("Add")
                            onClicked: {
                                if (qrLabelField.text.trim().length > 0 && qrScriptField.text.trim().length > 0) {
                                    backend.saveQuickReply({ label: qrLabelField.text.trim(), command: qrScriptField.text.trim() })
                                    qrLabelField.text = ""
                                    qrScriptField.text = ""
                                }
                            }
                        }
                    }
                    Repeater {
                        model: backend.quickReplies
                        delegate: RowLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            Label {
                                Layout.fillWidth: true
                                text: modelData.label + ": " + modelData.command
                                color: theme.foreground
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                            ToolButton {
                                text: "×"
                                onClicked: backend.deleteQuickReply(modelData.id)
                            }
                        }
                    }

                    Label { text: qsTr("Appearance & Translation"); font.pixelSize: 12; font.bold: true; color: theme.accent }
                    RowLayout {
                        Layout.fillWidth: true
                        Button { text: qsTr("Choose Background"); onClicked: backend.pickChatBackground() }
                        Button { text: qsTr("Clear Background"); flat: true; onClicked: backend.clearChatBackground() }
                    }
                    TextField { id: autoTranslateField; Layout.fillWidth: true; placeholderText: qsTr("Auto-Translate Output (e.g. pt-BR, empty = off)") }

                    Label { text: qsTr("Voice & Image Generation"); font.pixelSize: 12; font.bold: true; color: theme.accent }
                    ComboBox { id: ttsProviderBox; Layout.fillWidth: true; model: ["local", "openai"] }
                    TextField { id: ttsUrlField; Layout.fillWidth: true; placeholderText: qsTr("TTS Endpoint URL") }
                    ComboBox { id: imgProviderBox; Layout.fillWidth: true; model: ["ovms", "comfyui", "openai"] }
                    TextField { id: imgUrlField; Layout.fillWidth: true; placeholderText: qsTr("Image Endpoint URL") }
                    TextField { id: imgModelField; Layout.fillWidth: true; placeholderText: qsTr("Image Model / Checkpoint") }
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                Button { text: qsTr("Cancel"); flat: true; onClicked: root.closed() }
                Button {
                    text: qsTr("Save")
                    highlighted: true
                    Material.roundedScale: theme.radius
                    onClicked: {
                        backend.saveConfig({
                            provider: providerBox.currentText,
                            baseUrl: baseUrlField.text,
                            apiKey: apiKeyField.text,
                            model: modelField.text,
                            userName: userNameField.text,
                            ragEnabled: ragCheck.checked,
                            embeddingModel: embeddingModelField.text.trim(),
                            auxProvider: auxProviderBox.currentText,
                            auxBaseUrl: auxUrlField.text.trim(),
                            auxModel: auxModelField.text.trim(),
                            ttsProvider: ttsProviderBox.currentText,
                            ttsUrl: ttsUrlField.text,
                            imageProvider: imgProviderBox.currentText,
                            imageUrl: imgUrlField.text,
                            imageModel: imgModelField.text,
                            autoTranslateLang: autoTranslateField.text.trim()
                        })
                        root.closed()
                    }
                }
            }
        }
    }
}
