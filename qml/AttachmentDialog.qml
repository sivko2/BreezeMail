import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BreezeMail.Core

// Asks whether an attachment shall be opened with another program or saved
Dialog {
    id: dialog

    property string name: ""

    signal openChosen()
    signal saveChosen()

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    width: 520
    title: qsTr("Open or save this attachment?")

    ColumnLayout {
        width: parent.width
        spacing: 10

        Label {
            text: dialog.name
            textFormat: Text.PlainText
            font.pixelSize: 16
            font.weight: Font.DemiBold
            wrapMode: Text.WrapAnywhere
            maximumLineCount: 4
            elide: Text.ElideRight
            Layout.fillWidth: true
        }

        Label {
            text: qsTr("Open only attachments you expect. The program that Windows uses for this type of file will show it.")
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Label {
            text: qsTr("For this, BreezeMail writes a temporary copy to the disk and deletes it when it exits. The other program may remember the file name or keep a copy of its own.")
            wrapMode: Text.WordWrap
            font.pixelSize: 12
            opacity: 0.8
            Layout.fillWidth: true
        }
    }

    footer: RowLayout {
        spacing: 8

        PushButton {
            objectName: "openAttachment"
            text: qsTr("Open")
            Layout.leftMargin: 16
            Layout.bottomMargin: 12
            onClicked: {
                dialog.close()
                dialog.openChosen()
            }
        }

        Item { Layout.fillWidth: true }

        PushButton {
            text: qsTr("Save")
            highlighted: true
            Layout.bottomMargin: 12
            onClicked: {
                dialog.close()
                dialog.saveChosen()
            }
        }

        PushButton {
            text: qsTr("Cancel")
            focus: true
            Layout.bottomMargin: 12
            Layout.rightMargin: 16
            onClicked: dialog.close()
        }
    }
}
