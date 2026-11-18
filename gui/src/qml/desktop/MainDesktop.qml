import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Window

import org.streetpea.chiaking

import "../" as RootViews

Item {
    id: root
    property list<Item> restoreFocusItems
    property bool initialAsk: false
    readonly property bool preferSeparateStreamSettingsWindows: false
    property bool useSeparateStreamSettingsWindows: false
    readonly property bool streamSettingsOpen: displaySettingsRect.opacity > 0 || placeboSettingsRect.opacity > 0 || colorMappingSettingsRect.opacity > 0
    Material.theme: Material.Dark
    Material.accent: "#00a7ff"

    function controllerButton(name) {
        let type = "deck";
        for (let i = 0; i < Chiaki.controllers.length; ++i) {
            if (Chiaki.controllers[i].playStation) {
                type = "ps";
                break;
            }
        }
        return "image://svg/button-%1#%2".arg(type).arg(name);
    }

    function grabInput(item) {
        Chiaki.window.grabInput();
        restoreFocusItems.push(Window.window ? Window.window.activeFocusItem : null);
        if (item)
            item.forceActiveFocus(Qt.TabFocusReason);
    }

    function releaseInput() {
        Chiaki.window.releaseInput();
        let item = restoreFocusItems.pop();
        if (item && item.visible)
            item.forceActiveFocus(Qt.TabFocusReason);
    }

    function autoRegister(auto, host, ps5) {
        if (auto)
            Chiaki.autoRegister();
        else
            showRegistDialog(host, ps5);
    }

    function openDisplaySettings() {
        useSeparateStreamSettingsWindows = preferSeparateStreamSettingsWindows;
        const loader = useSeparateStreamSettingsWindows ? separateDisplaySettingsLoader : displaySettingsLoader;
        if (loader.status === Loader.Ready) {
            if (placeboSettingsRect.opacity || displaySettingsRect.opacity || colorMappingSettingsRect.opacity)
                closeDialog();
            displaySettingsRect.opacity = 1.0;
            grabInput(loader);
            loader.item.focusInitialItem();
            Chiaki.window.requestOverlayUpdate();
        }
    }

    function openPlaceboSettings() {
        if (!displaySettingsRect.opacity && !placeboSettingsRect.opacity && !colorMappingSettingsRect.opacity)
            useSeparateStreamSettingsWindows = preferSeparateStreamSettingsWindows;
        const loader = useSeparateStreamSettingsWindows ? separatePlaceboSettingsLoader : placeboSettingsLoader;
        if (loader.status === Loader.Ready) {
            if (placeboSettingsRect.opacity || displaySettingsRect.opacity || colorMappingSettingsRect.opacity)
                closeDialog();
            placeboSettingsRect.opacity = 1.0;
            grabInput(loader);
            loader.item.focusInitialItem();
            Chiaki.window.requestOverlayUpdate();
        }
    }

    function closeDialog() {
        if (displaySettingsRect.opacity) {
            displaySettingsRect.opacity = 0.0;
            const loader = useSeparateStreamSettingsWindows ? separateDisplaySettingsLoader : displaySettingsLoader;
            loader.item.restoreFocusItem = Window.window ? Window.window.activeFocusItem : null;
            releaseInput();
            useSeparateStreamSettingsWindows = false;
        } else if (placeboSettingsRect.opacity) {
            placeboSettingsRect.opacity = 0.0;
            const loader = useSeparateStreamSettingsWindows ? separatePlaceboSettingsLoader : placeboSettingsLoader;
            loader.item.restoreFocusItem = Window.window ? Window.window.activeFocusItem : null;
            releaseInput();
            useSeparateStreamSettingsWindows = false;
        } else if (colorMappingSettingsRect.opacity) {
            releaseInput();
            colorMappingSettingsRect.opacity = 0.0;
            const loader = useSeparateStreamSettingsWindows ? separateColorMappingSettingsLoader : colorMappingSettingsLoader;
            loader.item.restoreFocusItem = Window.window ? Window.window.activeFocusItem : null;
            root.openPlaceboSettings();
        } else if (stack.depth > 1) {
            stack.pop();
        }
    }

    function showMainView() {
        if (displaySettingsRect.opacity) {
            displaySettingsRect.opacity = 0.0;
            const loader = useSeparateStreamSettingsWindows ? separateDisplaySettingsLoader : displaySettingsLoader;
            loader.item.restoreFocusItem = Window.window ? Window.window.activeFocusItem : null;
            releaseInput();
            useSeparateStreamSettingsWindows = false;
        } else if (placeboSettingsRect.opacity) {
            placeboSettingsRect.opacity = 0.0;
            const loader = useSeparateStreamSettingsWindows ? separatePlaceboSettingsLoader : placeboSettingsLoader;
            loader.item.restoreFocusItem = Window.window ? Window.window.activeFocusItem : null;
            releaseInput();
            useSeparateStreamSettingsWindows = false;
        } else if (colorMappingSettingsRect.opacity) {
            colorMappingSettingsRect.opacity = 0.0;
            const loader = useSeparateStreamSettingsWindows ? separateColorMappingSettingsLoader : colorMappingSettingsLoader;
            loader.item.restoreFocusItem = Window.window ? Window.window.activeFocusItem : null;
            releaseInput();
            useSeparateStreamSettingsWindows = false;
        }
        if (stack.depth > 1)
            stack.pop(stack.get(0));
        else
            stack.replace(stack.get(0), desktopHomeComponent);
    }

    function showStreamView() {
        stack.replace(stack.get(0), streamViewComponent);
    }

    function showPsnView() {
        stack.replace(stack.get(0), psnViewComponent, {}, StackView.Immediate);
    }

    function showManualHostDialog() {
        stack.push(manualHostDialogComponent);
    }

    function showConfirmDialog(title, text, callback, rejectCallback = null) {
        confirmDialog.title = title;
        confirmDialog.text = text;
        confirmDialog.callback = callback;
        confirmDialog.rejectCallback = rejectCallback;
        confirmDialog.restoreFocusItem = Window.window ? Window.window.activeFocusItem : null;
        confirmDialog.open();
    }

    function showInfoDialog(title, text) {
        infoDialog.title = title;
        infoDialog.text = text;
        infoDialog.restoreFocusItem = Window.window ? Window.window.activeFocusItem : null;
        infoDialog.open();
    }

    function showRendererFallbackDialog(reason) {
        showInfoDialog("渲染器回退通知",
                       "Vulkan 渲染器当前不可用，已自动切换为 OpenGL。\n\n原因：%1".arg(reason));
    }

    function showRemindDialog(title, text, remotePlay, callback) {
        remindDialog.title = title;
        remindDialog.text = text;
        remindDialog.remotePlay = remotePlay;
        remindDialog.callback = callback;
        remindDialog.restoreFocusItem = Window.window ? Window.window.activeFocusItem : null;
        remindDialog.open();
    }

    function showRegistDialog(host, ps5) {
        stack.push(registDialogComponent, { host: host, ps5: ps5 });
    }

    function showSettingsDialog(initialTab = 0) {
        settingsLoader.pendingTab = initialTab;
        if (!settingsLoader.active)
            settingsLoader.active = true;
        openPreparedSettings();
    }

    function openPreparedSettings() {
        if (settingsLoader.status !== Loader.Ready || settingsLoader.pendingTab < 0)
            return;
        settingsLoader.item.currentTab = settingsLoader.pendingTab;
        settingsLoader.pendingTab = -1;
        if (stack.currentItem !== settingsLoader.item)
            stack.push(settingsLoader.item);
    }

    function showDisplaySettingsDialog() {
        stack.push(displaySettingsDialogComponent);
    }

    function showPlaceboSettingsDialog() {
        stack.push(placeboSettingsDialogComponent);
    }

    function showPlaceboColorMappingDialog() {
        if (placeboSettingsRect.opacity) {
            root.closeDialog();
            useSeparateStreamSettingsWindows = preferSeparateStreamSettingsWindows;
            const loader = useSeparateStreamSettingsWindows ? separateColorMappingSettingsLoader : colorMappingSettingsLoader;
            if (loader.status === Loader.Ready) {
                grabInput(loader);
                colorMappingSettingsRect.opacity = 0.85;
                if (!loader.item.restoreFocusItem) {
                    let item = loader.item.mainItem.nextItemInFocusChain();
                    if (item)
                        item.forceActiveFocus(Qt.TabFocusReason);
                } else {
                    loader.item.restoreFocusItem.forceActiveFocus(Qt.TabFocusReason);
                    loader.item.restoreFocusItem = null;
                }
            }
        } else {
            stack.push(placeboColorMappingDialogComponent);
        }
    }

    function showProfileDialog() {
        stack.push(profileDialogComponent);
    }

    function showConsolePinDialog(consoleIndex) {
        stack.push(consolePinDialogComponent, { consoleIndex: consoleIndex });
    }

    function showSteamShortcutDialog(fromReminder) {
        stack.push(steamShortcutDialogComponent, { fromReminder: fromReminder });
    }

    function showPSNTokenDialog(psnurl, expired) {
        stack.push(psnTokenDialogComponent, { psnurl: psnurl, expired: expired });
    }

    function showControllerMappingDialog() {
        stack.push(controllerMappingDialogComponent);
    }

    function showGameTrophiesDialog() {
        stack.push(gameTrophiesDialogComponent);
    }

    function showFriendProfileDialog() {
        stack.push(friendProfileDialogComponent);
    }

    Component.onCompleted: {
        if (Chiaki.session)
            stack.replace(stack.get(0), streamViewComponent, {}, StackView.Immediate);
    }

    Rectangle {
        anchors.fill: parent
        color: "#040916"
        visible: !Chiaki.window.hasVideo && !Chiaki.window.keepVideo
    }

    StackView {
        id: stack
        anchors.fill: parent
        hoverEnabled: false
        initialItem: desktopHomeComponent
        font.pixelSize: 14

        pushEnter: Transition {
            ParallelAnimation {
                PropertyAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 240; easing.type: Easing.OutCubic }
                PropertyAnimation { property: "scale"; from: 0.96; to: 1.0; duration: 260; easing.type: Easing.OutCubic }
            }
        }
        pushExit: Transition {
            ParallelAnimation {
                PropertyAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 180; easing.type: Easing.OutCubic }
                PropertyAnimation { property: "scale"; from: 1.0; to: 1.03; duration: 200; easing.type: Easing.OutCubic }
            }
        }
        popEnter: Transition {
            ParallelAnimation {
                PropertyAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 220; easing.type: Easing.OutCubic }
                PropertyAnimation { property: "scale"; from: 1.03; to: 1.0; duration: 240; easing.type: Easing.OutCubic }
            }
        }
        popExit: Transition {
            ParallelAnimation {
                PropertyAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 180; easing.type: Easing.OutCubic }
                PropertyAnimation { property: "scale"; from: 1.0; to: 0.96; duration: 180; easing.type: Easing.OutCubic }
            }
        }

        replaceEnter: Transition {
            PropertyAnimation {
                property: "opacity"
                from: 0.01
                to: 1.0
                duration: 200
            }
        }

        replaceExit: Transition {
            PropertyAnimation {
                property: "opacity"
                from: 1.0
                to: 0.0
                duration: 180
            }
        }
    }

    Rectangle {
        id: placeboSettingsRect
        opacity: 0.0
        visible: opacity && !useSeparateStreamSettingsWindows
        anchors.fill: parent
        color: "transparent"
        Loader {
            anchors.fill: parent
            id: placeboSettingsLoader
            active: !root.useSeparateStreamSettingsWindows
            sourceComponent: placeboSettingsDialogComponent
        }
    }

    Window {
        id: separatePlaceboSettingsWindow
        visible: useSeparateStreamSettingsWindows && placeboSettingsRect.opacity > 0.0
        transientParent: Chiaki.window
        flags: Qt.Dialog | Qt.FramelessWindowHint
        color: Material.background
        modality: Qt.NonModal
        x: Math.round(root.mapToGlobal(0, 0).x)
        y: Math.round(root.mapToGlobal(0, 0).y)
        width: Math.round(root.width)
        height: Math.min(Math.round(root.height), 650)
        onVisibleChanged: if (visible) requestActivate()

        Shortcut { sequence: "Ctrl+O"; onActivated: root.closeDialog() }
        Shortcut { sequence: StandardKey.Cancel; onActivated: root.closeDialog() }

        Loader {
            anchors.fill: parent
            id: separatePlaceboSettingsLoader
            active: root.useSeparateStreamSettingsWindows
            sourceComponent: placeboSettingsDialogComponent
        }
    }

    Rectangle {
        id: displaySettingsRect
        opacity: 0.0
        visible: opacity && !useSeparateStreamSettingsWindows
        anchors.fill: parent
        color: "transparent"
        Loader {
            anchors.fill: parent
            id: displaySettingsLoader
            active: !root.useSeparateStreamSettingsWindows
            sourceComponent: displaySettingsDialogComponent
        }
    }

    Window {
        id: separateDisplaySettingsWindow
        visible: useSeparateStreamSettingsWindows && displaySettingsRect.opacity > 0.0
        transientParent: Chiaki.window
        flags: Qt.Dialog | Qt.FramelessWindowHint
        color: Material.background
        modality: Qt.NonModal
        x: Math.round(root.mapToGlobal(0, 0).x)
        y: Math.round(root.mapToGlobal(0, 0).y)
        width: Math.round(root.width)
        height: Math.min(Math.round(root.height), 450)
        onVisibleChanged: if (visible) requestActivate()

        Shortcut { sequence: "Ctrl+V"; onActivated: root.closeDialog() }
        Shortcut { sequence: StandardKey.Cancel; onActivated: root.closeDialog() }

        Loader {
            anchors.fill: parent
            id: separateDisplaySettingsLoader
            active: root.useSeparateStreamSettingsWindows
            sourceComponent: displaySettingsDialogComponent
        }
    }

    Rectangle {
        id: colorMappingSettingsRect
        opacity: 0.0
        visible: opacity && !useSeparateStreamSettingsWindows
        height: 600
        width: 1100
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        color: Material.background
        Loader {
            anchors.fill: parent
            id: colorMappingSettingsLoader
            active: !root.useSeparateStreamSettingsWindows
            sourceComponent: placeboColorMappingDialogComponent
        }
    }

    Window {
        id: separateColorMappingSettingsWindow
        visible: useSeparateStreamSettingsWindows && colorMappingSettingsRect.opacity > 0.0
        transientParent: Chiaki.window
        flags: Qt.Dialog | Qt.FramelessWindowHint
        color: Material.background
        modality: Qt.NonModal
        x: Math.round(root.mapToGlobal(0, 0).x)
        y: Math.round(root.mapToGlobal(0, 0).y)
        width: Math.round(root.width)
        height: Math.min(Math.round(root.height), 600)
        onVisibleChanged: if (visible) requestActivate()

        Shortcut { sequence: "Ctrl+O"; onActivated: root.closeDialog() }
        Shortcut { sequence: StandardKey.Cancel; onActivated: root.closeDialog() }

        Loader {
            anchors.fill: parent
            id: separateColorMappingSettingsLoader
            active: root.useSeparateStreamSettingsWindows
            sourceComponent: placeboColorMappingDialogComponent
        }
    }

    // Toast Notification
    Rectangle {
        anchors {
            bottom: parent.bottom
            horizontalCenter: parent.horizontalCenter
            bottomMargin: 24
        }
        color: "#1e293b"
        border.color: "#38bdf8"
        border.width: 1
        width: Math.min(parent.width - 60, errorLayout.implicitWidth + 36)
        height: errorLayout.implicitHeight + 22
        radius: 10
        visible: opacity > 0.01
        opacity: errorHideTimer.running ? 0.96 : 0.0

        Behavior on opacity { NumberAnimation { duration: 250 } }

        ColumnLayout {
            id: errorLayout
            anchors.centerIn: parent
            spacing: 4

            Label {
                id: errorTitleLabel
                Layout.alignment: Qt.AlignCenter
                font.bold: true
                font.pixelSize: 15
                color: "#f8fafc"
            }

            Label {
                id: errorTextLabel
                Layout.alignment: Qt.AlignCenter
                Layout.maximumWidth: root.width - 120
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: 13
                color: "#cbd5e1"
            }
        }

        Timer {
            id: errorHideTimer
            interval: 3200
        }
    }

    Dialog {
        id: infoDialog
        property alias text: infoDialogLabel.text
        property Item restoreFocusItem
        parent: Overlay.overlay
        x: Math.round((root.width - width) / 2)
        y: Math.round((root.height - height) / 2)
        modal: true
        Material.roundedScale: Material.MediumScale
        onOpened: infoDialogLabel.forceActiveFocus(Qt.TabFocusReason)
        onClosed: {
            if (restoreFocusItem)
                restoreFocusItem.forceActiveFocus(Qt.TabFocusReason);
            infoDialogLabel.focus = false;
        }

        Component.onCompleted: {
            header.horizontalAlignment = Text.AlignHCenter;
            header.background = null;
        }

        ColumnLayout {
            spacing: 16

            Label {
                id: infoDialogLabel
                Layout.maximumWidth: 460
                wrapMode: Text.WordWrap
                font.pixelSize: 14
                Keys.onEscapePressed: infoDialog.close()
                Keys.onReturnPressed: infoDialog.close()
            }

            RowLayout {
                Layout.alignment: Qt.AlignCenter

                DesktopButton {
                    text: "确定"
                    highlighted: true
                    implicitWidth: 96
                    onClicked: infoDialog.close()
                }
            }
        }
    }

    RootViews.ConfirmDialog {
        id: confirmDialog
    }

    RootViews.RemindDialog {
        id: remindDialog
    }

    Connections {
        target: Chiaki

        function onSessionChanged() {
            if (Chiaki.session)
                root.showStreamView();
        }

        function onShowPsnView() {
            root.showPsnView();
        }

        function onPsnCredsExpired() {
            errorTitleLabel.text = "PSN 凭证已过期";
            errorTextLabel.text = "当前活跃 PSN 账号的登录凭证已失效，请在左侧账号栏点击“重新登录”或添加账号。";
            errorHideTimer.start();
        }

        function onError(title, text) {
            errorTitleLabel.text = title;
            errorTextLabel.text = text;
            errorHideTimer.start();
        }

        function onRegistDialogRequested(host, ps5, duid) {
            if (!duid) {
                showRegistDialog(host, ps5);
            } else {
                const msg = ps5
                    ? "是否使用 PSN 云端自动免 PIN 注册？（推荐）"
                    : "是否使用自动注册？（需为当前 PSN 账号绑定的常用 PS4 主机）";
                root.showConfirmDialog("主机注册配对方式", msg,
                    () => root.autoRegister(true, host, ps5),
                    () => root.autoRegister(false, host, ps5));
            }
        }

        function onWakeupStartInitiated() {
            stack.replace(stack.get(0), autoConnectViewComponent, {}, StackView.Immediate);
        }

        function onWebView2LoginUrlCaptured(url, tokenMode) {
            Chiaki.handlePsnLoginRedirect(url);
        }

        function onOpenPsnStoreRequested() {
            while (stack.depth > 1)
                stack.pop();
        }

        function onOpenGameTrophiesRequested() {
            root.showGameTrophiesDialog();
        }
    }

    Component { id: desktopHomeComponent; DesktopHomeView { } }
    Component { id: streamViewComponent; RootViews.StreamView { } }
    Component { id: autoConnectViewComponent; DesktopConnectionView { usePsn: false } }
    Component { id: psnViewComponent; DesktopConnectionView { } }
    Component { id: manualHostDialogComponent; RootViews.ManualHostDialog { } }
    // Prepare once in small idle-time slices; StackView returns this externally
    // owned item to its Loader on pop, so reopening does not rebuild the form.
    Loader {
        id: settingsLoader
        property int pendingTab: -1
        anchors.fill: parent
        visible: false
        active: false
        asynchronous: true
        sourceComponent: desktopSettingsDialogComponent
        onLoaded: root.openPreparedSettings()
    }
    Component { id: desktopSettingsDialogComponent; DesktopSettingsDialog { } }
    Component { id: displaySettingsDialogComponent; DesktopDisplaySettings { } }
    Component { id: placeboSettingsDialogComponent; DesktopRendererSettings { } }
    Component { id: placeboColorMappingDialogComponent; DesktopRendererSettings { currentCategory: 8 } }
    Component { id: profileDialogComponent; RootViews.ProfileDialog { } }
    Component { id: consolePinDialogComponent; RootViews.ConsolePinDialog { } }
    Component { id: steamShortcutDialogComponent; RootViews.SteamShortcutDialog { } }
    Component { id: psnTokenDialogComponent; RootViews.PSNTokenDialog { } }
    Component { id: registDialogComponent; RootViews.RegistDialog { } }
    Component { id: controllerMappingDialogComponent; RootViews.ControllerMappingDialog { } }
    Component { id: gameTrophiesDialogComponent; DesktopGameTrophiesDialog { } }
    Component { id: friendProfileDialogComponent; DesktopFriendProfileDialog { } }
}
