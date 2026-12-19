import QtQuick

// Pasta própria do Fine; demais arquivos usam o ícone do tema do sistema.
Item {
    id: root

    property bool isDir: false
    property string iconName: ""
    property int size: 56

    width: size
    height: size

    FolderIcon {
        anchors.fill: parent
        visible: root.isDir
    }
    Image {
        anchors.fill: parent
        visible: !root.isDir
        fillMode: Image.PreserveAspectFit
        sourceSize: Qt.size(root.size, root.size)
        source: root.isDir ? "" : "image://icon/" + root.iconName
    }
}
