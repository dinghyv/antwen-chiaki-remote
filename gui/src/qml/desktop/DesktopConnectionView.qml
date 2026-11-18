import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import org.streetpea.chiaking

FocusScope {
    id: view

    property bool usePsn: true
    property bool registering: false
    property bool cancelling: false
    property bool finished: false
    property bool failed: false
    property bool stageAllowsCancel: !usePsn
    property string statusText: usePsn ? "正在通过 PSN 连接主机…" : "正在等待主机启动…"
    property string errorDetails: ""
    readonly property bool currentPage: StackView.view?.currentItem === view
    readonly property bool canCancel: cancelDelay.ready && stageAllowsCancel
                                      && !cancelling && !finished && !pinDialog.visible
                                      && (!usePsn || Chiaki.session !== null)

    function leave() {
        if (currentPage)
            root.showMainView();
    }

    function cancel() {
        if (finished) {
            leave();
            return;
        }
        if (!canCancel)
            return;
        cancelling = true;
        statusText = registering ? "正在取消自动注册…" : "正在取消连接…";
        if (usePsn)
            Chiaki.psnCancel(false);
        else {
            Chiaki.stopAutoConnect();
            leave();
        }
    }

    function finish(message, isError, details = "") {
        statusText = message;
        failed = isError;
        errorDetails = details || "";
        finished = true;
        returnTimer.restart();
    }

    onCanCancelChanged: if (canCancel && activeFocus) actionButton.forceActiveFocus(Qt.TabFocusReason)
    onFinishedChanged: if (finished && currentPage) actionButton.forceActiveFocus(Qt.TabFocusReason)
    StackView.onActivated: {
        if (canCancel || finished)
            actionButton.forceActiveFocus(Qt.TabFocusReason);
        else
            view.forceActiveFocus(Qt.TabFocusReason);
    }

    Keys.onEscapePressed: view.cancel()
    Shortcut { sequence: "Ctrl+Q"; enabled: view.currentPage && !pinDialog.visible; onActivated: view.cancel() }

    Rectangle { anchors.fill: parent; color: "#030712" }
    Image {
        anchors.fill: parent
        source: "qrc:/desktop/images/main-bg.png"
        sourceSize: Qt.size(1280, 720)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
    }
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: "#7005122f" }
            GradientStop { position: 1; color: "#d0030714" }
        }
    }
    ScrollView {
        id: viewport
        anchors.centerIn: parent
        width: Math.max(0, Math.min(view.width - 40, 490))
        height: Math.max(0, Math.min(view.height - 32, card.implicitHeight))
        contentWidth: width
        contentHeight: card.implicitHeight
        clip: true
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        Rectangle {
            id: card
            width: viewport.width
            implicitHeight: body.implicitHeight + 52
            height: implicitHeight
            radius: 16
            color: "#f20d1930"
            border.color: "#395781"

            ColumnLayout {
                id: body
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 26
                spacing: 16

                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    implicitWidth: 54; implicitHeight: 54; radius: 15
                    color: "#172f51"; border.color: "#35557d"
                    Image {
                        anchors.centerIn: parent
                        width: view.usePsn ? 30 : 24
                        height: width
                        source: view.usePsn ? "qrc:/desktop/icons/ps5-logo.svg" : "qrc:/desktop/icons/monitor.svg"
                        sourceSize: Qt.size(48, 48)
                    }
                }
                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: view.registering ? "自动注册主机" : (view.usePsn ? "PSN 远程连接" : "局域网连接")
                    color: "#f1f5f9"; font.pixelSize: 24; font.bold: true
                }
                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: view.statusText
                    color: view.failed ? "#fca5a5" : "#a9c4e5"; font.pixelSize: 15
                }
                DesktopLoadingDots {
                    Layout.alignment: Qt.AlignHCenter
                    visible: !view.finished
                    running: visible && !pinDialog.visible
                    implicitWidth: 152
                }
                Text {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: view.errorDetails
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: "#a2b4cb"; font.pixelSize: 12
                }
                DesktopButton {
                    id: actionButton
                    Layout.alignment: Qt.AlignHCenter
                    visible: view.canCancel || view.finished
                    text: view.finished ? "返回主页" : (view.registering ? "取消注册" : "取消连接")
                    iconSource: "qrc:/desktop/icons/arrow-left.svg"
                    onClicked: view.cancel()
                }
                Text {
                    Layout.fillWidth: true
                    visible: view.canCancel
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: Chiaki.controllers.length ? "Esc、鼠标右键或手柄返回键可取消" : "按 Esc 或点击鼠标右键可取消"
                    color: "#879dbb"; font.pixelSize: 12
                }
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.RightButton
        enabled: view.canCancel || view.finished
        onClicked: view.cancel()
    }

    Timer {
        id: cancelDelay
        property bool ready: false
        interval: 1500
        running: true
        onTriggered: ready = true
    }
    Timer { id: returnTimer; interval: 4500; onTriggered: view.leave() }

    Dialog {
        id: pinDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(view.width - 24, 360)
        padding: 22
        modal: true
        closePolicy: Popup.NoAutoClose
        onAboutToShow: {
            pinField.clear();
            Chiaki.window.grabInput();
        }
        onOpened: pinField.forceActiveFocus(Qt.TabFocusReason)
        onClosed: {
            Chiaki.window.releaseInput();
            view.forceActiveFocus(Qt.TabFocusReason);
        }
        onAccepted: Chiaki.enterPin(pinField.text)
        onRejected: Chiaki.stopSession(false)
        background: Rectangle { color: "#111b2b"; radius: 14; border.color: "#395781" }
        contentItem: ColumnLayout {
            spacing: 14
            Text { text: "主机登录 PIN"; color: "#f1f5f9"; font.pixelSize: 20; font.bold: true }
            Text { text: "请输入 PlayStation 上显示的 4 位数字。"; color: "#a9c4e5" }
            Basic.TextField {
                id: pinField
                Layout.fillWidth: true
                placeholderText: "4 位数字"
                color: "#f1f5f9"
                padding: 10
                echoMode: Chiaki.settings.streamerMode ? TextInput.Password : TextInput.Normal
                inputMethodHints: Qt.ImhDigitsOnly
                maximumLength: 4
                validator: RegularExpressionValidator { regularExpression: /[0-9]{4}/ }
                background: Rectangle { color: "#0b1324"; radius: 6; border.color: "#395781" }
                onAccepted: if (acceptableInput) pinDialog.accept()
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                DesktopButton { text: "取消"; onClicked: pinDialog.reject() }
                DesktopButton { text: "确认"; enabled: pinField.acceptableInput; onClicked: pinDialog.accept() }
            }
            Keys.onEscapePressed: pinDialog.reject()
        }
    }

    Connections {
        target: Chiaki
        enabled: view.currentPage

        function onConnectStateChanged() {
            if (!view.usePsn || view.finished)
                return;
            const states = Chiaki.PsnConnectState;
            const state = Chiaki.connectState;
            if (state === states.ConnectFailed || state === states.ConnectFailedStart || state === states.ConnectFailedConsoleUnreachable) {
                if (view.cancelling)
                    view.finish(view.registering ? "已取消注册" : "已取消连接", false);
                else if (state === states.ConnectFailedConsoleUnreachable)
                    view.finish("无法访问主机，请检查主机状态和网络后重试。", true);
                else
                    view.finish(view.registering ? "自动注册失败，请重试。" : "PSN 连接失败，请重试。", true);
                return;
            }
            if (view.cancelling)
                return;

            view.stageAllowsCancel = state === states.InitiatingConnection || state === states.RegisteringConsole
                                     || state === states.DataConnectionStart;
            switch (state) {
            case states.WaitingForInternet:
                view.statusText = "正在等待网络恢复，以重新连接 PSN…";
                break;
            case states.InitiatingConnection:
                view.statusText = "正在通过 PSN 连接主机…";
                break;
            case states.RegisteringConsole:
                view.registering = true;
                view.statusText = "正在通过 PSN 注册主机…";
                break;
            case states.LinkingConsole:
                view.statusText = view.registering ? "正在完成主机注册…" : "正在与 PlayStation 主机建立会话…";
                break;
            case states.DataConnectionStart:
                view.statusText = "已找到主机，正在建立串流数据通道…";
                break;
            case states.DataConnectionFinished:
                view.statusText = "数据通道已建立，正在准备串流…";
                break;
            case states.RegistrationFinished:
                view.finish("主机注册成功", false);
                break;
            }
        }

        function onSessionChanged() {
            if (view.usePsn && !Chiaki.session && !view.finished)
                view.leave();
        }
        function onSessionError(title, details) {
            if (view.usePsn && !view.finished) {
                const status = view.cancelling ? "已取消连接" : (view.registering ? "主机注册失败" : "无法建立串流连接");
                view.finish(status, !view.cancelling, view.cancelling ? "" : details);
            }
        }
        function onSessionPinDialogRequested() {
            if (view.usePsn && !pinDialog.visible)
                pinDialog.open();
        }
        function onWakeupStartFailed() {
            if (!view.usePsn) {
                view.finish("等待主机启动超时，请检查主机和局域网连接。", true);
                Chiaki.stopAutoConnect();
            }
        }
    }
}
