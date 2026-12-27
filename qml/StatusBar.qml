import QtQuick
import QtQuick.Layouts
import Perspicio.UI

Item {
    id: root
    property var model
    property var selection: []
    Layout.preferredHeight: 26
    implicitHeight: 26
    readonly property var totals: model ? model.directorySummary : ({files: 0, folders: 0, known: 0, size: ""})
    readonly property var selected: {
        // Reevaluate on snapshot/metadata changes even if row numbers stayed
        // the same. The summary uses only already loaded metadata.
        const snapshot = totals
        return model ? model.selectionSummary(selection) : ({count: 0, known: 0, size: ""})
    }
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 16
        spacing: 12
        Text {
            Layout.fillWidth: true
            color: Theme.subtext
            font.pixelSize: Theme.fontSmall
            elide: Text.ElideRight
            text: qsTr("%1 arquivos · %2 pastas").arg(root.totals.files).arg(root.totals.folders)
                  + (root.totals.known > 0 && root.totals.size ? " · " + qsTr("%1 em arquivos").arg(root.totals.size) : "")
        }
        Text {
            Layout.maximumWidth: parent.width * 0.55
            visible: root.selected.count > 0
            color: Theme.subtext
            font.pixelSize: Theme.fontSmall
            elide: Text.ElideRight
            text: qsTr("%1 selecionado(s)").arg(root.selected.count)
                  + (root.selected.known > 0 && root.selected.size ? " · " + qsTr("%1 em arquivos").arg(root.selected.size) : "")
        }
    }
}
