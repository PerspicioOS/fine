import QtQuick
import QtQuick.Controls
import Perspicio.UI

// Barra lateral do Fine: lugares (Início, Downloads, Lixeira…) e dispositivos (pendrives,
// discos externos). A aparência vem do Perspicio UI; aqui ficam só os dados e o que é
// específico do gerenciador de arquivos (destaque do local atual, soltar itens, ejetar).
Sidebar {
    id: root

    property var places: []
    property var devices: []
    property var favorites: []
    signal favoriteRemoved(string path)
    property string currentPath
    signal placeClicked(string path)
    signal deviceClicked(var device)
    signal ejectClicked(string objectPath)
    signal itemsDropped(string path, var urls)   // itens soltos aqui (urls vazio = seleção desta janela)

    title: "Fine"

    Flickable {
        width: parent.width
        height: Math.max(0, root.height - Theme.toolbarHeight - 20)
        contentHeight: itemsColumn.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
        Column {
            id: itemsColumn
            width: parent.width
            spacing: 2
    // ---------- Lugares ----------
    Repeater {
        model: root.places

        SidebarItem {
            required property var modelData
            text: modelData.name
            iconSource: "image://icon/" + modelData.icon + "?fineRevision=" + fineIcons.revision
            current: root.currentPath === modelData.path
            acceptDrops: true
            onClicked: root.placeClicked(modelData.path)
            onDropped: drop => root.itemsDropped(modelData.path, drop.hasUrls ? drop.urls : [])
        }
    }

    SidebarSection { visible: root.favorites.length > 0; text: qsTr("Favoritos") }
    Repeater {
        model: root.favorites
        SidebarItem {
            id: fav
            required property var modelData
            text: modelData.name
            iconSource: "image://icon/folder?fineRevision=" + fineIcons.revision
            current: root.currentPath === modelData.path
            acceptDrops: true
            onClicked: root.placeClicked(modelData.path)
            onDropped: drop => root.itemsDropped(modelData.path, drop.hasUrls ? drop.urls : [])
            ToolbarButton { glyph: "×"; accessibleName: qsTr("Remover favorito"); width: 26; height: 26; onClicked: root.favoriteRemoved(fav.modelData.path) }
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
            iconSource: "image://icon/" + modelData.icon + "?fineRevision=" + fineIcons.revision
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
                    source: "image://icon/media-eject" + "?fineRevision=" + fineIcons.revision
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
