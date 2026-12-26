import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Window
import BreezeMail.Core

// Yes / No question before BreezeMail exits
Window {
    id: dialog

    title: qsTr("Exit BreezeMail")
    width: 420
    // Some languages need more lines
    height: Math.max(220, column.implicitHeight + 40)
    minimumWidth: 420
    minimumHeight: height
    maximumWidth: 420
    maximumHeight: height
    modality: Qt.ApplicationModal
    flags: Qt.Dialog | Qt.WindowTitleHint | Qt.WindowCloseButtonHint

    Material.theme: Settings.darkMode ? Material.Dark : Material.Light
    Material.accent: Material.LightBlue
    color: Material.backgroundColor

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 20
        spacing: 10

        RowLayout {
            spacing: 14
            Layout.fillWidth: true

            Image {
                source: "qrc:/qt/qml/BreezeMail/resources/icons/breezemail.svg"
                sourceSize: Qt.size(48, 48)
                Layout.alignment: Qt.AlignTop
            }

            ColumnLayout {
                spacing: 4
                Layout.fillWidth: true

                Label {
                    text: qsTr("Do you really want to exit BreezeMail?")
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                Label {
                    text: qsTr("You will not be told about new mail. Mails, pictures and passwords that are not saved are wiped from memory; unsent mails are lost.")
                    wrapMode: Text.WordWrap
                    opacity: 0.8
                    Layout.fillWidth: true
                }
            }
        }

        Item { Layout.fillHeight: true }

        RowLayout {
            spacing: 8
            Layout.alignment: Qt.AlignRight

            PushButton {
                text: qsTr("Yes")
                highlighted: true
                onClicked: Qt.quit()
            }

            PushButton {
                text: qsTr("No")
                focus: true
                onClicked: dialog.close()
            }
        }
    }
}
