// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import QtQml
import QtQuick.Controls.Basic
import Perspicio.UI
import org.kde.layershell 1.0 as LayerShell
import Scout

// A barra de pesquisa: a GlassWindow da Perspicio UI (vidro, desfoque, borda e cantos) numa superfície
// "layer-shell", centralizada pelo KWin. A janela tem sempre o tamanho do cartão e cresce para baixo.
GlassWindow {
    id: bar

    readonly property int barHeight: 60
    readonly property int rowHeight: 54
    readonly property int listPadding: Theme.menuPadding
    readonly property bool hasQuery: Scout.query !== ""
    readonly property bool nothingFound: hasQuery && (!Scout.searching || Scout.partial) && list.count === 0
    readonly property int listHeight: Math.min(list.count * rowHeight,
                                               Math.max(rowHeight, Scout.maximumHeight - barHeight - listPadding * 2 - 3))
    readonly property int bodyHeight: list.count > 0 ? listHeight + listPadding * 2 + 1
                                                     : nothingFound ? 72 : 0
    property bool animated: false
    property bool copied: false     // confirma por um instante o que Ctrl+C fez
    property bool partial: false    // segura o aviso de cobertura entre uma tecla e a resposta dela

    title: "Scout"
    resizable: false
    width: Scout.maximumWidth
    height: barHeight + 2 + bodyHeight
    Behavior on height {
        enabled: bar.animated
        NumberAnimation { duration: Theme.durationPanel; easing.type: Easing.OutCubic }
    }

    LayerShell.Window.scope: "perspicio-scout"
    LayerShell.Window.layer: LayerShell.Window.LayerOverlay
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop
    LayerShell.Window.margins.top: Scout.topMargin
    LayerShell.Window.exclusionZone: -1    // não reserva espaço nem é empurrada pela barra da shell
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityOnDemand

    onClosing: close => {
        close.accepted = false
        Scout.hide()
    }

    Connections {
        target: Scout
        function onOpened() {
            // Aparece recolhida, sem animar a partir do tamanho da pesquisa anterior
            field.text = Scout.query
            field.forceActiveFocus()
            bar.animated = true
            outside.start()
        }
        function onVisibleChanged(visible) {
            if (visible)
                return
            bar.animated = false
            bar.copied = false
            outside.stop()
            catchers.active = false
        }
        function onCompleted(text) {
            field.text = text
            field.cursorPosition = field.length
        }
        function onCopied() { bar.copied = true; copyNotice.restart() }
        function onPartialChanged() { if (Scout.partial || !Scout.searching) bar.partial = Scout.partial }
        function onSearchingChanged() { if (!Scout.searching) bar.partial = Scout.partial }
        function onQueryChanged() { if (field.text.trim() !== Scout.query) field.text = Scout.query }
    }

    Timer { id: copyNotice; interval: 1500; onTriggered: bar.copied = false }

    // Clique fora: outra janela toma o foco e a barra fecha (Scout, em C++). O papel de parede da
    // Perspicio Shell nunca recebe foco, então uma superfície transparente logo acima dele, e abaixo de
    // todas as janelas, percebe o clique. Só existe com a barra aberta, e depois de ela aparecer.
    Timer {
        id: outside
        interval: 120
        onTriggered: {
            Scout.warmUp()
            catchers.active = Qt.platform.pluginName.startsWith("wayland")
        }
    }
    Instantiator {
        id: catchers
        active: false
        model: Application.screens
        delegate: ClickCatcher {
            required property var modelData
            screen: modelData
        }
    }

    Image {
        id: magnifier
        x: 22    // centro e texto alinhados com os das linhas de resultado
        y: (bar.barHeight - height) / 2
        width: 24
        height: 24
        sourceSize: Qt.size(Math.ceil(24 * Screen.devicePixelRatio), Math.ceil(24 * Screen.devicePixelRatio))
        source: "image://scout/search/" + Theme.subtext.toString().slice(-6)
    }

    SearchField {
        id: field
        objectName: "searchField"
        anchors { left: magnifier.right; leftMargin: 8; right: parent.right; rightMargin: 16 + (coverage.visible ? coverage.width + 8 : 0) }
        height: bar.barHeight
        leftPadding: 8
        focus: true
        placeholderText: qsTr("Buscar no Scout...")
        font.pixelSize: Theme.fontHeader
        maximumLength: 256
        verticalAlignment: TextInput.AlignVCenter
        selectionColor: Theme.accent
        selectedTextColor: Theme.accentText
        background: null    // o vidro da janela já é o campo

        onTextChanged: Scout.query = text.trim()
        onAccepted: Scout.accept()
        Keys.onPressed: event => {
            event.accepted = true
            if (event.modifiers & Qt.ControlModifier) {
                switch (event.key) {
                case Qt.Key_Return:
                case Qt.Key_Enter:
                    if (event.modifiers & Qt.ShiftModifier) Scout.terminal()
                    else Scout.alternate()
                    return
                case Qt.Key_L: field.selectAll(); return
                // Com texto selecionado, é a cópia comum do campo
                case Qt.Key_C: event.accepted = field.selectedText === "" && Scout.copy(); return
                }
            }
            switch (event.key) {
            case Qt.Key_Down: Scout.results.moveSelection(1); break
            case Qt.Key_Up: Scout.results.moveSelection(-1); break
            case Qt.Key_PageDown: Scout.results.moveSelection(list.pageRows); break
            case Qt.Key_PageUp: Scout.results.moveSelection(-list.pageRows); break
            case Qt.Key_Tab: Scout.results.moveSelection(1); break
            case Qt.Key_Backtab: Scout.results.moveSelection(-1); break
            case Qt.Key_Escape: Scout.hide(); break
            default: event.accepted = false
            }
        }
    }

    // Cobertura parcial: há resultados, mas nem todas as pastas puderam ser lidas
    Text {
        id: coverage
        objectName: "coverage"
        anchors { right: parent.right; rightMargin: 20 }
        height: bar.barHeight
        verticalAlignment: Text.AlignVCenter
        visible: bar.hasQuery && bar.partial && list.count > 0
        text: qsTr("Resultados parciais")
        color: Theme.subtext
        font.pixelSize: Theme.fontCaption
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }

    Separator {
        y: bar.barHeight
        anchors { left: parent.left; right: parent.right }
        visible: bar.bodyHeight > 0
    }

    ListView {
        id: list
        objectName: "resultsList"
        readonly property int pageRows: Math.max(1, Math.floor(height / bar.rowHeight))
        x: bar.listPadding
        y: bar.barHeight + 1 + bar.listPadding
        width: parent.width - bar.listPadding * 2
        height: bar.listHeight
        clip: true
        model: Scout.results
        currentIndex: Scout.results.currentIndex
        onCurrentIndexChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height
        keyNavigationEnabled: false
        highlightFollowsCurrentItem: false
        reuseItems: true
        cacheBuffer: 0
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Resultados")

        delegate: ResultRow {
            width: ListView.view.width
            height: bar.rowHeight
            selected: ListView.isCurrentItem
            notice: selected && bar.copied ? qsTr("Copiado") : ""
            onClicked: Scout.activate(index)
        }

        ScrollBar.vertical: ScrollBar {
            id: scroll
            width: 8
            padding: 2
            policy: list.contentHeight > list.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            background: null
            contentItem: Rectangle {
                implicitWidth: 4
                radius: width / 2
                color: Theme.subtext
                opacity: scroll.pressed || scroll.hovered ? 0.75 : 0.35
            }
        }
    }

    EmptyState {
        objectName: "emptyState"
        y: bar.barHeight + 1
        width: parent.width
        height: 71
        visible: bar.nothingFound
        message: (!Scout.partial ? qsTr("Nenhum resultado")
                                 : Scout.searching ? qsTr("Nada encontrado ainda, buscando mais…")
                                                   : qsTr("Nada encontrado, mas nem todas as pastas foram lidas"))
                 + (Scout.storeOffer ? qsTr(" · Enter procura na PStore") : "")
        TapHandler { enabled: Scout.storeOffer; onTapped: Scout.accept() }
    }
}
