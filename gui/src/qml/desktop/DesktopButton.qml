import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

AbstractButton {
    id: btn
    property bool flat: false
    property bool highlighted: false
    property color customBg: "transparent"
    property bool hasCustomBg: customBg.a > 0.01
    property color borderColor: highlighted ? "#2b88d8" : (hovered ? "#3f4654" : "#2f343f")
    property int hPadding: 12
    property int vPadding: 6
    property string iconSource: ""
    property int iconSize: 15

    font.pixelSize: 13
    font.bold: highlighted
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    activeFocusOnTab: true

    Keys.onPressed: (event) => {
        if (btn.enabled && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space)) {
            btn.animateClick();
            event.accepted = true;
        }
    }
    Keys.onReleased: (event) => {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
            event.accepted = true;
        }
    }

    implicitWidth: Math.max(innerRow.implicitWidth + hPadding * 2, 32)
    implicitHeight: Math.max(innerRow.implicitHeight + vPadding * 2, 32)

    HoverHandler {
        cursorShape: btn.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    }

    background: Rectangle {
        radius: 6
        color: {
            if (!btn.enabled)
                return btn.flat ? "transparent" : "#1d2026";
            if (btn.flat)
                return btn.down ? "#2f343f" : (btn.hovered ? "#272b34" : "transparent");
            if (btn.hasCustomBg)
                return btn.down ? Qt.darker(btn.customBg, 1.15) : (btn.hovered ? Qt.lighter(btn.customBg, 1.12) : btn.customBg);
            if (btn.highlighted)
                return btn.down ? "#005a9e" : (btn.hovered ? "#1084d8" : "#0078d4");
            if (btn.checked)
                return btn.hovered ? "#233c57" : "#1d3249";
            return btn.down ? "#323844" : (btn.hovered ? "#2b303a" : "#242831");
        }
        border.width: btn.visualFocus ? 2 : (btn.flat ? 0 : 1)
        border.color: btn.visualFocus ? "#38bdf8" : (btn.checked ? "#2b88d8" : btn.borderColor)
    }

    contentItem: Item {
        implicitWidth: innerRow.implicitWidth
        implicitHeight: innerRow.implicitHeight

        RowLayout {
            id: innerRow
            anchors.centerIn: parent
            spacing: 6

            Image {
                visible: btn.iconSource !== ""
                source: btn.iconSource
                sourceSize: Qt.size(btn.iconSize, btn.iconSize)
                Layout.preferredWidth: btn.iconSize
                Layout.preferredHeight: btn.iconSize
                opacity: btn.enabled ? 1.0 : 0.45
            }

            Text {
                id: labelItem
                visible: btn.text !== ""
                text: btn.text
                font: btn.font
                color: !btn.enabled ? "#64748b" : (btn.highlighted ? "#ffffff" : (btn.checked ? "#93c5fd" : "#e5e7eb"))
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                renderType: Text.NativeRendering
            }
        }
    }
}
