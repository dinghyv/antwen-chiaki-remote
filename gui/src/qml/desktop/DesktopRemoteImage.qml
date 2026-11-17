import QtQuick

Image {
    id: rootImg

    property string imageUrl: ""
    property int maxRetries: 5
    property int stallTimeoutMs: 40000
    property int retryCount: 0

    asynchronous: true
    cache: true
    smooth: true
    source: imageUrl

    onImageUrlChanged: {
        retryTimer.stop();
        stallTimer.stop();
        retryCount = 0;
        if (source !== imageUrl)
            source = imageUrl;
    }

    onStatusChanged: {
        if (status === Image.Ready) {
            retryTimer.stop();
            stallTimer.stop();
        } else if (status === Image.Loading && imageUrl !== "") {
            stallTimer.restart();
        } else if (status === Image.Error && imageUrl !== "") {
            stallTimer.stop();
            if (retryCount < maxRetries && !retryTimer.running) {
                const backoff = Math.min(18000, 1400 * Math.pow(2, retryCount));
                retryTimer.interval = backoff + Math.floor(Math.random() * 900);
                retryTimer.start();
            }
        }
    }

    Timer {
        id: retryTimer
        repeat: false
        onTriggered: {
            if (rootImg.imageUrl === "" || rootImg.status === Image.Ready)
                return;
            rootImg.retryCount += 1;
            rootImg.source = "";
            Qt.callLater(() => {
                if (rootImg.imageUrl !== "")
                    rootImg.source = rootImg.imageUrl;
            });
        }
    }

    Timer {
        id: stallTimer
        interval: rootImg.stallTimeoutMs
        repeat: false
        onTriggered: {
            if (rootImg.imageUrl !== "" && rootImg.status === Image.Loading
                    && rootImg.retryCount < rootImg.maxRetries && !retryTimer.running) {
                retryTimer.interval = 400;
                retryTimer.start();
            }
        }
    }
}
