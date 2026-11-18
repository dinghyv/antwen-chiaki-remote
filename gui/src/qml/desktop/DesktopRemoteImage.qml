import QtQuick

Item {
    id: rootImg

    property string imageUrl: ""
    property int maxRetries: 5
    property int stallTimeoutMs: 40000
    property int retryCount: 0
    property int fillMode: Image.PreserveAspectFit
    property alias asynchronous: img.asynchronous
    property alias cache: img.cache
    property alias smooth: img.smooth
    property real imageOpacity: 1.0
    property bool showLoadingIndicator: true

    readonly property int status: img.status
    readonly property bool loadingActive: imageUrl !== ""
                                          && (img.status === Image.Loading
                                              || retryTimer.running
                                              || (img.status === Image.Error && retryCount < maxRetries))

    Image {
        id: img
        anchors.fill: parent
        asynchronous: true
        cache: true
        smooth: true
        fillMode: rootImg.fillMode
        source: rootImg.imageUrl
        opacity: rootImg.imageOpacity
        visible: status === Image.Ready

        onSourceChanged: {
            if (source === "") {
                stallTimer.stop();
            }
        }

        onStatusChanged: {
            if (status === Image.Ready) {
                retryTimer.stop();
                stallTimer.stop();
            } else if (status === Image.Loading && rootImg.imageUrl !== "") {
                stallTimer.restart();
            } else if (status === Image.Error && rootImg.imageUrl !== "") {
                stallTimer.stop();
                if (rootImg.retryCount < rootImg.maxRetries && !retryTimer.running) {
                    const backoff = Math.min(18000, 1400 * Math.pow(2, rootImg.retryCount));
                    retryTimer.interval = backoff + Math.floor(Math.random() * 900);
                    retryTimer.start();
                }
            }
        }
    }

    DesktopLoadingDots {
        anchors.centerIn: parent
        width: Math.max(20, Math.min(parent.width - 8, 42))
        dotCount: 4
        dotSize: Math.max(3, Math.min(5, Math.round(parent.width / 12)))
        visible: rootImg.showLoadingIndicator && rootImg.loadingActive && rootImg.width >= 24
        running: visible
    }

    onImageUrlChanged: {
        retryTimer.stop();
        stallTimer.stop();
        retryCount = 0;
        if (img.source !== imageUrl)
            img.source = imageUrl;
    }

    Timer {
        id: retryTimer
        repeat: false
        onTriggered: {
            if (rootImg.imageUrl === "" || img.status === Image.Ready)
                return;
            rootImg.retryCount += 1;
            img.source = "";
            Qt.callLater(() => {
                if (rootImg.imageUrl !== "")
                    img.source = rootImg.imageUrl;
            });
        }
    }

    Timer {
        id: stallTimer
        interval: rootImg.stallTimeoutMs
        repeat: false
        onTriggered: {
            if (rootImg.imageUrl !== "" && img.status === Image.Loading
                    && rootImg.retryCount < rootImg.maxRetries && !retryTimer.running) {
                retryTimer.interval = 400;
                retryTimer.start();
            }
        }
    }
}
