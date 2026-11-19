import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import org.streetpea.chiaking

Item {
    id: overlayRoot

    property Item initialFocusItem: closeButton
    readonly property int preferredOverlayHeight: mainCol.implicitHeight + 68

    signal closeRequested()
    signal displaySettingsRequested()
    signal placeboSettingsRequested()
    signal mainViewRequested()

    function triggerCloseSession() {
        if (Chiaki.session)
            Chiaki.window.close();
        else
            overlayRoot.mainViewRequested();
    }

    // Bottom gradient backdrop fade so the dock card stands out cleanly over gameplay
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00040b18" }
            GradientStop { position: 0.45; color: "#90050d1e" }
            GradientStop { position: 1.0; color: "#ea040b18" }
        }
    }

    // Floating PlayStation Midnight Blue Glass Dock
    Rectangle {
        id: dockCard
        anchors.fill: parent
        anchors.leftMargin: 20
        anchors.rightMargin: 20
        anchors.topMargin: 28
        anchors.bottomMargin: 16
        radius: 14
        color: "#ea09152e"
        border.width: 1
        border.color: "#2b4d8c"

        // Top subtle cyan highlight edge
        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 24
            anchors.rightMargin: 24
            height: 1
            color: "#5538bdf8"
        }

        ColumnLayout {
            id: mainCol
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            anchors.topMargin: 12
            anchors.bottomMargin: 12
            spacing: 10

            // ============================================================
            // Top Status & Network Telemetry Strip (never overlaps buttons)
            // ============================================================
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                // Connection status pill
                Rectangle {
                    visible: Boolean(Chiaki.session)
                    implicitWidth: connRow.implicitWidth + 16
                    implicitHeight: 28
                    radius: 14
                    color: "#80102247"
                    border.width: 1
                    border.color: (Chiaki.session && Chiaki.session.connected) ? "#22c55e" : "#38bdf8"

                    RowLayout {
                        id: connRow
                        anchors.centerIn: parent
                        spacing: 7

                        Rectangle {
                            width: 7
                            height: 7
                            radius: 3.5
                            color: (Chiaki.session && Chiaki.session.connected) ? "#4ade80" : "#38bdf8"
                        }

                        Text {
                            text: {
                                if (!Chiaki.session)
                                    return "";
                                var host = Chiaki.settings.streamerMode ? "已隐藏" : Chiaki.session.host;
                                return Chiaki.session.connected ? ("已连接 · " + host) : ("正在连接 · " + host);
                            }
                            font.bold: true
                            font.pixelSize: 12
                            color: "#f1f5f9"
                        }
                    }
                }

                Text {
                    visible: dockCard.width >= 760
                    text: "Ctrl+O / Esc 关闭"
                    font.pixelSize: 11
                    color: "#94a3b8"
                }

                Item { Layout.fillWidth: true }

                // Measured Bitrate pill
                Rectangle {
                    visible: Boolean(Chiaki.session)
                    implicitWidth: bitrateRow.implicitWidth + 16
                    implicitHeight: 28
                    radius: 14
                    color: "#800f254f"
                    border.width: 1
                    border.color: "#2b4f8c"

                    RowLayout {
                        id: bitrateRow
                        anchors.centerIn: parent
                        spacing: 4

                        Text {
                            text: (visible && Chiaki.session) ? Chiaki.session.measuredBitrate.toFixed(1) : "0.0"
                            font.bold: true
                            font.pixelSize: 13
                            color: "#38bdf8"
                        }
                        Text {
                            text: "Mbps"
                            font.pixelSize: 11
                            color: "#cbd5e1"
                        }
                    }
                }

                // Real-time FPS pill (Stream Input / Render Output)
                Rectangle {
                    visible: Boolean(Chiaki.session)
                    implicitWidth: fpsRow.implicitWidth + 16
                    implicitHeight: 28
                    radius: 14
                    color: "#800f254f"
                    border.width: 1
                    border.color: "#2b4f8c"

                    RowLayout {
                        id: fpsRow
                        anchors.centerIn: parent
                        spacing: 4

                        Text {
                            text: "输入 " + Chiaki.window.streamInputFps.toFixed(1)
                            font.pixelSize: 12
                            color: "#cbd5e1"
                        }
                        Text {
                            text: "·"
                            font.pixelSize: 12
                            color: "#64748b"
                        }
                        Text {
                            text: "渲染 " + Chiaki.window.renderOutputFps.toFixed(1) + " FPS"
                            font.bold: true
                            font.pixelSize: 12
                            color: (!Chiaki.window.directFrameMappingActive && Chiaki.settings.placeboFrameMixer > 0) ? "#4ade80" : "#38bdf8"
                        }
                    }
                }

                // Packet Loss pill
                Rectangle {
                    visible: Boolean(Chiaki.session)
                    property real lossPct: (Chiaki.session && isFinite(Chiaki.session.averagePacketLoss))
                                           ? (Chiaki.session.averagePacketLoss * 100)
                                           : 0.0
                    implicitWidth: lossTxt.implicitWidth + 16
                    implicitHeight: 28
                    radius: 14
                    color: lossPct > 0.5 ? "#5545121b" : "#800f2042"
                    border.width: 1
                    border.color: lossPct > 0.5 ? "#ef4444" : "#254073"

                    Text {
                        id: lossTxt
                        anchors.centerIn: parent
                        text: "丢包 " + parent.lossPct.toFixed(1) + "%"
                        font.pixelSize: 12
                        font.bold: parent.lossPct > 0.5
                        color: parent.lossPct > 0.5 ? "#fca5a5" : "#cbd5e1"
                    }
                }

                // Dropped Frames pill
                Rectangle {
                    visible: Boolean(Chiaki.session) && Chiaki.window.droppedFrames > 0
                    implicitWidth: dropTxt.implicitWidth + 16
                    implicitHeight: 28
                    radius: 14
                    color: "#5545121b"
                    border.width: 1
                    border.color: "#ef4444"

                    Text {
                        id: dropTxt
                        anchors.centerIn: parent
                        text: "掉帧 " + Chiaki.window.droppedFrames
                        font.pixelSize: 12
                        font.bold: true
                        color: "#fca5a5"
                    }
                }
            }

            // Thin horizontal separator
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 1
                color: "#22375f"
            }

            // ============================================================
            // Bottom Control Bar (auto-wrapping Flow for any window width)
            // ============================================================
            Flow {
                id: controlsFlow
                Layout.fillWidth: true
                spacing: 8
                flow: Flow.LeftToRight

                    // 1. Disconnect / Close Stream
                    DesktopButton {
                        id: closeButton
                        text: Chiaki.session ? "断开连接" : "返回主页"
                        iconSource: "qrc:/desktop/icons/power.svg"
                        hPadding: 12
                        implicitHeight: 38
                        customBg: "#70361420"
                        borderColor: activeFocus ? "#fca5a5" : (hovered ? "#ef4444" : "#7f1d1d")
                        onClicked: overlayRoot.triggerCloseSession()
                        KeyNavigation.right: volumeSlider
                        Keys.onEscapePressed: overlayRoot.closeRequested()
                    }

                    // 2. Volume Slider Pill
                    Rectangle {
                        width: 168
                        height: 38
                        radius: 8
                        color: "#800f1e3d"
                        border.width: volumeSlider.activeFocus ? 2 : 1
                        border.color: volumeSlider.activeFocus ? "#38bdf8" : "#254073"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 6

                            Image {
                                source: "qrc:/desktop/icons/volume.svg"
                                sourceSize: Qt.size(15, 15)
                                Layout.preferredWidth: 15
                                Layout.preferredHeight: 15
                                opacity: 0.85
                            }

                            Slider {
                                id: volumeSlider
                                Layout.fillWidth: true
                                from: 0
                                to: 128
                                stepSize: 1
                                value: Chiaki.settings.audioVolume
                                activeFocusOnTab: true
                                onMoved: Chiaki.settings.audioVolume = value
                                KeyNavigation.left: closeButton
                                KeyNavigation.right: muteButton
                                Keys.onEscapePressed: overlayRoot.closeRequested()
                            }

                            Text {
                                text: ((volumeSlider.value / 128.0) * 100).toFixed(0) + "%"
                                font.pixelSize: 11
                                font.bold: true
                                color: "#cbd5e1"
                                Layout.preferredWidth: 32
                                horizontalAlignment: Text.AlignRight
                            }
                        }
                    }

                    // 3. Mic Toggle
                    DesktopButton {
                        id: muteButton
                        text: (Chiaki.session && !Chiaki.session.muted) ? "麦克风: 开" : "麦克风: 关"
                        checkable: true
                        hPadding: 11
                        implicitHeight: 38
                        font.pixelSize: 12
                        enabled: Chiaki.session && Chiaki.session.connected
                        checked: Chiaki.session && !Chiaki.session.muted
                        onClicked: {
                            if (Chiaki.session)
                                Chiaki.session.muted = !Chiaki.session.muted;
                        }
                        KeyNavigation.left: volumeSlider
                        KeyNavigation.right: zoomButton
                        Keys.onEscapePressed: overlayRoot.closeRequested()
                    }

                    // 4. Video Aspect / Scale Modes
                    DesktopButton {
                        id: zoomButton
                        text: "缩放"
                        checkable: true
                        hPadding: 11
                        implicitHeight: 38
                        font.pixelSize: 12
                        checked: Chiaki.window.videoMode == ChiakiWindow.VideoMode.Zoom
                        onClicked: Chiaki.window.videoMode = Chiaki.window.videoMode == ChiakiWindow.VideoMode.Zoom
                                   ? ChiakiWindow.VideoMode.Normal
                                   : ChiakiWindow.VideoMode.Zoom
                        KeyNavigation.left: muteButton
                        KeyNavigation.right: Chiaki.window.videoMode == ChiakiWindow.VideoMode.Zoom ? zoomFactorSlider : stretchButton
                        Keys.onEscapePressed: overlayRoot.closeRequested()
                    }

                    Rectangle {
                        visible: Chiaki.window.videoMode == ChiakiWindow.VideoMode.Zoom
                        width: 146
                        height: 38
                        radius: 8
                        color: "#800f1e3d"
                        border.width: zoomFactorSlider.activeFocus ? 2 : 1
                        border.color: zoomFactorSlider.activeFocus ? "#38bdf8" : "#254073"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            spacing: 4

                            Slider {
                                id: zoomFactorSlider
                                Layout.fillWidth: true
                                from: -1
                                to: 4
                                stepSize: 0.01
                                value: Chiaki.window.ZoomFactor
                                activeFocusOnTab: true
                                onMoved: {
                                    Chiaki.window.ZoomFactor = value;
                                    Chiaki.settings.sZoomFactor = value;
                                }
                                KeyNavigation.left: zoomButton
                                KeyNavigation.right: stretchButton
                                Keys.onEscapePressed: overlayRoot.closeRequested()
                            }

                            Text {
                                text: {
                                    if (zoomFactorSlider.value === -1)
                                        return "去黑边";
                                    if (zoomFactorSlider.value >= 0)
                                        return (zoomFactorSlider.value + 1).toFixed(2) + "x";
                                    return zoomFactorSlider.value.toFixed(2) + "x";
                                }
                                font.pixelSize: 11
                                color: "#e2e8f0"
                                Layout.preferredWidth: 40
                                horizontalAlignment: Text.AlignRight
                            }
                        }
                    }

                    DesktopButton {
                        id: stretchButton
                        text: "拉伸"
                        checkable: true
                        hPadding: 11
                        implicitHeight: 38
                        font.pixelSize: 12
                        checked: Chiaki.window.videoMode == ChiakiWindow.VideoMode.Stretch
                        onClicked: Chiaki.window.videoMode = Chiaki.window.videoMode == ChiakiWindow.VideoMode.Stretch
                                   ? ChiakiWindow.VideoMode.Normal
                                   : ChiakiWindow.VideoMode.Stretch
                        KeyNavigation.left: Chiaki.window.videoMode == ChiakiWindow.VideoMode.Zoom ? zoomFactorSlider : zoomButton
                        KeyNavigation.right: defaultButton
                        Keys.onEscapePressed: overlayRoot.closeRequested()
                    }

                    // 5. Render Presets
                    DesktopButton {
                        id: defaultButton
                        text: "默认"
                        checkable: true
                        hPadding: 10
                        implicitHeight: 38
                        font.pixelSize: 12
                        checked: Chiaki.window.videoPreset == ChiakiWindow.VideoPreset.Default
                        onClicked: {
                            Chiaki.window.videoPreset = ChiakiWindow.VideoPreset.Default;
                            Chiaki.settings.videoPreset = ChiakiWindow.VideoPreset.Default;
                        }
                        KeyNavigation.left: stretchButton
                        KeyNavigation.right: highQualityButton
                        Keys.onEscapePressed: overlayRoot.closeRequested()
                    }

                    DesktopButton {
                        id: highQualityButton
                        text: "高画质"
                        checkable: true
                        hPadding: 10
                        implicitHeight: 38
                        font.pixelSize: 12
                        checked: Chiaki.window.videoPreset == ChiakiWindow.VideoPreset.HighQuality
                        onClicked: {
                            Chiaki.window.videoPreset = ChiakiWindow.VideoPreset.HighQuality;
                            Chiaki.settings.videoPreset = ChiakiWindow.VideoPreset.HighQuality;
                        }
                        KeyNavigation.left: defaultButton
                        KeyNavigation.right: highQualitySpatialButton
                        Keys.onEscapePressed: overlayRoot.closeRequested()
                    }

                    DesktopButton {
                        id: highQualitySpatialButton
                        text: "HQ+空间"
                        checkable: true
                        hPadding: 10
                        implicitHeight: 38
                        font.pixelSize: 12
                        checked: Chiaki.window.videoPreset == ChiakiWindow.VideoPreset.HighQualitySpatial
                        onClicked: {
                            Chiaki.window.videoPreset = ChiakiWindow.VideoPreset.HighQualitySpatial;
                            Chiaki.settings.videoPreset = ChiakiWindow.VideoPreset.HighQualitySpatial;
                        }
                        KeyNavigation.left: highQualityButton
                        KeyNavigation.right: highQualityAdvancedSpatialButton
                        Keys.onEscapePressed: overlayRoot.closeRequested()
                    }

                    DesktopButton {
                        id: highQualityAdvancedSpatialButton
                        text: "HQ+高级"
                        checkable: true
                        hPadding: 10
                        implicitHeight: 38
                        font.pixelSize: 12
                        checked: Chiaki.window.videoPreset == ChiakiWindow.VideoPreset.HighQualityAdvancedSpatial
                        onClicked: {
                            Chiaki.window.videoPreset = ChiakiWindow.VideoPreset.HighQualityAdvancedSpatial;
                            Chiaki.settings.videoPreset = ChiakiWindow.VideoPreset.HighQualityAdvancedSpatial;
                        }
                        KeyNavigation.left: highQualitySpatialButton
                        KeyNavigation.right: customButton
                        Keys.onEscapePressed: overlayRoot.closeRequested()
                    }

                    DesktopButton {
                        id: customButton
                        text: "自定义"
                        checkable: true
                        hPadding: 10
                        implicitHeight: 38
                        font.pixelSize: 12
                        checked: Chiaki.window.videoPreset == ChiakiWindow.VideoPreset.Custom
                        onClicked: {
                            Chiaki.window.videoPreset = ChiakiWindow.VideoPreset.Custom;
                            Chiaki.settings.videoPreset = ChiakiWindow.VideoPreset.Custom;
                        }
                        KeyNavigation.left: highQualityAdvancedSpatialButton
                        KeyNavigation.right: displaySettingsButton
                        Keys.onEscapePressed: overlayRoot.closeRequested()
                    }

                    // 6. Quick One-Click Frame Smoothing Toggle
                    DesktopButton {
                        id: frameMixerQuickButton
                        readonly property bool mixerWanted: !Chiaki.settings.directFrameMapping && Chiaki.settings.placeboFrameMixer !== 0
                        readonly property bool needsRestart: Chiaki.window.directFrameMappingActive !== Chiaki.settings.directFrameMapping
                        readonly property bool mixerActiveNow: !Chiaki.window.directFrameMappingActive && Chiaki.settings.placeboFrameMixer !== 0
                        readonly property bool c2ActiveNow: mixerActiveNow && Chiaki.settings.placeboFrameMixer === 5
                        text: needsRestart ? "插帧 · 点此重启" : (c2ActiveNow ? "C2插帧 · 开" : (mixerActiveNow ? "高刷插帧 · 开" : "高刷插帧 · 关"))
                        checkable: true
                        checked: needsRestart ? mixerWanted : mixerActiveNow
                        hPadding: 11
                        implicitHeight: 38
                        font.pixelSize: 12
                        onClicked: {
                            if (needsRestart) {
                                if (Chiaki.settings.restartApplication())
                                    Qt.quit();
                                return;
                            }
                            if (!Chiaki.window.directFrameMappingActive) {
                                // Queue mode is already active: toggle C2 MotionComp vs Off live without restart.
                                Chiaki.settings.placeboFrameMixer = (Chiaki.settings.placeboFrameMixer === 0) ? 5 : 0;
                            } else {
                                // Currently in direct mode: enable queue+C2 and show one-click restart button.
                                Chiaki.settings.directFrameMapping = false;
                                if (Chiaki.settings.placeboFrameMixer === 0)
                                    Chiaki.settings.placeboFrameMixer = 5; // MotionComp (C2)
                            }
                        }
                        KeyNavigation.left: customButton
                        KeyNavigation.right: displaySettingsButton
                        Keys.onEscapePressed: overlayRoot.closeRequested()
                    }

                    // 7. Display & Placebo Settings
                    DesktopButton {
                        id: displaySettingsButton
                        text: "显示设置"
                        iconSource: "qrc:/desktop/icons/monitor.svg"
                        hPadding: 11
                        implicitHeight: 38
                        font.pixelSize: 12
                        onClicked: overlayRoot.displaySettingsRequested()
                        KeyNavigation.left: frameMixerQuickButton
                        KeyNavigation.right: Chiaki.window.videoPreset == ChiakiWindow.VideoPreset.Custom ? placeboSettingsButton : displaySettingsButton
                        Keys.onEscapePressed: overlayRoot.closeRequested()
                    }

                    DesktopButton {
                        id: placeboSettingsButton
                        text: "渲染参数"
                        iconSource: "qrc:/desktop/icons/sliders.svg"
                        hPadding: 11
                        implicitHeight: 38
                        font.pixelSize: 12
                        visible: Chiaki.window.videoPreset == ChiakiWindow.VideoPreset.Custom
                        onClicked: overlayRoot.placeboSettingsRequested()
                        KeyNavigation.left: displaySettingsButton
                        Keys.onEscapePressed: overlayRoot.closeRequested()
                    }
            }
        }
    }
}
