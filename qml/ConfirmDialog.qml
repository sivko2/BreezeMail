import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Yes / No question inside the main window
Dialog {
    id: dialog

    property string question: ""
    // Called when the user agrees
    property var action: null

    function ask(titleText, questionText, callback) {
        title = titleText
        question = questionText
        action = callback
        open()
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    width: 420

    Label {
        width: parent.width
        text: dialog.question
        textFormat: Text.PlainText
        wrapMode: Text.WordWrap
    }

    footer: RowLayout {
        spacing: 8

        Item { Layout.fillWidth: true }

        PushButton {
            text: qsTr("Yes")
            highlighted: true
            Layout.bottomMargin: 12
            onClicked: {
                dialog.close()
                dialog.action()
            }
        }

        PushButton {
            text: qsTr("No")
            focus: true
            Layout.bottomMargin: 12
            Layout.rightMargin: 16
            onClicked: dialog.close()
        }
    }
}
