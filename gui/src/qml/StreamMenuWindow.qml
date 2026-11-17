import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Window

import org.streetpea.chiaking

import "desktop" as DesktopUI

Window {
    id: streamMenuWindow

    property bool open: false
    property bool closing: false
    readonly property int preferredOverlayHeight: overlayContent ? overlayContent.preferredOverlayHeight : 168

    signal closeRequested()
    signal displaySettingsRequested()
    signal placeboSettingsRequested()
    signal mainViewRequested()
    signal closeAnimationFinished()

    visible: open || closing
    flags: Qt.Tool | Qt.FramelessWindowHint
    color: "transparent"
    modality: Qt.NonModal

    function focusInitialItem() {
        requestActivate();
        if (overlayContent && overlayContent.initialFocusItem)
            overlayContent.initialFocusItem.forceActiveFocus(Qt.TabFocusReason);
    }

    onVisibleChanged: {
        if (visible)
            focusTimer.restart();
    }

    onActiveChanged: {
        if (active && visible)
            focusTimer.restart();
    }

    Shortcut {
        sequence: StandardKey.Cancel
        onActivated: streamMenuWindow.closeRequested()
    }

    Shortcut {
        sequence: "Ctrl+O"
        onActivated: {
            if (streamMenuWindow.open)
                streamMenuWindow.closeRequested();
        }
    }

    Behavior on y {
        NumberAnimation {
            id: menuAnimation
            duration: 250
            onRunningChanged: {
                if (!running && !streamMenuWindow.open)
                    streamMenuWindow.closeAnimationFinished();
            }
        }
    }

    Timer {
        id: focusTimer
        interval: 0
        repeat: false
        onTriggered: {
            if (streamMenuWindow.visible)
                streamMenuWindow.focusInitialItem();
        }
    }

    FocusScope {
        anchors.fill: parent
        focus: true
        Keys.onMenuPressed: streamMenuWindow.closeRequested()
        Keys.onEscapePressed: streamMenuWindow.closeRequested()

        DesktopUI.DesktopStreamOverlayContent {
            id: overlayContent
            anchors.fill: parent
            onCloseRequested: streamMenuWindow.closeRequested()
            onDisplaySettingsRequested: streamMenuWindow.displaySettingsRequested()
            onPlaceboSettingsRequested: streamMenuWindow.placeboSettingsRequested()
            onMainViewRequested: streamMenuWindow.mainViewRequested()
        }
    }
}
