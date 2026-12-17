import QtQuick
import QtQuick.Layouts

Rectangle {
    id: root

    property var places: []
    property var devices: []
    property string currentPath
    property real cornerRadius: Theme.radius
    signal placeClicked(string path)
    signal deviceClicked(var device)
    signal ejectClicked(string objectPath)

    color: Theme.sidebarBg
    topLeftRadius: cornerRadius
    bottomLeftRadius: cornerRadius

    // Cabeçalho (também serve para arrastar a janela)
    Item {
        id: header
        width: parent.width
        height: 56

        Text {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: 20
            text: "Fine"
            color: Theme.text
            font.pixelSize: 20
            font.weight: Font.DemiBold
        }

        DragHandler {
            target: null
            onActiveChanged: if (active) root.Window.window.startSystemMove()
        }
    }

    Column {
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 10
        spacing: 2

        // ---------- Lugares ----------
        Repeater {
            model: root.places

            delegate: Rectangle {
                required property var modelData
                readonly property bool current: root.currentPath === modelData.path

                width: parent.width
                height: 38
                radius: Theme.itemRadius
                color: current ? Theme.selected : (hover.hovered ? Theme.hover : "transparent")

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 10

                    Image {
                        source: "image://icon/" + modelData.icon
                        sourceSize: Qt.size(22, 22)
                        Layout.preferredWidth: 22
                        Layout.preferredHeight: 22
                    }
                    Text {
                        text: modelData.name
                        color: Theme.text
                        font.pixelSize: 14
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }

                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: root.placeClicked(modelData.path) }
            }
        }

        // ---------- Dispositivos (pendrives, discos externos) ----------
        Item {
            visible: root.devices.length > 0
            width: parent.width
            height: visible ? 34 : 0

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 10
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 4
                text: qsTr("Dispositivos")
                color: Theme.subtext
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
        }

        Repeater {
            model: root.devices

            delegate: Rectangle {
                id: dev
                required property var modelData
                readonly property bool current: modelData.mounted
                    && (root.currentPath === modelData.path
                        || root.currentPath.indexOf(modelData.path + "/") === 0)

                width: parent.width
                height: 38
                radius: Theme.itemRadius
                color: current ? Theme.selected : (rowArea.containsMouse ? Theme.hover : "transparent")

                MouseArea {
                    id: rowArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.deviceClicked(dev.modelData)
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 6
                    spacing: 10

                    Image {
                        source: "image://icon/" + dev.modelData.icon
                        sourceSize: Qt.size(22, 22)
                        Layout.preferredWidth: 22
                        Layout.preferredHeight: 22
                    }
                    Text {
                        text: dev.modelData.name
                        color: Theme.text
                        font.pixelSize: 14
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    // Botão de ejetar
                    Rectangle {
                        visible: dev.modelData.canEject
                        Layout.preferredWidth: 26
                        Layout.preferredHeight: 26
                        radius: 13
                        color: ejectArea.containsMouse ? Theme.hover : "transparent"

                        Image {
                            anchors.centerIn: parent
                            source: "image://icon/media-eject"
                            sourceSize: Qt.size(16, 16)
                            width: 16
                            height: 16
                        }
                        MouseArea {
                            id: ejectArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.ejectClicked(dev.modelData.objectPath)
                        }
                    }
                }
            }
        }
    }
}
