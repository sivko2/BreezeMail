import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import BreezeMail.Core

// Address box that proposes contacts for the address being typed
TextField {
    id: field

    // Text after the last comma
    function lastPart() {
        return text.substring(text.lastIndexOf(",") + 1).trim()
    }

    // Replaces the text after the last comma with a contact
    function take(address) {
        var comma = text.lastIndexOf(",")
        text = (comma < 0 ? "" : text.substring(0, comma + 1) + " ") + address + ", "
        cursorPosition = text.length
        proposals.close()
    }

    selectByMouse: true

    onTextEdited: {
        list.model = Contacts.complete(lastPart())
        list.currentIndex = 0
        if (list.count > 0)
            proposals.open()
        else
            proposals.close()
    }
    onActiveFocusChanged: if (!activeFocus) proposals.close()

    Keys.onPressed: function(event) {
        if (!proposals.opened)
            return
        if (event.key === Qt.Key_Down) {
            list.incrementCurrentIndex()
            event.accepted = true
        } else if (event.key === Qt.Key_Up) {
            list.decrementCurrentIndex()
            event.accepted = true
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Tab) {
            field.take(list.model[list.currentIndex])
            event.accepted = true
        } else if (event.key === Qt.Key_Escape) {
            proposals.close()
            event.accepted = true
        }
    }

    Popup {
        id: proposals

        y: field.height
        width: Math.min(field.width, 480)
        padding: 4
        closePolicy: Popup.CloseOnPressOutsideParent

        contentItem: ListView {
            id: list
            implicitHeight: contentHeight
            clip: true

            delegate: ItemDelegate {
                id: proposal

                required property string modelData
                required property int index

                width: list.width
                height: 38
                highlighted: index === list.currentIndex
                onClicked: field.take(modelData)

                contentItem: Label {
                    text: proposal.modelData
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }
}
