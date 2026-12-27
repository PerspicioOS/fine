import QtQuick
import Fine

// Pasta própria do Fine; demais arquivos usam o ícone do tema do sistema.
Item {
    id: root

    property bool isDir: false
    property string iconName: ""
    property int size: 56
    property var thumbnailService: null
    property string filePath: ""
    property string thumbnailStamp: ""
    property bool thumbnailActive: false

    width: size
    height: size

    FolderIcon {
        anchors.fill: parent
        visible: root.isDir
    }
    Image {
        anchors.fill: parent
        visible: !root.isDir && !(preview.item && preview.item.ready)
        fillMode: Image.PreserveAspectFit
        sourceSize: Qt.size(root.size, root.size)
        cache: false
        // Release the fallback pixmap while a real preview is rendered.
        source: root.isDir || (preview.item && preview.item.ready) ? "" : "image://icon/" + root.iconName + "?fineRevision=" + fineIcons.revision
    }
    Loader {
        id: preview
        anchors.fill: parent
        active: root.thumbnailActive && !root.isDir && root.thumbnailService !== null
        sourceComponent: Component {
            ThumbnailItem {
                objectName: "fineThumbnail"
                service: root.thumbnailService
                path: root.filePath
                stamp: root.thumbnailStamp
                side: Math.min(256, Math.ceil(root.size * Screen.devicePixelRatio))
                active: true
            }
        }
    }
}
