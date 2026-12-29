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
    property bool selected: false
    signal clicked()

    radius: Theme.itemRadius
    color: tap.pressed || selected ? Theme.selected : hover.hovered ? Theme.hover : "transparent"
    Accessible.role: Accessible.ListItem
    Accessible.name: title
    Accessible.description: subtitle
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
        Text {
            width: parent.width
            text: row.title
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            color: Theme.text
            font.pixelSize: Theme.fontLarge
        }
        Text {
            width: parent.width
            text: row.subtitle
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            color: Theme.subtext
            font.pixelSize: Theme.fontCaption
        }
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { id: tap; gesturePolicy: TapHandler.DragThreshold; onTapped: row.clicked() }
}
