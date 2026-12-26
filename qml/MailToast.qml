import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Window
import BreezeMail.Core

// Small notification above the system tray that disappears after 2 seconds.
// It names neither sender nor subject: others may see the screen.
Window {
    id: toast

    // Account that received the mail
    property string email: ""

    // The notification was clicked
    signal activated()

    // Shows the notification, or shows a visible one for another 2 seconds
    function announce(address) {
        email = address
        var area = Tray.notificationArea()
        x = area.x + area.width - width - 16
        y = area.y + area.height - height - 16
        show()
        raise()
        timer.restart()
    }

    title: qsTr("New mail")
    width: 340
    height: 84
    // Never takes the keyboard from the program the user works with
    flags: Qt.ToolTip | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus
    color: "transparent"

    Material.theme: Settings.darkMode ? Material.Dark : Material.Light
    Material.accent: Material.LightBlue

    Timer {
        id: timer
        interval: 2000
        onTriggered: toast.hide()
    }

    Rectangle {
        anchors.fill: parent
        radius: 10
        color: Settings.darkMode ? "#2b3138" : "#ffffff"
        border.color: Settings.darkMode ? "#4a525b" : "#c9d3da"

        RowLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 14

            Image {
                source: "qrc:/qt/qml/BreezeMail/resources/icons/breezemail.svg"
                sourceSize: Qt.size(44, 44)
            }

            ColumnLayout {
                spacing: 2
                Layout.fillWidth: true

                Label {
                    text: qsTr("New mail")
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }

                Label {
                    text: toast.email
                    textFormat: Text.PlainText
                    opacity: 0.75
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                toast.hide()
                toast.activated()
            }
        }
    }
}
