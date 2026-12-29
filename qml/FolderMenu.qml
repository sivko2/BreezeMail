import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import BreezeMail.Core

// Folders of an account to move mails to
Menu {
    id: folderMenu

    // Folder the mails are in; it cannot be chosen
    property string folder: ""
    property var targets: []
    // Called with the path of the chosen folder
    property var action: null

    function choose(accountId, folderPath, callback) {
        folder = folderPath
        action = callback
        targets = Mail.foldersOf(accountId)
        popup()
    }

    // Long lists scroll
    height: Math.min(implicitHeight, (Overlay.overlay ? Overlay.overlay.height : 600) * 0.8)

    Repeater {
        model: folderMenu.targets

        MenuItem {
            id: entry

            required property var modelData

            objectName: "moveTarget"
            enabled: modelData.path !== folderMenu.folder
            Accessible.name: modelData.name
            leftPadding: 16 + Math.min(modelData.depth, 5) * 14
            contentItem: Label {
                text: entry.modelData.name
                textFormat: Text.PlainText
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
                opacity: entry.enabled ? 1 : 0.4
            }
            onTriggered: folderMenu.action(modelData.path)
        }
    }
}
