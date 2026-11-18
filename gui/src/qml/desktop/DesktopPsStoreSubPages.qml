import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import org.streetpea.chiaking

Item {
    id: subRoot

    readonly property string pageKey: Chiaki.psnStoreSubPage || ""
    readonly property var d: Chiaki.psnStoreSubData || ({})

    // Local view state for interactive filters / Sony chart
    property string dealSelectedSec: ""
    property bool compareShowAllStores: false
    property string compareSearchText: ""
    property bool sonyUseYen: false
    property bool sonyAnnualMode: false
    property string sonyMetricMode: "revenue" // revenue | units
    property int sonyHoveredIdx: -1
    property string _lastSubCtxKey: ""

    function displayTitle(item) {
        if (!item)
            return "";
        const cid = item.conceptId || "";
        if (cid !== "" && Chiaki.psnStoreZhTitles && Chiaki.psnStoreZhTitles[cid])
            return Chiaki.psnStoreZhTitles[cid];
        return item.title || "";
    }

    function pageTitle(key) {
        if (key === "top-downloads") return "PlayStation 热门下载排行榜";
        if (key === "deals") return "PlayStation 商店优惠特惠精选";
        if (key === "compare") return "PlayStation 游戏榜单与区服对比";
        if (key === "top-rated") return "PlayStation 玩家高分口碑排行";
        if (key === "best-sellers") return "PlayStation 全球畅销与预购榜单";
        if (key === "sony") return "Sony PlayStation 商业财报与销量数据";
        return "PS 商店专栏";
    }

    function openCardOrSearch(item) {
        if (item && (item.conceptId || "") !== "")
            Chiaki.openPsnStoreGame(item, false);
        else if (item && (item.title || "") !== "")
            Chiaki.jumpToPsnStoreForGame({ name: item.title });
    }

    Connections {
        target: Chiaki
        function onPsnStoreChanged() {
            const ctx = (Chiaki.psnStoreSubPage || "") + "|" + (Chiaki.psnStoreRegion || "");
            if (ctx !== subRoot._lastSubCtxKey) {
                subRoot._lastSubCtxKey = ctx;
                subRoot.dealSelectedSec = "";
                subRoot.sonyHoveredIdx = -1;
            }
            if (subRoot.pageKey === "sony")
                Qt.callLater(() => { if (sonyCanvas) sonyCanvas.requestPaint(); });
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        // ============================================================
        // SubPage Compact Header Bar
        // ============================================================
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: hdrRow.implicitHeight + 18
            radius: 12
            color: "#800a1632"
            border.color: "#2b4678"
            border.width: 1

            RowLayout {
                id: hdrRow
                anchors.fill: parent
                anchors.margins: 9
                spacing: 10

                DesktopButton {
                    text: "返回"
                    iconSource: "qrc:/desktop/icons/arrow-left.svg"
                    implicitHeight: 34
                    hPadding: 12
                    onClicked: Chiaki.closePsnStoreSubPage()
                }

                Text {
                    text: subRoot.pageTitle(subRoot.pageKey)
                    font.bold: true
                    font.pixelSize: 16
                    color: "#ffffff"
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                // Store region switcher for region-aware subpages
                RowLayout {
                    visible: subRoot.pageKey === "deals" || subRoot.pageKey === "top-rated" || subRoot.pageKey === "best-sellers"
                    spacing: 4
                    Repeater {
                        model: ["HK", "TW", "US", "JP", "GB"]
                        delegate: DesktopButton {
                            required property string modelData
                            text: modelData
                            checked: Chiaki.psnStoreRegion === modelData
                            implicitHeight: 28
                            hPadding: 9
                            font.pixelSize: 11
                            onClicked: Chiaki.setPsnStoreRegion(modelData)
                        }
                    }
                }
            }
        }

        // Loading State
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: Chiaki.psnStoreSubLoading
            radius: 14
            color: "#800a1632"
            border.color: "#2b4678"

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
                    text: "正在同步数据..."
                    font.bold: true
                    font.pixelSize: 14
                    color: "#e2e8f0"
                }
            }
        }

        // Error State
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !Chiaki.psnStoreSubLoading && Chiaki.psnStoreSubError !== ""
            radius: 14
            color: "#7a231520"
            border.color: "#991b1b"

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 12

                Text {
                    text: "加载失败：" + Chiaki.psnStoreSubError
                    color: "#fca5a5"
                    font.pixelSize: 13
                }

                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 10
                    DesktopButton {
                        text: "重试"
                        highlighted: true
                        onClicked: Chiaki.openPsnStoreSubPage(subRoot.pageKey, {})
                    }
                    DesktopButton {
                        text: "返回"
                        onClicked: Chiaki.closePsnStoreSubPage()
                    }
                }
            }
        }

        // Main Scrollable SubPage Body
        Flickable {
            id: subFlick
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !Chiaki.psnStoreSubLoading && Chiaki.psnStoreSubError === ""
            clip: true
            contentWidth: width
            contentHeight: subCol.implicitHeight
            flickableDirection: Flickable.VerticalFlick
            boundsBehavior: Flickable.StopAtBounds

            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: subCol
                width: Math.max(320, subFlick.width - 12)
                spacing: 14

                // ========================================================
                // 1. TOP DOWNLOADS (热门下载榜)
                // ========================================================
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: subRoot.pageKey === "top-downloads"
                    spacing: 12

                    // Controls: Region + Platform + Month
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: tdCtrlCol.implicitHeight + 20
                        radius: 12
                        color: "#7a0a1632"
                        border.color: "#243d6b"

                        ColumnLayout {
                            id: tdCtrlCol
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                Text { text: "统计地区:"; font.pixelSize: 12; color: "#94a3b8" }
                                Repeater {
                                    model: [
                                        { slug: "us", label: "美加区" },
                                        { slug: "eu", label: "欧洲区" },
                                        { slug: "asia", label: "亚洲区" },
                                        { slug: "japan", label: "日本区" }
                                    ]
                                    delegate: DesktopButton {
                                        required property var modelData
                                        text: modelData.label
                                        checked: (subRoot.d.regionSlug || "us") === modelData.slug
                                        implicitHeight: 28
                                        hPadding: 11
                                        font.pixelSize: 11
                                        onClicked: Chiaki.openPsnStoreSubPage("top-downloads", {
                                            regionSlug: modelData.slug,
                                            platform: subRoot.d.platform || "",
                                            month: subRoot.d.month || ""
                                        })
                                    }
                                }
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: subRoot.d.platforms || []
                                    delegate: DesktopButton {
                                        required property var modelData
                                        text: modelData.label || "PS5"
                                        checked: (subRoot.d.platform || "") === (modelData.value || "")
                                        implicitHeight: 26
                                        hPadding: 10
                                        font.pixelSize: 11
                                        onClicked: Chiaki.openPsnStoreSubPage("top-downloads", {
                                            regionSlug: subRoot.d.regionSlug || "us",
                                            platform: modelData.value || "",
                                            month: subRoot.d.month || ""
                                        })
                                    }
                                }
                            }

                            // Month Quick Switcher (recent 10 months)
                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: (subRoot.d.months || []).slice(0, 10)
                                    delegate: DesktopButton {
                                        required property var modelData
                                        text: modelData.label || ""
                                        checked: (subRoot.d.month || "") === (modelData.value || "")
                                        implicitHeight: 25
                                        hPadding: 9
                                        font.pixelSize: 11
                                        onClicked: Chiaki.openPsnStoreSubPage("top-downloads", {
                                            regionSlug: subRoot.d.regionSlug || "us",
                                            platform: subRoot.d.platform || "",
                                            month: modelData.value || ""
                                        })
                                    }
                                }
                            }
                        }
                    }

                    // Monthly Top 20 Ranking List
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: tdRankCol.implicitHeight + 24
                        radius: 12
                        color: "#7a0a1632"
                        border.color: "#243d6b"

                        ColumnLayout {
                            id: tdRankCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 6

                            Text {
                                text: (subRoot.d.monthLabel || "当月") + " · 下载榜 Top 20（点击游戏查看详情）"
                                font.bold: true
                                font.pixelSize: 14
                                color: "#ffffff"
                            }

                            Repeater {
                                model: subRoot.d.rows || []
                                delegate: Rectangle {
                                    id: tdRow
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 38
                                    radius: 8
                                    color: tdHov.hovered ? "#96152f63" : "#660c1a3a"
                                    border.color: tdHov.hovered ? "#38bdf8" : "#1d3259"

                                    HoverHandler { id: tdHov; cursorShape: Qt.PointingHandCursor }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: Chiaki.jumpToPsnStoreForGame({ name: tdRow.modelData.title || "" })
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        spacing: 10

                                        Text {
                                            text: "#" + (tdRow.modelData.rank || 0)
                                            font.bold: true
                                            font.pixelSize: 13
                                            Layout.preferredWidth: 34
                                            color: (tdRow.modelData.rank || 99) <= 3 ? "#fbbf24" : "#94a3b8"
                                        }

                                        Text {
                                            text: tdRow.modelData.title || ""
                                            font.bold: true
                                            font.pixelSize: 13
                                            color: "#f8fafc"
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }

                                        Rectangle {
                                            visible: (tdRow.modelData.genre || "") !== ""
                                            implicitWidth: gTag.implicitWidth + 10
                                            implicitHeight: 20
                                            radius: 5
                                            color: "#152b54"
                                            Text {
                                                id: gTag
                                                anchors.centerIn: parent
                                                text: tdRow.modelData.genre || ""
                                                font.pixelSize: 10
                                                color: "#7dd3fc"
                                            }
                                        }

                                        Text {
                                            text: tdRow.modelData.delta || ""
                                            font.bold: true
                                            font.pixelSize: 11
                                            color: tdRow.modelData.deltaKind === "up" ? "#4ade80"
                                                   : (tdRow.modelData.deltaKind === "down" ? "#f87171"
                                                      : (tdRow.modelData.deltaKind === "new" ? "#fbbf24" : "#94a3b8"))
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Monthly Winners + All-Time Tally
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignTop
                            visible: (subRoot.d.monthlyWinners || []).length > 0
                            implicitHeight: mwCol.implicitHeight + 24
                            radius: 12
                            color: "#7a0a1632"
                            border.color: "#243d6b"

                            ColumnLayout {
                                id: mwCol
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 6

                                Text { text: "历月前 3 名回顾"; font.bold: true; font.pixelSize: 13; color: "#ffffff" }
                                Repeater {
                                    model: (subRoot.d.monthlyWinners || []).slice(0, 12)
                                    delegate: Rectangle {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        implicitHeight: 32
                                        radius: 6
                                        color: "#550c1a3a"
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 8
                                            anchors.rightMargin: 8
                                            spacing: 8
                                            Text { text: modelData.monthLabel || ""; font.pixelSize: 11; color: "#7dd3fc"; Layout.preferredWidth: 88 }
                                            Text { text: "① " + (modelData.first || ""); font.pixelSize: 11; color: "#f8fafc"; elide: Text.ElideRight; Layout.fillWidth: true }
                                            Text { text: "② " + (modelData.second || ""); font.pixelSize: 10; color: "#cbd5e1"; elide: Text.ElideRight; Layout.fillWidth: true }
                                        }
                                    }
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignTop
                            visible: (subRoot.d.tally || []).length > 0
                            implicitHeight: tlCol.implicitHeight + 24
                            radius: 12
                            color: "#7a0a1632"
                            border.color: "#243d6b"

                            ColumnLayout {
                                id: tlCol
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 6

                                Text { text: "历史累计霸榜次数"; font.bold: true; font.pixelSize: 13; color: "#ffffff" }
                                Repeater {
                                    model: (subRoot.d.tally || []).slice(0, 12)
                                    delegate: Rectangle {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        implicitHeight: 32
                                        radius: 6
                                        color: "#550c1a3a"
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 8
                                            anchors.rightMargin: 8
                                            spacing: 8
                                            Text { text: "#" + (modelData.rank || 0); font.bold: true; font.pixelSize: 11; color: "#fbbf24"; Layout.preferredWidth: 26 }
                                            Text { text: modelData.title || ""; font.pixelSize: 11; color: "#f8fafc"; elide: Text.ElideRight; Layout.fillWidth: true }
                                            Text { text: "冠军" + (modelData.at1 || 0) + "次 · 前十" + (modelData.top10 || 0) + "次"; font.pixelSize: 10; color: "#4ade80" }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // ========================================================
                // 2. DEALS (优惠特惠)
                // ========================================================
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: subRoot.pageKey === "deals"
                    spacing: 12

                    // Section Tabs
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        DesktopButton {
                            text: "全部优惠专区"
                            checked: subRoot.dealSelectedSec === ""
                            implicitHeight: 28
                            hPadding: 11
                            font.pixelSize: 11
                            onClicked: subRoot.dealSelectedSec = ""
                        }
                        Repeater {
                            model: subRoot.d.sections || []
                            delegate: DesktopButton {
                                required property var modelData
                                text: modelData.title || ""
                                checked: subRoot.dealSelectedSec === (modelData.title || "")
                                implicitHeight: 28
                                hPadding: 11
                                font.pixelSize: 11
                                onClicked: subRoot.dealSelectedSec = modelData.title || ""
                            }
                        }
                    }

                    Repeater {
                        model: subRoot.d.sections || []
                        delegate: ColumnLayout {
                            id: dealSecBlock
                            required property var modelData
                            Layout.fillWidth: true
                            visible: subRoot.dealSelectedSec === "" || subRoot.dealSelectedSec === (dealSecBlock.modelData.title || "")
                            spacing: 8

                            Text {
                                text: dealSecBlock.modelData.title || ""
                                font.bold: true
                                font.pixelSize: 15
                                color: "#ffffff"
                            }

                            Grid {
                                id: dealGrid
                                Layout.fillWidth: true
                                readonly property int gap: 10
                                readonly property int cols: width >= 980 ? 5 : (width >= 680 ? 3 : 2)
                                readonly property int cw: Math.max(165, Math.floor((width - gap * (cols - 1)) / cols))
                                readonly property int ch: cw + 74
                                readonly property int rows: cols > 0 ? Math.ceil(dealRep.count / cols) : 0
                                columns: cols
                                columnSpacing: gap
                                rowSpacing: gap
                                Layout.preferredHeight: rows > 0 ? (rows * ch + (rows - 1) * gap) : 0

                                Repeater {
                                    id: dealRep
                                    model: dealSecBlock.modelData.games || []
                                    delegate: Rectangle {
                                        id: dCard
                                        required property var modelData
                                        width: dealGrid.cw
                                        height: dealGrid.ch
                                        radius: 10
                                        color: dHov.hovered ? "#96142c5c" : "#780b1834"
                                        border.color: dHov.hovered ? "#22c55e" : "#233d6b"
                                        clip: true

                                        HoverHandler { id: dHov; cursorShape: Qt.PointingHandCursor }
                                        MouseArea {
                                            anchors.fill: parent
                                            onClicked: subRoot.openCardOrSearch(dCard.modelData)
                                        }

                                        ColumnLayout {
                                            anchors.fill: parent
                                            anchors.margins: 8
                                            spacing: 4

                                            Item {
                                                Layout.fillWidth: true
                                                Layout.fillHeight: true
                                                DesktopRemoteImage {
                                                    anchors.fill: parent
                                                    decodeWidth: 240
                                                    decodeHeight: 240
                                                    imageUrl: dCard.modelData.coverUrl || ""
                                                    fillMode: Image.PreserveAspectCrop
                                                }
                                                Rectangle {
                                                    visible: (dCard.modelData.discountText || "") !== ""
                                                    anchors.right: parent.right
                                                    anchors.top: parent.top
                                                    anchors.margins: 4
                                                    implicitWidth: dTagTxt.implicitWidth + 8
                                                    implicitHeight: 18
                                                    radius: 4
                                                    color: "#cc14532d"
                                                    border.color: "#22c55e"
                                                    Text {
                                                        id: dTagTxt
                                                        anchors.centerIn: parent
                                                        text: dCard.modelData.discountText || ""
                                                        font.bold: true
                                                        font.pixelSize: 10
                                                        color: "#86efac"
                                                    }
                                                }
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                text: subRoot.displayTitle(dCard.modelData)
                                                font.bold: true
                                                font.pixelSize: 12
                                                color: "#f8fafc"
                                                elide: Text.ElideRight
                                            }

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 6
                                                Text {
                                                    text: dCard.modelData.nowPrice || ""
                                                    font.bold: true
                                                    font.pixelSize: 12
                                                    color: "#4ade80"
                                                }
                                                Text {
                                                    visible: (dCard.modelData.wasPrice || "") !== ""
                                                    text: dCard.modelData.wasPrice || ""
                                                    font.pixelSize: 10
                                                    font.strikeout: true
                                                    color: "#94a3b8"
                                                }
                                                Item { Layout.fillWidth: true }
                                                Text {
                                                    visible: (dCard.modelData.rating || "") !== ""
                                                    text: "★" + (dCard.modelData.rating || "")
                                                    font.pixelSize: 10
                                                    color: "#fbbf24"
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // ========================================================
                // 3. COMPARE (全区榜单对比)
                // ========================================================
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: subRoot.pageKey === "compare"
                    spacing: 12

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: cmpTopCol.implicitHeight + 20
                        radius: 12
                        color: "#7a0a1632"
                        border.color: "#243d6b"

                        ColumnLayout {
                            id: cmpTopCol
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Text { text: "已选对比游戏（最多 4 款）:"; font.bold: true; font.pixelSize: 12; color: "#e2e8f0" }
                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Repeater {
                                        model: subRoot.d.games || []
                                        delegate: Rectangle {
                                            required property var modelData
                                            required property int index
                                            implicitWidth: chipRow.implicitWidth + 14
                                            implicitHeight: 28
                                            radius: 14
                                            color: "#152b54"
                                            border.color: index === 0 ? "#38bdf8" : (index === 1 ? "#a855f7" : (index === 2 ? "#22c55e" : "#f59e0b"))

                                            RowLayout {
                                                id: chipRow
                                                anchors.centerIn: parent
                                                spacing: 6
                                                Text {
                                                    text: subRoot.displayTitle(modelData)
                                                    font.pixelSize: 11
                                                    color: "#f8fafc"
                                                }
                                                Text {
                                                    visible: (subRoot.d.games || []).length > 1
                                                    text: "✕"
                                                    font.bold: true
                                                    font.pixelSize: 11
                                                    color: "#fca5a5"
                                                    MouseArea {
                                                        anchors.fill: parent
                                                        cursorShape: Qt.PointingHandCursor
                                                        onClicked: {
                                                            const next = [];
                                                            const cur = subRoot.d.games || [];
                                                            for (let i = 0; i < cur.length; ++i) {
                                                                if (i !== index && (cur[i].conceptId || "") !== "")
                                                                    next.push(cur[i].conceptId);
                                                            }
                                                            if (next.length > 0)
                                                                Chiaki.openPsnStoreSubPage("compare", { conceptIds: next, compareRegion: subRoot.d.compareRegion || "US" });
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            // Add Game Picker Row
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                TextField {
                                    id: cmpSearchInput
                                    Layout.fillWidth: true
                                    implicitHeight: 34
                                    verticalAlignment: TextInput.AlignVCenter
                                    color: "#f8fafc"
                                    font.pixelSize: 12
                                    leftPadding: 12
                                    rightPadding: 12
                                    selectByMouse: true
                                    background: Rectangle {
                                        radius: 8
                                        color: "#09132b"
                                        border.color: cmpSearchInput.activeFocus ? "#38bdf8" : "#274372"
                                    }
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        visible: cmpSearchInput.text.length === 0
                                        text: "输入游戏英文名搜索添加对比（例如：Elden Ring、Cyberpunk 2077）"
                                        font.pixelSize: 12
                                        color: "#64748b"
                                        elide: Text.ElideRight
                                    }
                                    Keys.onReturnPressed: {
                                        if (cmpSearchInput.text.trim().length > 0)
                                            Chiaki.searchPsnStore(cmpSearchInput.text.trim(), Chiaki.psnStoreRegion);
                                    }
                                }
                                DesktopButton {
                                    text: Chiaki.psnStoreSearching ? "搜索中..." : "搜索添加"
                                    highlighted: true
                                    implicitHeight: 34
                                    enabled: !Chiaki.psnStoreSearching && cmpSearchInput.text.trim().length > 0
                                    onClicked: Chiaki.searchPsnStore(cmpSearchInput.text.trim(), Chiaki.psnStoreRegion)
                                }
                            }

                            // Picker Suggestions from Chiaki.psnStoreResults
                            Flow {
                                Layout.fillWidth: true
                                visible: (Chiaki.psnStoreResults || []).length > 0
                                spacing: 6
                                Repeater {
                                    model: (Chiaki.psnStoreResults || []).slice(0, 6)
                                    delegate: DesktopButton {
                                        required property var modelData
                                        text: "+ " + subRoot.displayTitle(modelData)
                                        implicitHeight: 26
                                        hPadding: 9
                                        font.pixelSize: 11
                                        onClicked: {
                                            const cid = modelData.conceptId || "";
                                            const ids = (subRoot.d.conceptIds || []).slice();
                                            if (cid !== "" && ids.indexOf(cid) < 0 && ids.length < 4) {
                                                ids.push(cid);
                                                Chiaki.openPsnStoreSubPage("compare", { conceptIds: ids, compareRegion: subRoot.d.compareRegion || "US" });
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Head-to-head + Region + Stores comparison tables
                    Repeater {
                        model: [
                            { title: "综合成绩对比", rows: subRoot.d.headRows || [], limit: 99 },
                            { title: "各大区平均排名", rows: subRoot.d.regionRows || [], limit: 99 },
                            { title: "全球各区服逐区排名", rows: subRoot.d.storeRows || [], limit: subRoot.compareShowAllStores ? 99 : 16 }
                        ]
                        delegate: Rectangle {
                            id: cmpSecCard
                            required property var modelData
                            required property int index
                            Layout.fillWidth: true
                            visible: (cmpSecCard.modelData.rows || []).length > 0
                            implicitHeight: cmpSecCol.implicitHeight + 24
                            radius: 12
                            color: "#7a0a1632"
                            border.color: "#243d6b"

                            ColumnLayout {
                                id: cmpSecCol
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true
                                    Text {
                                        text: cmpSecCard.modelData.title
                                        font.bold: true
                                        font.pixelSize: 14
                                        color: "#ffffff"
                                        Layout.fillWidth: true
                                    }
                                    DesktopButton {
                                        visible: cmpSecCard.index === 2 && (cmpSecCard.modelData.rows || []).length > 16
                                        text: subRoot.compareShowAllStores ? "收起区服" : ("展开全部 " + (cmpSecCard.modelData.rows || []).length + " 个区服")
                                        implicitHeight: 26
                                        hPadding: 10
                                        font.pixelSize: 11
                                        onClicked: subRoot.compareShowAllStores = !subRoot.compareShowAllStores
                                    }
                                }

                                // Column headers (game names — aligned identically with data cells)
                                RowLayout {
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 8
                                    Layout.rightMargin: 8
                                    spacing: 8
                                    Text {
                                        text: "对比项"
                                        font.bold: true
                                        font.pixelSize: 11
                                        color: "#94a3b8"
                                        Layout.preferredWidth: 152
                                        Layout.minimumWidth: 152
                                        Layout.maximumWidth: 152
                                    }
                                    Repeater {
                                        model: subRoot.d.games || []
                                        delegate: Text {
                                            required property var modelData
                                            required property int index
                                            text: subRoot.displayTitle(modelData)
                                            font.bold: true
                                            font.pixelSize: 11
                                            color: index === 0 ? "#38bdf8" : (index === 1 ? "#c084fc" : (index === 2 ? "#4ade80" : "#fbbf24"))
                                            elide: Text.ElideRight
                                            Layout.preferredWidth: 100
                                            Layout.minimumWidth: 0
                                            Layout.fillWidth: true
                                        }
                                    }
                                }

                                Repeater {
                                    model: (cmpSecCard.modelData.rows || []).slice(0, cmpSecCard.modelData.limit)
                                    delegate: Rectangle {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        implicitHeight: 30
                                        radius: 6
                                        color: "#550c1a3a"
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 8
                                            anchors.rightMargin: 8
                                            spacing: 8
                                            Text {
                                                text: modelData.label || ""
                                                font.pixelSize: 11
                                                color: "#cbd5e1"
                                                Layout.preferredWidth: 152
                                                Layout.minimumWidth: 152
                                                Layout.maximumWidth: 152
                                                elide: Text.ElideRight
                                            }
                                            Repeater {
                                                model: modelData.cells || []
                                                delegate: Text {
                                                    required property var modelData
                                                    text: modelData.value || "—"
                                                    font.bold: Boolean(modelData.isLead)
                                                    font.pixelSize: 11
                                                    color: modelData.isLead ? "#4ade80" : "#e2e8f0"
                                                    elide: Text.ElideRight
                                                    Layout.preferredWidth: 100
                                                    Layout.minimumWidth: 0
                                                    Layout.fillWidth: true
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // ========================================================
                // 4. TOP RATED (高分口碑榜)
                // ========================================================
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: subRoot.pageKey === "top-rated"
                    spacing: 12

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: trCtrl.implicitHeight + 20
                        radius: 12
                        color: "#7a0a1632"
                        border.color: "#243d6b"

                        ColumnLayout {
                            id: trCtrl
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                DesktopButton {
                                    text: "2026 年度榜单"
                                    checked: (subRoot.d.period || "") === ""
                                    implicitHeight: 28
                                    onClicked: Chiaki.openPsnStoreSubPage("top-rated", { period: "", sort: subRoot.d.sort || "", genre: subRoot.d.genre || "", gems: Boolean(subRoot.d.gems), show: subRoot.d.show || "" })
                                }
                                DesktopButton {
                                    text: "PlayStation 历史总榜"
                                    checked: (subRoot.d.period || "") === "all"
                                    implicitHeight: 28
                                    onClicked: Chiaki.openPsnStoreSubPage("top-rated", { period: "all", sort: subRoot.d.sort || "", genre: subRoot.d.genre || "", gems: Boolean(subRoot.d.gems), show: subRoot.d.show || "" })
                                }
                                Rectangle { width: 1; height: 18; color: "#2b4678" }
                                DesktopButton {
                                    text: "按评分最高"
                                    checked: (subRoot.d.sort || "") === ""
                                    implicitHeight: 28
                                    onClicked: Chiaki.openPsnStoreSubPage("top-rated", { period: subRoot.d.period || "", sort: "", genre: subRoot.d.genre || "", gems: Boolean(subRoot.d.gems), show: subRoot.d.show || "" })
                                }
                                DesktopButton {
                                    text: "按评价数最多"
                                    checked: (subRoot.d.sort || "") === "reviews"
                                    implicitHeight: 28
                                    onClicked: Chiaki.openPsnStoreSubPage("top-rated", { period: subRoot.d.period || "", sort: "reviews", genre: subRoot.d.genre || "", gems: Boolean(subRoot.d.gems), show: subRoot.d.show || "" })
                                }
                                DesktopButton {
                                    text: "小众高分宝藏"
                                    checked: Boolean(subRoot.d.gems)
                                    implicitHeight: 28
                                    onClicked: Chiaki.openPsnStoreSubPage("top-rated", { period: subRoot.d.period || "", sort: subRoot.d.sort || "", genre: subRoot.d.genre || "", gems: !Boolean(subRoot.d.gems), show: subRoot.d.show || "" })
                                }
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: [
                                        { code: "", label: "全部分类" },
                                        { code: "action", label: "动作" },
                                        { code: "adventure", label: "冒险" },
                                        { code: "rpg", label: "角色扮演" },
                                        { code: "shooter", label: "射击" },
                                        { code: "racing", label: "竞速" },
                                        { code: "horror", label: "恐怖" },
                                        { code: "puzzle", label: "解谜" }
                                    ]
                                    delegate: DesktopButton {
                                        required property var modelData
                                        text: modelData.label
                                        checked: (subRoot.d.genre || "") === modelData.code
                                        implicitHeight: 25
                                        hPadding: 10
                                        font.pixelSize: 11
                                        onClicked: Chiaki.openPsnStoreSubPage("top-rated", {
                                            period: subRoot.d.period || "",
                                            sort: subRoot.d.sort || "",
                                            genre: modelData.code,
                                            gems: Boolean(subRoot.d.gems),
                                            show: subRoot.d.show || ""
                                        })
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: trListCol.implicitHeight + 24
                        radius: 12
                        color: "#7a0a1632"
                        border.color: "#243d6b"

                        ColumnLayout {
                            id: trListCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: subRoot.d.heading || "高分排行"; font.bold: true; font.pixelSize: 14; color: "#ffffff"; Layout.fillWidth: true }
                                Text { text: subRoot.d.ruleText || ""; font.pixelSize: 11; color: "#94a3b8" }
                            }

                            Repeater {
                                model: subRoot.d.items || []
                                delegate: Rectangle {
                                    id: trItemRow
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 54
                                    radius: 8
                                    color: trHov.hovered ? "#96152f63" : "#660c1a3a"
                                    border.color: trHov.hovered ? "#fbbf24" : "#1d3259"

                                    HoverHandler { id: trHov; cursorShape: Qt.PointingHandCursor }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: subRoot.openCardOrSearch(trItemRow.modelData)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.margins: 8
                                        spacing: 10

                                        Text {
                                            text: "#" + (trItemRow.modelData.rank || 0)
                                            font.bold: true
                                            font.pixelSize: 13
                                            Layout.preferredWidth: 32
                                            color: (trItemRow.modelData.rank || 99) <= 3 ? "#fbbf24" : "#94a3b8"
                                        }

                                        Rectangle {
                                            Layout.preferredWidth: 38
                                            Layout.preferredHeight: 38
                                            radius: 6
                                            color: "#070e1f"
                                            clip: true
                                            DesktopRemoteImage {
                                                anchors.fill: parent
                                                decodeWidth: 96
                                                decodeHeight: 96
                                                imageUrl: trItemRow.modelData.coverUrl || ""
                                                fillMode: Image.PreserveAspectCrop
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 3
                                            Text {
                                                text: subRoot.displayTitle(trItemRow.modelData)
                                                font.bold: true
                                                font.pixelSize: 13
                                                color: "#f8fafc"
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                            Rectangle {
                                                Layout.fillWidth: true
                                                Layout.maximumWidth: 240
                                                implicitHeight: 4
                                                radius: 2
                                                color: "#0b1730"
                                                Rectangle {
                                                    width: parent.width * Math.min(1.0, Math.max(0.0, (trItemRow.modelData.meterPct || 0) / 100.0))
                                                    height: parent.height
                                                    radius: 2
                                                    color: "#fbbf24"
                                                }
                                            }
                                        }

                                        ColumnLayout {
                                            spacing: 1
                                            Text {
                                                text: "★ " + (trItemRow.modelData.rating || "")
                                                font.bold: true
                                                font.pixelSize: 13
                                                color: "#fbbf24"
                                                Layout.alignment: Qt.AlignRight
                                            }
                                            Text {
                                                text: trItemRow.modelData.reviewsText || ""
                                                font.pixelSize: 10
                                                color: "#94a3b8"
                                                Layout.alignment: Qt.AlignRight
                                            }
                                        }
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: 4
                                visible: Boolean(subRoot.d.hasMore) || (subRoot.d.show || "") === "100"
                                Item { Layout.fillWidth: true }
                                DesktopButton {
                                    text: (subRoot.d.show || "") === "100" ? "仅看前 10 名" : "加载更多（显示 Top 100 完整榜单）"
                                    highlighted: (subRoot.d.show || "") !== "100"
                                    implicitHeight: 32
                                    hPadding: 16
                                    font.pixelSize: 12
                                    onClicked: Chiaki.openPsnStoreSubPage("top-rated", {
                                        period: subRoot.d.period || "",
                                        sort: subRoot.d.sort || "",
                                        genre: subRoot.d.genre || "",
                                        gems: Boolean(subRoot.d.gems),
                                        show: (subRoot.d.show || "") === "100" ? "" : "100"
                                    })
                                }
                                Item { Layout.fillWidth: true }
                            }
                        }
                    }
                }

                // ========================================================
                // 5. BEST SELLERS (全球畅销 & 最受期待)
                // ========================================================
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: subRoot.pageKey === "best-sellers"
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        DesktopButton {
                            text: "全球畅销榜"
                            checked: (subRoot.d.mode || "best-sellers") === "best-sellers"
                            implicitHeight: 28
                            onClicked: Chiaki.openPsnStoreSubPage("best-sellers", { mode: "best-sellers", window: subRoot.d.window || "" })
                        }
                        DesktopButton {
                            text: "最受期待预购榜"
                            checked: (subRoot.d.mode || "") === "most-anticipated"
                            implicitHeight: 28
                            onClicked: Chiaki.openPsnStoreSubPage("best-sellers", { mode: "most-anticipated", window: "" })
                        }
                        Rectangle {
                            visible: (subRoot.d.mode || "best-sellers") === "best-sellers"
                            width: 1; height: 18; color: "#2b4678"
                        }
                        DesktopButton {
                            visible: (subRoot.d.mode || "best-sellers") === "best-sellers"
                            text: "近 7 天"
                            checked: (subRoot.d.window || "") === ""
                            implicitHeight: 28
                            onClicked: Chiaki.openPsnStoreSubPage("best-sellers", { mode: "best-sellers", window: "" })
                        }
                        DesktopButton {
                            visible: (subRoot.d.mode || "best-sellers") === "best-sellers"
                            text: "近 30 天"
                            checked: (subRoot.d.window || "") === "30-days"
                            implicitHeight: 28
                            onClicked: Chiaki.openPsnStoreSubPage("best-sellers", { mode: "best-sellers", window: "30-days" })
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            visible: (subRoot.d.periodLabel || "") !== ""
                            text: "统计周期：" + (subRoot.d.periodLabel || "")
                            font.pixelSize: 12
                            color: "#94a3b8"
                        }
                    }

                    Grid {
                        id: bsGrid
                        Layout.fillWidth: true
                        readonly property int gap: 10
                        readonly property int cols: width >= 980 ? 5 : (width >= 680 ? 3 : 2)
                        readonly property int cw: Math.max(165, Math.floor((width - gap * (cols - 1)) / cols))
                        readonly property int ch: cw + 46
                        readonly property int rows: cols > 0 ? Math.ceil(bsRep.count / cols) : 0
                        columns: cols
                        columnSpacing: gap
                        rowSpacing: gap
                        Layout.preferredHeight: rows > 0 ? (rows * ch + (rows - 1) * gap) : 0

                        Repeater {
                            id: bsRep
                            model: subRoot.d.items || []
                            delegate: Rectangle {
                                id: bsCard
                                required property var modelData
                                width: bsGrid.cw
                                height: bsGrid.ch
                                radius: 10
                                color: bsHov.hovered ? "#96142c5c" : "#780b1834"
                                border.color: bsHov.hovered ? "#38bdf8" : "#233d6b"
                                clip: true

                                HoverHandler { id: bsHov; cursorShape: Qt.PointingHandCursor }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: subRoot.openCardOrSearch(bsCard.modelData)
                                }

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 6
                                    Item {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        DesktopRemoteImage {
                                            anchors.fill: parent
                                            decodeWidth: 260
                                            decodeHeight: 260
                                            imageUrl: bsCard.modelData.coverUrl || ""
                                            fillMode: Image.PreserveAspectCrop
                                        }
                                        Rectangle {
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.margins: 5
                                            implicitWidth: bsRk.implicitWidth + 10
                                            implicitHeight: 20
                                            radius: 5
                                            color: (bsCard.modelData.rank || 99) <= 3 ? "#cc1d4ed8" : "#cc091326"
                                            border.color: (bsCard.modelData.rank || 99) <= 3 ? "#60a5fa" : "#2d4c80"
                                            Text {
                                                id: bsRk
                                                anchors.centerIn: parent
                                                text: "#" + (bsCard.modelData.rank || 0)
                                                font.bold: true
                                                font.pixelSize: 11
                                                color: "#ffffff"
                                            }
                                        }
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: subRoot.displayTitle(bsCard.modelData)
                                        font.bold: true
                                        font.pixelSize: 12
                                        color: "#f1f5f9"
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }
                    }
                }

                // ========================================================
                // 6. SONY BUSINESS RESULTS (#x/revenue/quarter/5/3)
                // ========================================================
                ColumnLayout {
                    id: sonySection
                    Layout.fillWidth: true
                    visible: subRoot.pageKey === "sony"
                    spacing: 12

                    readonly property var seriesList: {
                        const raw = subRoot.sonyAnnualMode
                                  ? (subRoot.d.years || [])
                                  : (subRoot.d.quarters || []);
                        const len = raw ? Number(raw.length || 0) : 0;
                        const out = [];
                        const start = subRoot.sonyAnnualMode ? 0 : Math.max(0, len - 20);
                        for (let i = start; i < len; ++i) {
                            const row = raw[i];
                            if (row)
                                out.push(row);
                        }
                        return out;
                    }

                    // Controls: Currency + Period + Chart Metric
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        DesktopButton {
                            text: "美元 ($ USD)"
                            checked: !subRoot.sonyUseYen
                            implicitHeight: 28
                            onClicked: { subRoot.sonyUseYen = false; sonyCanvas.requestPaint(); }
                        }
                        DesktopButton {
                            text: "日元 (¥ JPY)"
                            checked: subRoot.sonyUseYen
                            implicitHeight: 28
                            onClicked: { subRoot.sonyUseYen = true; sonyCanvas.requestPaint(); }
                        }
                        Rectangle { width: 1; height: 18; color: "#2b4678" }
                        DesktopButton {
                            text: "近 20 季度趋势"
                            checked: !subRoot.sonyAnnualMode
                            implicitHeight: 28
                            onClicked: { subRoot.sonyAnnualMode = false; subRoot.sonyHoveredIdx = -1; sonyCanvas.requestPaint(); }
                        }
                        DesktopButton {
                            text: "历年全年趋势"
                            checked: subRoot.sonyAnnualMode
                            implicitHeight: 28
                            onClicked: { subRoot.sonyAnnualMode = true; subRoot.sonyHoveredIdx = -1; sonyCanvas.requestPaint(); }
                        }
                        Rectangle { width: 1; height: 18; color: "#2b4678" }
                        DesktopButton {
                            text: "营收与营业利润"
                            checked: subRoot.sonyMetricMode === "revenue"
                            implicitHeight: 28
                            onClicked: { subRoot.sonyMetricMode = "revenue"; sonyCanvas.requestPaint(); }
                        }
                        DesktopButton {
                            text: "主机与游戏销量"
                            checked: subRoot.sonyMetricMode === "units"
                            implicitHeight: 28
                            onClicked: { subRoot.sonyMetricMode = "units"; sonyCanvas.requestPaint(); }
                        }
                    }

                    // Interactive Revenue / Units Canvas Chart
                    Rectangle {
                        id: sonyChartCard
                        Layout.fillWidth: true
                        visible: sonySection.seriesList.length > 0
                        implicitHeight: 270
                        radius: 12
                        color: "#071026"
                        border.color: "#1e3763"

                        readonly property var hoveredRow: (subRoot.sonyHoveredIdx >= 0 && subRoot.sonyHoveredIdx < sonySection.seriesList.length)
                                                          ? sonySection.seriesList[subRoot.sonyHoveredIdx] : null

                        readonly property real chartMaxA: {
                            const rows = sonySection.seriesList;
                            let mx = 1.0;
                            for (let i = 0; i < rows.length; ++i) {
                                const r = rows[i];
                                if (!r) continue;
                                const rate = Number(r.usd_rate || 150);
                                let a = 0;
                                if (subRoot.sonyMetricMode === "revenue") {
                                    const s = Number(r.sales_bn || 0);
                                    a = subRoot.sonyUseYen ? s : (rate > 0 ? s / rate : 0);
                                } else {
                                    a = Number((r.ps5_units_m !== undefined ? r.ps5_units_m : r.ps4_units_m) || 0);
                                }
                                if (a > mx) mx = a;
                            }
                            return mx * 1.12;
                        }

                        function fmtAxisA(val) {
                            if (subRoot.sonyMetricMode === "revenue") {
                                return subRoot.sonyUseYen
                                       ? ("¥" + Math.round(val) + "b")
                                       : ("$" + val.toFixed(1) + "b");
                            }
                            return val.toFixed(1) + "m";
                        }

                        function fmtMoney(bnYen, rate) {
                            if (bnYen === undefined || bnYen === null)
                                return "—";
                            if (subRoot.sonyUseYen)
                                return "¥" + Math.round(bnYen).toLocaleString() + "bn";
                            const usd = rate > 0 ? (bnYen / rate) : 0;
                            return "$" + usd.toFixed(2) + "bn";
                        }

                        Text {
                            id: sonyChartHdr
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.margins: 12
                            text: subRoot.sonyMetricMode === "revenue"
                                  ? ("PlayStation 游戏与网络服务营收（柱状）& 营业利润（折线） · " + (subRoot.sonyUseYen ? "十亿日元" : "十亿美元"))
                                  : "PS5/PS4 硬件出货量（柱状, 百万台）& 全平台游戏销量（折线, 百万份）"
                            font.bold: true
                            font.pixelSize: 12
                            color: "#e2e8f0"
                        }

                        Canvas {
                            id: sonyCanvas
                            renderTarget: Canvas.Image
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: sonyChartHdr.bottom
                            anchors.bottom: parent.bottom
                            anchors.leftMargin: 58
                            anchors.rightMargin: 16
                            anchors.topMargin: 10
                            anchors.bottomMargin: 32

                            property var modelRef: sonySection.seriesList
                            onModelRefChanged: Qt.callLater(requestPaint)
                            onWidthChanged: Qt.callLater(requestPaint)
                            onHeightChanged: Qt.callLater(requestPaint)
                            onVisibleChanged: if (visible) Qt.callLater(requestPaint)
                            onAvailableChanged: if (available) Qt.callLater(requestPaint)

                            onPaint: {
                                const ctx = getContext("2d");
                                ctx.clearRect(0, 0, width, height);
                                const rows = sonySection.seriesList;
                                if (!rows || rows.length === 0 || width <= 0 || height <= 0)
                                    return;

                                // Horizontal reference lines first
                                ctx.strokeStyle = "rgba(148, 163, 184, 0.2)";
                                ctx.lineWidth = 1;
                                for (let g = 0; g <= 2; ++g) {
                                    const gy = Math.round((height - 2) * g / 2 + 1) + 0.5;
                                    ctx.beginPath();
                                    ctx.moveTo(0, gy);
                                    ctx.lineTo(width, gy);
                                    ctx.stroke();
                                }

                                let maxPrimary = 1.0;
                                let maxSecondary = 1.0;
                                const valsA = [];
                                const valsB = [];
                                for (let i = 0; i < rows.length; ++i) {
                                    const r = rows[i];
                                    const rate = r ? Number(r.usd_rate || 150) : 150;
                                    let a = 0, b = 0;
                                    if (r && subRoot.sonyMetricMode === "revenue") {
                                        const s = Number(r.sales_bn || 0);
                                        const o = Number(r.oi_bn || 0);
                                        a = subRoot.sonyUseYen ? s : (rate > 0 ? s / rate : 0);
                                        b = subRoot.sonyUseYen ? o : (rate > 0 ? o / rate : 0);
                                        maxSecondary = Math.max(maxSecondary, a);
                                    } else if (r) {
                                        a = Number((r.ps5_units_m !== undefined ? r.ps5_units_m : r.ps4_units_m) || 0);
                                        b = Number(r.sw_units_m || 0);
                                        maxSecondary = Math.max(maxSecondary, b);
                                    }
                                    valsA.push(a);
                                    valsB.push(b);
                                    maxPrimary = Math.max(maxPrimary, a);
                                }
                                maxPrimary *= 1.12;
                                maxSecondary *= 1.12;

                                const slotW = width / rows.length;
                                const barW = Math.max(6, Math.min(28, slotW * 0.62));

                                // Draw bars
                                for (let i = 0; i < rows.length; ++i) {
                                    const x = i * slotW + (slotW - barW) * 0.5;
                                    const h = Math.max(2, (valsA[i] / maxPrimary) * height);
                                    const isHov = (i === subRoot.sonyHoveredIdx);
                                    ctx.fillStyle = isHov ? "#38bdf8" : "rgba(56, 189, 248, 0.48)";
                                    ctx.fillRect(x, height - h, barW, h);
                                }

                                // Draw secondary trend line (Operating income or Software units)
                                ctx.beginPath();
                                for (let i = 0; i < rows.length; ++i) {
                                    const cx = i * slotW + slotW * 0.5;
                                    const cy = height - (valsB[i] / maxSecondary) * height;
                                    if (i === 0) ctx.moveTo(cx, cy);
                                    else ctx.lineTo(cx, cy);
                                }
                                ctx.strokeStyle = "#4ade80";
                                ctx.lineWidth = 2.4;
                                ctx.lineJoin = "round";
                                ctx.stroke();

                                for (let i = 0; i < rows.length; ++i) {
                                    const cx = i * slotW + slotW * 0.5;
                                    const cy = height - (valsB[i] / maxSecondary) * height;
                                    const isHov = (i === subRoot.sonyHoveredIdx);
                                    ctx.beginPath();
                                    ctx.arc(cx, cy, isHov ? 5 : 3, 0, Math.PI * 2);
                                    ctx.fillStyle = isHov ? "#ffffff" : "#86efac";
                                    ctx.fill();
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                hoverEnabled: true
                                onPositionChanged: (mouse) => {
                                    const n = sonySection.seriesList.length;
                                    if (n > 0 && sonyCanvas.width > 0) {
                                        const idx = Math.max(0, Math.min(n - 1, Math.floor(mouse.x / (sonyCanvas.width / n))));
                                        if (subRoot.sonyHoveredIdx !== idx) {
                                            subRoot.sonyHoveredIdx = idx;
                                            sonyCanvas.requestPaint();
                                        }
                                    }
                                }
                                onExited: {
                                    subRoot.sonyHoveredIdx = -1;
                                    sonyCanvas.requestPaint();
                                }
                            }
                        }

                        // Y-Axis Labels on left
                        Text {
                            anchors.right: sonyCanvas.left
                            anchors.rightMargin: 6
                            anchors.top: sonyCanvas.top
                            text: sonyChartCard.fmtAxisA(sonyChartCard.chartMaxA)
                            font.pixelSize: 10
                            color: "#94a3b8"
                        }
                        Text {
                            anchors.right: sonyCanvas.left
                            anchors.rightMargin: 6
                            anchors.verticalCenter: sonyCanvas.verticalCenter
                            text: sonyChartCard.fmtAxisA(sonyChartCard.chartMaxA * 0.5)
                            font.pixelSize: 10
                            color: "#64748b"
                        }
                        Text {
                            anchors.right: sonyCanvas.left
                            anchors.rightMargin: 6
                            anchors.bottom: sonyCanvas.bottom
                            text: "0"
                            font.pixelSize: 10
                            color: "#94a3b8"
                        }

                        // Hover Tooltip on Sony Chart
                        Rectangle {
                            visible: sonyChartCard.hoveredRow !== null
                            anchors.right: parent.right
                            anchors.top: sonyChartHdr.bottom
                            anchors.margins: 10
                            radius: 8
                            color: "#ee0b1838"
                            border.color: "#38bdf8"
                            implicitWidth: sTtCol.implicitWidth + 18
                            implicitHeight: sTtCol.implicitHeight + 12
                            z: 20

                            ColumnLayout {
                                id: sTtCol
                                anchors.centerIn: parent
                                spacing: 3
                                Text {
                                    text: sonyChartCard.hoveredRow
                                          ? ((sonyChartCard.hoveredRow.period || "") + " · " + (sonyChartCard.hoveredRow.short || "")) : ""
                                    font.bold: true
                                    font.pixelSize: 11
                                    color: "#7dd3fc"
                                }
                                Text {
                                    text: sonyChartCard.hoveredRow
                                          ? ("总营收：" + sonyChartCard.fmtMoney(sonyChartCard.hoveredRow.sales_bn, sonyChartCard.hoveredRow.usd_rate)
                                             + "  |  营业利润：" + sonyChartCard.fmtMoney(sonyChartCard.hoveredRow.oi_bn, sonyChartCard.hoveredRow.usd_rate))
                                          : ""
                                    font.pixelSize: 11
                                    color: "#f8fafc"
                                }
                                Text {
                                    visible: sonyChartCard.hoveredRow && sonyChartCard.hoveredRow.hardware_rev_bn !== undefined
                                    text: sonyChartCard.hoveredRow
                                          ? ("硬件:" + sonyChartCard.fmtMoney(sonyChartCard.hoveredRow.hardware_rev_bn, sonyChartCard.hoveredRow.usd_rate)
                                             + "  数字游戏:" + sonyChartCard.fmtMoney(sonyChartCard.hoveredRow.digital_sw_bn, sonyChartCard.hoveredRow.usd_rate)
                                             + "  PS Plus:" + sonyChartCard.fmtMoney(sonyChartCard.hoveredRow.network_bn, sonyChartCard.hoveredRow.usd_rate))
                                          : ""
                                    font.pixelSize: 10
                                    color: "#cbd5e1"
                                }
                                Text {
                                    text: sonyChartCard.hoveredRow
                                          ? ("主机出货：" + (sonyChartCard.hoveredRow.ps5_units_m !== undefined
                                                              ? sonyChartCard.hoveredRow.ps5_units_m
                                                              : (sonyChartCard.hoveredRow.ps4_units_m !== undefined ? sonyChartCard.hoveredRow.ps4_units_m : "—")) + "m"
                                             + "  |  游戏销量：" + (sonyChartCard.hoveredRow.sw_units_m !== undefined ? sonyChartCard.hoveredRow.sw_units_m : "—") + "m"
                                             + (sonyChartCard.hoveredRow.digital_ratio_pct !== undefined ? ("  |  数字版占比：" + sonyChartCard.hoveredRow.digital_ratio_pct + "%") : ""))
                                          : ""
                                    font.pixelSize: 10
                                    color: "#4ade80"
                                }
                            }
                        }

                        // Bottom X-axis period endpoints
                        RowLayout {
                            anchors.left: sonyCanvas.left
                            anchors.right: sonyCanvas.right
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 8
                            Text {
                                text: sonySection.seriesList.length > 0 && sonySection.seriesList[0] ? (sonySection.seriesList[0].period || "") : ""
                                font.pixelSize: 10
                                color: "#94a3b8"
                            }
                            Item { Layout.fillWidth: true }
                            Text {
                                text: "鼠标悬停柱状图可查看单季营收构成与出货详情"
                                font.pixelSize: 10
                                color: "#64748b"
                            }
                            Item { Layout.fillWidth: true }
                            Text {
                                text: sonySection.seriesList.length > 0 && sonySection.seriesList[sonySection.seriesList.length - 1]
                                      ? (sonySection.seriesList[sonySection.seriesList.length - 1].period || "") : ""
                                font.pixelSize: 10
                                color: "#94a3b8"
                            }
                        }
                    }

                    // Latest Quarter Summary Table (bz-lines)
                    Rectangle {
                        Layout.fillWidth: true
                        visible: (subRoot.d.summaryRows || []).length > 0
                        implicitHeight: snSumCol.implicitHeight + 24
                        radius: 12
                        color: "#7a0a1632"
                        border.color: "#243d6b"

                        ColumnLayout {
                            id: snSumCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 6

                            Text {
                                text: subRoot.d.latestTitle || "最新季度核心业绩速览"
                                font.bold: true
                                font.pixelSize: 14
                                color: "#ffffff"
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "指标项目"; font.bold: true; font.pixelSize: 11; color: "#94a3b8"; Layout.fillWidth: true }
                                Text { text: "最新数值"; font.bold: true; font.pixelSize: 11; color: "#94a3b8"; Layout.preferredWidth: 110; horizontalAlignment: Text.AlignRight }
                                Text { text: "同比 (YoY)"; font.bold: true; font.pixelSize: 11; color: "#94a3b8"; Layout.preferredWidth: 100; horizontalAlignment: Text.AlignRight }
                                Text { text: "环比 (QoQ)"; font.bold: true; font.pixelSize: 11; color: "#94a3b8"; Layout.preferredWidth: 100; horizontalAlignment: Text.AlignRight }
                            }

                            Repeater {
                                model: subRoot.d.summaryRows || []
                                delegate: Rectangle {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 32
                                    radius: 6
                                    color: "#550c1a3a"
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        Text { text: modelData.label || ""; font.pixelSize: 12; color: "#e2e8f0"; Layout.fillWidth: true }
                                        Text {
                                            text: subRoot.sonyUseYen ? (modelData.valYen || "") : (modelData.valUsd || "")
                                            font.bold: true
                                            font.pixelSize: 12
                                            color: "#ffffff"
                                            Layout.preferredWidth: 110
                                            horizontalAlignment: Text.AlignRight
                                        }
                                        Text {
                                            text: subRoot.sonyUseYen ? (modelData.yoyYen || "") : (modelData.yoyUsd || "")
                                            font.bold: true
                                            font.pixelSize: 11
                                            color: modelData.yoyUp ? "#4ade80" : "#f87171"
                                            Layout.preferredWidth: 100
                                            horizontalAlignment: Text.AlignRight
                                        }
                                        Text {
                                            text: subRoot.sonyUseYen ? (modelData.qoqYen || "") : (modelData.qoqUsd || "")
                                            font.bold: true
                                            font.pixelSize: 11
                                            color: modelData.qoqUp ? "#4ade80" : "#f87171"
                                            Layout.preferredWidth: 100
                                            horizontalAlignment: Text.AlignRight
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Item { implicitHeight: 20 }
            }
        }
    }
}
