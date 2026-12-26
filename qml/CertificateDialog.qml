import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BreezeMail.Core

// Shows how the connection to the mail server is encrypted and who vouches for the server
Dialog {
    id: dialog

    property var info: ({})

    function show(account) {
        info = Mail.securityInfo(account)
        open()
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    width: 600
    height: Math.min(implicitHeight, parent ? parent.height - 40 : 600)
    title: info.host ? qsTr("Secure connection to %1").arg(info.host) : qsTr("Not connected")

    ScrollView {
        id: scroll
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scroll.availableWidth
            spacing: 12

            Label {
                visible: !!dialog.info.host
                text: qsTr("%1, %2").arg(dialog.info.protocol || "").arg(dialog.info.cipher || "")
                textFormat: Text.PlainText
                Layout.fillWidth: true
            }

            Repeater {
                model: dialog.info.chain || []

                delegate: ColumnLayout {
                    id: certificate

                    required property var modelData
                    required property int index

                    spacing: 2
                    Layout.fillWidth: true

                    Label {
                        text: certificate.index === 0 ? qsTr("Certificate of the server") : qsTr("Vouched for by")
                        color: Material.accentColor
                        font.pixelSize: 12
                    }

                    Label {
                        text: certificate.modelData.subject
                        textFormat: Text.PlainText
                        font.weight: Font.DemiBold
                        wrapMode: Text.WrapAnywhere
                        Layout.fillWidth: true
                    }

                    Label {
                        text: qsTr("Issued by %1, valid from %2 to %3").arg(certificate.modelData.issuer)
                              .arg(certificate.modelData.from).arg(certificate.modelData.until)
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        font.pixelSize: 12
                        Layout.fillWidth: true
                    }

                    Label {
                        visible: certificate.index === 0 && certificate.modelData.names.length > 0
                        text: qsTr("Names: %1").arg(certificate.modelData.names)
                        textFormat: Text.PlainText
                        wrapMode: Text.WrapAnywhere
                        font.pixelSize: 12
                        Layout.fillWidth: true
                    }

                    Label {
                        text: "SHA-256 " + certificate.modelData.fingerprint
                        textFormat: Text.PlainText
                        wrapMode: Text.WrapAnywhere
                        opacity: 0.6
                        font.pixelSize: 11
                        Layout.fillWidth: true
                    }
                }
            }
        }
    }

    footer: RowLayout {
        Item { Layout.fillWidth: true }

        PushButton {
            text: qsTr("Close")
            Layout.bottomMargin: 12
            Layout.rightMargin: 16
            onClicked: dialog.close()
        }
    }
}
