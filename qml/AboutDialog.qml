import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Window
import BreezeMail.Core

// About dialog: product, version, copyright, Qt and engine credits
Window {
    id: dialog

    title: AppInfo.fullTitle
    width: 480
    height: 470
    minimumWidth: 480
    minimumHeight: 470
    maximumWidth: 480
    maximumHeight: 470
    modality: Qt.ApplicationModal
    flags: Qt.Dialog | Qt.WindowTitleHint | Qt.WindowCloseButtonHint

    Material.theme: Settings.darkMode ? Material.Dark : Material.Light
    Material.accent: Material.LightBlue
    color: Material.backgroundColor

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 8

        Image {
            source: "qrc:/qt/qml/BreezeMail/resources/icons/breezemail.svg"
            sourceSize: Qt.size(96, 96)
            Layout.alignment: Qt.AlignHCenter
        }

        Label {
            text: AppInfo.productName
            font.pixelSize: 22
            font.weight: Font.DemiBold
            Layout.alignment: Qt.AlignHCenter
        }

        Label {
            text: qsTr("Version %1").arg(AppInfo.version)
            opacity: 0.75
            Layout.alignment: Qt.AlignHCenter
        }

        Label {
            text: AppInfo.tagline
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            Layout.maximumWidth: 432
            font.italic: true
            opacity: 0.85
            Layout.alignment: Qt.AlignHCenter
        }

        Label {
            text: qsTr("A private, light-weight email client")
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            Layout.fillWidth: true
            Layout.topMargin: 6
        }

        Label {
            text: qsTr("Built with Qt %1 (C++ and QML).\nQt is a trademark of The Qt Company Ltd.").arg(AppInfo.qtVersion)
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            opacity: 0.75
            font.pixelSize: 10
            Layout.fillWidth: true
        }

        Label {
            text: qsTr("Local language models run with llama.cpp, © The ggml authors (MIT license).")
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            opacity: 0.75
            font.pixelSize: 10
            Layout.fillWidth: true
        }

        Item { Layout.fillHeight: true }

        RowLayout {
            spacing: 8
            Layout.alignment: Qt.AlignHCenter

            Image {
                source: "qrc:/qt/qml/BreezeMail/resources/images/pronic_apps_logo.png"
                sourceSize.height: 48
                Layout.preferredHeight: 24
                Layout.preferredWidth: 24 * implicitWidth / Math.max(1, implicitHeight)
                fillMode: Image.PreserveAspectFit
                mipmap: true
            }

            Label {
                text: AppInfo.copyright
                font.pixelSize: 10
                wrapMode: Text.WordWrap
            }
        }

        PushButton {
            text: qsTr("OK")
            highlighted: true
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 8
            onClicked: dialog.close()
        }
    }
}
