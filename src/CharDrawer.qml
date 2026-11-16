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

    property bool isNew: false
    property string editId: ""

    function openNew() {
        isNew = true
        editId = ""
        nameField.text = ""
        descField.text = ""
        persField.text = ""
        scenField.text = ""
        firstMsgField.text = ""
        sysField.text = ""
    }

    function openEdit(c) {
        isNew = false
        editId = c.id || ""
        nameField.text = c.name || ""
        descField.text = c.description || ""
        persField.text = c.personality || ""
        scenField.text = c.scenario || ""
        firstMsgField.text = c.firstMessage || ""
        sysField.text = c.systemPrompt || ""
    }

    MouseArea { anchors.fill: parent; onClicked: root.closed() }

    Rectangle {
        width: Math.min(620, parent.width - 48)
        height: Math.min(640, parent.height - 48)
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
                Label {
                    text: root.isNew ? qsTr("New Character") : qsTr("Edit Character")
                    font.pixelSize: 18
                    font.bold: true
                    color: theme.foreground
                    Layout.fillWidth: true
                }
                Button {
                    visible: !root.isNew
                    text: qsTr("Export Card")
                    flat: true
                    onClicked: backend.exportCharacterDialog(root.editId)
                }
                Button {
                    visible: !root.isNew
                    text: qsTr("Delete")
                    flat: true
                    onClicked: {
                        backend.deleteCharacter(root.editId)
                        root.closed()
                    }
                }
            }

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                ColumnLayout {
                    width: parent.width - 16
                    spacing: 10

                    TextField { id: nameField; Layout.fillWidth: true; placeholderText: qsTr("Name") }
                    TextArea { id: descField; Layout.fillWidth: true; Layout.minimumHeight: 80; placeholderText: qsTr("Description"); wrapMode: TextEdit.Wrap }
                    TextArea { id: persField; Layout.fillWidth: true; Layout.minimumHeight: 60; placeholderText: qsTr("Personality"); wrapMode: TextEdit.Wrap }
                    TextArea { id: scenField; Layout.fillWidth: true; Layout.minimumHeight: 60; placeholderText: qsTr("Scenario"); wrapMode: TextEdit.Wrap }
                    TextArea { id: firstMsgField; Layout.fillWidth: true; Layout.minimumHeight: 80; placeholderText: qsTr("First Message"); wrapMode: TextEdit.Wrap }
                    TextArea { id: sysField; Layout.fillWidth: true; Layout.minimumHeight: 70; placeholderText: qsTr("Character System Prompt"); wrapMode: TextEdit.Wrap }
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
                        if (root.isNew) {
                            backend.createCharacter(nameField.text, descField.text, persField.text,
                                                    scenField.text, firstMsgField.text, sysField.text)
                        } else {
                            backend.updateCharacter(root.editId, {
                                name: nameField.text,
                                description: descField.text,
                                personality: persField.text,
                                scenario: scenField.text,
                                firstMessage: firstMsgField.text,
                                systemPrompt: sysField.text
                            })
                        }
                        root.closed()
                    }
                }
            }
        }
    }
}
