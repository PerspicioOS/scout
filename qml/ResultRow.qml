// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import Perspicio.UI
import Scout

// Uma linha de resultado: ícone, nome e informação complementar.
Rectangle {
    id: row

    required property int index
    required property string title
    required property string subtitle
    required property string iconName
    required property string hint
    required property string caption
    property bool selected: false
    property string notice    // toma o lugar da dica
    signal clicked()

    radius: Theme.itemRadius
    color: tap.pressed || selected ? Theme.selected : hover.hovered ? Theme.hover : "transparent"
    Accessible.role: Accessible.ListItem
    Accessible.name: title
    Accessible.description: hint !== "" ? subtitle + ". " + hint : subtitle
    Accessible.selected: selected
    Accessible.onPressAction: clicked()

    Image {
        id: picture
        x: 12
        anchors.verticalCenter: parent.verticalCenter
        width: 32
        height: 32
        sourceSize: Qt.size(Math.ceil(32 * Screen.devicePixelRatio), Math.ceil(32 * Screen.devicePixelRatio))
        fillMode: Image.PreserveAspectFit
        source: "image://scout/theme/" + row.iconName + "?revision=" + Scout.iconRevision
    }
    Column {
        anchors { left: picture.right; leftMargin: 12; right: parent.right; rightMargin: 14
                  verticalCenter: parent.verticalCenter }
        spacing: 1
        Item {
            width: parent.width
            height: name.height
            Text {
                id: name
                width: parent.width - (group.visible ? group.width + 12 : 0)
                text: row.title
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                color: Theme.text
                font.pixelSize: Theme.fontLarge
            }
            Text {
                id: group
                objectName: "caption"
                anchors { right: parent.right; verticalCenter: name.verticalCenter }
                visible: text !== ""
                text: row.caption
                textFormat: Text.PlainText
                color: Theme.subtext
                font.pixelSize: Theme.fontCaption
            }
        }
        // A dica fica ao lado da informação complementar: o nome continua com a linha inteira
        Item {
            width: parent.width
            height: info.height
            Text {
                id: info
                width: parent.width - (tip.visible ? tip.width + 12 : 0)
                text: row.subtitle
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                color: Theme.subtext
                font.pixelSize: Theme.fontCaption
            }
            Text {
                id: tip
                objectName: "hint"
                anchors.right: parent.right
                visible: row.selected && text !== ""
                text: row.notice !== "" ? row.notice : row.hint
                textFormat: Text.PlainText
                color: Theme.subtext
                font.pixelSize: Theme.fontCaption
            }
        }
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { id: tap; gesturePolicy: TapHandler.DragThreshold; onTapped: row.clicked() }
}
