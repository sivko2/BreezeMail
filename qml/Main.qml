import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Window
import BreezeMail.Core

// Main window of BreezeMail: the mailbox and one tab per opened or written mail.
// Closing it hides BreezeMail in the tray.
ApplicationWindow {
    id: mainWindow

    // mailto: address given on the command line
    property string startAddress: ""
    // Started by Windows at login: only the intro and the tray icon are shown
    property bool trayOnly: false
    // Open dialog windows (one of each), kept referenced so the garbage collector leaves them alone
    property var dialogs: ({})
    // Intro window while it is shown (kept referenced for the same reason)
    property var splashWindow: null
    // Values of the tabs by tab number: mail to show, or start values of a new mail
    property var tabValues: ({})
    // Number of the next tab
    property int nextTab: 1
    // Page of the current tab, null for the mailbox
    readonly property var currentPage: tabBar.currentIndex > 0 && pages.itemAt(tabBar.currentIndex - 1)
                                       ? pages.itemAt(tabBar.currentIndex - 1).item : null
    // Mail pane the keyboard shortcuts work on, null while a mail is written
    readonly property var activePane: tabBar.currentIndex === 0 ? preview
                                      : (currentPage && currentPage.isMessage ? currentPage : null)

    title: AppInfo.fullTitle
    // Size and position are set once in Component.onCompleted (remembered size or 85% of the screen)
    minimumWidth: 900
    minimumHeight: 560
    visible: false

    Material.theme: Settings.darkMode ? Material.Dark : Material.Light
    Material.accent: Material.LightBlue
    Material.primary: Settings.darkMode ? "#1e3a5f" : "#1565c0"

    // Shows the main window from the tray
    function showMain() {
        if (mainWindow.visibility === Window.Minimized)
            mainWindow.showNormal()
        else if (mainWindow.visibility === Window.Hidden && Settings.mainWindowMaximized)
            mainWindow.showMaximized()
        else
            mainWindow.show()
        mainWindow.raise()
        mainWindow.requestActivate()
    }

    // Opens a dialog window once; a second request brings it to the front
    function openWindow(name, file, properties) {
        var existing = dialogs[name]
        if (existing) {
            existing.show()
            existing.raise()
            existing.requestActivate()
            return existing
        }
        var component = Qt.createComponent(file)
        if (component.status !== Component.Ready) {
            console.warn("Cannot open", file, component.errorString())
            return null
        }
        var window = component.createObject(null, Object.assign({ transientParent: mainWindow.visible ? mainWindow : null },
                                                                properties || {}))
        dialogs[name] = window
        window.closing.connect(function() {
            dialogs[name] = undefined
            window.destroy()
        })
        window.show()
        window.raise()
        window.requestActivate()
        return window
    }

    function openSettings() { openWindow("settings", "SettingsDialog.qml") }
    function openHelp() { openWindow("help", "HelpDialog.qml") }
    function openAbout() { openWindow("about", "AboutDialog.qml") }
    function openExit() { openWindow("exit", "ExitDialog.qml") }
    function openContacts() { openWindow("contacts", "ContactsWindow.qml", { host: mainWindow }) }
    function openAccount(id) { openWindow("account", "AccountDialog.qml", { accountId: id }) }

    // Asks a Yes / No question
    function ask(titleText, question, callback) { confirmDialog.ask(titleText, question, callback) }

    // Shows a short message
    function showNotice(text) { toast.show(text) }

    // Opens a tab and shows it
    function addTab(kind, tabTitle, values) {
        var number = nextTab++
        tabValues[number] = values
        tabs.append({ kind: kind, tabTitle: tabTitle, number: number })
        tabBar.setCurrentIndex(tabs.count)
        return number
    }

    // Writes a new mail
    function compose(values) {
        if (Mail.accounts.length === 0) {
            openAccount("")
            return
        }
        addTab("compose", values && values.subject ? values.subject : "", values || {})
        showMain()
    }

    // Answers or forwards a mail; asks about a language model when one is set up
    function composeAnswer(values) {
        var engines = values.source && Mail.accounts.length > 0 ? Writer.engines() : []
        if (engines.length > 0)
            writeDialog.ask(values, engines)
        else
            compose(values)
    }

    // Writes a mail to a mailto: address
    function openMailto(link) {
        showMain()
        var values = Mail.parseMailto(link)
        if (values.to !== undefined)
            compose(values)
    }

    // Shows a mail of the list in its own tab
    function openMessageTab(account, folder, uid, subject) {
        for (var i = 0; i < tabs.count; ++i) {
            var values = tabValues[tabs.get(i).number]
            if (tabs.get(i).kind === "message" && values.account === account && values.folder === folder && values.uid === uid) {
                tabBar.setCurrentIndex(i + 1)
                return
            }
        }
        addTab("message", subject, { account: account, folder: folder, uid: uid })
    }

    // Shows several mails of the list, each in its own tab, and the first one of them
    function openMessageTabs(account, folder, mails) {
        mails.forEach(function(mail) { openMessageTab(account, folder, mail.uid, mail.subject) })
        if (mails.length > 0)
            openMessageTab(account, folder, mails[0].uid, mails[0].subject)
    }

    // Position of a tab in the list of tabs, -1 when it is gone
    function tabIndex(number) {
        for (var i = 0; i < tabs.count; ++i) {
            if (tabs.get(i).number === number)
                return i
        }
        return -1
    }

    // Closes a tab without asking
    function removeTab(number) {
        var index = tabIndex(number)
        if (index < 0)
            return
        var current = tabBar.currentIndex
        tabs.remove(index)
        delete tabValues[number]
        tabBar.setCurrentIndex(Math.min(current > index + 1 ? current - 1 : current, tabs.count))
        if (tabBar.currentIndex === current && current > tabs.count)
            tabBar.setCurrentIndex(tabs.count)
    }

    // Closes a tab; an unsent mail is only thrown away after a question
    function closeTab(number) {
        var index = tabIndex(number)
        var page = index >= 0 && pages.itemAt(index) ? pages.itemAt(index).item : null
        if (page && page.isModified) {
            tabBar.setCurrentIndex(index + 1)
            ask(qsTr("Discard this mail?"), qsTr("The mail was not sent. BreezeMail does not keep drafts."),
                function() { mainWindow.removeTab(number) })
        } else {
            removeTab(number)
        }
    }

    // Checks a link of a mail and asks before it is opened
    function openLink(link) {
        var checked = Mail.checkLink(link)
        if (!checked.url) {
            toast.show(qsTr("This link is not safe and was not opened."))
        } else if (checked.mailto) {
            openMailto(checked.url)
        } else {
            linkDialog.url = checked.url
            linkDialog.host = checked.host
            linkDialog.open()
        }
    }

    // Moves a mail to the trash; asks when it would be gone for good
    function deleteMessage(account, folder, uid) {
        if (Mail.deletesForGood(account, folder))
            ask(qsTr("Delete this mail for good?"), qsTr("It cannot be brought back."),
                function() { Mail.removeMessage(account, folder, uid) })
        else
            Mail.removeMessage(account, folder, uid)
    }

    // Deletes the selected mails of the list; asks when they would be gone for good
    function deleteSelected() {
        var account = Mail.currentAccount
        var folder = Mail.currentFolder
        var uids = messageList.selection()
        var forGood = Mail.deletesForGood(account, folder)
        var remove = function() {
            messageList.clearSelection()
            preview.forget()
            Mail.removeMessages(account, folder, uids)
            toast.show(forGood ? qsTr("%n mail(s) deleted", "", uids.length) : qsTr("%n mail(s) moved to the trash", "", uids.length))
        }
        if (uids.length === 0)
            return
        if (forGood)
            ask(qsTr("Delete %n mail(s) for good?", "", uids.length), qsTr("They cannot be brought back."), remove)
        else
            remove()
    }

    // Moves the selected mails of the list to another folder of the account
    function moveSelected(path) {
        var uids = messageList.selection()
        var target = Mail.foldersOf(Mail.currentAccount).find(function(entry) { return entry.path === path })
        if (uids.length === 0 || !target)
            return
        var account = Mail.currentAccount
        var folder = Mail.currentFolder
        messageList.clearSelection()
        preview.forget()
        Mail.moveMessages(account, folder, uids, path)
        toast.show(qsTr("%n mail(s) moved to %1", "", uids.length).arg(target.name))
    }

    // Asks for the name of a new folder; the parent is empty at the top
    function createFolder(account, parentPath, parentName) { folderDialog.create(account, parentPath, parentName) }

    // Asks for another name of a folder
    function renameFolder(account, path, name) { folderDialog.rename(account, path, name) }

    // Deletes a folder after a question
    function deleteFolder(account, path, name) {
        ask(qsTr("Delete this folder?"), qsTr("The folder %1 and all mails in it are deleted for good. They cannot be brought back.").arg(name),
            function() { Mail.deleteFolder(account, path) })
    }

    // Signs out and wipes everything from memory
    function burn() {
        ask(qsTr("Burn everything?"),
            qsTr("BreezeMail signs out, closes all tabs (also unsent mails) and wipes mails, pictures and passwords that are not saved from memory. Your mails on the server stay."),
            function() {
                while (tabs.count > 0)
                    mainWindow.removeTab(tabs.get(0).number)
                Mail.burn()
                toast.show(qsTr("Everything is gone. Click an account to sign in again."))
            })
    }

    // Remembers the size of the main window for the next start-up
    function rememberSize() {
        if (mainWindow.visibility === Window.Windowed)
            Settings.mainWindowSize = Qt.size(mainWindow.width, mainWindow.height)
    }

    onWidthChanged: sizeTimer.restart()
    onHeightChanged: sizeTimer.restart()
    onVisibilityChanged: function(visibility) {
        if (visibility === Window.Maximized)
            Settings.mainWindowMaximized = true
        else if (visibility === Window.Windowed)
            Settings.mainWindowMaximized = false
    }

    // Stores the size once the user stops resizing
    Timer {
        id: sizeTimer
        interval: 500
        onTriggered: mainWindow.rememberSize()
    }

    // Right after login the network is often not ready: tries again soon, not only at the next check for new mail
    Timer {
        id: networkTimer
        interval: 30000
        onTriggered: Mail.refresh()
    }

    onClosing: function(close) {
        close.accepted = false
        mainWindow.rememberSize()
        mainWindow.hide()
    }

    Component.onCompleted: {
        // Remembered size (fitted to the screen) or 85% of the screen, centered
        var saved = Settings.mainWindowSize
        var w = saved.width > 0 ? saved.width : Math.round(Screen.width * 0.85)
        var h = saved.height > 0 ? saved.height : Math.round(Screen.height * 0.85)
        mainWindow.width = Math.max(mainWindow.minimumWidth, Math.min(w, Screen.desktopAvailableWidth))
        mainWindow.height = Math.max(mainWindow.minimumHeight, Math.min(h, Screen.desktopAvailableHeight))
        mainWindow.x = Screen.virtualX + Math.round((Screen.width - mainWindow.width) / 2)
        mainWindow.y = Screen.virtualY + Math.round((Screen.height - mainWindow.height) / 2)

        var component = Qt.createComponent("SplashWindow.qml")
        var splash = component.createObject(null)
        mainWindow.splashWindow = splash
        splash.finished.connect(function() {
            splash.close()
            splash.destroy()
            mainWindow.splashWindow = null
            Tray.show()
            Tray.notify(AppInfo.name, qsTr("BreezeMail is running in the system tray."))
            if (mainWindow.trayOnly)
                networkTimer.start()
            else
                mainWindow.showMain()
            Mail.start()
            if (mainWindow.startAddress.length > 0)
                mainWindow.openMailto(mainWindow.startAddress)
        })
        splash.show()
    }

    Connections {
        target: Tray
        function onOpenRequested() { mainWindow.showMain() }
        function onComposeRequested() { mainWindow.compose() }
        function onRefreshRequested() { Mail.refresh() }
        function onSettingsRequested() { mainWindow.openSettings() }
        function onHelpRequested() { mainWindow.openHelp() }
        function onAboutRequested() { mainWindow.openAbout() }
        function onExitRequested() { mainWindow.openExit() }
    }

    Connections {
        target: Mail

        function onPasswordRequested(account, email, error) {
            mainWindow.showMain()
            passwordDialog.ask(account, email, error)
        }

        function onNotice(text) { toast.show(text) }

        function onNewMail(account, email) { mailToast.announce(email) }

        // Unread mails on the tray icon
        function onSidebarChanged() { Tray.setUnread(Mail.unread) }

        function onMessageGone(account, folder, uid) {
            for (var i = tabs.count - 1; i >= 0; --i) {
                var values = mainWindow.tabValues[tabs.get(i).number]
                if (tabs.get(i).kind === "message" && values.account === account && values.folder === folder && values.uid === uid)
                    mainWindow.removeTab(tabs.get(i).number)
            }
        }

        function onFolderGone(account, folder) {
            for (var i = tabs.count - 1; i >= 0; --i) {
                var values = mainWindow.tabValues[tabs.get(i).number]
                if (tabs.get(i).kind === "message" && values.account === account && values.folder === folder)
                    mainWindow.removeTab(tabs.get(i).number)
            }
        }

        function onForgetRequested(account) {
            for (var i = tabs.count - 1; i >= 0; --i) {
                if (tabs.get(i).kind === "message" && (account === "" || mainWindow.tabValues[tabs.get(i).number].account === account))
                    mainWindow.removeTab(tabs.get(i).number)
            }
        }
    }

    MailToast {
        id: mailToast
        onActivated: mainWindow.showMain()
    }

    // One kind of tab per entry: "message" or "compose"
    ListModel { id: tabs }

    Shortcut { sequences: ["Ctrl+N", "Ctrl+T"]; onActivated: mainWindow.compose() }
    Shortcut { sequences: ["Ctrl+F", "Ctrl+K"]; onActivated: { tabBar.setCurrentIndex(0); searchField.forceActiveFocus(); searchField.selectAll() } }
    Shortcut { sequence: "Ctrl+W"; enabled: tabBar.currentIndex > 0; onActivated: mainWindow.closeTab(tabs.get(tabBar.currentIndex - 1).number) }
    Shortcut { sequence: "Ctrl+Tab"; onActivated: tabBar.setCurrentIndex((tabBar.currentIndex + 1) % (tabs.count + 1)) }
    Shortcut { sequence: "Ctrl+R"; enabled: !!mainWindow.activePane; onActivated: mainWindow.activePane.answer("reply") }
    Shortcut { sequence: "Ctrl+Shift+R"; enabled: !!mainWindow.activePane; onActivated: mainWindow.activePane.answer("replyAll") }
    Shortcut { sequence: "Ctrl+L"; enabled: !!mainWindow.activePane; onActivated: mainWindow.activePane.answer("forward") }
    Shortcut { sequence: "Ctrl+Shift+L"; enabled: !!mainWindow.activePane; onActivated: mainWindow.activePane.answer("forwardOriginal") }
    Shortcut {
        sequence: "Ctrl+Shift+G"
        enabled: !!mainWindow.activePane
        onActivated: tabBar.currentIndex === 0 && messageList.many ? messageList.toggleFlags() : mainWindow.activePane.toggleFlag()
    }
    // Text fields keep both keys for themselves
    Shortcut { sequence: "Ctrl+A"; enabled: tabBar.currentIndex === 0; onActivated: messageList.selectAll() }
    Shortcut {
        sequence: "Delete"
        enabled: !!mainWindow.activePane && (mainWindow.activePane.uid > 0 || (tabBar.currentIndex === 0 && messageList.many))
        onActivated: tabBar.currentIndex === 0 && messageList.many ? mainWindow.deleteSelected() : mainWindow.activePane.remove()
    }
    Shortcut { sequences: ["Ctrl++", "Ctrl+="]; enabled: !!mainWindow.activePane; onActivated: mainWindow.activePane.changeZoom(1) }
    Shortcut { sequence: "Ctrl+-"; enabled: !!mainWindow.activePane; onActivated: mainWindow.activePane.changeZoom(-1) }
    Shortcut { sequence: "Ctrl+0"; enabled: !!mainWindow.activePane; onActivated: mainWindow.activePane.changeZoom(0) }

    menuBar: MenuBar {
        Menu {
            title: qsTr("&BreezeMail")

            Action { text: qsTr("&New message\tCtrl+N"); onTriggered: mainWindow.compose() }
            Action { text: qsTr("&Check for new mail"); shortcut: "F5"; onTriggered: Mail.refresh() }

            MenuSeparator {}

            Action { text: qsTr("&Add account..."); onTriggered: mainWindow.openAccount("") }
            Action { text: qsTr("C&ontacts"); shortcut: "Ctrl+Shift+O"; onTriggered: mainWindow.openContacts() }
            Action { text: qsTr("&Burn everything"); shortcut: "Ctrl+Shift+Del"; onTriggered: mainWindow.burn() }

            MenuSeparator {}

            Action { text: qsTr("&Settings"); shortcut: "Ctrl+,"; onTriggered: mainWindow.openSettings() }

            MenuSeparator {}

            Action { text: qsTr("E&xit"); onTriggered: mainWindow.openExit() }
        }

        Menu {
            title: qsTr("&Help")

            Action { text: qsTr("&Help"); shortcut: "F1"; onTriggered: mainWindow.openHelp() }
            Action { text: qsTr("&About"); onTriggered: mainWindow.openAbout() }
        }
    }

    header: ToolBar {
        Material.foreground: "white"
        implicitHeight: 60

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 12

            Image {
                source: "qrc:/qt/qml/BreezeMail/resources/icons/breezemail.svg"
                sourceSize: Qt.size(36, 36)
            }

            Label {
                text: AppInfo.name
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }

            PushButton {
                text: qsTr("New message")
                Material.background: "white"
                Material.foreground: "#1565c0"
                Layout.leftMargin: 12
                onClicked: mainWindow.compose()
            }

            Item { Layout.fillWidth: true }

            // Black text on a light field, in light and dark mode
            TextField {
                id: searchField
                Layout.preferredWidth: Math.min(520, mainWindow.width * 0.34)
                Layout.preferredHeight: 40
                topPadding: 0
                bottomPadding: 0
                verticalAlignment: TextInput.AlignVCenter
                Material.theme: Material.Light
                color: "black"
                placeholderTextColor: "#666666"
                enabled: Mail.currentFolder.length > 0
                placeholderText: Mail.currentName.length > 0 ? qsTr("Search in %1").arg(Mail.currentName) : qsTr("Search")
                selectByMouse: true
                onAccepted: {
                    tabBar.setCurrentIndex(0)
                    Mail.search(text)
                }
                Keys.onEscapePressed: {
                    text = ""
                    Mail.search("")
                }

                background: Rectangle {
                    radius: 20
                    color: "#f5f9fc"
                    opacity: searchField.enabled ? 1 : 0.6
                }

                leftPadding: 18
                rightPadding: 18

                Connections {
                    target: Mail
                    function onFolderChanged() { searchField.text = Mail.searchText }
                }
            }

            IconButton {
                glyph: "\uE72C"
                glyphColor: "white"
                hint: qsTr("Check for new mail (F5)")
                onClicked: Mail.refresh()
            }

            IconButton {
                glyph: "\uE716"
                glyphColor: "white"
                hint: qsTr("Contacts (Ctrl+Shift+O)")
                onClicked: mainWindow.openContacts()
            }

            IconButton {
                glyph: "\uE713"
                glyphColor: "white"
                hint: qsTr("Settings (Ctrl+,)")
                onClicked: mainWindow.openSettings()
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TabBar {
            id: tabBar
            visible: tabs.count > 0
            Layout.fillWidth: true
            Layout.preferredHeight: visible ? 40 : 0

            TabButton {
                text: qsTr("Mailbox")
                width: 130
                height: 40
            }

            Repeater {
                model: tabs

                delegate: TabButton {
                    id: tabButton

                    required property string tabTitle
                    required property string kind
                    required property int number
                    // Mails without a subject get a title in the current language
                    readonly property string shownTitle: tabTitle.length > 0 ? tabTitle
                                                       : kind === "compose" ? qsTr("New message") : qsTr("(no subject)")

                    width: Math.min(230, (mainWindow.width - 140) / Math.max(1, tabs.count))
                    height: 40
                    topPadding: 0
                    bottomPadding: 0
                    Accessible.name: shownTitle

                    contentItem: RowLayout {
                        spacing: 4

                        Label {
                            text: tabButton.shownTitle
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            verticalAlignment: Text.AlignVCenter
                            Layout.fillWidth: true
                            Layout.leftMargin: 6
                        }

                        IconButton {
                            implicitWidth: 28
                            implicitHeight: 28
                            glyph: "\uE711"
                            hint: qsTr("Close (Ctrl+W)")
                            onClicked: mainWindow.closeTab(tabButton.number)
                        }
                    }
                }
            }
        }

        StackLayout {
            currentIndex: tabBar.currentIndex
            Layout.fillWidth: true
            Layout.fillHeight: true

            SplitView {
                orientation: Qt.Horizontal

                handle: Rectangle {
                    implicitWidth: 1
                    color: Material.dividerColor

                    containmentMask: Item {
                        x: -4
                        width: 9
                        height: parent ? parent.height : 0
                    }
                }

                Sidebar {
                    host: mainWindow
                    SplitView.preferredWidth: 250
                    SplitView.minimumWidth: 170
                    SplitView.maximumWidth: 420
                }

                MessageList {
                    id: messageList
                    host: mainWindow
                    SplitView.preferredWidth: Math.max(320, mainWindow.width * 0.28)
                    SplitView.minimumWidth: 260
                    onManyChanged: if (many) preview.forget()
                    onSelected: function(uid) { preview.show(Mail.currentAccount, Mail.currentFolder, uid) }
                    onOpened: function(uid, subject) { mainWindow.openMessageTab(Mail.currentAccount, Mail.currentFolder, uid, subject) }
                }

                MessagePane {
                    id: preview
                    host: mainWindow
                    selectedCount: messageList.selectedCount
                    SplitView.fillWidth: true
                    SplitView.minimumWidth: 320

                    Connections {
                        target: Mail

                        function onMessageGone(account, folder, uid) {
                            if (preview.account === account && preview.folder === folder && preview.uid === uid)
                                messageList.selectNext()
                        }

                        function onFolderChanged() {
                            messageList.dropSelection()
                            // The preview belongs to the list
                            if (preview.account !== Mail.currentAccount || preview.folder !== Mail.currentFolder) {
                                messageList.clearSelection()
                                preview.forget()
                            }
                        }
                    }
                }
            }

            Repeater {
                id: pages
                model: tabs

                delegate: Loader {
                    id: page

                    required property string kind
                    required property int number

                    Component.onCompleted: {
                        var values = mainWindow.tabValues[number]
                        if (kind === "message") {
                            setSource("MessagePane.qml", { host: mainWindow })
                            item.show(values.account, values.folder, values.uid)
                        } else {
                            setSource("ComposePane.qml", { host: mainWindow, number: number, values: values })
                        }
                    }

                    Connections {
                        target: page.item
                        ignoreUnknownSignals: true
                        function onTitleChanged(text) {
                            var index = mainWindow.tabIndex(page.number)
                            if (index >= 0)
                                tabs.setProperty(index, "tabTitle", text)
                        }
                    }
                }
            }
        }
    }

    footer: ToolBar {
        implicitHeight: 32
        Material.background: Settings.darkMode ? "#262b31" : "#eceff1"
        Material.foreground: Settings.darkMode ? "#cfd8dc" : "#37474f"

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 8

            // Address of the link under the mouse, otherwise the state of the list
            Label {
                readonly property string link: mainWindow.activePane ? mainWindow.activePane.hoveredLink : ""

                text: {
                    if (link.length > 0)
                        return link
                    if (Mail.accounts.length === 0)
                        return qsTr("No account")
                    if (!Mail.online)
                        return qsTr("Not connected")
                    if (Mail.loading)
                        return qsTr("Reading %1...").arg(Mail.currentName)
                    return Mail.searchText.length > 0 ? qsTr("%1 found").arg(Mail.total)
                                                      : qsTr("%1: %n mail(s)", "", Mail.total).arg(Mail.currentName)
                }
                textFormat: Text.PlainText
                font.pixelSize: 12
                elide: Text.ElideMiddle
                Layout.fillWidth: true
            }

            Label {
                text: Settings.routeNames[Settings.route]
                font.pixelSize: 12
                opacity: 0.8
            }

            Image {
                source: "qrc:/qt/qml/BreezeMail/resources/images/pronic_apps_logo.png"
                sourceSize.height: 44
                Layout.preferredHeight: 22
                Layout.preferredWidth: 22 * implicitWidth / Math.max(1, implicitHeight)
                fillMode: Image.PreserveAspectFit
                mipmap: true
            }
        }
    }

    ConfirmDialog { id: confirmDialog }
    LinkDialog { id: linkDialog }
    WriteDialog { id: writeDialog; objectName: "writeDialog"; host: mainWindow }
    PasswordDialog { id: passwordDialog }
    FolderDialog { id: folderDialog; objectName: "folderDialog" }
    CertificateDialog { id: certificateDialog }

    // Shows the encryption of an account's connection
    function showCertificate(account) { certificateDialog.show(account) }

    // Short message at the bottom of the window
    Popup {
        id: toast

        function show(text) {
            toastText.text = text
            open()
            toastTimer.restart()
        }

        parent: Overlay.overlay
        x: Math.round((parent.width - width) / 2)
        y: parent.height - height - 56
        width: Math.min(toastText.implicitWidth + 40, parent.width - 80)
        padding: 14
        closePolicy: Popup.NoAutoClose
        Material.background: "#323a42"

        contentItem: Label {
            id: toastText
            color: "white"
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
        }

        Timer {
            id: toastTimer
            interval: 5000
            onTriggered: toast.close()
        }
    }
}
