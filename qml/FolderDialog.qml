import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BreezeMail.Core

// Asks for the name of a new folder, or for another name of a folder
Dialog {
    id: dialog

    property string account: ""
    // Folder to rename, or the one that will contain the new folder (empty at the top)
    property string folder: ""
    property string folderName: ""
    property bool renames: false
    property string error: ""

    function create(accountId, parentPath, parentName) {
        start(accountId, parentPath, parentName, false)
    }

    function rename(accountId, folderPath, name) {
        start(accountId, folderPath, name, true)
    }

    function start(accountId, folderPath, name, renaming) {
        account = accountId
        folder = folderPath
        folderName = name
        renames = renaming
        nameField.text = renaming ? name : ""
        error = ""
        open()
        nameField.forceActiveFocus()
        nameField.selectAll()
    }

    function submit() {
        if (nameField.text.trim().length === 0)
            return
        error = renames ? Mail.renameFolder(account, folder, nameField.text) : Mail.createFolder(account, folder, nameField.text)
        if (error.length === 0)
            close()
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    width: 420
    title: renames ? qsTr("Rename folder") : qsTr("New folder")

    ColumnLayout {
        width: parent.width
        spacing: 8

        Label {
            visible: !dialog.renames && dialog.folderName.length > 0
            text: qsTr("Inside the folder %1").arg(dialog.folderName)
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        TextField {
            id: nameField
            objectName: "folderName"
            placeholderText: qsTr("Name")
            maximumLength: 100
            selectByMouse: true
            Layout.fillWidth: true
            Layout.topMargin: 6
            onTextEdited: dialog.error = ""
            onAccepted: dialog.submit()
        }

        Label {
            visible: dialog.error.length > 0
            text: dialog.error
            textFormat: Text.PlainText
            color: Settings.darkMode ? "#ef9a9a" : "#c62828"
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
    }

    footer: RowLayout {
        spacing: 8

        Item { Layout.fillWidth: true }

        PushButton {
            text: dialog.renames ? qsTr("Rename") : qsTr("Create")
            highlighted: true
            enabled: nameField.text.trim().length > 0
            Layout.bottomMargin: 12
            onClicked: dialog.submit()
        }

        PushButton {
            text: qsTr("Cancel")
            Layout.bottomMargin: 12
            Layout.rightMargin: 16
            onClicked: dialog.close()
        }
    }
}
