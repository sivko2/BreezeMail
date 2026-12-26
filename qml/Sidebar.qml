import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BreezeMail.Core

// Accounts with their folders
Rectangle {
    id: sidebar

    // Main window
    property var host: null

    // Signs by purpose: inbox, drafts, sent, archive, junk, trash, other folders
    readonly property var glyphs: ["\uE715", "\uE70F", "\uE724", "\uE7B8", "\uE7BA", "\uE74D", "\uE8B7"]

    color: Settings.darkMode ? "#22272c" : "#f3f7fa"

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ListView {
            id: list

            // Keeps the position when the list is built again
            property real keptY: 0

            clip: true
            Layout.fillWidth: true
            Layout.fillHeight: true
            topMargin: 6
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            onContentYChanged: if (moving || dragging) keptY = contentY
            model: Mail.sidebar
            onModelChanged: contentY = Math.max(-topMargin, Math.min(keptY, contentHeight - height))

            delegate: Loader {
                id: row

                required property var modelData

                width: list.width
                sourceComponent: modelData.kind === "account" ? accountRow : folderRow

                Component {
                    id: accountRow

                    ItemDelegate {
                        id: accountItem

                        // Engine state: 0 signed out, 1 connecting, 2 online, 3 failed
                        readonly property int accountState: row.modelData.state

                        width: list.width
                        height: accountState === 3 ? 62 : 48
                        leftPadding: 12
                        rightPadding: 2
                        Accessible.name: row.modelData.name
                        onClicked: if (accountState !== 2) Mail.connectAccount(row.modelData.account)

                        contentItem: RowLayout {
                            spacing: 4

                            ColumnLayout {
                                spacing: 0
                                Layout.fillWidth: true

                                Label {
                                    text: row.modelData.name
                                    textFormat: Text.PlainText
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Label {
                                    visible: accountItem.accountState !== 2
                                    text: accountItem.accountState === 0 ? qsTr("Click to sign in")
                                          : accountItem.accountState === 1 ? qsTr("Connecting...") : row.modelData.error
                                    textFormat: Text.PlainText
                                    color: accountItem.accountState === 3 ? (Settings.darkMode ? "#ef9a9a" : "#c62828") : Material.foreground
                                    opacity: accountItem.accountState === 3 ? 1 : 0.65
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }

                            IconButton {
                                visible: accountItem.accountState === 2
                                implicitWidth: 32
                                implicitHeight: 32
                                glyph: "\uE72E"
                                glyphColor: Settings.darkMode ? "#81c784" : "#2e7d32"
                                hint: qsTr("Encrypted connection")
                                onClicked: sidebar.host.showCertificate(row.modelData.account)
                            }

                            IconButton {
                                implicitWidth: 32
                                implicitHeight: 32
                                glyph: "\uE712"
                                hint: qsTr("Account")
                                onClicked: accountMenu.popup()

                                Menu {
                                    id: accountMenu

                                    MenuItem {
                                        text: qsTr("Edit account...")
                                        onTriggered: sidebar.host.openAccount(row.modelData.account)
                                    }

                                    MenuItem {
                                        text: qsTr("Remove account")
                                        onTriggered: {
                                            var id = row.modelData.account
                                            sidebar.host.ask(qsTr("Remove this account?"),
                                                             qsTr("BreezeMail forgets %1. The mails on the server stay.").arg(row.modelData.name),
                                                             function() { Mail.removeAccount(id) })
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Component {
                    id: folderRow

                    ItemDelegate {
                        id: folderItem

                        readonly property bool current: row.modelData.account === Mail.currentAccount
                                                        && row.modelData.folder === Mail.currentFolder

                        width: list.width
                        height: 36
                        enabled: row.modelData.selectable
                        highlighted: current
                        leftPadding: 18 + Math.min(row.modelData.depth, 5) * 14
                        rightPadding: 12
                        Accessible.name: row.modelData.name
                        onClicked: Mail.selectFolder(row.modelData.account, row.modelData.folder)

                        contentItem: RowLayout {
                            spacing: 10

                            Label {
                                text: sidebar.glyphs[row.modelData.role]
                                font.family: "Segoe Fluent Icons"
                                font.pixelSize: 15
                                color: folderItem.current ? Material.accentColor : Material.foreground
                                opacity: folderItem.current ? 1 : 0.7
                            }

                            Label {
                                text: row.modelData.name
                                textFormat: Text.PlainText
                                font.weight: row.modelData.unseen > 0 ? Font.DemiBold : Font.Normal
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Label {
                                visible: row.modelData.unseen > 0
                                text: row.modelData.unseen
                                color: Settings.darkMode ? "#81d4fa" : "#0277bd"
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }
            }
        }

        PushButton {
            text: qsTr("Add account")
            flat: true
            Layout.fillWidth: true
            Layout.margins: 8
            onClicked: sidebar.host.openAccount("")
        }
    }
}
