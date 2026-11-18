import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Window

import org.streetpea.chiaking

Item {
    id: trophyPage

    property string selectedGroupId: "all"
    property string statusFilter: "all" // "all" | "earned" | "unearned"
    property bool searchSetBarOpen: false

    readonly property var gameInfo: Chiaki.psnSelectedGame || ({})
    readonly property var rawGroups: Chiaki.psnTitleTrophyGroups || []
    readonly property var rawTrophies: Chiaki.psnTitleTrophies || []

    readonly property var filteredTrophies: {
        const list = rawTrophies || [];
        const out = [];
        for (let i = 0; i < list.length; ++i) {
            const t = list[i];
            if (selectedGroupId !== "all" && (t.trophyGroupId || "default") !== selectedGroupId)
                continue;
            const earned = Boolean(t.earned);
            if (statusFilter === "earned" && !earned)
                continue;
            if (statusFilter === "unearned" && earned)
                continue;
            out.push(t);
        }
        return out;
    }

    readonly property int earnedCountInGroup: {
        const list = rawTrophies || [];
        let c = 0;
        for (let i = 0; i < list.length; ++i) {
            if (selectedGroupId !== "all" && (list[i].trophyGroupId || "default") !== selectedGroupId)
                continue;
            if (list[i].earned)
                c++;
        }
        return c;
    }

    readonly property int totalCountInGroup: {
        const list = rawTrophies || [];
        let c = 0;
        for (let i = 0; i < list.length; ++i) {
            if (selectedGroupId !== "all" && (list[i].trophyGroupId || "default") !== selectedGroupId)
                continue;
            c++;
        }
        return c;
    }

    function trophyGradeColor(type) {
        switch ((type || "").toLowerCase()) {
        case "platinum": return "#60a5fa";
        case "gold":     return "#fbbf24";
        case "silver":   return "#cbd5e1";
        case "bronze":   return "#d97706";
        default:         return "#9ca3af";
        }
    }

    function trophyGradeBg(type) {
        switch ((type || "").toLowerCase()) {
        case "platinum": return "#172554";
        case "gold":     return "#422006";
        case "silver":   return "#1e293b";
        case "bronze":   return "#451a03";
        default:         return "#1f2937";
        }
    }

    function gradeCount(type) {
        if (Boolean(trophyPage.gameInfo.fromStore)) {
            const list = rawTrophies || [];
            let c = 0;
            const target = type.toLowerCase();
            for (let i = 0; i < list.length; ++i) {
                if ((list[i].trophyType || "").toLowerCase() === target)
                    c++;
            }
            return c;
        }
        switch (type.toLowerCase()) {
        case "platinum": return trophyPage.gameInfo.earnedPlatinum || 0;
        case "gold":     return trophyPage.gameInfo.earnedGold || 0;
        case "silver":   return trophyPage.gameInfo.earnedSilver || 0;
        case "bronze":   return trophyPage.gameInfo.earnedBronze || 0;
        default:         return 0;
        }
    }

    function trophyGradeIcon(type) {
        switch ((type || "").toLowerCase()) {
        case "platinum": return "qrc:/desktop/images/trophy-platinum.png";
        case "gold":     return "qrc:/desktop/images/trophy-gold.png";
        case "silver":   return "qrc:/desktop/images/trophy-silver.png";
        case "bronze":   return "qrc:/desktop/images/trophy-bronze.png";
        default:         return "";
        }
    }

    StackView.onActivated: {
        selectedGroupId = "all";
        statusFilter = "all";
        Qt.callLater(() => {
            if (backBtn)
                backBtn.forceActiveFocus(Qt.TabFocusReason);
        });
    }

    Keys.onEscapePressed: (event) => {
        root.closeDialog();
        event.accepted = true;
    }

    Rectangle {
        anchors.fill: parent
        color: "#030712"
    }

    Image {
        anchors.fill: parent
        source: "qrc:/desktop/images/main-bg.png"
        sourceSize: Qt.size(1280, 720)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        smooth: true
        opacity: 0.9
    }

    Rectangle {
        anchors.fill: parent
        color: "#62040a1c"
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top Navigation Bar
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 58
            color: "#8008132b"

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: "#2b4678"
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                spacing: 12

                DesktopButton {
                    id: backBtn
                    flat: true
                    hPadding: 10
                    implicitHeight: 34
                    iconSource: "qrc:/desktop/icons/arrow-left.svg"
                    text: "返回"
                    onClicked: root.closeDialog()
                }

                Rectangle {
                    width: 1
                    height: 20
                    color: "#2b303a"
                }

                Text {
                    text: (trophyPage.gameInfo && trophyPage.gameInfo.ownerLabel)
                          ? (trophyPage.gameInfo.ownerLabel + " · 游戏奖杯详情")
                          : "游戏奖杯详情"
                    font.bold: true
                    font.pixelSize: 15
                    color: "#f3f4f6"
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }

                Text {
                    visible: Chiaki.psnTitleTrophyLoading
                    text: "正在同步奖杯明细..."
                    font.pixelSize: 12
                    color: "#60a5fa"
                }

                DesktopButton {
                    visible: Boolean(trophyPage.gameInfo.fromStore) || Chiaki.psnTitleTrophyError !== "" || trophyPage.searchSetBarOpen
                    text: trophyPage.searchSetBarOpen ? "收起搜索" : "搜单个游戏奖杯组"
                    checked: trophyPage.searchSetBarOpen
                    hPadding: 10
                    implicitHeight: 30
                    onClicked: {
                        trophyPage.searchSetBarOpen = !trophyPage.searchSetBarOpen
                        if (trophyPage.searchSetBarOpen)
                            trophySetSearchField.forceActiveFocus()
                    }
                }

                DesktopButton {
                    visible: !Boolean(trophyPage.gameInfo.fromStore) && (trophyPage.gameInfo.name || "") !== ""
                    text: "PS 商店"
                    iconSource: "qrc:/desktop/icons/store.svg"
                    hPadding: 10
                    implicitHeight: 30
                    onClicked: Chiaki.jumpToPsnStoreForGame(trophyPage.gameInfo)
                }

                DesktopButton {
                    text: "刷新奖杯"
                    iconSource: "qrc:/desktop/icons/refresh.svg"
                    enabled: !Chiaki.psnTitleTrophyLoading
                    hPadding: 10
                    implicitHeight: 30
                    onClicked: Chiaki.openGameTrophies(trophyPage.gameInfo, true)
                }
            }
        }

        // Game Overview Header Banner
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 16
            implicitHeight: bannerRow.implicitHeight + 28
            radius: 12
            color: "#8a0c1b3b"
            border.color: "#2d4c80"
            border.width: 1

            RowLayout {
                id: bannerRow
                anchors.fill: parent
                anchors.margins: 14
                spacing: 16

                Rectangle {
                    Layout.preferredWidth: 76
                    Layout.preferredHeight: 76
                    radius: 8
                    color: "#11141a"
                    border.color: "#2d3340"
                    border.width: 1

                    DesktopRemoteImage {
                        anchors.fill: parent
                        anchors.margins: 2
                        decodeWidth: 160
                        decodeHeight: 160
                        imageUrl: trophyPage.gameInfo.imageUrl || ""
                        fillMode: Image.PreserveAspectCrop
                    }

                    Text {
                        anchors.centerIn: parent
                        visible: !trophyPage.gameInfo.imageUrl
                        text: "游戏"
                        font.bold: true
                        font.pixelSize: 14
                        color: "#4b5563"
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            text: trophyPage.gameInfo.name || "PlayStation 游戏"
                            font.bold: true
                            font.pixelSize: 18
                            color: "#f9fafb"
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Rectangle {
                            visible: (trophyPage.gameInfo.platform || "") !== ""
                            implicitWidth: platTxt.implicitWidth + 14
                            implicitHeight: 22
                            radius: 4
                            color: "#252b36"
                            border.color: "#363e4d"

                            Text {
                                id: platTxt
                                anchors.centerIn: parent
                                text: trophyPage.gameInfo.platform || ""
                                font.bold: true
                                font.pixelSize: 11
                                color: "#93c5fd"
                            }
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 16

                        Text {
                            visible: Boolean(trophyPage.gameInfo.bundleTitle)
                                     && trophyPage.gameInfo.bundleTitle !== trophyPage.gameInfo.name
                            text: "所属合集：" + (trophyPage.gameInfo.bundleTitle || "")
                            font.pixelSize: 12
                            color: "#93c5fd"
                        }

                        Text {
                            text: "累计游玩：" + (trophyPage.gameInfo.playDurationText || "暂无数据")
                            font.pixelSize: 12
                            color: "#d1d5db"
                        }

                        Text {
                            visible: (trophyPage.gameInfo.playCount || 0) > 0
                            text: "启动次数：" + (trophyPage.gameInfo.playCount || 0) + " 次"
                            font.pixelSize: 12
                            color: "#9ca3af"
                        }

                        Text {
                            visible: (trophyPage.gameInfo.lastPlayedText || "") !== ""
                            text: "最近游玩：" + (trophyPage.gameInfo.lastPlayedText || "")
                            font.pixelSize: 12
                            color: "#9ca3af"
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            Layout.preferredWidth: 180
                            implicitHeight: 7
                            radius: 3.5
                            color: "#11141a"

                            Rectangle {
                                width: {
                                    const pct = trophyPage.totalCountInGroup > 0
                                        ? Math.round(trophyPage.earnedCountInGroup * 100 / trophyPage.totalCountInGroup)
                                        : (trophyPage.gameInfo.trophyProgress || 0);
                                    return Math.max(0, Math.min(parent.width, parent.width * pct / 100));
                                }
                                height: parent.height
                                radius: 3.5
                                color: "#0078d4"
                            }
                        }

                        Text {
                            text: {
                                if (trophyPage.totalCountInGroup > 0) {
                                    const pct = Math.round(trophyPage.earnedCountInGroup * 100 / trophyPage.totalCountInGroup);
                                    return pct + "%  (" + trophyPage.earnedCountInGroup + " / " + trophyPage.totalCountInGroup + ")";
                                }
                                return (trophyPage.gameInfo.trophyProgress || 0) + "%";
                            }
                            font.bold: true
                            font.pixelSize: 12
                            color: "#60a5fa"
                        }

                        RowLayout {
                            spacing: 12
                            visible: (trophyPage.gameInfo.definedTotal || 0) > 0 || trophyPage.rawTrophies.length > 0

                            Repeater {
                                model: [
                                    { icon: "qrc:/desktop/images/trophy-platinum.png", count: trophyPage.gradeCount("platinum"), color: "#60a5fa" },
                                    { icon: "qrc:/desktop/images/trophy-gold.png",     count: trophyPage.gradeCount("gold"),     color: "#fbbf24" },
                                    { icon: "qrc:/desktop/images/trophy-silver.png",   count: trophyPage.gradeCount("silver"),   color: "#cbd5e1" },
                                    { icon: "qrc:/desktop/images/trophy-bronze.png",   count: trophyPage.gradeCount("bronze"),   color: "#d97706" }
                                ]
                                delegate: RowLayout {
                                    spacing: 4
                                    Image {
                                        source: modelData.icon
                                        Layout.preferredWidth: 16
                                        Layout.preferredHeight: 16
                                        fillMode: Image.PreserveAspectFit
                                        smooth: true
                                    }
                                    Text {
                                        text: String(modelData.count)
                                        font.bold: true
                                        font.pixelSize: 12
                                        color: modelData.color
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Bundle / Collection Sub-Game Trophy Set Switcher
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 10
            visible: (Chiaki.psnTrophySetCandidates || []).length > 0
            implicitHeight: candidateCol.implicitHeight + 18
            radius: 10
            color: "#7a09152d"
            border.color: "#274372"
            border.width: 1

            ColumnLayout {
                id: candidateCol
                anchors.fill: parent
                anchors.margins: 10
                spacing: 8

                Text {
                    text: "识别到合集/关联子游戏奖杯组（共 " + (Chiaki.psnTrophySetCandidates || []).length + " 款，点击切换查看）："
                    font.pixelSize: 12
                    font.bold: true
                    color: "#93c5fd"
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 8

                    Repeater {
                        model: Chiaki.psnTrophySetCandidates || []

                        delegate: DesktopButton {
                            text: (modelData.title || "")
                                  + ((modelData.platform || "") !== "" ? (" [" + modelData.platform + "]") : "")
                            checked: modelData.npCommunicationId === trophyPage.gameInfo.npCommunicationId
                            hPadding: 12
                            implicitHeight: 30
                            onClicked: {
                                trophyPage.selectedGroupId = "all";
                                Chiaki.selectPsnTrophySet(modelData);
                            }
                        }
                    }
                }
            }
        }

        // Manual Individual Trophy Set Search Bar (for bundles or standalone game lookups)
        Rectangle {
            id: trophySetSearchBox
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 10
            visible: trophyPage.searchSetBarOpen || (!Chiaki.psnTitleTrophyLoading && Chiaki.psnTitleTrophyError !== "")
            implicitHeight: searchSetCol.implicitHeight + 20
            radius: 10
            color: "#800a1632"
            border.color: "#2b4678"
            border.width: 1

            ColumnLayout {
                id: searchSetCol
                anchors.fill: parent
                anchors.margins: 10
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    TextField {
                        id: trophySetSearchField
                        Layout.fillWidth: true
                        implicitHeight: 34
                        color: "#f8fafc"
                        font.pixelSize: 13
                        leftPadding: 12
                        rightPadding: 12
                        selectByMouse: true
                        background: Rectangle {
                            radius: 8
                            color: "#09132b"
                            border.width: trophySetSearchField.activeFocus ? 1.5 : 1
                            border.color: trophySetSearchField.activeFocus ? "#38bdf8" : "#274372"
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            visible: trophySetSearchField.text.length === 0
                            text: "输入单个游戏名称搜索独立奖杯组（支持中/英文，如：Vice City、罪恶都市、圣安地列斯、Grand Theft Auto III）"
                            font.pixelSize: 12
                            color: "#64748b"
                            elide: Text.ElideRight
                        }
                        Keys.onReturnPressed: Chiaki.searchPsnTrophySets(trophySetSearchField.text)
                        Keys.onEnterPressed: Chiaki.searchPsnTrophySets(trophySetSearchField.text)
                    }

                    DesktopButton {
                        text: Chiaki.psnTrophySetSearching ? "搜索中..." : "搜奖杯组"
                        enabled: !Chiaki.psnTrophySetSearching && trophySetSearchField.text.trim().length > 0
                        hPadding: 14
                        implicitHeight: 34
                        onClicked: Chiaki.searchPsnTrophySets(trophySetSearchField.text)
                    }
                }

                Text {
                    visible: Chiaki.psnTrophySetSearchError !== ""
                    text: Chiaki.psnTrophySetSearchError
                    font.pixelSize: 12
                    color: "#fca5a5"
                }

                Flickable {
                    Layout.fillWidth: true
                    visible: (Chiaki.psnTrophySetSearchResults || []).length > 0
                    implicitHeight: Math.min(180, searchResFlow.implicitHeight + 4)
                    contentHeight: searchResFlow.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    Flow {
                        id: searchResFlow
                        width: parent.width
                        spacing: 8

                        Repeater {
                            model: Chiaki.psnTrophySetSearchResults || []

                            delegate: Rectangle {
                                implicitWidth: Math.min(searchResFlow.width, resRow.implicitWidth + 20)
                                implicitHeight: 44
                                radius: 8
                                color: resMa.containsMouse ? "#1b3363" : "#0e1c3a"
                                border.color: modelData.npCommunicationId === trophyPage.gameInfo.npCommunicationId ? "#38bdf8" : "#2a4375"
                                border.width: 1

                                RowLayout {
                                    id: resRow
                                    anchors.fill: parent
                                    anchors.leftMargin: 8
                                    anchors.rightMargin: 10
                                    spacing: 8

                                    DesktopRemoteImage {
                                        visible: (modelData.iconUrl || "") !== ""
                                        Layout.preferredWidth: 28
                                        Layout.preferredHeight: 28
                                        decodeWidth: 64
                                        decodeHeight: 64
                                        imageUrl: modelData.iconUrl || ""
                                        fillMode: Image.PreserveAspectCrop
                                    }

                                    ColumnLayout {
                                        spacing: 1
                                        Text {
                                            text: (modelData.title || "")
                                                  + ((modelData.platform || "") !== "" ? (" [" + modelData.platform + "]") : "")
                                            font.pixelSize: 12
                                            font.bold: true
                                            color: "#f1f5f9"
                                            elide: Text.ElideRight
                                            Layout.maximumWidth: 320
                                        }
                                        Text {
                                            text: (modelData.countsText ? (modelData.countsText + " · ") : "") + (modelData.npCommunicationId || "")
                                            font.pixelSize: 10
                                            color: "#94a3b8"
                                        }
                                    }
                                }

                                MouseArea {
                                    id: resMa
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        trophyPage.searchSetBarOpen = false;
                                        trophyPage.selectedGroupId = "all";
                                        Chiaki.selectPsnTrophySet(modelData);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Group & Status Filter Bar
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 12
            spacing: 8

            DesktopButton {
                text: "全部 (" + trophyPage.totalCountInGroup + ")"
                checked: trophyPage.statusFilter === "all"
                hPadding: 12
                implicitHeight: 30
                onClicked: trophyPage.statusFilter = "all"
            }

            DesktopButton {
                text: "已解锁 (" + trophyPage.earnedCountInGroup + ")"
                checked: trophyPage.statusFilter === "earned"
                hPadding: 12
                implicitHeight: 30
                onClicked: trophyPage.statusFilter = "earned"
            }

            DesktopButton {
                text: "未解锁 (" + Math.max(0, trophyPage.totalCountInGroup - trophyPage.earnedCountInGroup) + ")"
                checked: trophyPage.statusFilter === "unearned"
                hPadding: 12
                implicitHeight: 30
                onClicked: trophyPage.statusFilter = "unearned"
            }

            Item { Layout.fillWidth: true }

            // DLC / Group switcher pills when multiple groups exist
            RowLayout {
                visible: trophyPage.rawGroups.length > 1
                spacing: 6

                DesktopButton {
                    text: "全部奖杯组"
                    checked: trophyPage.selectedGroupId === "all"
                    hPadding: 10
                    implicitHeight: 30
                    onClicked: trophyPage.selectedGroupId = "all"
                }

                Repeater {
                    model: trophyPage.rawGroups

                    delegate: DesktopButton {
                        text: modelData.trophyGroupId === "default"
                              ? "本体"
                              : (modelData.trophyGroupName || modelData.trophyGroupId)
                        checked: trophyPage.selectedGroupId === modelData.trophyGroupId
                        hPadding: 10
                        implicitHeight: 30
                        onClicked: trophyPage.selectedGroupId = modelData.trophyGroupId
                    }
                }
            }
        }

        // Initial Loading Card (prevents blank screen while fetching trophy details)
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 14
            visible: Chiaki.psnTitleTrophyLoading && trophyPage.rawTrophies.length === 0
            implicitHeight: 156
            radius: 12
            color: "#800a1632"
            border.color: "#2b4678"
            border.width: 1

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 12

                DesktopLoadingDots {
                    Layout.alignment: Qt.AlignHCenter
                    width: 240
                    dotCount: 5
                    dotSize: 7
                    running: visible
                }

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: "正在加载游戏奖杯与达成详情..."
                    font.bold: true
                    font.pixelSize: 13
                    color: "#e2e8f0"
                }

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: "正在从 PSN 同步奖杯列表与解锁率，请稍候"
                    font.pixelSize: 11
                    color: "#94a3b8"
                }
            }
        }

        // Error or Empty Message
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 14
            visible: !Chiaki.psnTitleTrophyLoading && trophyPage.filteredTrophies.length === 0
            implicitHeight: 110
            radius: 8
            color: "#1c2028"
            border.color: "#2b303a"

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 8

                Text {
                    Layout.alignment: Qt.AlignCenter
                    text: Chiaki.psnTitleTrophyError !== ""
                          ? Chiaki.psnTitleTrophyError
                          : "当前筛选条件下没有奖杯记录"
                    font.pixelSize: 13
                    color: Chiaki.psnTitleTrophyError !== "" ? "#fca5a5" : "#9ca3af"
                }

                DesktopButton {
                    Layout.alignment: Qt.AlignCenter
                    visible: Chiaki.psnTitleTrophyError !== ""
                    text: "重新加载"
                    onClicked: Chiaki.openGameTrophies(trophyPage.gameInfo, true)
                }
            }
        }

        // Detailed Trophy List
        ListView {
            id: trophyList
            property bool uiConsumesVertArrows: true
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 12
            Layout.bottomMargin: 16
            clip: true
            spacing: 8
            activeFocusOnTab: true
            model: trophyPage.filteredTrophies
            boundsBehavior: Flickable.StopAtBounds

            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            Keys.onUpPressed: (event) => {
                if (currentIndex > 0) {
                    currentIndex--;
                    positionViewAtIndex(currentIndex, ListView.Contain);
                    event.accepted = true;
                } else {
                    backBtn.forceActiveFocus(Qt.TabFocusReason);
                    event.accepted = true;
                }
            }
            Keys.onDownPressed: (event) => {
                if (currentIndex + 1 < count) {
                    currentIndex++;
                    positionViewAtIndex(currentIndex, ListView.Contain);
                }
                event.accepted = true;
            }

            delegate: Rectangle {
                id: trophyRow
                width: trophyList.width
                implicitHeight: Math.max(78, infoCol.implicitHeight + 22)
                radius: 10
                readonly property bool isCurrent: trophyList.activeFocus && trophyList.currentIndex === index
                readonly property bool isHiddenTrophy: Boolean(modelData.trophyHidden)
                scale: isCurrent ? 1.01 : 1.0
                Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                color: modelData.earned
                       ? (rowHover.hovered || isCurrent ? "#9e142a56" : "#860d1c3c")
                       : (rowHover.hovered || isCurrent ? "#880f1d38" : "#6c09142a")
                border.width: isCurrent ? 2 : 1
                border.color: isCurrent
                              ? "#bae6fd"
                              : (modelData.earned ? "#2f4e82" : "#22365c")

                HoverHandler { id: rowHover }

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 11
                    spacing: 14

                    // Trophy Icon
                    Rectangle {
                        Layout.preferredWidth: 54
                        Layout.preferredHeight: 54
                        radius: 6
                        color: "#101318"
                        border.color: modelData.earned ? trophyPage.trophyGradeColor(modelData.trophyType) : "#262b35"
                        border.width: 1

                        Image {
                            anchors.fill: parent
                            anchors.margins: 4
                            visible: (modelData.trophyIconUrl || "") === ""
                            source: "qrc:/desktop/images/trophy-hidden.png"
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                            opacity: modelData.earned ? 1.0 : 0.65
                        }

                        DesktopRemoteImage {
                            anchors.fill: parent
                            anchors.margins: 2
                            decodeWidth: 120
                            decodeHeight: 120
                            imageUrl: modelData.trophyIconUrl || ""
                            fillMode: Image.PreserveAspectFit
                            imageOpacity: modelData.earned ? 1.0 : 0.42
                            visible: (modelData.trophyIconUrl || "") !== ""
                        }
                    }

                    // Name, Description, Rarity
                    ColumnLayout {
                        id: infoCol
                        Layout.fillWidth: true
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Image {
                                source: trophyPage.trophyGradeIcon(modelData.trophyType)
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                                visible: source !== ""
                            }

                            Text {
                                text: modelData.trophyName || "未命名奖杯"
                                font.bold: true
                                font.pixelSize: 14
                                color: modelData.earned ? "#f9fafb" : "#cbd5e1"
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Rectangle {
                                visible: trophyRow.isHiddenTrophy
                                implicitWidth: hidTxt.implicitWidth + 10
                                implicitHeight: 19
                                radius: 4
                                color: "#27272a"

                                Text {
                                    id: hidTxt
                                    anchors.centerIn: parent
                                    text: "隐藏"
                                    font.pixelSize: 10
                                    color: "#a1a1aa"
                                }
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: modelData.trophyDetail || "暂无说明"
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: modelData.earned ? "#d1d5db" : "#8b949e"
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 14

                            Text {
                                visible: (modelData.trophyEarnedRate || "") !== ""
                                text: "全球解锁率：" + modelData.trophyEarnedRate + "%"
                                      + ((modelData.rarityLabel || "") !== "" ? (" · " + modelData.rarityLabel) : "")
                                font.pixelSize: 11
                                color: "#9ca3af"
                            }

                            Item { Layout.fillWidth: true }

                            Text {
                                text: modelData.earned
                                      ? ("已解锁 · " + (modelData.earnedDateText || ""))
                                      : "未解锁"
                                font.bold: Boolean(modelData.earned)
                                font.pixelSize: 11
                                color: modelData.earned ? "#34d399" : "#6b7280"
                            }
                        }
                    }
                }
            }
        }
    }
}
