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

    onVisibleChanged: {
        if (visible) {
            const cfg = backend.config
            providerBox.currentIndex = Math.max(0, providerBox.model.indexOf(cfg.provider || "ollama"))
            baseUrlField.text = cfg.baseUrl || "http://127.0.0.1:11434"
            apiKeyField.text = cfg.apiKey || ""
            modelField.text = cfg.model || "llama3.2"
            userNameField.text = cfg.userName || "User"
            ragCheck.checked = cfg.ragEnabled !== false
            ttsProviderBox.currentIndex = Math.max(0, ttsProviderBox.model.indexOf(cfg.ttsProvider || "local"))
            ttsUrlField.text = cfg.ttsUrl || ""
            imgProviderBox.currentIndex = Math.max(0, imgProviderBox.model.indexOf(cfg.imageProvider || "ovms"))
            imgUrlField.text = cfg.imageUrl || "http://127.0.0.1:9000/v3/images/generations"
            imgModelField.text = cfg.imageModel || "Juggernaut-XL-v9"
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

                    TextField { id: userNameField; Layout.fillWidth: true; placeholderText: qsTr("Your Persona Name ({{user}})") }

                    Label { text: qsTr("Presets & Memory"); font.pixelSize: 12; font.bold: true; color: theme.accent }
                    RowLayout {
                        Layout.fillWidth: true
                        ComboBox {
                            Layout.fillWidth: true
                            model: backend.presets
                            textRole: "name"
                            onActivated: function(idx) {
                                backend.selectPreset(backend.presets[idx].id)
                            }
                        }
                        Button { text: qsTr("Clear RAG Memory"); flat: true; onClicked: backend.purgeActiveMemory() }
                    }
                    CheckBox { id: ragCheck; text: qsTr("Enable Local Vector Memory (RAG)") }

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
                            ttsProvider: ttsProviderBox.currentText,
                            ttsUrl: ttsUrlField.text,
                            imageProvider: imgProviderBox.currentText,
                            imageUrl: imgUrlField.text,
                            imageModel: imgModelField.text
                        })
                        root.closed()
                    }
                }
            }
        }
    }
}
