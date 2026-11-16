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

    property int selectedBookIndex: 0

    MouseArea { anchors.fill: parent; onClicked: root.closed() }

    Rectangle {
        width: Math.min(680, parent.width - 48)
        height: Math.min(600, parent.height - 48)
        anchors.centerIn: parent
        color: theme.surface
        radius: theme.radius

        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                Label { text: qsTr("World Info / Lorebooks"); font.pixelSize: 18; font.bold: true; color: theme.foreground; Layout.fillWidth: true }
                TextField { id: newBookName; placeholderText: qsTr("New Lorebook Name"); Layout.preferredWidth: 180 }
                Button {
                    text: qsTr("Create")
                    onClicked: {
                        if (newBookName.text.trim().length > 0) {
                            backend.createLorebook(newBookName.text)
                            newBookName.text = ""
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                ComboBox {
                    id: bookSelector
                    Layout.fillWidth: true
                    model: backend.lorebooks
                    textRole: "name"
                    onActivated: function(idx) { root.selectedBookIndex = idx }
                }
                Button {
                    text: qsTr("Link to Character")
                    enabled: backend.lorebooks.length > 0 && !backend.isGroupActive
                    onClicked: {
                        var b = backend.lorebooks[root.selectedBookIndex]
                        if (b) backend.linkLorebookToCharacter(b.id)
                    }
                }
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
                model: backend.lorebooks.length > root.selectedBookIndex ? backend.lorebooks[root.selectedBookIndex].entries : []
                delegate: Rectangle {
                    required property var modelData
                    width: parent ? parent.width : 400
                    height: 64
                    color: theme.surfaceAlt
                    radius: Math.min(4, theme.radius)
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        ColumnLayout {
                            Layout.fillWidth: true
                            Label {
                                text: (modelData.comment || qsTr("Entry")) + " [" + (modelData.key || []).join(", ") + "]"
                                font.bold: true
                                font.pixelSize: 12
                                color: theme.accent
                                elide: Text.ElideRight
                            }
                            Label {
                                text: modelData.content || ""
                                font.pixelSize: 12
                                color: theme.foreground
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }
                        ToolButton {
                            text: "×"
                            onClicked: {
                                var b = backend.lorebooks[root.selectedBookIndex]
                                if (b) backend.deleteLoreEntry(b.id, modelData.id)
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                TextField { id: entryKeys; Layout.preferredWidth: 160; placeholderText: qsTr("Keywords (comma-sep)") }
                TextField { id: entryContent; Layout.fillWidth: true; placeholderText: qsTr("Lore content injected into prompt…") }
                Button {
                    text: qsTr("Add Entry")
                    highlighted: true
                    enabled: backend.lorebooks.length > root.selectedBookIndex
                    onClicked: {
                        var b = backend.lorebooks[root.selectedBookIndex]
                        if (b && entryContent.text.trim().length > 0) {
                            backend.saveLoreEntry(b.id, {
                                comment: entryKeys.text.split(",")[0] || "Entry",
                                keys: entryKeys.text,
                                content: entryContent.text,
                                enabled: true
                            })
                            entryKeys.text = ""
                            entryContent.text = ""
                        }
                    }
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                Button { text: qsTr("Close"); flat: true; onClicked: root.closed() }
            }
        }
    }
}
