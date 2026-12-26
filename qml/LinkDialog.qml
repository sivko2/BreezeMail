import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BreezeMail.Core

// Shows where a link of a mail really leads before the browser opens it
Dialog {
    id: dialog

    property string url: ""
    property string host: ""

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    width: 520
    title: qsTr("Open this link?")

    ColumnLayout {
        width: parent.width
        spacing: 10

        Label {
            text: qsTr("The link leads to this website. Go on only if you know it:")
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Label {
            text: dialog.host
            textFormat: Text.PlainText
            font.pixelSize: 20
            font.weight: Font.DemiBold
            wrapMode: Text.WrapAnywhere
            Layout.fillWidth: true
        }

        Label {
            text: dialog.url
            textFormat: Text.PlainText
            opacity: 0.7
            font.pixelSize: 12
            wrapMode: Text.WrapAnywhere
            maximumLineCount: 6
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
    }

    footer: RowLayout {
        spacing: 8

        PushButton {
            text: qsTr("Copy")
            flat: true
            Layout.leftMargin: 16
            Layout.bottomMargin: 12
            onClicked: {
                Mail.copyText(dialog.url)
                dialog.close()
            }
        }

        Item { Layout.fillWidth: true }

        PushButton {
            text: qsTr("Open in browser")
            highlighted: true
            Layout.bottomMargin: 12
            onClicked: {
                dialog.close()
                Mail.openLink(dialog.url)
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
