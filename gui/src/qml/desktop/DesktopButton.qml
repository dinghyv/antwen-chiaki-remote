import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

AbstractButton {
    id: btn
    property bool flat: false
    property bool highlighted: false
    property color customBg: "transparent"
    property bool hasCustomBg: customBg.a > 0.01
    property color borderColor: highlighted ? "#38bdf8" : (hovered ? "#60a5fa" : "#334155")
    property int hPadding: 14
    property int vPadding: 6
    property int buttonRadius: -1
    property string iconSource: ""
    property int iconSize: 15

    font.pixelSize: 13
    font.bold: highlighted
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    activeFocusOnTab: true
    transformOrigin: Item.Center

    scale: {
        if (!btn.enabled)
            return 1.0;
        if (btn.down)
            return 0.96;
        if (btn.activeFocus)
            return 1.035;
        if (btn.hovered)
            return 1.018;
        return 1.0;
    }

    Behavior on scale {
        NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
    }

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

    implicitWidth: Math.max(innerRow.implicitWidth + hPadding * 2, 34)
    implicitHeight: Math.max(innerRow.implicitHeight + vPadding * 2, 34)

    HoverHandler {
        cursorShape: btn.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    }

    background: Rectangle {
        id: bgRect
        radius: btn.buttonRadius >= 0 ? btn.buttonRadius : Math.min(height / 2, 18)
        gradient: btn.highlighted && btn.enabled && !btn.hasCustomBg ? blueGrad : null
        color: {
            if (!btn.enabled)
                return btn.flat ? "transparent" : "#121a2d";
            if (btn.flat)
                return btn.down ? "#263a5e" : (btn.hovered ? "#1b2c4b" : "transparent");
            if (btn.hasCustomBg)
                return btn.down ? Qt.darker(btn.customBg, 1.15) : (btn.hovered ? Qt.lighter(btn.customBg, 1.14) : btn.customBg);
            if (btn.highlighted)
                return "#0070f3";
            if (btn.checked)
                return btn.hovered ? "#173c73" : "#122e59";
            return btn.down ? "#1c2d4a" : (btn.hovered ? "#172642" : "#0e192f");
        }
        opacity: btn.flat && !btn.hovered && !btn.down && !btn.activeFocus ? 1.0 : 0.96
        border.width: btn.activeFocus && btn.enabled ? 2 : (btn.flat ? 0 : 1)
        border.color: {
            if (btn.activeFocus && btn.enabled)
                return "#7dd3fc";
            if (btn.checked)
                return "#38bdf8";
            if (btn.highlighted && btn.enabled)
                return "#60a5fa";
            return btn.hovered ? "#475569" : "#283956";
        }

        Gradient {
            id: blueGrad
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: btn.down ? "#0284c7" : (btn.hovered ? "#38bdf8" : "#0ea5e9") }
            GradientStop { position: 0.55; color: btn.down ? "#0369a1" : (btn.hovered ? "#2563eb" : "#0070f3") }
            GradientStop { position: 1.0; color: btn.down ? "#1d4ed8" : "#0052d4" }
        }

        // Subtle glossy top highlight rim (PS5 capsule style)
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: parent.radius * 0.45
            anchors.rightMargin: parent.radius * 0.45
            anchors.topMargin: 1
            height: 1
            visible: !btn.flat && btn.enabled && !btn.activeFocus
            color: btn.highlighted ? "#7dd3fc" : "#ffffff"
            opacity: btn.highlighted ? 0.35 : 0.12
        }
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
                color: !btn.enabled ? "#64748b" : (btn.highlighted ? "#ffffff" : (btn.checked ? "#93c5fd" : "#e2e8f0"))
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                renderType: Text.NativeRendering
            }
        }
    }
}
