import QtQuick
import QtQuick.Controls

MenuItem {
    id: control

    implicitWidth: 218
    implicitHeight: 36

    contentItem: Text {
        text: control.text
        color: Theme.text
        opacity: control.enabled ? 1.0 : 0.4
        font.pixelSize: 14
        verticalAlignment: Text.AlignVCenter
        leftPadding: 10
    }

    background: Rectangle {
        radius: 9
        color: control.highlighted && control.enabled ? Theme.hover : "transparent"
    }
}
