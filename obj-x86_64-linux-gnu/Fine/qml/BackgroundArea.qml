import QtQuick

// Fundo clicável da lista de arquivos: clique limpa a seleção, clique direito abre o menu
// da pasta e arrastar desenha um retângulo que seleciona o que ele tocar.
MouseArea {
    id: bg

    property Item view            // GridView ou ListView que contém esta área
    property Item owner           // FileView

    property point start
    property bool band: false
    property bool bandUsed: false

    // Precisa ficar DENTRO do conteúdo da lista (atrás dos itens); fora dele a própria lista
    // consome o clique antes e esta área nunca o recebe.
    parent: view.contentItem
    z: -1
    x: -view.leftMargin
    y: -view.topMargin
    width: view.width
    height: Math.max(view.contentHeight + view.topMargin + view.bottomMargin, view.height)
    acceptedButtons: Qt.LeftButton | Qt.RightButton
    preventStealing: true

    onPressed: mouse => {
        band = false
        bandUsed = false
        if (mouse.button === Qt.LeftButton) {
            start = mapToItem(owner, mouse.x, mouse.y)
            owner.beginBand(mouse.modifiers & Qt.ControlModifier)
        }
    }
    onPositionChanged: mouse => {
        if (!(pressedButtons & Qt.LeftButton))
            return
        const p = mapToItem(owner, mouse.x, mouse.y)
        if (!band && (Math.abs(p.x - start.x) > 6 || Math.abs(p.y - start.y) > 6)) {
            band = true
            bandUsed = true
        }
        if (band)
            owner.updateBand(start, p)
    }
    onReleased: {
        if (band) {
            band = false
            owner.endBand()
        }
    }
    onClicked: mouse => {
        if (!bandUsed)
            owner.handleClick(-1, mouse.button, mouse.modifiers)
    }
}
