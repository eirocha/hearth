import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root
    anchors.fill: parent
    color: Qt.rgba(0, 0, 0, 0.72)
    z: 70

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    signal closed()

    MouseArea { anchors.fill: parent; onClicked: root.closed() }

    Rectangle {
        width: 440
        height: 360
        anchors.centerIn: parent
        color: theme.surface
        radius: theme.radius

        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 22
            spacing: 12

            Label {
                text: qsTr("Keyboard Shortcuts")
                font.pixelSize: 18
                font.bold: true
                color: theme.foreground
            }

            GridLayout {
                columns: 2
                columnSpacing: 20
                rowSpacing: 8
                Layout.fillWidth: true

                Label { text: "Enter"; color: theme.accent; font.bold: true }
                Label { text: qsTr("Send message"); color: theme.foreground }

                Label { text: "Shift + Enter"; color: theme.accent; font.bold: true }
                Label { text: qsTr("Insert newline"); color: theme.foreground }

                Label { text: "Ctrl + N"; color: theme.accent; font.bold: true }
                Label { text: qsTr("New chat"); color: theme.foreground }

                Label { text: "Ctrl + R"; color: theme.accent; font.bold: true }
                Label { text: qsTr("Regenerate last reply"); color: theme.foreground }

                Label { text: "Ctrl + K"; color: theme.accent; font.bold: true }
                Label { text: qsTr("Filter characters"); color: theme.foreground }

                Label { text: "Ctrl + I"; color: theme.accent; font.bold: true }
                Label { text: qsTr("Import character card"); color: theme.foreground }

                Label { text: "Ctrl + ,"; color: theme.accent; font.bold: true }
                Label { text: qsTr("Settings"); color: theme.foreground }

                Label { text: "Esc"; color: theme.accent; font.bold: true }
                Label { text: qsTr("Stop generation / close dialog"); color: theme.foreground }

                Label { text: "F1 / Ctrl + ?"; color: theme.accent; font.bold: true }
                Label { text: qsTr("Toggle this help"); color: theme.foreground }

                Label { text: "Ctrl + Q"; color: theme.accent; font.bold: true }
                Label { text: qsTr("Quit"); color: theme.foreground }
            }

            Item { Layout.fillHeight: true }

            Button {
                Layout.alignment: Qt.AlignRight
                text: qsTr("Close")
                flat: true
                onClicked: root.closed()
            }
        }
    }
}
