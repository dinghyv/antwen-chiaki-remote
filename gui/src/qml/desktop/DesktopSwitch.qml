import QtQuick
import QtQuick.Controls

AbstractButton {
    id: sw
    checkable: true
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    activeFocusOnTab: true
    implicitWidth: 46
    implicitHeight: 24

    Keys.onReturnPressed: (event) => {
        sw.toggle();
        event.accepted = true;
    }
    Keys.onEnterPressed: (event) => {
        sw.toggle();
        event.accepted = true;
    }
    Keys.onSpacePressed: (event) => {
        sw.toggle();
        event.accepted = true;
    }

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }

    background: Rectangle {
        radius: 12
        color: sw.checked ? (sw.hovered ? "#1a8fe3" : "#0078d4") : (sw.hovered ? "#2c394f" : "#222d40")
        border.width: sw.visualFocus ? 2 : 1
        border.color: sw.visualFocus ? "#38bdf8" : (sw.checked ? "#38bdf8" : "#374762")

        Behavior on color { ColorAnimation { duration: 120 } }

        Rectangle {
            width: 18
            height: 18
            radius: 9
            y: 2
            x: sw.checked ? parent.width - width - 3 : 3
            color: "#ffffff"

            Behavior on x { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
        }
    }
}
