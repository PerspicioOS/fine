import QtQuick
import Perspicio.UI

// Barra lateral do Fine: lugares (Início, Downloads, Lixeira…) e dispositivos (pendrives,
// discos externos). A aparência vem do Perspicio UI; aqui ficam só os dados e o que é
// específico do gerenciador de arquivos (destaque do local atual, soltar itens, ejetar).
Sidebar {
    id: root

    property var places: []
    property var devices: []
    property string currentPath
    signal placeClicked(string path)
    signal deviceClicked(var device)
    signal ejectClicked(string objectPath)
    signal itemsDropped(string path, var urls)   // itens soltos aqui (urls vazio = seleção desta janela)

    title: "Fine"

    // ---------- Lugares ----------
    Repeater {
        model: root.places

        SidebarItem {
            required property var modelData
            text: modelData.name
            iconSource: "image://icon/" + modelData.icon
            current: root.currentPath === modelData.path
            acceptDrops: true
            onClicked: root.placeClicked(modelData.path)
            onDropped: drop => root.itemsDropped(modelData.path, drop.hasUrls ? drop.urls : [])
        }
    }

    // ---------- Dispositivos (pendrives, discos externos) ----------
    SidebarSection {
        visible: root.devices.length > 0
        text: qsTr("Dispositivos")
    }

    Repeater {
        model: root.devices

        SidebarItem {
            id: dev
            required property var modelData
            text: modelData.name
            iconSource: "image://icon/" + modelData.icon
            current: modelData.mounted
                     && (root.currentPath === modelData.path
                         || root.currentPath.indexOf(modelData.path + "/") === 0)
            acceptDrops: modelData.mounted
            // O espaço do botão de ejetar fica sempre reservado (6 px do lado direito); sem o
            // botão, a área à direita continua com a mesma largura (a área extra do SidebarItem
            // soma o espaçamento de 10 px mesmo vazia, daí o -4).
            rightMargin: modelData.canEject ? 6 : -4
            onClicked: root.deviceClicked(modelData)
            onDropped: drop => root.itemsDropped(modelData.path, drop.hasUrls ? drop.urls : [])

            // Botão de ejetar
            Rectangle {
                visible: dev.modelData.canEject
                width: 26
                height: 26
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
