#include "qmlbackend.h"
#include "qmlsettings.h"
#include "qmlmainwindow.h"
#include "streamsession.h"
#include "controllermanager.h"
#include "psnaccountid.h"
#include "psntoken.h"
#include "jsonrequester.h"
#include "systemdinhibit.h"
#include "chiaki/remote/holepunch.h"
#ifdef Q_OS_MACOS
#include "macWakeSleep.h"
#elif defined(Q_OS_WINDOWS)
#include "windowsWakeSleep.h"
#endif
#if CHIAKI_GUI_ENABLE_STEAM_SHORTCUT
#include "steamtools.h"
#endif

#ifdef CHIAKI_HAVE_WEBENGINE
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
#include <QWebEngineClientHints>
#endif
#include <QWebEngineCookieStore>
#endif
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrlQuery>
#include <QMetaObject>
#include <QtGlobal>
#include <QGuiApplication>
#include <QPixmap>
#include <QImageReader>
#include <QProcessEnvironment>
#include <QDesktopServices>
#include <QStandardPaths>
#include <QtConcurrent>
#include <QTimer>
#include <QDir>
#include <QDateTime>
#include <QKeyEvent>
#include <QQuickItem>

extern "C" {
#include <chiaki/time.h>
#include <libavcodec/avcodec.h>
#include <libavutil/pixdesc.h>
#include <libavutil/pixfmt.h>
}

static bool detailedVerboseTelemetryEnabled()
{
    return qEnvironmentVariableIntValue("CHIAKI_VERBOSE_LOG_NOISE") == 1;
}

#define CHIAKI_NOISY_DEBUG() if (!detailedVerboseTelemetryEnabled()) {} else qCDebug(chiakiGui)

static void logDecoderDeliveryStats(qint64 now_us, int32_t frames_lost, bool recovered)
{
    static qint64 last_sample_us = 0;
    static qint64 last_log_us = 0;
    static qint64 min_interval_us = 0;
    static qint64 max_interval_us = 0;
    static qint64 sum_interval_us = 0;
    static int samples = 0;
    static int lost_samples = 0;
    static int recovered_samples = 0;

    if (frames_lost > 0)
        lost_samples += frames_lost;
    if (recovered)
        recovered_samples++;

    if (last_sample_us != 0) {
        const qint64 interval_us = now_us - last_sample_us;
        if (min_interval_us == 0 || interval_us < min_interval_us)
            min_interval_us = interval_us;
        if (interval_us > max_interval_us)
            max_interval_us = interval_us;
        sum_interval_us += interval_us;
        samples++;
    }
    last_sample_us = now_us;

    if (last_log_us == 0)
        last_log_us = now_us;
    else if (now_us - last_log_us >= 1000000 && samples > 0) {
        CHIAKI_NOISY_DEBUG().nospace()
            << "[decode] arrival interval_us_min=" << min_interval_us
            << " interval_us_max=" << max_interval_us
            << " interval_us_avg=" << (sum_interval_us / samples)
            << " frames_lost=" << lost_samples
            << " recovered=" << recovered_samples
            << " samples=" << samples;
        last_log_us = now_us;
        min_interval_us = 0;
        max_interval_us = 0;
        sum_interval_us = 0;
        samples = 0;
        lost_samples = 0;
        recovered_samples = 0;
    }
}

static void logDecoderHandoffStats(qint64 now_us, qint64 handoff_us, double pts)
{
    static qint64 last_log_us = 0;
    static qint64 min_handoff_us = 0;
    static qint64 max_handoff_us = 0;
    static qint64 sum_handoff_us = 0;
    static int samples = 0;

    if (handoff_us < 0)
        handoff_us = 0;
    if (handoff_us >= 12000) {
        CHIAKI_NOISY_DEBUG().nospace()
            << "[decode] handoff_outlier_us=" << handoff_us
            << " pts=" << pts;
    }
    if (min_handoff_us == 0 || handoff_us < min_handoff_us)
        min_handoff_us = handoff_us;
    if (handoff_us > max_handoff_us)
        max_handoff_us = handoff_us;
    sum_handoff_us += handoff_us;
    samples++;

    if (last_log_us == 0)
        last_log_us = now_us;
    else if (now_us - last_log_us >= 1000000 && samples > 0) {
        CHIAKI_NOISY_DEBUG().nospace()
            << "[decode] handoff_us_min=" << min_handoff_us
            << " handoff_us_max=" << max_handoff_us
            << " handoff_us_avg=" << (sum_handoff_us / samples)
            << " pts=" << pts
            << " samples=" << samples;
        last_log_us = now_us;
        min_handoff_us = 0;
        max_handoff_us = 0;
        sum_handoff_us = 0;
        samples = 0;
    }
}

static void logDecoderFramePtsStats(qint64 now_us, double pts, float duration)
{
    static qint64 last_log_us = 0;
    static double last_pts = -1.0;
    static qint64 min_interval_us = 0;
    static qint64 max_interval_us = 0;
    static qint64 sum_interval_us = 0;
    static qint64 min_duration_us = 0;
    static qint64 max_duration_us = 0;
    static qint64 sum_duration_us = 0;
    static int samples = 0;

    if (last_pts >= 0.0) {
        const qint64 interval_us = static_cast<qint64>((pts - last_pts) * 1000000.0 + 0.5);
        if (min_interval_us == 0 || interval_us < min_interval_us)
            min_interval_us = interval_us;
        if (interval_us > max_interval_us)
            max_interval_us = interval_us;
        sum_interval_us += interval_us;
        samples++;
    }
    last_pts = pts;

    const qint64 duration_us = static_cast<qint64>(duration * 1000000.0 + 0.5);
    if (min_duration_us == 0 || duration_us < min_duration_us)
        min_duration_us = duration_us;
    if (duration_us > max_duration_us)
        max_duration_us = duration_us;
    sum_duration_us += duration_us;

    if (last_log_us == 0)
        last_log_us = now_us;
    else if (now_us - last_log_us >= 1000000 && samples > 0) {
        CHIAKI_NOISY_DEBUG().nospace()
            << "[decode] pts interval_us_min=" << min_interval_us
            << " interval_us_max=" << max_interval_us
            << " interval_us_avg=" << (sum_interval_us / samples)
            << " duration_us_min=" << min_duration_us
            << " duration_us_max=" << max_duration_us
            << " duration_us_avg=" << (sum_duration_us / samples)
            << " samples=" << samples;
        last_log_us = now_us;
        min_interval_us = 0;
        max_interval_us = 0;
        sum_interval_us = 0;
        min_duration_us = 0;
        max_duration_us = 0;
        sum_duration_us = 0;
        samples = 0;
    }
}

static inline bool frame_has_planes(const AVFrame *frame)
{
    if (!frame)
        return false;
    if (frame->hw_frames_ctx)
        return true; // zero copy frames still map via hw context
    const int planes = av_pix_fmt_count_planes(static_cast<AVPixelFormat>(frame->format));
    return frame->data[0] && planes > 0;
}

static bool frame_can_use_direct_render(const AVFrame *frame, bool use_opengl_renderer)
{
    if (!frame || !frame->hw_frames_ctx)
        return true;

    switch (frame->format) {
    case AV_PIX_FMT_VULKAN:
        return true;
#ifdef Q_OS_LINUX
    case AV_PIX_FMT_VAAPI:
        return !use_opengl_renderer;
#endif
    default:
        return false;
    }
}

#define PSN_DEVICES_TRIES 2
#define MAX_PSN_RECONNECT_TRIES 6
#define PSN_INTERNET_WAIT_SECONDS 5
#define WAKEUP_PSN_IGNORE_SECONDS 10
#define WAKEUP_WAIT_SECONDS 25
// A wakeup is one UDP packet, so it is resent this often while a session waits for the console to wake
#define WAKEUP_RESEND_MS 1000
static QMutex chiaki_log_mutex;
static ChiakiLog *chiaki_log_ctx = nullptr;
static QtMessageHandler qt_msg_handler = nullptr;

static void msg_handler(QtMsgType type, const QMessageLogContext &context, const QString &msg)
{
    QMutexLocker lock(&chiaki_log_mutex);
    if (!chiaki_log_ctx) {
        qt_msg_handler(type, context, msg);
        return;
    }
    ChiakiLogLevel chiaki_level;
    switch (type) {
    case QtDebugMsg:
        chiaki_level = CHIAKI_LOG_DEBUG;
        break;
    case QtInfoMsg:
        chiaki_level = CHIAKI_LOG_INFO;
        break;
    case QtWarningMsg:
        chiaki_level = CHIAKI_LOG_WARNING;
        break;
    case QtCriticalMsg:
        chiaki_level = CHIAKI_LOG_ERROR;
        break;
    case QtFatalMsg:
        chiaki_level = CHIAKI_LOG_ERROR;
        break;
    }
    chiaki_log(chiaki_log_ctx, chiaki_level, "%s", qPrintable(msg));
}

QmlRegist::QmlRegist(const ChiakiRegistInfo &regist_info, uint32_t log_mask, QObject *parent)
    : QObject(parent)
{
    chiaki_log_init(&chiaki_log, log_mask, &QmlRegist::log_cb, this);
    chiaki_regist_start(&chiaki_regist, &chiaki_log, &regist_info, &QmlRegist::regist_cb, this);
}

void QmlRegist::log_cb(ChiakiLogLevel level, const char *msg, void *user)
{
    chiaki_log_cb_print(level, msg, nullptr);
    auto r = static_cast<QmlRegist*>(user);
    QMetaObject::invokeMethod(r, std::bind(&QmlRegist::log, r, level, QString::fromUtf8(msg)), Qt::QueuedConnection);
}

void QmlRegist::regist_cb(ChiakiRegistEvent *event, void *user)
{
    auto r = static_cast<QmlRegist*>(user);
    switch (event->type) {
    case CHIAKI_REGIST_EVENT_TYPE_FINISHED_SUCCESS:
        QMetaObject::invokeMethod(r, std::bind(&QmlRegist::success, r, *event->registered_host), Qt::QueuedConnection);
        QMetaObject::invokeMethod(r, &QObject::deleteLater, Qt::QueuedConnection);
        break;
    case CHIAKI_REGIST_EVENT_TYPE_FINISHED_FAILED:
        QMetaObject::invokeMethod(r, &QmlRegist::failed, Qt::QueuedConnection);
        QMetaObject::invokeMethod(r, &QObject::deleteLater, Qt::QueuedConnection);
        break;
    default:
        break;
    }
}

QmlBackend::QmlBackend(Settings *settings, QmlMainWindow *window)
    : QObject(window)
    , settings(settings)
    , settings_qml(new QmlSettings(settings, this))
    , window(window)
{
    qt_msg_handler = qInstallMessageHandler(msg_handler);

    const char *uri = "org.streetpea.chiaking";
    qmlRegisterSingletonInstance(uri, 1, 0, "Chiaki", this);
    qmlRegisterUncreatableType<QmlMainWindow>(uri, 1, 0, "ChiakiWindow", {});
    qmlRegisterUncreatableType<QmlSettings>(uri, 1, 0, "ChiakiSettings", {});
    qmlRegisterUncreatableType<StreamSession>(uri, 1, 0, "ChiakiSession", {});

    QObject *frame_obj = new QObject();
    frame_thread = new QThread(frame_obj);
    frame_thread->setObjectName("frame");
    frame_thread->start();
    frame_obj->moveToThread(frame_thread);

    PsnConnectionWorker *worker = new PsnConnectionWorker;
    worker->moveToThread(&psn_connection_thread);
    connect(&psn_connection_thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(this, &QmlBackend::psnConnect, worker, &PsnConnectionWorker::ConnectPsnConnection);
    connect(worker, &PsnConnectionWorker::resultReady, this, &QmlBackend::checkPsnConnection);
    connect(&psn_hosts_watcher, &QFutureWatcher<void>::finished, [this]{
        this->updating_psn_hosts = false;
        emit this->updatingPsnHostsChanged();
    });
    psn_connection_thread.start();

    setConnectState(PsnConnectState::NotStarted);
    connect(settings_qml, &QmlSettings::audioVolumeChanged, this, &QmlBackend::updateAudioVolume);
    connect(settings_qml, &QmlSettings::placeboChanged, window, &QmlMainWindow::updatePlacebo);
    connect(settings_qml, &QmlSettings::placeboFsrSharpnessChanged, window, &QmlMainWindow::updateFsrSharpness);
    connect(settings_qml, &QmlSettings::videoPresetChanged, this, [this]() {
        if (!this->window || !this->settings)
            return;
        this->window->setVideoPreset(QmlMainWindow::videoPresetFromPlaceboPreset(this->settings->GetPlaceboPreset()));
    });
        connect(settings_qml,
            &QmlSettings::vSyncEnabledChanged,
            window,
            &QmlMainWindow::updateVSync,
            Qt::QueuedConnection);
    connect(settings_qml,
            &QmlSettings::vulkanDeferredSwapChanged,
            window,
            &QmlMainWindow::updateVulkanDeferredSwap,
            Qt::QueuedConnection);
    connect(settings_qml, &QmlSettings::streamMenuEnabledChanged, this, &QmlBackend::updateStreamShortcut);
    connect(settings_qml, &QmlSettings::streamMenuShortcut1Changed, this, &QmlBackend::updateStreamShortcut);
    connect(settings_qml, &QmlSettings::streamMenuShortcut2Changed, this, &QmlBackend::updateStreamShortcut);
    connect(settings_qml, &QmlSettings::streamMenuShortcut3Changed, this, &QmlBackend::updateStreamShortcut);
    connect(settings_qml, &QmlSettings::streamMenuShortcut4Changed, this, &QmlBackend::updateStreamShortcut);
    connect(settings, &Settings::RegisteredHostsUpdated, this, &QmlBackend::hostsChanged);
    connect(settings, &Settings::HiddenHostsUpdated, this, &QmlBackend::hiddenHostsChanged);
    connect(settings, &Settings::ManualHostsUpdated, this, &QmlBackend::hostsChanged);
    connect(settings, &Settings::CurrentProfileChanged, this, &QmlBackend::profileChanged);
    connect(settings, &Settings::PsnAccountsUpdated, this, &QmlBackend::psnAccountsChanged);
    connect(settings, &Settings::PsnAccountsUpdated, this, &QmlBackend::psnTokenChanged);
    connect(&discovery_manager, &DiscoveryManager::HostsUpdated, this, &QmlBackend::updateDiscoveryHosts);
    discovery_manager.SetSettings(settings);
    setDiscoveryEnabled(true);
    connect(ControllerManager::GetInstance(), &ControllerManager::AvailableControllersUpdated, this, &QmlBackend::updateControllers);
    connect(ControllerManager::GetInstance(), &ControllerManager::UiNavigationKey, this, [this](int qt_key, int fallback_qt_key) {
        if (!this->window || !this->window->quickWindow() || session)
            return;
        QQuickWindow *qw = this->window->quickWindow();
        QQuickItem *cur = qobject_cast<QQuickItem*>(qw->activeFocusItem());
        const bool isArrow = (qt_key == Qt::Key_Up || qt_key == Qt::Key_Down || qt_key == Qt::Key_Left || qt_key == Qt::Key_Right);
        bool wantsArrow = false;
        for (QQuickItem *owner = cur; isArrow && owner && !wantsArrow; owner = owner->parentItem()) {
            if (owner->property("uiConsumesAllArrows").toBool())
                wantsArrow = true;
            else if (owner->property("uiConsumesVertArrows").toBool() && (qt_key == Qt::Key_Up || qt_key == Qt::Key_Down))
                wantsArrow = true;
            else if (owner->property("uiConsumesHorizArrows").toBool() && (qt_key == Qt::Key_Left || qt_key == Qt::Key_Right))
                wantsArrow = true;
        }
        if (qEnvironmentVariableIntValue("CHIAKI_UI_NAV_TRACE")) {
            qCInfo(chiakiGui) << "UiNav key=" << qt_key << "backend=" << this << "window=" << qw << "cur=" << cur << "wantsArrow=" << wantsArrow;
            for (QQuickItem *item = cur; item; item = item->parentItem())
                qCInfo(chiakiGui) << "UiNav focus chain" << item;
        }
        if (isArrow && !wantsArrow) {
            if (navigateFocus(qt_key))
                return;
        }

        QKeyEvent press(QEvent::KeyPress, qt_key, Qt::NoModifier);
        press.setAccepted(false);
        QGuiApplication::sendEvent(qw, &press);
        if (qEnvironmentVariableIntValue("CHIAKI_UI_NAV_TRACE"))
            qCInfo(chiakiGui) << "UiNav delivered accepted=" << press.isAccepted() << "focusAfter=" << qw->activeFocusItem();
        if (press.isAccepted()) {
            QKeyEvent release(QEvent::KeyRelease, qt_key, Qt::NoModifier);
            QGuiApplication::sendEvent(qw, &release);
            return;
        }
        if (isArrow && !wantsArrow && navigateFocus(qt_key))
            return;
        if (fallback_qt_key != 0) {
            QKeyEvent fbPress(QEvent::KeyPress, fallback_qt_key, Qt::NoModifier);
            QGuiApplication::sendEvent(qw, &fbPress);
            QKeyEvent fbRelease(QEvent::KeyRelease, fallback_qt_key, Qt::NoModifier);
            QGuiApplication::sendEvent(qw, &fbRelease);
        } else {
            QKeyEvent release(QEvent::KeyRelease, qt_key, Qt::NoModifier);
            QGuiApplication::sendEvent(qw, &release);
        }
    });
    connect(this, &QmlBackend::sessionChanged, this, [](StreamSession *s) {
        ControllerManager::GetInstance()->SetUiNavigationEnabled(s == nullptr);
    });
    connect(settings_qml, &QmlSettings::allowJoystickBackgroundEventsChanged, this, &QmlBackend::setAllowJoystickBackgroundEvents);
    connect(window, &QmlMainWindow::activeChanged, this, &QmlBackend::setIsAppActive);
    connect(this, &QmlBackend::sessionChanged, this, &QmlBackend::setIsAppActive);
    setAllowJoystickBackgroundEvents();
    setIsAppActive();
    ControllerManager::GetInstance()->SetIsAppActive(window->isActive());
    updateControllers();
    updateControllerMappings();
    connect(settings, &Settings::ControllerMappingsUpdated, this, &QmlBackend::updateControllerMappings);
    connect(this, &QmlBackend::controllersChanged, this, &QmlBackend::updateControllerMappings);
    // Never auto-connect on startup across any platform
    auto_connect_mac = {};
    auto_connect_nickname.clear();
    psn_auto_connect_timer = new QTimer(this);
    psn_auto_connect_timer->setSingleShot(true);
    psn_reconnect_tries = 0;
    psn_reconnect_timer = new QTimer(this);
    wakeup_start_timer = new QTimer(this);
    wakeup_start_timer->setSingleShot(true);
    wakeup_resend_timer = new QTimer(this);
    wakeup_resend_timer->setInterval(WAKEUP_RESEND_MS);
    if(autoConnect() && !auto_connect_nickname.isEmpty())
    {
        connect(psn_auto_connect_timer, &QTimer::timeout, this, [this]
        {
            int i = 0;
            for (const auto &host : std::as_const(psn_hosts))
            {
                if(host.GetName() == auto_connect_nickname)
                {
                    int index = discovery_manager.GetHosts().size() + this->settings->GetManualHosts().size() + i;
                    connectToHost(index);
                    return;
                }
                i++;
            }
            qCWarning(chiakiGui) << "Couldn't find PSN host with the requested nickname: " << auto_connect_nickname;
        });
        psn_auto_connect_timer->start(PSN_INTERNET_WAIT_SECONDS * 1000);
    }
    connect(psn_reconnect_timer, &QTimer::timeout, this, [this]{
        QString refresh = this->settings->GetPsnRefreshToken();
        if(refresh.isEmpty())
        {
            qCWarning(chiakiGui) << "No refresh token found, can't refresh PSN token to use PSN remote connection";
            psn_reconnect_tries = 0;
            resume_session = false;
            psn_reconnect_timer->stop();
            setConnectState(PsnConnectState::ConnectFailed);
            return;
        }
        PSNToken *psnToken = new PSNToken(this->settings, this);
        connect(psnToken, &PSNToken::PSNTokenError, this, [this](const QString &error) {
            qCWarning(chiakiGui) << "Internet is currently down...waiting 5 seconds" << error;
            psn_reconnect_tries++;
            if(psn_reconnect_tries < MAX_PSN_RECONNECT_TRIES)
                return;
            else
            {
                resume_session = false;
                psn_reconnect_tries = 0;
                psn_reconnect_timer->stop();
                setConnectState(PsnConnectState::ConnectFailed);
            }
        });
        connect(psnToken, &PSNToken::UnauthorizedError, this, &QmlBackend::psnCredsExpired);
        connect(psnToken, &PSNToken::PSNTokenSuccess, this, [this]() {
            qCWarning(chiakiGui) << "PSN Remote Connection Tokens Refreshed. Internet is back up";
            resume_session = false;
            psn_reconnect_tries = 0;
            psn_reconnect_timer->stop();
            createSession(session_info);
        });
        connect(psnToken, &PSNToken::Finished, psnToken, &QObject::deleteLater);
        QString refresh_token = this->settings->GetPsnRefreshToken();
        psnToken->RefreshPsnToken(std::move(refresh_token));
    });
    connect(wakeup_start_timer, &QTimer::timeout, this, [this]
    {
        emit wakeupStartFailed();
    });
    connect(wakeup_resend_timer, &QTimer::timeout, this, [this]
    {
        // stop once the console woke up, the wait was cancelled or it timed out
        if(!wakeup_start || !wakeup_start_timer->isActive())
        {
            wakeup_resend_timer->stop();
            return;
        }
        // the console this session is waiting for, not whichever was woken last
        if(session_info.host.isEmpty())
            return;
        try {
            discovery_manager.SendWakeup(session_info.host, session_info.regist_key, chiaki_target_is_ps5(session_info.target));
        } catch (const Exception &e) {
            qCWarning(chiakiGui) << "Failed to resend Wakeup packet:" << e.what();
        }
    });
    psn_auto_connect_timer->start(PSN_INTERNET_WAIT_SECONDS * 1000);
    sleep_inhibit = new SystemdInhibit(QGuiApplication::applicationName(), tr("Remote Play session"), "sleep", "delay", this);
    connect(sleep_inhibit, &SystemdInhibit::sleep, this, &QmlBackend::goToSleep);
    connect(sleep_inhibit, &SystemdInhibit::resume, this, &QmlBackend::resumeFromSleep);
    connect(ControllerManager::GetInstance(), &ControllerManager::ControllerMoved, sleep_inhibit, &SystemdInhibit::simulateUserActivity);
#ifdef Q_OS_MACOS
    mac_wake_sleep = new MacWakeSleep(this);
    connect(mac_wake_sleep, &MacWakeSleep::wokeUp, this, &QmlBackend::resumeFromSleep);
    connect(ControllerManager::GetInstance(), &ControllerManager::ControllerMoved, mac_wake_sleep, &MacWakeSleep::simulateUserActivity);
#elif defined(Q_OS_WINDOWS)
    windows_wake_sleep = new WindowsWakeSleep(this);
    connect(windows_wake_sleep, &WindowsWakeSleep::wokeUp, this, &QmlBackend::resumeFromSleep);
    connect(windows_wake_sleep, &WindowsWakeSleep::sleeping, this, &QmlBackend::goToSleep);
#endif
#ifdef Q_OS_WINDOWS
    webview2_poll_timer = new QTimer(this);
    webview2_poll_timer->setInterval(100);
    connect(webview2_poll_timer, &QTimer::timeout, this, [this] {
        WebView2LoginResult res;
        if (!webview2_login.poll_result(res))
            return;
        webview2_poll_timer->stop();
        if (res.completed && !res.redirect_url.empty()) {
            pending_webview2_npsso = QString::fromStdString(res.npsso).trimmed();
            emit webView2LoginUrlCaptured(QString::fromStdString(res.redirect_url), webview2_token_mode);
        } else if (res.cancelled) {
            emit webView2LoginCancelled(webview2_token_mode);
        } else {
            emit webView2LoginFailed(QString::fromStdString(res.error.empty() ? "WebView2 login failed" : res.error), webview2_token_mode);
        }
    });
#endif
    setupPsnApiClient();
    refreshPsnToken();
    refreshPsnPlayHistory(false);
    refreshPsnFriends(false);
}

bool QmlBackend::prepareFrameForPresentation(ChiakiFfmpegFrame &frame, bool use_opengl_renderer)
{
    if (!frame.frame)
        return false;

    if (frame.frame->format == AV_PIX_FMT_NONE)
        return false;

    if (!frame.frame->hw_frames_ctx)
        return frame_has_planes(frame.frame);

    const bool direct_render = !disable_zero_copy && frame_can_use_direct_render(frame.frame, use_opengl_renderer);
    if (direct_render)
        return frame_has_planes(frame.frame);

    const int format = frame.frame->format;
    {
        QMutexLocker locker(&hw_transfer_state_mutex);
        if (!logged_hw_transfer_formats.contains(format)) {
            logged_hw_transfer_formats.insert(format);
            const char *format_name = av_get_pix_fmt_name(static_cast<AVPixelFormat>(format));
            qCInfo(chiakiGui) << "Transferring hardware-decoded frames to software for presentation:"
                              << (format_name ? format_name : "unknown");
        }
    }

    AVFrame *sw_frame = av_frame_alloc();
    if (!sw_frame)
        return false;

    if (av_hwframe_transfer_data(sw_frame, frame.frame, 0) < 0) {
        bool should_log_failure = false;
        {
            QMutexLocker locker(&hw_transfer_state_mutex);
            if (!logged_hw_transfer_failures.contains(format)) {
                logged_hw_transfer_failures.insert(format);
                should_log_failure = true;
            }
        }
        if (should_log_failure) {
            const char *format_name = av_get_pix_fmt_name(static_cast<AVPixelFormat>(format));
            qCWarning(chiakiGui) << "Failed to transfer hardware frame for presentation:"
                                 << (format_name ? format_name : "unknown");
        }
        av_frame_free(&sw_frame);
        return false;
    }

    av_frame_copy_props(sw_frame, frame.frame);
    av_frame_free(&frame.frame);
    frame.frame = sw_frame;
    return frame_has_planes(frame.frame);
}

QmlBackend::~QmlBackend()
{
    teardownSession();
#ifdef CHIAKI_HAVE_WEBENGINE
    if(request_interceptor)
        request_interceptor->deleteLater();
#endif
    frame_thread->quit();
    frame_thread->wait();
    frame_thread->parent()->deleteLater();
    psn_connection_thread.quit();
    psn_connection_thread.wait();
}

void QmlBackend::teardownSession()
{
    if (!session)
        return;

    chiaki_log_mutex.lock();
    chiaki_log_ctx = nullptr;
    chiaki_log_mutex.unlock();

    // 1) Stop any new signal deliveries from the session, most importantly the
    //    frame-thread FfmpegFrameAvailable handler.
    session->disconnect();

    // 2) Drain the frame thread's already-queued lambdas. QMetaObject::invoke
    //    queues this barrier *after* any in-flight FfmpegFrameAvailable call, so
    //    blocking until it runs guarantees no handler still touches `session`
    //    before we schedule its deletion below. Without this, deleteLater's
    //    asynchronous free races the frame thread reading `session`, which is the
    //    use-after-free crash in session->GetFfmpegDecoder().
    if (QObject *frame_ctx = frame_thread ? frame_thread->parent() : nullptr) {
        QMetaObject::invokeMethod(frame_ctx, []() {}, Qt::BlockingQueuedConnection);
    }

    // 3) Safe now: schedule the deferred delete and drop the member.
    session->deleteLater();
    session = nullptr;
}

QmlMainWindow *QmlBackend::qmlWindow() const
{
    return window;
}

QmlSettings *QmlBackend::qmlSettings() const
{
    return settings_qml;
}

StreamSession *QmlBackend::qmlSession() const
{
    return session;
}

void QmlBackend::updateAudioVolume()
{
    if(session)
        session->SetAudioVolume(settings->GetAudioVolume());
}

void QmlBackend::goToSleep()
{
    qCInfo(chiakiGui) << "About to sleep";
    if (session) {
        if (this->settings->GetSuspendAction() == SuspendAction::Sleep)
            session->GoToBed();
        session->Stop();
        if(!session_info.duid.isEmpty())
            psnCancel(true);
        resume_session = true;
    }
}
void QmlBackend::resumeFromSleep()
{
#ifdef Q_OS_WINDOWS
    if(windows_wake_sleep->getWakeState() == WindowsWakeState::AboutToSleep)
    {
        windows_wake_sleep->setWakeState(WindowsWakeState::Awake);
        return;
    }
    windows_wake_sleep->setWakeState(WindowsWakeState::Awake);
#endif
    if (resume_session) {
        qCInfo(chiakiGui) << "Resuming session...";
        resume_session = false;
        if(session_info.duid.isEmpty())
        {
            createSession({
                session_info.settings,
                session_info.target,
                session_info.host,
                session_info.nickname,
                session_info.regist_key,
                session_info.morning,
                session_info.initial_login_pin,
                session_info.duid,
                session_info.auto_regist,
                session_info.fullscreen,
                session_info.zoom,
                session_info.stretch,
            });
        }
        else
        {
            emit showPsnView();
            setConnectState(PsnConnectState::WaitingForInternet);
            psn_reconnect_timer->start(PSN_INTERNET_WAIT_SECONDS * 1000);
        }
    }
}

QList<QmlController*> QmlBackend::qmlControllers() const
{
    return controllers.values();
}

void QmlBackend::profileChanged()
{
    QString profile = settings->GetCurrentProfile();
    Settings *settings_copy = new Settings(profile);
    if(settings_allocd)
        settings->deleteLater();
    settings_allocd = true;
    settings = settings_copy;
    emit hostsChanged();
    updateControllerMappings();
    connect(settings, &Settings::RegisteredHostsUpdated, this, &QmlBackend::hostsChanged);
    connect(settings, &Settings::HiddenHostsUpdated, this, &QmlBackend::hiddenHostsChanged);
    connect(settings, &Settings::ManualHostsUpdated, this, &QmlBackend::hostsChanged);
    connect(settings, &Settings::CurrentProfileChanged, this, &QmlBackend::profileChanged);
    connect(settings, &Settings::PsnAccountsUpdated, this, &QmlBackend::psnAccountsChanged);
    connect(settings, &Settings::PsnAccountsUpdated, this, &QmlBackend::psnTokenChanged);
    connect(settings, &Settings::ControllerMappingsUpdated, this, &QmlBackend::updateControllerMappings);
    settings_qml->setSettings(settings);
    discovery_manager.SetSettings(settings);
    window->setSettings(settings);
    setDiscoveryEnabled(true);

    // Never auto-connect on startup across any platform
    auto_connect_mac = {};
    auto_connect_nickname.clear();
    psn_reconnect_timer->deleteLater();
    psn_auto_connect_timer->deleteLater();
    psn_auto_connect_timer = new QTimer(this);
    psn_auto_connect_timer->setSingleShot(true);
    psn_reconnect_tries = 0;
    psn_reconnect_timer = new QTimer(this);
    if(autoConnect() && !auto_connect_nickname.isEmpty())
    {
        connect(psn_auto_connect_timer, &QTimer::timeout, this, [this]
        {
            int i = 0;
            for (const auto &host : std::as_const(psn_hosts))
            {
                if(host.GetName() == auto_connect_nickname)
                {
                    int index = discovery_manager.GetHosts().size() + this->settings->GetManualHosts().size() + i;
                    connectToHost(index);
                    return;
                }
                i++;
            }
            qCWarning(chiakiGui) << "Couldn't find PSN host with the requested nickname: " << auto_connect_nickname;
        });
        psn_auto_connect_timer->start(PSN_INTERNET_WAIT_SECONDS * 1000);
    }
    connect(psn_reconnect_timer, &QTimer::timeout, this, [this]{
        QString refresh = this->settings->GetPsnRefreshToken();
        if(refresh.isEmpty())
        {
            qCWarning(chiakiGui) << "No refresh token found, can't refresh PSN token to use PSN remote connection";
            psn_reconnect_tries = 0;
            resume_session = false;
            psn_reconnect_timer->stop();
            setConnectState(PsnConnectState::ConnectFailed);
            return;
        }
        PSNToken *psnToken = new PSNToken(this->settings, this);
        connect(psnToken, &PSNToken::PSNTokenError, this, [this](const QString &error) {
            qCWarning(chiakiGui) << "Internet is currently down...waiting 5 seconds" << error;
            psn_reconnect_tries++;
            if(psn_reconnect_tries < MAX_PSN_RECONNECT_TRIES)
                return;
            else
            {
                resume_session = false;
                psn_reconnect_tries = 0;
                psn_reconnect_timer->stop();
                setConnectState(PsnConnectState::ConnectFailed);
            }
        });
        connect(psnToken, &PSNToken::UnauthorizedError, this, &QmlBackend::psnCredsExpired);
        connect(psnToken, &PSNToken::PSNTokenSuccess, this, []() {
            qCWarning(chiakiGui) << "PSN Remote Connection Tokens Refreshed. Internet is back up";
        });
        connect(psnToken, &PSNToken::PSNTokenSuccess, this, [this]() {
            resume_session = false;
            psn_reconnect_tries = 0;
            psn_reconnect_timer->stop();
            createSession(session_info);
        });
        connect(psnToken, &PSNToken::Finished, psnToken, &QObject::deleteLater);
        QString refresh_token = this->settings->GetPsnRefreshToken();
        psnToken->RefreshPsnToken(std::move(refresh_token));
    });
    sleep_inhibit->deleteLater();
    sleep_inhibit = new SystemdInhibit(QGuiApplication::applicationName(), tr("Remote Play session"), "sleep", "delay", this);
    connect(sleep_inhibit, &SystemdInhibit::sleep, this, &QmlBackend::goToSleep);
    connect(sleep_inhibit, &SystemdInhibit::resume, this, &QmlBackend::resumeFromSleep);
    connect(ControllerManager::GetInstance(), &ControllerManager::ControllerMoved, sleep_inhibit, &SystemdInhibit::simulateUserActivity);
#ifdef Q_OS_MACOS
    mac_wake_sleep->deleteLater();
    mac_wake_sleep = new MacWakeSleep(this);
    connect(mac_wake_sleep, &MacWakeSleep::wokeUp, this, &QmlBackend::resumeFromSleep);
    connect(ControllerManager::GetInstance(), &ControllerManager::ControllerMoved, mac_wake_sleep, &MacWakeSleep::simulateUserActivity);
#elif defined(Q_OS_WINDOWS)
    windows_wake_sleep->deleteLater();
    windows_wake_sleep = new WindowsWakeSleep(this);
    connect(windows_wake_sleep, &WindowsWakeSleep::wokeUp, this, &QmlBackend::resumeFromSleep);
    connect(windows_wake_sleep, &WindowsWakeSleep::sleeping, this, &QmlBackend::goToSleep);
#endif
    refreshPsnToken();
    emit hostsChanged();
    emit hiddenHostsChanged();
}

bool QmlBackend::discoveryEnabled() const
{
    return discovery_manager.GetActive();
}

void QmlBackend::setDiscoveryEnabled(bool enabled)
{
    discovery_manager.SetActive(enabled);
    emit discoveryEnabledChanged();
}

QmlBackend::PsnConnectState QmlBackend::connectState() const
{
    return psn_connect_state;
}

void QmlBackend::checkNickname(QString nickname)
{
    if(!session)
        return;
    if(!settings->GetNicknameRegisteredHostRegistered(nickname))
    {
        emit error(tr("PS4 Console Unregistered"), tr("Can't proceed...please register your PS4 console locally"));
        session->Stop();
    }
}

void QmlBackend::setConnectState(PsnConnectState connect_state)
{
    psn_connect_state = connect_state;
    if(connect_state == PsnConnectState::ConnectFailed)
    {
        if(!this->settings->GetGeometry().isEmpty())
        {
            window->setGeometry(this->settings->GetGeometry());
            window->normalTime();
        }
        else
            window->showMaximized();
    }
    emit connectStateChanged();
}

QVariantList QmlBackend::hosts() const
{
    QVariantList out;
    QList<QString> discovered_nicknames;
    QList<ManualHost> discovered_manual_hosts;
    size_t registered_discovered_ps4s = 0;
    auto manual_hosts = settings->GetManualHosts();
    for (const auto &host : discovery_manager.GetHosts()) {
        QVariantMap m;
        HostMAC host_mac = host.GetHostMAC();
        bool registered = settings->GetRegisteredHostRegistered(host_mac);
        bool hidden = settings->GetHiddenHostHidden(host_mac);
        if(registered && hidden)
        {
            settings->RemoveHiddenHost(host_mac);
            bool hidden = false;
        }
        // Update hidden host nickname if it's changed
        if(hidden)
        {
            auto hidden_host = settings->GetHiddenHost(host_mac);
            if(hidden_host.GetNickname() != host.host_name)
            {
                hidden_host.SetNickname(host.host_name);
                settings->RemoveHiddenHost(host_mac);
                settings->AddHiddenHost(hidden_host);
            }
        }
        m["discovered"] = true;
        bool manual = false;
        for(int i = 0; i < manual_hosts.length(); i++)
        {
            const auto &manual_host = manual_hosts.at(i);
            if(manual_host.GetRegistered() && manual_host.GetMAC() == host_mac && manual_host.GetHost() == host.host_addr)
            {
                manual = true;
                discovered_manual_hosts.append(manual_host);
            }
        }
        m["manual"] = manual;
        m["name"] = host.host_name;
        QString duid = "";
        if(!registered)
        {
            if(psn_nickname_hosts.contains(host.host_name))
                duid = psn_nickname_hosts.value(host.host_name).GetDuid();
            else if(!host.ps5)
                duid =  psn_nickname_hosts.value(QString("Main PS4 Console")).GetDuid();
        }
        m["duid"] = duid;
        m["address"] = host.host_addr;
        m["ps5"] = host.ps5;
        m["mac"] = host_mac.ToString();
        m["state"] = chiaki_discovery_host_state_string(host.state);
        m["app"] = host.running_app_name;
        m["titleId"] = host.running_app_titleid;
        m["registered"] = registered;
        m["display"] = hidden ? false : true;
        discovered_nicknames.append(host.host_name);
        out.append(m);
        if(!host.ps5 && registered)
            registered_discovered_ps4s++;
    }
    for (const auto &host : settings->GetManualHosts()) {
        QVariantMap m;
        m["discovered"] = false;
        m["manual"] = true;
        m["name"] = host.GetHost();
        m["duid"] = "";
        m["address"] = host.GetHost();
        m["state"] = "unknown";
        m["registered"] = false;
        m["display"] = discovered_manual_hosts.contains(host) ? false : true;
        if (host.GetRegistered() && settings->GetRegisteredHostRegistered(host.GetMAC())) {
            auto registered = settings->GetRegisteredHost(host.GetMAC());
            m["registered"] = true;
            m["name"] = registered.GetServerNickname();
            m["ps5"] = chiaki_target_is_ps5(registered.GetTarget());
            m["mac"] = registered.GetServerMAC().ToString();
        }
        out.append(m);
    }
    if(registered_discovered_ps4s >= settings->GetPS4RegisteredHostsRegistered())
        discovered_nicknames.append(QString("Main PS4 Console"));
    for (const auto &host : psn_hosts) {
        QVariantMap m;
        // Only list PSN remote hosts that aren't discovered locally
        bool discovered = false;
        for (int i = 0; i < discovered_nicknames.size(); ++i)
        {
            if (discovered_nicknames.at(i) == host.GetName())
                discovered = true;
        }
        for (int i = 0; i < waking_sleeping_nicknames.size(); ++i)
        {
            if (waking_sleeping_nicknames.at(i) == host.GetName())
                discovered = true;
        }
        if(discovered)
            continue;
        m["discovered"] = false;
        m["manual"] = false;
        m["display"] = true;
        m["name"] = host.GetName();
        m["duid"] = host.GetDuid();
        m["address"] = "";
        m["registered"] = true;
        m["ps5"] = host.IsPS5();
        out.append(m);
    }
    return out;
}

bool QmlBackend::autoConnect() const
{
    return false;
}

void QmlBackend::psnCancel(bool stop_thread)
{
    session->CancelPsnConnection(stop_thread);
}

void QmlBackend::checkPsnConnection(const ChiakiErrorCode &err)
{
    switch(err)
    {
        case CHIAKI_ERR_SUCCESS:
            setConnectState(PsnConnectState::LinkingConsole);
            psnSessionStart();
            break;
        case CHIAKI_ERR_HOST_DOWN:
            setConnectState(PsnConnectState::ConnectFailedStart);
            teardownSession();
            setDiscoveryEnabled(true);
            break;
        case CHIAKI_ERR_HOST_UNREACH:
            setConnectState(PsnConnectState::ConnectFailedConsoleUnreachable);
            teardownSession();
            setDiscoveryEnabled(true);
            break;
        default:
            setConnectState(PsnConnectState::ConnectFailed);
            teardownSession();
            setDiscoveryEnabled(true);
            break;
    }
}

void QmlBackend::psnSessionStart()
{
    startSession(true);
}

void QmlBackend::startSession(bool emit_session_changed)
{
    if (window)
        window->armVerbosePlaceboQuietWindow();

    applyStartupWindowSizing();
    if (emit_session_changed)
        prepareStartupPresentation(true);

    try {
        session->Start();
    } catch (const Exception &e) {
        if (window) {
            window->resetPlaceboQueue();
            window->requestOverlayUpdate();
        }
        teardownSession();
        emit sessionChanged(nullptr);
        emit error(tr("Stream failed"), tr("Failed to start Stream Session: %1").arg(e.what()));
        return;
    }

    if (emit_session_changed)
        emit sessionChanged(session);

    sleep_inhibit->inhibit();
}

void QmlBackend::createSession(const StreamSessionConnectInfo &connect_info)
{
    pending_recovered_frame.storeRelaxed(0);

    if (autoConnect()) {
        auto_connect_mac = {};
        emit autoConnectChanged();
    }

    if (session) {
        qCWarning(chiakiGui) << "Another session is already active";
        return;
    }

    session_info = connect_info;
    window->setStreamMaxFPS(connect_info.video_profile.max_fps);
    disable_zero_copy = !settings->GetUseZeroCopy();
    {
        QMutexLocker locker(&hw_transfer_state_mutex);
        logged_hw_transfer_formats.clear();
        logged_hw_transfer_failures.clear();
    }
    QStringList availableDecoders = settings_qml->availableDecoders();
    if (!session_info.hw_decoder.isEmpty()
        && session_info.hw_decoder != "auto"
        && session_info.hw_decoder != "none"
        && !availableDecoders.contains(session_info.hw_decoder)) {
        qCInfo(chiakiGui) << "Configured hw decoder" << session_info.hw_decoder
                          << "is not currently available, falling back to auto";
        session_info.hw_decoder = "auto";
    }
    bool use_opengl_renderer = window && window->runtimeRendererBackend() == static_cast<int>(RenderBackend::OpenGL);
    bool prefer_cuda = window && window->nvidiaCard() && availableDecoders.contains("cuda");
    auto fallbackVulkanDecoderForOpenGL = [&]() {
        if (!use_opengl_renderer || session_info.hw_decoder != "vulkan")
            return;

        bool fallbackApplied = false;
#if defined(Q_OS_LINUX)
        if (prefer_cuda)
        {
            qCInfo(chiakiGui) << "Renderer backend is OpenGL, falling back from vulkan decoder to cuda";
            session_info.hw_decoder = "cuda";
            fallbackApplied = true;
        }
        else
        if (availableDecoders.contains("vaapi"))
        {
            qCInfo(chiakiGui) << "Renderer backend is OpenGL, falling back from vulkan decoder to vaapi";
            session_info.hw_decoder = "vaapi";
            fallbackApplied = true;
        }
#elif defined(Q_OS_WIN)
        if (prefer_cuda)
        {
            qCInfo(chiakiGui) << "Renderer backend is OpenGL, falling back from vulkan decoder to cuda";
            session_info.hw_decoder = "cuda";
            fallbackApplied = true;
        }
        else
        if (availableDecoders.contains("d3d11va"))
        {
            qCInfo(chiakiGui) << "Renderer backend is OpenGL, falling back from vulkan decoder to d3d11va";
            session_info.hw_decoder = "d3d11va";
            fallbackApplied = true;
        }
#elif defined(Q_OS_MACOS)
        if (availableDecoders.contains("videotoolbox"))
        {
            qCInfo(chiakiGui) << "Renderer backend is OpenGL, falling back from vulkan decoder to videotoolbox";
            session_info.hw_decoder = "videotoolbox";
            fallbackApplied = true;
        }
#endif
        if (!fallbackApplied)
        {
            qCInfo(chiakiGui) << "Renderer backend is OpenGL, falling back from vulkan decoder to software decoder";
            session_info.hw_decoder.clear();
        }
    };
    if(session_info.hw_decoder == "auto")
    {
        session_info.hw_decoder = QString();
#if defined(Q_OS_LINUX)
        if(!use_opengl_renderer && availableDecoders.contains("vulkan"))
        {
            qCInfo(chiakiGui) << "Auto hw decoder selecting vulkan";
            session_info.hw_decoder = "vulkan";
        }
        else if(prefer_cuda)
        {
            qCInfo(chiakiGui) << "Auto hw decoder selecting cuda";
            session_info.hw_decoder = "cuda";
        }
        else if(availableDecoders.contains("vaapi"))
        {
            qCInfo(chiakiGui) << "Auto hw decoder selecting vaapi";
            session_info.hw_decoder = "vaapi";
        }
#elif defined(Q_OS_WIN)
        if(!use_opengl_renderer && availableDecoders.contains("vulkan"))
        {
            qCInfo(chiakiGui) << "Auto hw decoder selecting vulkan";
            session_info.hw_decoder = "vulkan";
        }
        else if(prefer_cuda)
        {
            qCInfo(chiakiGui) << "Auto hw decoder selecting cuda";
            session_info.hw_decoder = "cuda";
        }
        else if(availableDecoders.contains("d3d11va"))
        {
            qCInfo(chiakiGui) << "Auto hw decoder selecting d3d11va";
            session_info.hw_decoder = "d3d11va";
        }
#elif defined(Q_OS_MACOS)
        if(availableDecoders.contains("videotoolbox"))
        {
            qCInfo(chiakiGui) << "Auto hw decoder selecting videotoolbox";
            session_info.hw_decoder = "videotoolbox";
        }
#endif
    }
    fallbackVulkanDecoderForOpenGL();
    if (session_info.hw_decoder == "vulkan") {
        session_info.hw_device_ctx = window->vulkanHwDeviceCtx();
        if (!session_info.hw_device_ctx)
        {
            session_info.hw_decoder.clear();
            qCInfo(chiakiGui) << "vulkan video decoding not supported by your gpu driver, retrying other hw video decoders";
#if defined(Q_OS_LINUX)
            if(prefer_cuda)
            {
                qCInfo(chiakiGui) << "Falling back to cuda";
                session_info.hw_decoder = "cuda";
            }
            else if(availableDecoders.contains("vaapi"))
            {
                qCInfo(chiakiGui) << "Falling back to vaapi";
                session_info.hw_decoder = "vaapi";
            }
#elif defined(Q_OS_WIN)
            if(prefer_cuda)
            {
                qCInfo(chiakiGui) << "Falling back to cuda";
                session_info.hw_decoder = "cuda";
            }
            else if(availableDecoders.contains("d3d11va"))
            {
                qCInfo(chiakiGui) << "Falling back to d3d11va";
                session_info.hw_decoder = "d3d11va";
            }
#endif
        }
        if(session_info.hw_decoder.isEmpty())
            qCInfo(chiakiGui) << "Falling back to software decoder";
    }

    try {
        session = new StreamSession(session_info, this);
    } catch (const Exception &e) {
        emit error(tr("Stream failed"), tr("Failed to initialize Stream Session: %1").arg(e.what()));
        return;
    }

    connect(session, &StreamSession::FfmpegFrameAvailable, frame_thread->parent(), [this, use_opengl_renderer]() {
        ChiakiFfmpegDecoder *decoder = session->GetFfmpegDecoder();
        if (!decoder) {
            qCCritical(chiakiGui) << "Session has no FFmpeg decoder";
            return;
        }
        int32_t frames_lost;
        ChiakiFfmpegFrame frame = chiaki_ffmpeg_decoder_pull_frame(decoder, &frames_lost);
        if (!frame.frame)
            return;
        logDecoderDeliveryStats(static_cast<qint64>(chiaki_time_now_monotonic_us()), frames_lost, frame.recovered);
        logDecoderFramePtsStats(static_cast<qint64>(chiaki_time_now_monotonic_us()), frame.pts, frame.duration);
        if (frame.recovered)
            pending_recovered_frame.storeRelaxed(1);

        const qint64 prepare_begin_us = static_cast<qint64>(chiaki_time_now_monotonic_us());
        if (!prepareFrameForPresentation(frame, use_opengl_renderer))
        {
            av_frame_free(&frame.frame);
            return;
        }
        const qint64 prepare_end_us = static_cast<qint64>(chiaki_time_now_monotonic_us());
        if (prepare_end_us >= prepare_begin_us && prepare_end_us - prepare_begin_us >= 5000) {
            CHIAKI_NOISY_DEBUG().nospace()
                << "[decode] prepare_frame_us=" << (prepare_end_us - prepare_begin_us)
                << " pts=" << frame.pts;
        }

        if (pending_recovered_frame.fetchAndStoreRelaxed(0) != 0) {
            frame.recovered = true;
        }

        const qint64 delivery_us = static_cast<qint64>(chiaki_time_now_monotonic_us());
        QmlMainWindow *target_window = window;
        QMetaObject::invokeMethod(target_window, [target_window, frame, frames_lost, delivery_us]() mutable {
            target_window->presentFrame(frame, frames_lost, delivery_us);
        });
    });

    StreamSession *session_for_connections = session;
    connect(session, &StreamSession::SessionQuit, this, [this, session_for_connections](ChiakiQuitReason reason, const QString &reason_str) {
        if (session != session_for_connections)
            return;

        if (chiaki_quit_reason_is_error(reason)) {
            QString m = tr("Chiaki Session has quit") + ":\n" + chiaki_quit_reason_string(reason);
            if (!reason_str.isEmpty())
                m += "\n" + tr("Reason") + ": \"" + reason_str + "\"";
            emit sessionError(tr("Session has quit"), m);
        }

        chiaki_log_mutex.lock();
        chiaki_log_ctx = nullptr;
        chiaki_log_mutex.unlock();
        pending_recovered_frame.storeRelaxed(0);
        {
            QMutexLocker locker(&hw_transfer_state_mutex);
            logged_hw_transfer_formats.clear();
            logged_hw_transfer_failures.clear();
        }

        teardownSession();
        emit sessionChanged(session);

        sleep_inhibit->release();
        setDiscoveryEnabled(true);
#ifdef Q_OS_WINDOWS
        qCInfo(chiakiGui) << "Checking sleep state: ";
        if(windows_wake_sleep->getWakeState() == WindowsWakeState::Awake)
            QTimer::singleShot(2000, this, &QmlBackend::resumeFromSleep);
        else
            windows_wake_sleep->setWakeState(WindowsWakeState::Sleeping);
#endif
    });

    connect(session, &StreamSession::LoginPINRequested, this, [this, connect_info](bool incorrect) {
        if (!connect_info.initial_login_pin.isEmpty() && incorrect == false)
            session->SetLoginPIN(connect_info.initial_login_pin);
        else
            emit sessionPinDialogRequested();
    });

    connect(session, &StreamSession::DataHolepunchProgress, this, [this](bool finished) {
        if(finished)
        {
            setConnectState(PsnConnectState::DataConnectionFinished);
        }
        else
            setConnectState(PsnConnectState::DataConnectionStart);
    });

    connect(session, &StreamSession::NicknameReceived, this, &QmlBackend::checkNickname);

    connect(session, &StreamSession::AutoRegistSucceeded, this, &QmlBackend::finishAutoRegister);

    connect(session, &StreamSession::ConnectedChanged, this, [this, session_for_connections]() {
        if (session != session_for_connections)
            return;

        if (session_for_connections->IsConnected())
            setDiscoveryEnabled(false);
    });
    chiaki_log_mutex.lock();
    chiaki_log_ctx = session->GetChiakiLog();
    chiaki_log_mutex.unlock();

    if(connect_info.duid.isEmpty())
    {
        if(!wakeup_nickname.isEmpty())
        {
            wakeup_start = true;
            wakeup_start_timer->start(WAKEUP_WAIT_SECONDS * 1000);
            wakeup_resend_timer->start();
            emit wakeupStartInitiated();
            QTimer::singleShot(0, this, &QmlBackend::updateDiscoveryHosts);
        }
        else
        {
            startSession(true);
        }
    }
    else
    {
        setDiscoveryEnabled(false);
        emit showPsnView();
        if(session_info.auto_regist)
            setConnectState(PsnConnectState::RegisteringConsole);
        else
            setConnectState(PsnConnectState::InitiatingConnection);
            emit psnConnect(session, session_info.duid, chiaki_target_is_ps5(session_info.target));
    }
}

bool QmlBackend::closeRequested()
{
    if (!session)
        return true;

    bool stop = true;
    if (session->IsConnected()) {
        switch (settings->GetDisconnectAction()) {
        case DisconnectAction::Ask:
            stop = false;
            emit sessionStopDialogRequested();
            break;
        case DisconnectAction::AlwaysSleep:
            session->GoToBed();
            break;
        default:
            break;
        }
    }

    if (stop)
        session->Stop();

    return false;
}

void QmlBackend::deleteHost(int index)
{
    auto server = displayServerAt(index);
    auto id = server.manual_host.GetID();
    if (!server.valid || (id < 0))
        return;
    settings->RemoveManualHost(id);
}

void QmlBackend::wakeUpHost(int index, QString nickname)
{
    auto server = displayServerAt(index);
    if (!server.valid)
        return;
    if (!server.registered)
        return;
    if (!nickname.isEmpty())
    {
        waking_sleeping_nicknames.append(nickname);
        QTimer::singleShot(WAKEUP_PSN_IGNORE_SECONDS * 1000, [this, nickname]{
            waking_sleeping_nicknames.removeOne(nickname);
            emit hostsChanged();
        });
    }
    const QString wake_host = server.GetHostAddr();
    const QByteArray wake_regist_key = server.registered_host.GetRPRegistKey();
    const bool wake_ps5 = server.IsPS5();
    QTimer::singleShot(0, this, [this, wake_host, wake_regist_key, wake_ps5]() {
        if(!sendWakeup(wake_host, wake_regist_key, wake_ps5))
            qCWarning(chiakiGui) << "Couldn't wakeup server";
    });
}

void QmlBackend::setConsolePin(int index, QString console_pin)
{
    auto server = displayServerAt(index);
    if (!server.valid)
        return;
    server.registered_host.SetConsolePin(server.registered_host, std::move(console_pin));
    settings->AddRegisteredHost(server.registered_host);
}

void QmlBackend::addManualHost(int index, const QString &address)
{
    HostMAC hmac;
    QList<RegisteredHost> registered_hosts = settings->GetRegisteredHosts();
    bool registered = (index >= 0 && (index < registered_hosts.length()));
    if (registered)
        hmac = registered_hosts.at(index).GetServerMAC();
    ManualHost host(-1, address, registered, hmac);
    settings->SetManualHost(host);
}

void QmlBackend::hideHost(const QString &mac_string, const QString &host_nickname)
{
    QByteArray mac_array = QByteArray::fromHex(mac_string.toUtf8());
    if (mac_array.size() != 6)
    {
        qCCritical(chiakiGui) << "Invalid host mac:" << mac_string.toUtf8();
        qCCritical(chiakiGui) << "Aborting hidden host creation because mac string couldn't be converted to a valid host mac!";
        qCCritical(chiakiGui) << "Received an array of unexpected size. Expected: 6 bytes, Received:" << mac_array.size() << "bytes";
        return;
    }
    HostMAC mac((const uint8_t *)mac_array.constData());
    HiddenHost hidden_host(mac, host_nickname);
    settings->AddHiddenHost(hidden_host);
    emit hostsChanged();
}

void QmlBackend::unhideHost(const QString &mac_string)
{
    QByteArray mac_array = QByteArray::fromHex(mac_string.toUtf8());
    const char *mac_ptr = mac_array.constData();
    if (strlen(mac_ptr) != 6)
    {
        qCCritical(chiakiGui) << " Aborting hidden host creation because mac string couldn't be converted to a valid host mac!";
        return;
    }
    HostMAC mac((const uint8_t *)mac_ptr);
    settings->RemoveHiddenHost(mac);
    emit hostsChanged();
}

QVariantList QmlBackend::hiddenHosts() const
{
    QVariantList out;
    for (const auto &host : settings->GetHiddenHosts()) {
        QVariantMap m;
        m["name"] = host.GetNickname();
        m["mac"] = host.GetMAC().ToString();
        out.append(m);
    }
    return out;
}


bool QmlBackend::registerHost(const QString &host, const QString &psn_id, const QString &pin, const QString &cpin, bool broadcast, int target, const QJSValue &callback)
{
    ChiakiRegistInfo info = {};
    QByteArray hostb = host.toUtf8();
    info.host = hostb.constData();
    info.target = static_cast<ChiakiTarget>(target);
    info.broadcast = broadcast;
    info.pin = (uint32_t)pin.toULong();
    info.console_pin = (uint32_t)cpin.toULong();
    info.holepunch_info = nullptr;
    info.rudp = nullptr;
    QByteArray psn_idb;
    if (target == CHIAKI_TARGET_PS4_8) {
        psn_idb = psn_id.toUtf8();
        info.psn_online_id = psn_idb.constData();
    } else {
        QByteArray account_id = QByteArray::fromBase64(psn_id.toUtf8());
        if (account_id.size() != CHIAKI_PSN_ACCOUNT_ID_SIZE) {
            emit error(tr("Invalid Account-ID"), tr("The PSN Account-ID must be exactly %1 bytes encoded as base64.").arg(CHIAKI_PSN_ACCOUNT_ID_SIZE));
            return false;
        }
        info.psn_online_id = nullptr;
        memcpy(info.psn_account_id, account_id.constData(), CHIAKI_PSN_ACCOUNT_ID_SIZE);
    }
    auto regist = new QmlRegist(info, settings->GetLogLevelMask(), this);
    connect(regist, &QmlRegist::log, this, [callback](ChiakiLogLevel level, QString msg) {
        QJSValue cb = callback;
        if (cb.isCallable())
            cb.call({QString("[%1] %2").arg(chiaki_log_level_char(level)).arg(msg), true, false});
    });
    connect(regist, &QmlRegist::failed, this, [this, callback]() {
        QJSValue cb = callback;
        if (cb.isCallable())
            cb.call({QString(), false, true});

        regist_dialog_server = {};
    });
    connect(regist, &QmlRegist::success, this, [this, host, callback](const RegisteredHost &rhost) {
        QJSValue cb = callback;
        if (cb.isCallable())
            cb.call({QString(), true, true});

        settings->AddRegisteredHost(rhost);
        if(regist_dialog_server.discovered == false)
        {
            ManualHost manual_host = regist_dialog_server.manual_host;
            if(manual_host.GetHost().isEmpty())
                manual_host.SetHost(host);
            manual_host.Register(rhost);
            settings->SetManualHost(manual_host);
        }
    });
    return true;
}

void QmlBackend::autoRegister()
{
    const auto &server = regist_dialog_server;
    resume_session = false;
    StreamSessionConnectInfo info(
            settings,
            server.discovery_host.target,
            QString(),
            QString(),
            QByteArray(),
            QByteArray(),
            0,
            server.duid,
            true,
            false,
            false,
            false);

    QString expiry_s = settings->GetPsnAuthTokenExpiry();
    QString refresh = settings->GetPsnRefreshToken();
    if(expiry_s.isEmpty() || refresh.isEmpty())
        return;
    QDateTime expiry = QDateTime::fromString(expiry_s, settings->GetTimeFormat());
    // give 1 minute buffer
    QDateTime now = QDateTime::currentDateTime().addSecs(60);
    if(now.secsTo(expiry) < 1)
    {
        PSNToken *psnToken = new PSNToken(settings, this);
        connect(psnToken, &PSNToken::PSNTokenError, this, [this](const QString &error) {
            qCWarning(chiakiGui) << "Could not refresh token. Automatic PSN Connection Unavailable!" << error;
        });
        connect(psnToken, &PSNToken::UnauthorizedError, this, &QmlBackend::psnCredsExpired);
        connect(psnToken, &PSNToken::PSNTokenSuccess, this, []() {
            qCWarning(chiakiGui) << "PSN Remote Connection Tokens Refreshed.";
        });
        connect(psnToken, &PSNToken::PSNTokenSuccess, this, [this, info]() {
            createSession(info);
        });
        connect(psnToken, &PSNToken::Finished, psnToken, &QObject::deleteLater);
        QString refresh_token = settings->GetPsnRefreshToken();
        psnToken->RefreshPsnToken(std::move(refresh_token));
    }
    else
        createSession(info);
}

void QmlBackend::finishAutoRegister(const ChiakiRegisteredHost &host)
{
    QString nickname(host.server_nickname);
    if(session_info.auto_regist && !regist_dialog_server.discovery_host.ps5 && regist_dialog_server.discovery_host.host_name != nickname)
    {
        emit error(tr("PS4 Console Not Main"), tr("Can't proceed...%1 is not your main PS4 console in PSN").arg(regist_dialog_server.discovery_host.host_name));
        return;
    }
    settings->AddRegisteredHost(host);
    if(session_info.auto_regist)
        setConnectState(PsnConnectState::RegistrationFinished);
    updatePsnHosts();
}

#ifdef CHIAKI_HAVE_WEBENGINE
void QmlBackend::clearCookies(QQuickWebEngineProfile *profile)
{
    auto cookieStore = profile->cookieStore();
    cookieStore->deleteAllCookies();
}

void QmlBackend::setWebEngineHints(QQuickWebEngineProfile *profile)
{
    QDate starting_release_date(2025, 02, 18);
    QDate today = QDate::currentDate();
    auto daysSinceStart = starting_release_date.daysTo(today);
    qint64 versionsSinceStart = daysSinceStart / 28;
    qint64 release = 133 + versionsSinceStart;
    QString chrome_version = QString::number(release);
    auto userAgent = profile->httpUserAgent();
    userAgent = userAgent.replace(QRegularExpression(" \\bQtWebEngine[^ ]*\\b"), "");
    userAgent = userAgent.replace(QRegularExpression("\\bChrome[^ ]*\\b"), QString("Chrome/%1.0.0.0").arg(chrome_version));
#ifdef Q_OS_WINDOWS
    userAgent = userAgent.replace("Windows NT 6.2", "Windows NT 10.0");
    userAgent += QString(" Edg/%1.0.0.0").arg(chrome_version);
#endif
    profile->setHttpUserAgent(userAgent);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    auto hints = profile->clientHints();
    hints->setFullVersion(QString("%1.0.0.0").arg(chrome_version));
    QMap<QString, QVariant> fullVersionList;
    fullVersionList.insert("Not A(Brand", "99.0.0.0");
#ifdef Q_OS_WINDOWS
    fullVersionList.insert("Microsoft Edge", QString("%1.0.0.0").arg(chrome_version));
#else
    fullVersionList.insert("Google Chrome", QString("%1.0.0.0").arg(chrome_version));
#endif
    fullVersionList.insert("Chromium", QString("%1.0.0.0").arg(chrome_version));
    hints->setFullVersionList(fullVersionList);
#endif
    request_interceptor = new SecUaRequestInterceptor(chrome_version);
    profile->setUrlRequestInterceptor(request_interceptor);
}
#endif

void QmlBackend::connectToHost(int index, QString nickname)
{
    window->setWindowAdjustable(false);
    auto server = displayServerAt(index);
    if (!server.valid)
        return;

    if (!server.registered) {
        regist_dialog_server = server;
        emit registDialogRequested(server.GetHostAddr(), server.IsPS5(), server.duid);
        return;
    }

    if (server.discovered && server.discovery_host.state == CHIAKI_DISCOVERY_HOST_STATE_STANDBY)
    {
        const QString wake_host = server.GetHostAddr();
        const QByteArray wake_regist_key = server.registered_host.GetRPRegistKey();
        const bool wake_ps5 = server.IsPS5();
        if(!sendWakeup(wake_host, wake_regist_key, wake_ps5))
        {
            qCWarning(chiakiGui) << "Couldn't wakeup server";
            window->setWindowAdjustable(true);
            return;
        }
        if(nickname.isEmpty())
        {
            qCWarning(chiakiGui) << "No nickname given for registered connection, not connecting...";
            return;
        }
        waking_sleeping_nicknames.append(nickname);
        QTimer::singleShot(WAKEUP_PSN_IGNORE_SECONDS * 1000, [this, nickname]{
            waking_sleeping_nicknames.removeOne(nickname);
            emit hostsChanged();
        });
        wakeup_nickname = nickname;
    }

    bool fullscreen = false, zoom = false, stretch = false;
    switch (settings->GetWindowType()) {
    case WindowType::SelectedResolution:
        break;
    case WindowType::CustomResolution:
        break;
    case WindowType::AdjustableResolution:
        break;
    case WindowType::Fullscreen:
        fullscreen = true;
        break;
    case WindowType::Zoom:
        zoom = true;
        break;
    case WindowType::Stretch:
        stretch = true;
        break;
    default:
        break;
    }
    emit windowTypeUpdated(settings->GetWindowType());

    resume_session = false;
    if(server.duid.isEmpty())
    {
        QString host = server.GetHostAddr();
        StreamSessionConnectInfo info(
                settings,
                server.registered_host.GetTarget(),
                std::move(host),
                std::move(nickname),
                server.registered_host.GetRPRegistKey(),
                server.registered_host.GetRPKey(),
                server.registered_host.GetConsolePin(),
                server.duid,
                false,
                fullscreen,
                zoom,
                stretch);
        createSession(info);
    }
    else
    {
        StreamSessionConnectInfo info(
                settings,
                server.psn_host.GetTarget(),
                QString(),
                QString(),
                QByteArray(),
                QByteArray(),
                server.registered_host.GetConsolePin(),
                server.duid,
                false,
                fullscreen,
                zoom,
                stretch);

        QString expiry_s = settings->GetPsnAuthTokenExpiry();
        QString refresh = settings->GetPsnRefreshToken();
        if(expiry_s.isEmpty() || refresh.isEmpty())
            return;
        QDateTime expiry = QDateTime::fromString(expiry_s, settings->GetTimeFormat());
        // give 1 minute buffer
        QDateTime now = QDateTime::currentDateTime().addSecs(60);
        if(now.secsTo(expiry) < 1)
        {
            PSNToken *psnToken = new PSNToken(settings, this);
            connect(psnToken, &PSNToken::PSNTokenError, this, [this](const QString &error) {
                qCWarning(chiakiGui) << "Could not refresh token. Automatic PSN Connection Unavailable!" << error;
            });
            connect(psnToken, &PSNToken::UnauthorizedError, this, &QmlBackend::psnCredsExpired);
            connect(psnToken, &PSNToken::PSNTokenSuccess, this, []() {
                qCWarning(chiakiGui) << "PSN Remote Connection Tokens Refreshed.";
            });
            connect(psnToken, &PSNToken::PSNTokenSuccess, this, [this, info]() {
                createSession(info);
            });
                connect(psnToken, &PSNToken::Finished, psnToken, &QObject::deleteLater);
            QString refresh_token = settings->GetPsnRefreshToken();
            psnToken->RefreshPsnToken(std::move(refresh_token));
        }
        else
            createSession(info);
    }
}

void QmlBackend::stopSession(bool sleep)
{
    if (!session)
        return;

    if (!session_info.nickname.isEmpty())
    {
        waking_sleeping_nicknames.append(session_info.nickname);
        QTimer::singleShot(WAKEUP_PSN_IGNORE_SECONDS * 1000, [this]{
            waking_sleeping_nicknames.removeOne(session_info.nickname);
            emit hostsChanged();
        });
    }

    if (sleep)
        session->GoToBed();

    session->Stop();
}

void QmlBackend::sessionGoHome()
{
    if (!session)
        return;

    session->GoHome();
}

void QmlBackend::enterPin(const QString &pin)
{
    qCInfo(chiakiGui) << "Set login pin";
    if (session)
        session->SetLoginPIN(pin);
}

QUrl QmlBackend::psnLoginUrl() const
{
    size_t duid_size = CHIAKI_DUID_STR_SIZE;
    char duid[duid_size];
    chiaki_holepunch_generate_client_device_uid(duid, &duid_size);
    return QUrl(PSNAuth::LOGIN_URL + "duid=" + QString(duid) + "&");
}

QUrl QmlBackend::psnQrLoginUrl() const
{
    size_t duid_size = CHIAKI_DUID_STR_SIZE;
    char duid[duid_size];
    chiaki_holepunch_generate_client_device_uid(duid, &duid_size);
    QString url = QString(
        "https://ca.account.sony.com/api/authz/v3/oauth/authorize"
        "?access_type=offline"
        "&client_id=%1"
        "&redirect_uri=https://remoteplay.dl.playstation.net/remoteplay/redirect"
        "&response_type=code"
        "&scope=psn%3Aclientapp%20referenceDataService%3AcountryConfig.read%20pushNotification%3AwebSocket.desktop.connect%20sessionManager%3AremotePlaySession.system.update"
        "&duid=%2"
        "&ui=dsb"
        "&request_locale=zh_CN"
        "&elements_visibility=showPSSignIn,showSystemVoice"
        "&disableQRCodeFocus=false"
        "&useQRPdrLink=true"
        "&useQRExternalLink=true"
        "&prompt=login").arg(PSNAuth::CLIENT_ID, QString(duid));
    return QUrl(url);
}

bool QmlBackend::openWebView2Login(bool token_mode, bool fresh_session)
{
#ifdef Q_OS_WINDOWS
    webview2_token_mode = token_mode;
    QString base_dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/webview2_sessions";
    QDir sessions_dir(base_dir);
    if (!sessions_dir.exists())
        sessions_dir.mkpath(".");

    QString data_dir;
    if (fresh_session) {
        // Best-effort cleanup of stale login profiles so Sony always presents a fresh QR/login page
        const auto entries = sessions_dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &name : entries) {
            QDir old_dir(sessions_dir.filePath(name));
            old_dir.removeRecursively();
        }
        data_dir = sessions_dir.filePath(QString("s_%1").arg(QDateTime::currentMSecsSinceEpoch()));
    } else {
        data_dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/webview2";
    }

    std::string err;
    if (!webview2_login.start(psnQrLoginUrl().toString().toStdString(), data_dir.toStdString(), err)) {
        emit webView2LoginFailed(QString::fromStdString(err), token_mode);
        return false;
    }
    webview2_poll_timer->start();
    return true;
#else
    Q_UNUSED(token_mode);
    Q_UNUSED(fresh_session);
    return false;
#endif
}

void QmlBackend::cancelWebView2Login()
{
#ifdef Q_OS_WINDOWS
    if (webview2_poll_timer)
        webview2_poll_timer->stop();
    webview2_login.cancel();
#endif
}

bool QmlBackend::handlePsnLoginRedirect(const QUrl &url)
{
    if (!url.toString().startsWith(QString::fromStdString(PSNAuth::REDIRECT_PAGE)))
    {
        emit psnLoginAccountIdError(QString("Redirect URL invalid does not start with:\n") + QString::fromStdString(PSNAuth::REDIRECT_PAGE));
        return false;
    }

    const QString code = QUrlQuery(url).queryItemValue("code");
    if (code.isEmpty()) {
        qCWarning(chiakiGui) << "Invalid code from redirect url";
        emit psnLoginAccountIdError("Redirect URL invalid");
        return false;
    }
    PSNAccountID *psnId = new PSNAccountID(settings, this);
    connect(psnId, &PSNAccountID::AccountIDResponse, this, [this](const QString &accountId) {
        emit psnLoginAccountIdDone(accountId);
        refreshPsnPlayHistory(true);
        refreshPsnFriends(true);
    });
    connect(psnId, &PSNAccountID::AccountIDResponse, this, &QmlBackend::updatePsnHosts);
    connect(psnId, &PSNAccountID::AccountIDError, [this](const QString &error) {
        qCWarning(chiakiGui) << "Could not retrieve psn token or account Id!" << error;
        emit psnLoginAccountIdError(error);
    });
    connect(psnId, &PSNAccountID::Finished, psnId, &QObject::deleteLater);
    const QString npsso = pending_webview2_npsso;
    pending_webview2_npsso.clear();
    psnId->GetPsnAccountId(code, npsso);
    emit psnTokenChanged();
    return true;
}

void QmlBackend::stopAutoConnect()
{
    auto_connect_mac = {};
    if(!wakeup_nickname.isEmpty())
    {
        wakeup_start_timer->stop();
        wakeup_nickname.clear();
        if(wakeup_start)
        {
            wakeup_start = false;
            teardownSession();
        }
    }
    emit autoConnectChanged();
}

QmlBackend::DisplayServer QmlBackend::displayServerAt(int index) const
{
    if (index < 0)
        return {};
    auto discovered = discovery_manager.GetHosts();
    auto manual = settings->GetManualHosts();
    if (index < discovered.size()) {
        DisplayServer server;
        server.valid = true;
        server.discovered = true;
        server.discovery_host = discovered.at(index);
        auto host_mac = server.discovery_host.GetHostMAC();
        server.registered = settings->GetRegisteredHostRegistered(host_mac);
        QString duid = "";
        if(!server.registered)
        {
            if(psn_nickname_hosts.contains(server.discovery_host.host_name))
                duid = psn_nickname_hosts.value(server.discovery_host.host_name).GetDuid();
            else if(!server.discovery_host.ps5)
                duid =  psn_nickname_hosts.value(QString("Main PS4 Console")).GetDuid();
        }
        server.duid = std::move(duid);
        if (server.registered)
            server.registered_host = settings->GetRegisteredHost(host_mac);
        for (int i = 0; i < manual.size(); i++)
        {
            const auto &manual_host = manual.at(i);
            if(manual_host.GetRegistered() && manual_host.GetMAC() == host_mac && manual_host.GetHost() == server.discovery_host.host_addr)
            {
                server.manual_host = std::move(manual_host);
                break;
            }
        }
        return server;
    }
    index -= discovered.size();
    if (index < manual.size()) {
        DisplayServer server;
        server.valid = true;
        server.discovered = false;
        server.manual_host = manual.at(index);
        server.registered = false;
        server.duid = QString();
        if (server.manual_host.GetRegistered() && settings->GetRegisteredHostRegistered(server.manual_host.GetMAC())) {
            server.registered = true;
            server.registered_host = settings->GetRegisteredHost(server.manual_host.GetMAC());
        }
        return server;
    }
    index -= manual.size();
    if (index < psn_hosts.count())
    {
        DisplayServer server;

        QMapIterator<QString, PsnHost> i(psn_hosts);
        size_t j = 0;
        while (i.hasNext())
        {
            i.next();
            PsnHost psn_host = i.value();
            bool hidden = false;
            for (const auto &host : discovery_manager.GetHosts())
            {
                if(host.host_name == psn_host.GetName())
                    hidden = true;
            }
            if(hidden)
                continue;
            if(j == index)
            {
                server.valid = true;
                server.discovered = false;
                server.psn_host = std::move(psn_host);
                server.duid = i.key();
                server.registered = true;
                if (settings->GetNicknameRegisteredHostRegistered(server.psn_host.GetName()))
                    server.registered_host = settings->GetNicknameRegisteredHost(server.psn_host.GetName());
                return server;
            }
            j++;
        }
        return {};
    }
    return {};
}

bool QmlBackend::sendWakeup(const DisplayServer &server)
{
    if (!server.registered)
        return false;
    return sendWakeup(server.GetHostAddr(), server.registered_host.GetRPRegistKey(), server.IsPS5());
}

bool QmlBackend::sendWakeup(const QString &host, const QByteArray &regist_key, bool ps5)
{
    try {
        discovery_manager.SendWakeup(host, regist_key, ps5);
        return true;
    } catch (const Exception &e) {
        emit error(tr("Wakeup failed"), tr("Failed to send Wakeup packet:\n%1").arg(e.what()));
        return false;
    }
}

void QmlBackend::setAllowJoystickBackgroundEvents()
{
    ControllerManager::GetInstance()->SetAllowJoystickBackgroundEvents(settings->GetAllowJoystickBackgroundEvents());
}

void QmlBackend::setIsAppActive()
{
    ControllerManager::GetInstance()->SetIsAppActive(window->isActive());
}

uint32_t QmlBackend::getStreamShortcut() const
{
    if(!settings->GetStreamMenuEnabled())
        return 0;
	uint32_t stream_menu_shortcut1 = settings->GetStreamMenuShortcut1();
	if(stream_menu_shortcut1 > 0)
		stream_menu_shortcut1 = 1 << (stream_menu_shortcut1 - 1);
	uint32_t stream_menu_shortcut2 = settings->GetStreamMenuShortcut2();
	if(stream_menu_shortcut2 > 0)
		stream_menu_shortcut2 = 1 << (stream_menu_shortcut2 - 1);
	uint32_t stream_menu_shortcut3 = settings->GetStreamMenuShortcut3();
	if(stream_menu_shortcut3 > 0)
		stream_menu_shortcut3 = 1 << (stream_menu_shortcut3 - 1);
	uint32_t stream_menu_shortcut4 = settings->GetStreamMenuShortcut4();
	if(stream_menu_shortcut4 > 0)
		stream_menu_shortcut4 = 1 << (stream_menu_shortcut4 - 1);
    uint32_t shortcut = stream_menu_shortcut1 | stream_menu_shortcut2 | stream_menu_shortcut3 | stream_menu_shortcut4;
    return shortcut;
}

void QmlBackend::updateStreamShortcut()
{
    uint32_t shortcut = getStreamShortcut();
    for (const auto &controller : std::as_const(controllers)) {
       controller->setEscapeShortcut(shortcut);
    }
}

void QmlBackend::updateControllers()
{
    bool changed = false;
    QMap<QString,QString> controller_mappings = settings->GetControllerMappings();
    for (auto it = controllers.begin(); it != controllers.end();) {
        if (ControllerManager::GetInstance()->GetAvailableControllers().contains(it.key())) {
            it++;
            continue;
        }
        if(it.key() == controller_mapping_id)
        {
            controller_mapping_controller = nullptr;
            controllerMappingQuit();
        }
        QString vidpid = it.value()->GetVIDPID();
        QString guid = it.value()->GetGUID();
        it.value()->deleteLater();
        it = controllers.erase(it);
        changed = true;
    }
    uint32_t stream_shortcut = getStreamShortcut();
    for (auto id : ControllerManager::GetInstance()->GetAvailableControllers()) {
        if (controllers.contains(id))
            continue;
        auto controller = ControllerManager::GetInstance()->OpenController(id);
        if (!controller)
            continue;
        controllers[id] = new QmlController(controller, stream_shortcut ,window, this);
        QString vidpid = controller->GetVIDPIDString();
        QString guid = controller->GetGUIDString();
        QStringList existing_vidpid;
        if(controller_guids_to_update.contains(vidpid))
            existing_vidpid.append(controller_guids_to_update.value(vidpid));
        existing_vidpid.append(guid);
        controller_guids_to_update.insert(vidpid, existing_vidpid);
        // replace old guid with new vid/pid
        if(controller_mappings.contains(guid))
        {
            QString old_mapping = controller_mappings.value(guid);
            qsizetype guid_string_length = old_mapping.indexOf(",") + 1;
            old_mapping.remove(0, guid_string_length);
            settings->RemoveControllerMapping(guid);
            settings->SetControllerMapping(vidpid, old_mapping);
            qCInfo(chiakiGui) << "Migrated controller mapping from platform-specific GUID: " << guid << " to platform-agnostic VID/PID: " << vidpid;
        }
        controller_guids_to_update.insert(vidpid, existing_vidpid);
        connect(controller, &Controller::UpdatingControllerMapping, this, &QmlBackend::controllerMappingUpdate);
        connect(controller, &Controller::NewButtonMapping, this, &QmlBackend::controllerMappingChangeButton);
        changed = true;
    }
    if (changed)
        emit controllersChanged();
}

void QmlBackend::setControllerMappingDefaultMapping(bool is_default_mapping)
{
    if(controller_mapping_default_mapping != is_default_mapping)
    {
        controller_mapping_default_mapping = is_default_mapping;
        emit controllerMappingDefaultMappingChanged();
    }
}

void QmlBackend::setControllerMappingAltered(bool altered)
{
    if(controller_mapping_altered != altered)
    {
        controller_mapping_altered = altered;
        emit controllerMappingAlteredChanged();
    }
}

void QmlBackend::setControllerMappingInProgress(bool is_in_progress)
{
    if(controller_mapping_in_progress != is_in_progress)
    {
        controller_mapping_in_progress = is_in_progress;
        emit controllerMappingInProgressChanged();
    }
}

void QmlBackend::setEnableAnalogStickMapping(bool enabled)
{
    if(enable_analog_stick_mapping != enabled)
    {
        if(controller_mapping_in_progress && controller_mapping_controller)
            controller_mapping_controller->EnableAnalogStickMapping(enabled);
        enable_analog_stick_mapping = enabled;
        emit enableAnalogStickMappingChanged();
    }
}

QVariantList QmlBackend::currentControllerMapping() const
{
    QVariantList out;
    if(!controller_mapping_in_progress)
        return out;
	QMap<int, QStringList> result =
	{
		{CHIAKI_CONTROLLER_BUTTON_CROSS     , controller_mapping_controller_mappings.contains("a") ? controller_mapping_controller_mappings.value("a") : QStringList()},
		{CHIAKI_CONTROLLER_BUTTON_MOON      , controller_mapping_controller_mappings.contains("b") ? controller_mapping_controller_mappings.value("b") : QStringList()},
		{CHIAKI_CONTROLLER_BUTTON_BOX       , controller_mapping_controller_mappings.contains("x") ? controller_mapping_controller_mappings.value("x") : QStringList()},
		{CHIAKI_CONTROLLER_BUTTON_PYRAMID   , controller_mapping_controller_mappings.contains("y") ? controller_mapping_controller_mappings.value("y") : QStringList()},
		{CHIAKI_CONTROLLER_BUTTON_DPAD_LEFT , controller_mapping_controller_mappings.contains("dpleft") ? controller_mapping_controller_mappings.value("dpleft") : QStringList()},
		{CHIAKI_CONTROLLER_BUTTON_DPAD_RIGHT, controller_mapping_controller_mappings.contains("dpright") ? controller_mapping_controller_mappings.value("dpright") : QStringList()},
		{CHIAKI_CONTROLLER_BUTTON_DPAD_UP   , controller_mapping_controller_mappings.contains("dpup") ? controller_mapping_controller_mappings.value("dpup") : QStringList()},
		{CHIAKI_CONTROLLER_BUTTON_DPAD_DOWN , controller_mapping_controller_mappings.contains("dpdown") ? controller_mapping_controller_mappings.value("dpdown") : QStringList()},
		{CHIAKI_CONTROLLER_BUTTON_L1        , controller_mapping_controller_mappings.contains("leftshoulder") ? controller_mapping_controller_mappings.value("leftshoulder") : QStringList()},
		{CHIAKI_CONTROLLER_BUTTON_R1        , controller_mapping_controller_mappings.contains("rightshoulder") ? controller_mapping_controller_mappings.value("rightshoulder") : QStringList()},
		{CHIAKI_CONTROLLER_BUTTON_L3        , controller_mapping_controller_mappings.contains("leftstick") ? controller_mapping_controller_mappings.value("leftstick") : QStringList()},
		{CHIAKI_CONTROLLER_BUTTON_R3        , controller_mapping_controller_mappings.contains("rightstick") ? controller_mapping_controller_mappings.value("rightstick") : QStringList()},
		{CHIAKI_CONTROLLER_BUTTON_OPTIONS   , controller_mapping_controller_mappings.contains("start") ? controller_mapping_controller_mappings.value("start") : QStringList()},
		{CHIAKI_CONTROLLER_BUTTON_SHARE     , controller_mapping_controller_mappings.contains("back") ? controller_mapping_controller_mappings.value("back") : QStringList()},
		{CHIAKI_CONTROLLER_BUTTON_TOUCHPAD  , controller_mapping_controller_mappings.contains("touchpad") ? controller_mapping_controller_mappings.value("touchpad") : QStringList()},
		{CHIAKI_CONTROLLER_BUTTON_PS        , controller_mapping_controller_mappings.contains("guide") ? controller_mapping_controller_mappings.value("guide") : QStringList()},
		{CHIAKI_CONTROLLER_ANALOG_BUTTON_L2 , controller_mapping_controller_mappings.contains("lefttrigger") ? controller_mapping_controller_mappings.value("lefttrigger") : QStringList()},
		{CHIAKI_CONTROLLER_ANALOG_BUTTON_R2 , controller_mapping_controller_mappings.contains("righttrigger") ? controller_mapping_controller_mappings.value("righttrigger") : QStringList()},
		{static_cast<int>(ControllerButtonExt::ANALOG_STICK_LEFT_X)   , controller_mapping_controller_mappings.contains("leftx") ? controller_mapping_controller_mappings.value("leftx") : QStringList()},
		{static_cast<int>(ControllerButtonExt::ANALOG_STICK_LEFT_Y)   , controller_mapping_controller_mappings.contains("lefty") ? controller_mapping_controller_mappings.value("lefty") : QStringList()},
		{static_cast<int>(ControllerButtonExt::ANALOG_STICK_RIGHT_X)  , controller_mapping_controller_mappings.contains("rightx") ? controller_mapping_controller_mappings.value("rightx") : QStringList()},
		{static_cast<int>(ControllerButtonExt::ANALOG_STICK_RIGHT_Y)  , controller_mapping_controller_mappings.contains("righty") ? controller_mapping_controller_mappings.value("righty") : QStringList()},
        {static_cast<int>(ControllerButtonExt::MISC1)   ,      controller_mapping_controller_mappings.contains("misc1") ? controller_mapping_controller_mappings.value("misc1") : QStringList()},
	};

    for (auto it = result.cbegin(); it != result.cend(); ++it) {
        QVariantMap m;
        m["buttonName"] = Settings::GetChiakiControllerButtonName(it.key());
        m["buttonValue"] = it.key();
        m["physicalButton"] = it.value();
        out.append(m);
    }
    return out;
}

void QmlBackend::updateControllerMappings()
{
    if(SDL_WasInit(SDL_INIT_GAMECONTROLLER)==0)
        return;
    QMap<QString,QString> controller_mappings = settings->GetControllerMappings();
    QStringList mapping_vidpids = controller_mappings.keys();
    for(int i=0; i<mapping_vidpids.length(); i++)
    {
        QString vidpid = mapping_vidpids.at(i);
        if(!controller_guids_to_update.contains(vidpid))
            continue;
        QStringList guids_to_update = controller_guids_to_update.value(vidpid);
        for(int j=0; j<guids_to_update.length(); j++)
        {
            QString guid = guids_to_update.at(j);
            if(!controller_mapping_original_controller_mappings.contains(guid))
            {
                const SDL_JoystickGUID real_guid = SDL_JoystickGetGUIDFromString(guid.toUtf8().constData());
                const char *mapping = SDL_GameControllerMappingForGUID(real_guid);
                QString original_controller_mapping(mapping);
                SDL_free((char *)mapping);
                if(original_controller_mapping.isEmpty())
                {
                    qCWarning(chiakiGui) << "Error retrieving controller mapping of GUID " << guid << "with error: " << SDL_GetError();
                    return;
                }
                controller_mapping_original_controller_mappings.insert(guid, original_controller_mapping);
            }
            QString controller_mapping_to_add = controller_mappings.value(vidpid);
            controller_mapping_to_add.prepend(QString("%1,").arg(guid));
            int result = SDL_GameControllerAddMapping(controller_mapping_to_add.toUtf8().constData());
            switch(result)
            {
                case -1:
                    qCWarning(chiakiGui) << "Error setting controller mapping for guid: " << guid << " with error: " << SDL_GetError();
                    break;
                case 0:
                    qCInfo(chiakiGui) << "Updated controller mapping for guid: " << guid;
                    break;
                case 1:
                    qCInfo(chiakiGui) << "Added controller mapping for guid: " << guid;
                    break;
                default:
                    qCInfo(chiakiGui) << "Unidentified problem mapping for guid: " << guid;
                    break;
            }
        }
        controller_guids_to_update.remove(vidpid);
    }
}

void QmlBackend::creatingControllerMapping(bool creating_controller_mapping)
{
    ControllerManager::GetInstance()->creatingControllerMapping(creating_controller_mapping);
}

void QmlBackend::beginControllerMapping(bool reset_mapping)
{
    controller_mapping_reset_requested = reset_mapping;
    creatingControllerMapping(true);
}

void QmlBackend::controllerMappingChangeButton(QString button)
{
    if(!controller_mapping_in_progress || !controller_mapping_controller)
        return;
    emit controllerMappingButtonSelected(std::move(button));
}

void QmlBackend::updateButton(int chiaki_button, QString physical_button, int new_index)
{
	QMap<int, QString> button_map =
	{
		{CHIAKI_CONTROLLER_BUTTON_CROSS     , "a"},
		{CHIAKI_CONTROLLER_BUTTON_MOON      , "b"},
		{CHIAKI_CONTROLLER_BUTTON_BOX       , "x"},
		{CHIAKI_CONTROLLER_BUTTON_PYRAMID   , "y"},
		{CHIAKI_CONTROLLER_BUTTON_DPAD_LEFT , "dpleft"},
		{CHIAKI_CONTROLLER_BUTTON_DPAD_RIGHT, "dpright"},
		{CHIAKI_CONTROLLER_BUTTON_DPAD_UP   , "dpup"},
		{CHIAKI_CONTROLLER_BUTTON_DPAD_DOWN , "dpdown"},
		{CHIAKI_CONTROLLER_BUTTON_L1        , "leftshoulder"},
		{CHIAKI_CONTROLLER_BUTTON_R1        , "rightshoulder"},
		{CHIAKI_CONTROLLER_BUTTON_L3        , "leftstick"},
		{CHIAKI_CONTROLLER_BUTTON_R3        , "rightstick"},
		{CHIAKI_CONTROLLER_BUTTON_OPTIONS   , "start"},
		{CHIAKI_CONTROLLER_BUTTON_SHARE     , "back"},
		{CHIAKI_CONTROLLER_BUTTON_TOUCHPAD  , "touchpad"},
		{CHIAKI_CONTROLLER_BUTTON_PS        , "guide"},
		{CHIAKI_CONTROLLER_ANALOG_BUTTON_L2 , "lefttrigger"},
		{CHIAKI_CONTROLLER_ANALOG_BUTTON_R2 , "righttrigger"},
		{static_cast<int>(ControllerButtonExt::ANALOG_STICK_LEFT_X)   , "leftx"},
		{static_cast<int>(ControllerButtonExt::ANALOG_STICK_LEFT_Y)   , "lefty"},
		{static_cast<int>(ControllerButtonExt::ANALOG_STICK_RIGHT_X)  , "rightx"},
		{static_cast<int>(ControllerButtonExt::ANALOG_STICK_RIGHT_Y)  , "righty"},
        {static_cast<int>(ControllerButtonExt::MISC1)   , "misc1"},
	};
    QString button = button_map.value(chiaki_button);
    QString old_mapping = controller_mapping_physical_button_mappings.contains(physical_button) ? controller_mapping_physical_button_mappings.value(physical_button) : QString();
    if(button == old_mapping)
        return;
    if(!old_mapping.isEmpty())
    {
        QStringList old_mapping_buttons = controller_mapping_controller_mappings.value(old_mapping);
        if(old_mapping_buttons.length() > 1)
        {
            old_mapping_buttons.removeOne(physical_button);
            controller_mapping_controller_mappings.insert(old_mapping, old_mapping_buttons);
        }
        else
            controller_mapping_controller_mappings.remove(old_mapping);
    }
    QStringList new_mapping_buttons = controller_mapping_controller_mappings.value(button);
    if(new_mapping_buttons.length() > new_index)
    {
        controller_mapping_physical_button_mappings.insert(new_mapping_buttons.at(new_index), QString());
        new_mapping_buttons.remove(new_index);
    }
    if(new_index == 0)
        new_mapping_buttons.prepend(physical_button);
    else
        new_mapping_buttons.append(physical_button);
    controller_mapping_controller_mappings.insert(button, new_mapping_buttons);
    controller_mapping_physical_button_mappings.insert(physical_button, button);
    if(controller_mapping_controller_mappings == controller_mapping_applied_controller_mappings)
        setControllerMappingAltered(false);
    else
        setControllerMappingAltered(true);
    emit currentControllerMappingChanged();
}

void QmlBackend::controllerMappingUpdate(Controller *controller)
{
    if(SDL_WasInit(SDL_INIT_GAMECONTROLLER)==0)
        return;
    if(controller_mapping_in_progress)
        return;
    controller_mapping_controller = controller;
    if(controller->IsSteamVirtual() && !controller_mapping_reset_requested)
    {
        controllerMappingQuit();
        emit controllerMappingSteamControllerSelected();
        return;
    }
    controller_mapping_id = controller->GetDeviceID();
    const char *mapping = SDL_GameControllerMapping(controller->GetController());
    QString original_controller_mapping(mapping);
    qCInfo(chiakiGui) << "Original controller mapping: " << original_controller_mapping;
    SDL_free((char *)mapping);
    if(original_controller_mapping.isEmpty())
    {
        qCWarning(chiakiGui) << "Error retrieving controller mapping " << SDL_GetError();
        controller_mapping_id = -1;
        controller_mapping_controller = nullptr;
        return;
    }
	QStringList mapping_results = original_controller_mapping.split(u',');
    if(mapping_results.length() < 2)
    {
        qCWarning(chiakiGui) << "Received invalid Mapping List";
        controller_mapping_id = -1;
        controller_mapping_controller = nullptr;
        return;
    }
	controller_mapping_controller_guid = mapping_results.takeFirst();
    controller_mapping_controller_vid_pid = controller_mapping_controller->GetVIDPIDString();
    if(!controller_mapping_original_controller_mappings.contains(controller_mapping_controller_guid))
    {
        setControllerMappingDefaultMapping(true);
        controller_mapping_original_controller_mappings.insert(controller_mapping_controller_guid, original_controller_mapping);
    }
    controller_mapping_controller->EnableAnalogStickMapping(enable_analog_stick_mapping);
	controller_mapping_controller_type = mapping_results.takeFirst();
    if(controller_mapping_controller_type == "*")
    {
        controller_mapping_controller_type = controller_mapping_controller->GetType();
        if(controller_mapping_controller_type.isEmpty())
            controller_mapping_controller_type = QString("Unidentified Controller");
    }
    for(int i=0; i<mapping_results.length(); i++)
    {
        QString individual_mapping = mapping_results.at(i);
        QStringList individual_mapping_list = individual_mapping.split(u':');
        if(individual_mapping_list.length() < 2)
            continue;
        QString key = individual_mapping_list.takeFirst();
        if(controller_mapping_controller_mappings.contains(key))
        {
            auto update_list = controller_mapping_controller_mappings.value(key);
            individual_mapping_list = update_list + individual_mapping_list;
        }
        controller_mapping_controller_mappings.insert(key, individual_mapping_list);
        // only add buttons to physical mapping list
        if(key != "crc" && key != "platform" && key != "type" && key != "hint" && !key.startsWith("sdk"))
        {
            for(int j = 0; j < individual_mapping_list.length(); j++)
                controller_mapping_physical_button_mappings.insert(individual_mapping_list[j], key);
        }
    }

    controller_mapping_applied_controller_mappings = controller_mapping_controller_mappings;
    emit currentControllerTypeChanged();
    emit currentControllerMappingChanged();
    setControllerMappingInProgress(true);
}

void QmlBackend::controllerMappingSelectButton()
{
    if(controller_mapping_in_progress && controller_mapping_controller)
        controller_mapping_controller->IsUpdatingMappingButton(true);
}

void QmlBackend::controllerMappingReset()
{
    if(!controller_mapping_original_controller_mappings.contains(controller_mapping_controller_guid) || SDL_WasInit(SDL_INIT_GAMECONTROLLER)==0 || !settings->GetControllerMappings().keys().contains(controller_mapping_controller_vid_pid))
    {
        controllerMappingQuit();
        return;
    }
    settings->RemoveControllerMapping(controller_mapping_controller_vid_pid);
    int result = SDL_GameControllerAddMapping(controller_mapping_original_controller_mappings.value(controller_mapping_controller_guid).toUtf8().constData());
    switch(result)
    {
        case -1:
            qCWarning(chiakiGui) << "Error setting controller mapping for guid: " << controller_mapping_controller_guid << " with error: " << SDL_GetError();
            break;
        case 0:
            qCInfo(chiakiGui) << "Updated controller mapping for guid: " << controller_mapping_controller_guid;
            break;
        case 1:
            qCInfo(chiakiGui) << "Added controller mapping for guid: " << controller_mapping_controller_guid;
            break;
        default:
            qCInfo(chiakiGui) << "Unidentified problem mapping for guid: " << controller_mapping_controller_guid;
            break;
    }
    controllerMappingQuit();
}

void QmlBackend::controllerMappingQuit()
{
    if(controller_mapping_in_progress && controller_mapping_controller)
        controller_mapping_controller->IsUpdatingMappingButton(false);
    else
        creatingControllerMapping(false);
    controller_mapping_reset_requested = false;
    setEnableAnalogStickMapping(false);
    controller_mapping_controller = nullptr;
    setControllerMappingDefaultMapping(false);
    setControllerMappingAltered(false);
    controller_mapping_id = -1;
    controller_mapping_controller_guid.clear();
    controller_mapping_controller_vid_pid.clear();
    controller_mapping_controller_type.clear();
    controller_mapping_controller_mappings.clear();
    controller_mapping_applied_controller_mappings.clear();
    controller_mapping_physical_button_mappings.clear();
    setControllerMappingInProgress(false);
    emit currentControllerTypeChanged();
    emit currentControllerMappingChanged();
}

void QmlBackend::controllerMappingButtonQuit()
{
    if(controller_mapping_in_progress && controller_mapping_controller)
        controller_mapping_controller->IsUpdatingMappingButton(false);
}

void QmlBackend::controllerMappingApply()
{
    QString new_controller_mapping = controller_mapping_controller_type;
    QMapIterator<QString, QStringList> i(controller_mapping_controller_mappings);
    while (i.hasNext()) {
        i.next();
        const auto &physical_buttons = i.value();
        for(int j = 0; j < physical_buttons.length(); j++)
            new_controller_mapping += "," + (i.key() + ":" + physical_buttons.at(j));
    }
    // if user actually reset to default manually, reset mapping, else add
    if(new_controller_mapping == controller_mapping_original_controller_mappings.value(controller_mapping_controller_guid))
    {
        settings->RemoveControllerMapping(controller_mapping_controller_vid_pid);
        int result = SDL_GameControllerAddMapping(controller_mapping_original_controller_mappings.value(controller_mapping_controller_guid).toUtf8().constData());
        switch(result)
        {
            case -1:
                qCWarning(chiakiGui) << "Error setting controller mapping for guid: " << controller_mapping_controller_guid << " with error: " << SDL_GetError();
                break;
            case 0:
                qCInfo(chiakiGui) << "Updated controller mapping for guid: " << controller_mapping_controller_guid;
                break;
            case 1:
                qCInfo(chiakiGui) << "Added controller mapping for guid: " << controller_mapping_controller_guid;
                break;
            default:
                qCInfo(chiakiGui) << "Unidentified problem mapping for guid: " << controller_mapping_controller_guid;
                break;
        }
    }
    else
    {
        QStringList existing_vidpid;
        if(controller_guids_to_update.contains(controller_mapping_controller_vid_pid))
            existing_vidpid.append(controller_guids_to_update.value(controller_mapping_controller_vid_pid));
        existing_vidpid.append(controller_mapping_controller_guid);
        controller_guids_to_update.insert(controller_mapping_controller_vid_pid, existing_vidpid);
        settings->SetControllerMapping(controller_mapping_controller_vid_pid, new_controller_mapping);
    }
}

void QmlBackend::updateDiscoveryHosts()
{
    // Wakeup console that we are currently connecting to
    for (const auto &host : discovery_manager.GetHosts()) {
        if (host.host_addr != session_info.host)
            continue;
        if (host.ps5 != chiaki_target_is_ps5(session_info.target))
            continue;
        if (!settings->GetRegisteredHostRegistered(host.GetHostMAC()))
            continue;
        auto registered = settings->GetRegisteredHost(host.GetHostMAC());
        if (registered.GetRPRegistKey() == session_info.regist_key) {
            if(wakeup_start && session && host.host_name == wakeup_nickname && host.state == CHIAKI_DISCOVERY_HOST_STATE_READY)
            {
                wakeup_nickname.clear();
                wakeup_start = false;
                wakeup_start_timer->stop();
                startSession(true);
            }
            else if(host.state == CHIAKI_DISCOVERY_HOST_STATE_STANDBY && session && session->IsConnecting())
            {
                sendWakeup(host.host_addr, registered.GetRPRegistKey(), host.ps5);
                QString nickname = host.host_name;
                wakeup_nickname = nickname;
                waking_sleeping_nicknames.append(nickname);
                QTimer::singleShot(WAKEUP_PSN_IGNORE_SECONDS * 1000, [this, nickname]{
                    waking_sleeping_nicknames.removeOne(nickname);
                    emit hostsChanged();
                });
                break;
            }
        }
    }
    if (autoConnect()) {
        const int hosts_count = discovery_manager.GetHosts().count();
        for (int i = 0; i < hosts_count; ++i) {
            if (discovery_manager.GetHosts().at(i).GetHostMAC() != auto_connect_mac)
                continue;
            psn_auto_connect_timer->stop();
            connectToHost(i, discovery_manager.GetHosts().at(i).host_name);
            break;
        }
    }
    emit hostsChanged();
}

void QmlBackend::prepareStartupPresentation(bool present_warmup)
{
    if (!window)
        return;

    const auto &connect_info = session_info;
    if (present_warmup && connect_info.video_profile.width > 0 && connect_info.video_profile.height > 0)
        window->presentStartupWarmupFrame(connect_info.video_profile.width,
                                          connect_info.video_profile.height,
                                          connect_info.video_profile.codec == CHIAKI_CODEC_H265_HDR);
}

void QmlBackend::applyStartupWindowSizing()
{
    if (!window)
        return;

    window->prepareStreamWindow();

    const auto &connect_info = session_info;
    if (window->windowState() == Qt::WindowFullScreen)
        return;

    window->setMinimumSize(QSize(0, 0));
    window->setMaximumSize(QSize(16777215, 16777215));
    window->showNormal();

    if(settings->GetWindowType() == WindowType::CustomResolution)
    {
        const QSize customSize(settings->GetCustomResolutionWidth() ? settings->GetCustomResolutionWidth() : 1920,
                               settings->GetCustomResolutionHeight() ? settings->GetCustomResolutionHeight() : 1080);
        window->resize(customSize);
        window->setMaximumSize(customSize);
    }
    else if(settings->GetWindowType() == WindowType::AdjustableResolution)
    {
        window->normalTime();
        if(!settings->GetStreamGeometry().isEmpty())
            window->setGeometry(settings->GetStreamGeometry());
    }
    else if (connect_info.video_profile.width > 0 && connect_info.video_profile.height > 0)
    {
        window->resize(connect_info.video_profile.width, connect_info.video_profile.height);
    }
}

#if CHIAKI_GUI_ENABLE_STEAM_SHORTCUT
QString QmlBackend::getExecutable() {
#if defined(Q_OS_LINUX)
    //Check for flatpak
    const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    QString flatpakId = env.value("FLATPAK_ID");
    QString appImagePath = env.value("APPIMAGE");
    if (!flatpakId.isEmpty()) {
        return QString("flatpak");
    }
    if (!appImagePath.isEmpty())
        return appImagePath;
#endif
    return QCoreApplication::applicationFilePath();
}

void QmlBackend::createSteamShortcut(QString shortcutName, QString launchOptions, const QJSValue &callback, QString steamDir)
{
    QJSValue cb = callback;
    QString controller_layout_workshop_id = "3049833406";
    QMap<QString, const QPixmap*> artwork;
    auto landscape = QPixmap(":/icons/steam_landscape.png");
    auto portrait = QPixmap(":/icons/steam_portrait.png");
    QImageReader reader;
    reader.setAllocationLimit(512);
    reader.setFileName(":/icons/steam_hero.png");
    auto hero = QPixmap::fromImageReader(&reader);
    auto icon = QPixmap(":/icons/steam_icon.png");
    auto logo = QPixmap(":/icons/steam_logo.png");
    artwork.insert("landscape", &landscape);
    artwork.insert("portrait", &portrait);
    artwork.insert("hero", &hero);
    artwork.insert("icon", &icon);
    artwork.insert("logo", &logo);
    
    auto infoLambda = [callback](const QString &infoMessage) {
        QJSValue icb = callback;
        if (icb.isCallable())
            icb.call({infoMessage, true, false});
    };

    auto errorLambda = [callback](const QString &errorMessage) {
        QJSValue icb = callback;
        if (icb.isCallable())
            icb.call({errorMessage, false, true});
    };
    SteamTools* steam_tools = new SteamTools(infoLambda, errorLambda, steamDir);
    bool steamExists = steam_tools->steamExists();
    if(!steamExists)
    {
        if (cb.isCallable())
            cb.call({QString("[E] Steam does not exist, cannot create Steam Shortcut"), false, true});
        delete steam_tools;
        return;
    }

    QString executable = getExecutable();
    if(executable == "flatpak")
    {
        const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        QString flatpakId = env.value("FLATPAK_ID");
        launchOptions.prepend(QString("run %1 ").arg(flatpakId));
    }
    SteamShortcutEntry newShortcut = steam_tools->buildShortcutEntry(std::move(shortcutName), std::move(executable), std::move(launchOptions), std::move(artwork));

    QVector<SteamShortcutEntry> shortcuts = steam_tools->parseShortcuts();
    bool found = false;
    for (auto& map : shortcuts) {
        if (map.getExe() == newShortcut.getExe() && map.getLaunchOptions() == newShortcut.getLaunchOptions()) {
            // Replace the entire map with the new one
            
            if (cb.isCallable())
                cb.call({QString("[I] Updating Steam entry"), true, false});
            map = newShortcut;
            found = true;
            break;  // Stop iterating once a match is found
        }
    }

   //If we didn't find it to update, let's add it to the end
    if (!found) {
        if (cb.isCallable())
            cb.call({QString("[I] Adding Steam entry ") + QString(newShortcut.getAppName().toStdString().c_str()), false, true});
        shortcuts.append(newShortcut);
    }
    steam_tools->updateShortcuts(std::move(shortcuts));
    steam_tools->updateControllerConfig(newShortcut.getAppName(), std::move(controller_layout_workshop_id));
    if (!found)
    {
        if (cb.isCallable())
            cb.call({QString("[I] Added Steam entry: ") + QString(newShortcut.getAppName().toStdString().c_str()), true, true});
    }
    else
    {
        if (cb.isCallable())
            cb.call({QString("[I] Updated Steam entry: ") + QString(newShortcut.getAppName().toStdString().c_str()), true, true});
    }
    delete steam_tools;
}
#endif

QString QmlBackend::openPsnLink()
{
    QUrl url = psnLoginUrl();
    QDesktopServices::openUrl(url);
    url = psnLoginUrl();
    return QString(url.toEncoded());
}

QString QmlBackend::openPlaceboOptionsLink()
{
    QUrl url = QUrl("https://libplacebo.org/options/");
    QDesktopServices::openUrl(url);
    url = psnLoginUrl();
    return QString(url.toEncoded());
}

bool QmlBackend::checkPsnRedirectURL(const QUrl &url) const
{
    return url.toString().startsWith(QString::fromStdString(PSNAuth::REDIRECT_PAGE));
}

void QmlBackend::initPsnAuth(const QUrl &url, const QJSValue &callback)
{
    const QJSValue cb = callback;
    if (!url.toString().startsWith(QString::fromStdString(PSNAuth::REDIRECT_PAGE)))
    {
        if (cb.isCallable())
            cb.call({QString("[E] Invalid URL: Please make sure you have copy and pasted the URL correctly."), false, true});
        return;
    }
    const QString code = QUrlQuery(url).queryItemValue("code");
    if (code.isEmpty())
    {
        if (cb.isCallable())
            cb.call({QString("[E] Invalid code from redirect url."), false, true});
        return;
    }
    PSNAccountID *psnId = new PSNAccountID(settings, this);
    connect(psnId, &PSNAccountID::AccountIDResponse, this, &QmlBackend::updatePsnHosts);
    connect(psnId, &PSNAccountID::AccountIDError, this, [cb](const QString &url, const QString &error) {
        if (cb.isCallable())
            cb.call({QString("[E] %1: %2").arg(url, error), false, true});
    });
    connect(psnId, &PSNAccountID::AccountIDResponse, this, [cb]() {
        if (cb.isCallable())
            cb.call({QString("[I] PSN Remote Connection Tokens Generated."), true, true});
    });
    connect(psnId, &PSNAccountID::Finished, psnId, &QObject::deleteLater);
    psnId->GetPsnAccountId(code);
    emit psnTokenChanged();
}

void QmlBackend::refreshAuth()
{
    PSNToken *psnToken = new PSNToken(settings, this);
    connect(psnToken, &PSNToken::PSNTokenError, this, [this](const QString &error) {
        qCWarning(chiakiGui) << "Could not refresh token. Automatic PSN Connection Unavailable!" << error;
    });
    connect(psnToken, &PSNToken::UnauthorizedError, this, &QmlBackend::psnCredsExpired);
    connect(psnToken, &PSNToken::PSNTokenSuccess, this, []() {
        qCWarning(chiakiGui) << "PSN Remote Connection Tokens Refreshed.";
    });
    connect(psnToken, &PSNToken::PSNTokenSuccess, this, &QmlBackend::updatePsnHosts);
    connect(psnToken, &PSNToken::Finished, psnToken, &QObject::deleteLater);
    QString refresh_token = settings->GetPsnRefreshToken();
    psnToken->RefreshPsnToken(std::move(refresh_token));
}

void QmlBackend::updatePsnHosts()
{
    enrichActivePsnProfileIfNeeded();
    if(updating_psn_hosts)
    {
        qCInfo(chiakiGui) << "Already updating psn hosts, skipping...";
        return;
    }
    updating_psn_hosts = true;
    emit updatingPsnHostsChanged();
    psn_hosts_future = QtConcurrent::run(&QmlBackend::updatePsnHostsThread, this);
    psn_hosts_watcher.setFuture(psn_hosts_future);
}

void QmlBackend::enrichActivePsnProfileIfNeeded()
{
    if (!settings)
        return;
    const QString token = settings->GetPsnAuthToken();
    const QString active_id = settings->GetActivePsnAccountId();
    if (token.isEmpty())
        return;

    bool needs_enrich = false;
    QString target_acc_id = active_id;
    QString b64_id = settings->GetPsnAccountId();
    for (const auto &acc : settings->GetPsnAccounts()) {
        if (acc.account_id == active_id || (!b64_id.isEmpty() && acc.psn_account_id_b64 == b64_id)) {
            target_acc_id = acc.account_id;
            if (acc.online_id.isEmpty() || acc.avatar_url.isEmpty() || !psn_presence_cache.contains(acc.account_id))
                needs_enrich = true;
            break;
        }
    }
    if (!needs_enrich)
        return;

    const QString profile_url = QStringLiteral("https://us-prof.np.community.playstation.net/userProfile/v1/users/me/profile2?fields=accountId,onlineId,npId,avatarUrls,plus,primaryOnlineStatus,presences(@titleInfo)");
    JsonRequester *requester = new JsonRequester(this);
    connect(requester, &JsonRequester::requestFinished, this, [this, requester, target_acc_id](const QString &, const QJsonDocument &doc) {
        const QJsonObject root = doc.object();
        const QJsonObject prof = (root.contains("profile") && root.value("profile").isObject())
            ? root.value("profile").toObject()
            : root;
        const QString online_id = prof.value("onlineId").toString();
        const QString region = prof.value("region").toString();
        const QString acc_id = !prof.value("accountId").toString().isEmpty()
            ? prof.value("accountId").toString()
            : (!target_acc_id.isEmpty() ? target_acc_id : settings->GetActivePsnAccountId());
        QString avatar_url;
        int best_rank = -1;
        const QJsonArray arr = prof.contains("avatarUrls") ? prof.value("avatarUrls").toArray() : prof.value("avatars").toArray();
        for (const QJsonValue &v : arr) {
            if (!v.isObject()) continue;
            const QJsonObject ao = v.toObject();
            QString u = ao.value("avatarUrl").toString();
            if (u.isEmpty()) u = ao.value("url").toString();
            if (u.isEmpty()) continue;
            const QString sz = ao.value("size").toString().toLower();
            int r = (sz == "xl") ? 4 : (sz == "l" ? 3 : (sz == "m" ? 2 : (sz == "s" ? 1 : 0)));
            if (r >= best_rank) {
                best_rank = r;
                avatar_url = u;
            }
        }
        if (!online_id.isEmpty() || !region.isEmpty() || !avatar_url.isEmpty()) {
            PsnAccountEntry entry;
            entry.account_id = acc_id;
            entry.psn_account_id_b64 = settings->GetPsnAccountId();
            entry.online_id = online_id;
            entry.region = region;
            entry.avatar_url = avatar_url;
            entry.access_token = settings->GetPsnAuthToken();
            entry.refresh_token = settings->GetPsnRefreshToken();
            entry.expiry = settings->GetPsnAuthTokenExpiry();
            settings->UpsertPsnAccount(entry, false);
        }
        if (!acc_id.isEmpty() && (prof.contains("plus") || prof.contains("isPlus"))) {
            const bool isPlus = prof.contains("plus")
                ? (prof.value("plus").toInt(0) > 0 || prof.value("plus").toBool(false))
                : prof.value("isPlus").toBool(false);
            settings->UpdatePsnAccountPlusStatus(acc_id, isPlus);
        }
        if (!acc_id.isEmpty()) {
            const QString onlineStatus = prof.value("primaryOnlineStatus").toString().toLower();
            QString playingGame;
            const QJsonArray pres = prof.value("presences").toArray();
            for (const QJsonValue &pv : pres) {
                if (!pv.isObject()) continue;
                const QString tn = pv.toObject().value("titleInfo").toObject().value("name").toString();
                if (!tn.isEmpty()) {
                    playingGame = tn;
                    break;
                }
            }
            if (!onlineStatus.isEmpty() || !playingGame.isEmpty()) {
                psn_presence_cache.insert(acc_id, qMakePair(onlineStatus, playingGame));
                emit psnAccountsChanged();
            }
        }
        requester->deleteLater();
    });
    connect(requester, &JsonRequester::requestError, requester, &QObject::deleteLater);
    requester->makeGetRequest(profile_url, JsonRequester::generateBearerAuthHeader(token), "application/json");
}

void QmlBackend::updatePsnHostsThread()
{
    QString psn_token = settings->GetPsnAuthToken();
    QMap<QString, PsnHost> new_hosts;
    QMap<QString, PsnHost> new_nickname_hosts;

    if(!psn_token.isEmpty())
    {
        ChiakiHolepunchDeviceInfo *device_info_ps5 = nullptr;
        size_t num_devices_ps5 = 0;
        ChiakiLog backend_log;
        chiaki_log_init(&backend_log, settings->GetLogLevelMask(), chiaki_log_cb_print, nullptr);
        for(int i = 0; i < PSN_DEVICES_TRIES; i++)
        {
            ChiakiErrorCode err = chiaki_holepunch_list_devices(psn_token.toUtf8().constData(), CHIAKI_HOLEPUNCH_CONSOLE_TYPE_PS5, &device_info_ps5, &num_devices_ps5, &backend_log);
            if (err != CHIAKI_ERR_SUCCESS)
            {
                if(PSN_DEVICES_TRIES - i > 1)
                {
                    qCWarning(chiakiGui) << "Failed to get PS5 devices trying again";
                    continue;
                }
                else
                {
                    qCWarning(chiakiGui) << "Failed to get PS5 devices after max tries: " << PSN_DEVICES_TRIES;
                    num_devices_ps5 = 0;
                }
            }
            break;
        }
        for (size_t i = 0; i < num_devices_ps5; i++)
        {
            ChiakiHolepunchDeviceInfo dev = device_info_ps5[i];
            if(!dev.remoteplay_enabled)
                continue;
            QByteArray duid_bytes(reinterpret_cast<char*>(dev.device_uid), sizeof(dev.device_uid));
            QString duid = QString(duid_bytes.toHex());
            QString name = QString(dev.device_name);
            bool ps5 = true;
            PsnHost psn_host(duid, name, ps5);
            if(!new_nickname_hosts.contains(name))
                new_nickname_hosts.insert(name, psn_host);
            if(!new_hosts.contains(duid))
                new_hosts.insert(duid, psn_host);
        }
        if(settings->GetPS4RegisteredHostsRegistered() > 0)
        {
            QByteArray duid_bytes(32, 'A');
            QString duid = QString(duid_bytes.toHex());
            QString name = QString("Main PS4 Console");
            bool ps5 = false;
            PsnHost psn_host(duid, name, ps5);
            if(!new_nickname_hosts.contains(name))
                new_nickname_hosts.insert(name, psn_host);
            if(!new_hosts.contains(duid))
                new_hosts.insert(duid, psn_host);
        }
        if(device_info_ps5)
            chiaki_holepunch_free_device_list(&device_info_ps5);
    }

    QMetaObject::invokeMethod(this, [this, new_hosts, new_nickname_hosts]() {
        psn_hosts = new_hosts;
        psn_nickname_hosts = new_nickname_hosts;
        emit hostsChanged();
    }, Qt::QueuedConnection);
    qCInfo(chiakiGui) << "Updated PSN hosts:" << new_hosts.size();
}

QVariantList QmlBackend::psnAccounts() const
{
    QVariantList list;
    const auto entries = settings->GetPsnAccounts();
    const QString active_id = settings->GetActivePsnAccountId();
    const QDateTime now = QDateTime::currentDateTime();
    for(const auto &e : entries)
    {
        QVariantMap m;
        m["account_id"] = e.account_id;
        m["psn_account_id_b64"] = e.psn_account_id_b64;
        m["online_id"] = !e.online_id.isEmpty() ? e.online_id : QString("PSN-%1").arg(e.account_id.right(6));
        m["region"] = e.region;
        m["avatar_url"] = e.avatar_url;
        m["is_plus"] = e.is_plus;
        const auto pres = psn_presence_cache.value(e.account_id);
        m["online_status"] = pres.first;
        m["playing_game"] = pres.second;
        m["expiry"] = e.expiry;
        m["has_token"] = !e.access_token.isEmpty();
        m["has_app_auth"] = (!e.app_access_token.isEmpty() || !e.app_refresh_token.isEmpty() || !e.npsso.isEmpty());
        m["is_active"] = (!active_id.isEmpty() && e.account_id == active_id);
        bool expired = false;
        if(!e.expiry.isEmpty())
        {
            const QDateTime dt = QDateTime::fromString(e.expiry, settings->GetTimeFormat());
            if(dt.isValid() && now >= dt)
                expired = true;
        }
        m["is_expired"] = expired;
        list.append(m);
    }
    return list;
}

void QmlBackend::switchPsnAccount(const QString &account_id)
{
    if(!settings->SwitchPsnAccount(account_id))
        return;
    psn_hosts.clear();
    psn_nickname_hosts.clear();
    psn_join_in_progress = false;
    psn_join_status_message.clear();
    psn_join_status_error = false;
    psn_pending_join_request.clear();
    emit hostsChanged();
    emit psnCanClientsChanged();
    emit psnJoinStateChanged();
    refreshPsnToken();
    refreshPsnPlayHistory(false);
    refreshPsnFriends(false);
}

void QmlBackend::removePsnAccount(const QString &account_id)
{
    psn_history_cache.remove(account_id);
    psn_summary_cache.remove(account_id);
    psn_friends_cache.remove(account_id);
    psn_can_clients_cache.remove(account_id);
    psn_join_in_progress = false;
    psn_join_status_message.clear();
    psn_join_status_error = false;
    psn_pending_join_request.clear();
    settings->RemovePsnAccount(account_id);
    psn_hosts.clear();
    psn_nickname_hosts.clear();
    emit hostsChanged();
    emit psnCanClientsChanged();
    emit psnJoinStateChanged();
    if(!settings->GetPsnAuthToken().isEmpty())
        refreshPsnToken();
    refreshPsnPlayHistory(false);
    refreshPsnFriends(false);
}

void QmlBackend::refreshPsnHosts()
{
    psn_hosts.clear();
    psn_nickname_hosts.clear();
    emit hostsChanged();
    if(settings->GetPsnAuthToken().isEmpty())
        return;
    refreshPsnToken();
}

void QmlBackend::refreshAllHosts()
{
    if (discovery_manager.GetActive()) {
        discovery_manager.SetActive(false);
        discovery_manager.SetActive(true);
    }
    refreshPsnHosts();
}

static void collectFocusableItems(QQuickItem *item, QList<QQuickItem*> &out)
{
    if (!item || !item->isVisible() || !item->isEnabled() || item->opacity() <= 0.01)
        return;
    if (item->activeFocusOnTab() && item->width() > 0 && item->height() > 0)
        out.append(item);
    const auto children = item->childItems();
    for (QQuickItem *child : children)
        collectFocusableItems(child, out);
}

bool QmlBackend::navigateFocus(int qt_key)
{
    if (!window || !window->quickWindow() || !window->quickWindow()->contentItem())
        return false;

    QQuickWindow *qw = window->quickWindow();
    QList<QQuickItem*> candidates;
    collectFocusableItems(qw->contentItem(), candidates);
    if (candidates.isEmpty())
        return false;

    QQuickItem *cur = qobject_cast<QQuickItem*>(qw->activeFocusItem());
    if (!cur || !candidates.contains(cur)) {
        candidates.first()->forceActiveFocus(Qt::TabFocusReason);
        return true;
    }

    const QPointF curCenter = cur->mapToScene(QPointF(cur->width() / 2.0, cur->height() / 2.0));
    QQuickItem *best = nullptr;
    double bestScore = 1e18;

    for (QQuickItem *cand : candidates) {
        if (cand == cur)
            continue;
        const QPointF candCenter = cand->mapToScene(QPointF(cand->width() / 2.0, cand->height() / 2.0));
        const double dx = candCenter.x() - curCenter.x();
        const double dy = candCenter.y() - curCenter.y();

        double primary = 0.0;
        double secondary = 0.0;
        bool inDir = false;

        switch (qt_key) {
        case Qt::Key_Up:
            if (dy < -6.0) { inDir = true; primary = -dy; secondary = qAbs(dx); }
            break;
        case Qt::Key_Down:
            if (dy > 6.0) { inDir = true; primary = dy; secondary = qAbs(dx); }
            break;
        case Qt::Key_Left:
            if (dx < -6.0) { inDir = true; primary = -dx; secondary = qAbs(dy); }
            break;
        case Qt::Key_Right:
            if (dx > 6.0) { inDir = true; primary = dx; secondary = qAbs(dy); }
            break;
        default:
            return false;
        }
        if (!inDir)
            continue;

        const double score = primary + 2.2 * secondary;
        if (score < bestScore) {
            bestScore = score;
            best = cand;
        }
    }

    if (!best)
        return false;

    best->forceActiveFocus(Qt::TabFocusReason);

    // Ensure target item is scrolled into view inside any ancestor Flickable / ScrollView
    for (QQuickItem *p = best->parentItem(); p != nullptr; p = p->parentItem()) {
        if (p->property("contentY").isValid() && p->property("contentHeight").isValid() && p->property("height").isValid()) {
            const double viewH = p->property("height").toDouble();
            const double contentH = p->property("contentHeight").toDouble();
            if (contentH > viewH && viewH > 0) {
                QQuickItem *contentItem = p->property("contentItem").value<QQuickItem*>();
                if (contentItem) {
                    const QPointF pt = best->mapToItem(contentItem, QPointF(0, 0));
                    double cy = p->property("contentY").toDouble();
                    const double pad = 24.0;
                    if (pt.y() < cy + pad)
                        cy = qMax(0.0, pt.y() - pad);
                    else if (pt.y() + best->height() > cy + viewH - pad)
                        cy = qMin(contentH - viewH, pt.y() + best->height() - viewH + pad);
                    p->setProperty("contentY", cy);
                }
            }
            break;
        }
    }
    return true;
}

void QmlBackend::refreshPsnToken()
{
    QString expiry_s = settings->GetPsnAuthTokenExpiry();
    QString refresh = settings->GetPsnRefreshToken();
    if(expiry_s.isEmpty() || refresh.isEmpty())
        return;
    QDateTime expiry = QDateTime::fromString(expiry_s, settings->GetTimeFormat());
    // give 1 minute buffer
    QDateTime now = QDateTime::currentDateTime().addSecs(60);
    if (now >= expiry)
        refreshAuth();
    else
        updatePsnHosts();
}

static QString normalizeFriendGameKey(const QString &name)
{
    QString s = name.toLower().trimmed();
    s.remove(QRegularExpression(QStringLiteral("[\\s\\-_:：·•™®©\\(\\)（）]+")));
    return s;
}

static bool fillFriendGameIconsFromHistory(QVariantList &friendsList, const QVariantList &historyList)
{
    if (friendsList.isEmpty() || historyList.isEmpty())
        return false;
    QHash<QString, QString> iconByTitleId;
    QHash<QString, QString> iconByNormName;
    for (const QVariant &hv : historyList) {
        const QVariantMap gm = hv.toMap();
        const QString img = gm.value("imageUrl").toString();
        if (img.isEmpty())
            continue;
        const QString tid = gm.value("titleId").toString();
        if (!tid.isEmpty() && !iconByTitleId.contains(tid))
            iconByTitleId.insert(tid, img);
        const QString nk = normalizeFriendGameKey(gm.value("name").toString());
        if (!nk.isEmpty() && !iconByNormName.contains(nk))
            iconByNormName.insert(nk, img);
    }
    bool changed = false;
    for (int i = 0; i < friendsList.size(); ++i) {
        QVariantMap fm = friendsList.at(i).toMap();
        if (!fm.value("gameIconUrl").toString().isEmpty())
            continue;
        const QString tid = fm.value("gameTitleId").toString();
        QString matched = !tid.isEmpty() ? iconByTitleId.value(tid) : QString();
        if (matched.isEmpty()) {
            const QString nk = normalizeFriendGameKey(fm.value("playingGame").toString());
            if (!nk.isEmpty())
                matched = iconByNormName.value(nk);
        }
        if (!matched.isEmpty()) {
            fm["gameIconUrl"] = matched;
            friendsList[i] = fm;
            changed = true;
        }
    }
    return changed;
}

static QString selectBestCanDuid(const QVariantList &clients, const QMap<QString, PsnHost> &psnHosts, const QString &gameTitleId)
{
    QString ps5Fallback;
    QString anyFallback;
    for (const QVariant &cv : clients) {
        const QVariantMap cm = cv.toMap();
        const QString duid = cm.value("duid").toString();
        if (duid.isEmpty())
            continue;
        if (anyFallback.isEmpty())
            anyFallback = duid;
        if (cm.value("platform").toString() == QLatin1String("PS5")) {
            if (!gameTitleId.isEmpty() && cm.value("installedTitleIds").toStringList().contains(gameTitleId))
                return duid;
            if (ps5Fallback.isEmpty())
                ps5Fallback = duid;
        }
    }
    if (!ps5Fallback.isEmpty())
        return ps5Fallback;
    if (!anyFallback.isEmpty())
        return anyFallback;
    // Fallback to discovered PSN cloud host DUID (PS5 preferred)
    for (auto it = psnHosts.constBegin(); it != psnHosts.constEnd(); ++it) {
        if (it.value().IsPS5() && !it.key().isEmpty())
            return it.key();
    }
    if (!psnHosts.isEmpty())
        return psnHosts.constBegin().key();
    return {};
}

void QmlBackend::setupPsnApiClient()
{
    if (psn_api)
        return;
    psn_api = new PsnApiClient(this);

    connect(psn_api, &PsnApiClient::userStatusReady, this,
            [this](const QString &accountId,
                   const QString &onlineId,
                   const QString &avatarUrl,
                   bool hasPlusInfo,
                   bool isPlus,
                   const QString &onlineStatus,
                   const QString &playingGame) {
        if (!settings)
            return;
        if (!avatarUrl.isEmpty())
            settings->UpdatePsnAccountAppData(accountId, avatarUrl, QString(), QString(), QString(), QString());
        if (hasPlusInfo)
            settings->UpdatePsnAccountPlusStatus(accountId, isPlus);
        if (!onlineId.isEmpty()) {
            const PsnAccountEntry cur = settings->GetActivePsnAccountEntry();
            if (cur.account_id == accountId && cur.online_id.isEmpty()) {
                PsnAccountEntry patched = cur;
                patched.online_id = onlineId;
                patched.avatar_url = !avatarUrl.isEmpty() ? avatarUrl : cur.avatar_url;
                settings->UpsertPsnAccount(patched, false);
            }
        }
        if (!onlineStatus.isEmpty() || !playingGame.isEmpty()) {
            psn_presence_cache.insert(accountId, qMakePair(onlineStatus, playingGame));
            emit psnAccountsChanged();
        }
    });

    connect(psn_api, &PsnApiClient::appTokensReady, this,
            [this](const QString &accountId, const QString &accessToken, const QString &refreshToken, const QString &expiryStr) {
        app_token_in_flight = false;
        if (!settings)
            return;
        settings->UpdatePsnAccountAppData(accountId, QString(), QString(), accessToken, refreshToken, expiryStr);
        const PsnAccountEntry active = settings->GetActivePsnAccountEntry();
        if (active.account_id != accountId && !accountId.isEmpty())
            return;
        psn_history_needs_auth = false;
        psn_history_error.clear();
        psn_friends_needs_auth = false;
        psn_friends_error.clear();
        psn_api->fetchUserProfileAndPresence(active.account_id, accessToken);

        if (psn_detail_pending_auth && !psn_pending_detail_game.isEmpty()) {
            psn_detail_pending_auth = false;
            const QVariantMap pendingGame = psn_pending_detail_game;
            psn_pending_detail_game.clear();
            psn_api->fetchTitleTrophies(active.account_id,
                                        accessToken,
                                        pendingGame.value("npCommunicationId").toString(),
                                        pendingGame.value("npServiceName").toString(),
                                        pendingGame.value("titleId").toString(),
                                        pendingGame.value("targetUserId").toString(),
                                        pendingGame.value("fallbackTrophyQuery").toString(),
                                        pendingGame.value("platform").toString());
        }
        if (psn_friend_profile_pending_auth && !psn_pending_friend_account_id.isEmpty()) {
            psn_friend_profile_pending_auth = false;
            const QString fid = psn_pending_friend_account_id;
            psn_pending_friend_account_id.clear();
            psn_api->fetchFriendProfileAndTrophies(active.account_id, accessToken, fid);
        }
        if (psn_friends_pending_auth) {
            psn_friends_pending_auth = false;
            psn_api->fetchFriendsAndPresences(active.account_id, accessToken);
        }
        if (psn_history_pending_auth) {
            psn_history_pending_auth = false;
            psn_api->fetchUserPlayHistoryAndTrophies(active.account_id, accessToken);
        }
        if (psn_store_jump_pending_auth && !psn_store_pending_jump_game.isEmpty()) {
            psn_store_jump_pending_auth = false;
            psn_api->resolveStoreConceptByTitleId(psn_store_pending_jump_game.value("titleId").toString(),
                                                  accessToken,
                                                  psn_store_region);
        }
        if (!psn_can_clients_cache.contains(active.account_id))
            psn_api->fetchCanClients(active.account_id, accessToken);
        if (!psn_pending_join_request.isEmpty() && psn_pending_join_request.value("accountId").toString() == active.account_id) {
            const QVariantMap req = psn_pending_join_request;
            if (!req.value("waitingClients").toBool()) {
                const QString duid = selectBestCanDuid(psn_can_clients_cache.value(active.account_id),
                                                       psn_hosts,
                                                       req.value("gameTitleId").toString());
                if (!duid.isEmpty()) {
                    psn_pending_join_request.clear();
                    psn_api->sendJoinGameCommand(active.account_id,
                                                 accessToken,
                                                 duid,
                                                 req.value("gameIntent"),
                                                 req.value("friendName").toString(),
                                                 req.value("playingGame").toString(),
                                                 req.value("autoStream").toBool());
                } else {
                    psn_pending_join_request["waitingClients"] = true;
                    psn_api->fetchCanClients(active.account_id, accessToken);
                }
            }
        }
        emit psnHistoryChanged();
        emit psnFriendsChanged();
    });

    connect(psn_api, &PsnApiClient::appAuthError, this,
            [this](const QString &accountId, const QString &err, bool unauthorized) {
        app_token_in_flight = false;
        if (!settings || settings->GetActivePsnAccountId() != accountId)
            return;
        const PsnAccountEntry acc = settings->GetActivePsnAccountEntry();
        // If refresh_token failed once and we still have npsso, fall back to npsso once
        if (unauthorized && !psn_history_retry_auth && !acc.npsso.isEmpty() && !acc.app_refresh_token.isEmpty()) {
            psn_history_retry_auth = true;
            app_token_in_flight = true;
            psn_api->exchangeNpssoForAppTokens(acc.account_id, acc.npsso);
            return;
        }
        if (!psn_pending_join_request.isEmpty() && psn_pending_join_request.value("accountId").toString() == accountId) {
            psn_pending_join_request.clear();
            psn_join_in_progress = false;
            psn_join_status_error = true;
            psn_join_status_message = !err.isEmpty() ? err : QStringLiteral("账号授权已失效，无法发送加入指令");
            emit psnJoinStateChanged();
        }
        if (psn_history_pending_auth) {
            psn_history_pending_auth = false;
            psn_history_loading = false;
            psn_history_needs_auth = unauthorized;
            psn_history_error = err;
            emit psnHistoryChanged();
        }
        if (psn_detail_pending_auth) {
            psn_detail_pending_auth = false;
            psn_title_trophy_loading = false;
            psn_title_trophy_error = err;
            emit psnTrophyDetailChanged();
        }
        if (psn_friends_pending_auth) {
            psn_friends_pending_auth = false;
            psn_friends_loading = false;
            psn_friends_needs_auth = unauthorized;
            psn_friends_error = err;
            emit psnFriendsChanged();
        }
        if (psn_friend_profile_pending_auth) {
            psn_friend_profile_pending_auth = false;
            psn_friend_profile_loading = false;
            psn_friend_profile_error = err;
            emit psnFriendProfileChanged();
        }
    });

    connect(psn_api, &PsnApiClient::playHistoryReady, this,
            [this](const QString &accountId, const QVariantMap &trophySummary, const QVariantList &games) {
        psn_history_cache.insert(accountId, games);
        if (!trophySummary.isEmpty())
            psn_summary_cache.insert(accountId, trophySummary);
        bool updatedFriendsIcons = false;
        if (psn_friends_cache.contains(accountId)) {
            auto fpair = psn_friends_cache.value(accountId);
            if (fillFriendGameIconsFromHistory(fpair.first, games)) {
                psn_friends_cache.insert(accountId, fpair);
                updatedFriendsIcons = true;
            }
        }
        if (!settings || settings->GetActivePsnAccountId() != accountId)
            return;
        psn_history_loading = false;
        psn_history_needs_auth = false;
        psn_history_retry_auth = false;
        psn_history_error.clear();
        emit psnHistoryChanged();
        if (updatedFriendsIcons)
            emit psnFriendsChanged();
    });

    connect(psn_api, &PsnApiClient::playHistoryError, this,
            [this](const QString &accountId, const QString &err, bool unauthorized) {
        if (!settings || settings->GetActivePsnAccountId() != accountId)
            return;
        const PsnAccountEntry acc = settings->GetActivePsnAccountEntry();
        if (unauthorized && !psn_history_retry_auth) {
            psn_history_retry_auth = true;
            psn_history_pending_auth = true;
            if (!app_token_in_flight) {
                if (!acc.app_refresh_token.isEmpty()) {
                    app_token_in_flight = true;
                    psn_api->refreshAppTokens(acc.account_id, acc.app_refresh_token);
                    return;
                }
                if (!acc.npsso.isEmpty()) {
                    app_token_in_flight = true;
                    psn_api->exchangeNpssoForAppTokens(acc.account_id, acc.npsso);
                    return;
                }
            }
            return;
        }
        psn_history_loading = false;
        psn_history_needs_auth = unauthorized;
        psn_history_error = err;
        emit psnHistoryChanged();
    });

    connect(psn_api, &PsnApiClient::titleTrophiesReady, this,
            [this](const QString &accountId, const QString &npCommunicationId, const QVariantList &groups, const QVariantList &trophies) {
        const QString targetUid = psn_selected_game.value("targetUserId").toString();
        if (!npCommunicationId.isEmpty()) {
            const QString cacheKey = QStringLiteral("%1|%2|%3").arg(accountId, targetUid, npCommunicationId);
            while (psn_trophy_detail_cache.size() >= 24 && !psn_trophy_detail_cache.contains(cacheKey))
                psn_trophy_detail_cache.erase(psn_trophy_detail_cache.begin());
            psn_trophy_detail_cache.insert(cacheKey, qMakePair(groups, trophies));
        }
        if (!settings || settings->GetActivePsnAccountId() != accountId)
            return;
        if (!npCommunicationId.isEmpty() && psn_selected_game.value("npCommunicationId").toString().isEmpty())
            psn_selected_game["npCommunicationId"] = npCommunicationId;
        psn_title_trophy_groups = groups;
        psn_title_trophies = trophies;
        psn_title_trophy_loading = false;
        psn_title_trophy_error.clear();
        emit psnTrophyDetailChanged();
    });

    connect(psn_api, &PsnApiClient::titleTrophiesError, this,
            [this](const QString &accountId, const QString &err, bool unauthorized) {
        if (!settings || settings->GetActivePsnAccountId() != accountId)
            return;
        const PsnAccountEntry acc = settings->GetActivePsnAccountEntry();
        if (unauthorized && !psn_history_retry_auth && !psn_selected_game.isEmpty()) {
            psn_history_retry_auth = true;
            psn_detail_pending_auth = true;
            psn_pending_detail_game = psn_selected_game;
            if (!app_token_in_flight) {
                if (!acc.app_refresh_token.isEmpty()) {
                    app_token_in_flight = true;
                    psn_api->refreshAppTokens(acc.account_id, acc.app_refresh_token);
                    return;
                }
                if (!acc.npsso.isEmpty()) {
                    app_token_in_flight = true;
                    psn_api->exchangeNpssoForAppTokens(acc.account_id, acc.npsso);
                    return;
                }
            }
            return;
        }
        if (psn_bundle_resolving && psn_selected_game.value("fromStore").toBool())
            return;
        psn_title_trophy_loading = false;
        psn_title_trophy_error = err;
        emit psnTrophyDetailChanged();
    });

    connect(psn_api, &PsnApiClient::trophySetSearchReady, this,
            [this](const QString &, const QVariantList &sets, const QString &err) {
        psn_trophy_set_searching = false;
        psn_trophy_set_search_results = sets;
        psn_trophy_set_search_error = err;
        emit psnTrophySearchChanged();
    });

    connect(psn_api, &PsnApiClient::bundleTrophySetsReady, this,
            [this](const QString &bundleTitle, const QVariantList &sets) {
        psn_bundle_resolving = false;
        const QString curBundle = psn_selected_game.value("bundleTitle").toString();
        const QString curName = psn_selected_game.value("name").toString();
        if (curBundle != bundleTitle && curName != bundleTitle)
            return;
        psn_trophy_set_candidates = sets;
        if (psn_title_trophies.isEmpty() && !sets.isEmpty()) {
            selectPsnTrophySet(sets.first().toMap());
            return;
        }
        if (psn_title_trophies.isEmpty() && sets.isEmpty() && psn_title_trophy_loading) {
            psn_title_trophy_loading = false;
            if (psn_title_trophy_error.isEmpty())
                psn_title_trophy_error = QStringLiteral("未找到该合集的独立 PSN 奖杯组，请在下方搜索单个子游戏名称");
        }
        emit psnTrophyDetailChanged();
    });

    connect(psn_api, &PsnApiClient::friendsReady, this,
            [this](const QString &accountId, const QVariantList &friends, int onlineCount) {
        QVariantList enrichedFriends = friends;
        if (psn_history_cache.contains(accountId))
            fillFriendGameIconsFromHistory(enrichedFriends, psn_history_cache.value(accountId));
        psn_friends_cache.insert(accountId, qMakePair(enrichedFriends, onlineCount));
        if (!settings || settings->GetActivePsnAccountId() != accountId)
            return;
        psn_friends_loading = false;
        psn_friends_needs_auth = false;
        psn_history_retry_auth = false;
        psn_friends_error.clear();
        emit psnFriendsChanged();
    });

    connect(psn_api, &PsnApiClient::friendsError, this,
            [this](const QString &accountId, const QString &err, bool unauthorized) {
        if (!settings || settings->GetActivePsnAccountId() != accountId)
            return;
        const PsnAccountEntry acc = settings->GetActivePsnAccountEntry();
        if (unauthorized && !psn_history_retry_auth) {
            psn_history_retry_auth = true;
            psn_friends_pending_auth = true;
            if (!app_token_in_flight) {
                if (!acc.app_refresh_token.isEmpty()) {
                    app_token_in_flight = true;
                    psn_api->refreshAppTokens(acc.account_id, acc.app_refresh_token);
                    return;
                }
                if (!acc.npsso.isEmpty()) {
                    app_token_in_flight = true;
                    psn_api->exchangeNpssoForAppTokens(acc.account_id, acc.npsso);
                    return;
                }
            }
            return;
        }
        psn_friends_loading = false;
        psn_friends_needs_auth = unauthorized;
        psn_friends_error = err;
        emit psnFriendsChanged();
    });

    connect(psn_api, &PsnApiClient::friendProfileReady, this,
            [this](const QString &accountId,
                   const QString &friendAccountId,
                   const QVariantMap &profile,
                   const QVariantMap &trophySummary,
                   const QVariantList &games,
                   bool trophiesPrivate) {
        const QString cacheKey = QStringLiteral("%1|%2").arg(accountId, friendAccountId);
        FriendProfileCacheEntry entry;
        entry.profile = profile;
        entry.trophySummary = trophySummary;
        entry.games = games;
        entry.trophiesPrivate = trophiesPrivate;
        while (psn_friend_profile_cache.size() >= 16 && !psn_friend_profile_cache.contains(cacheKey))
            psn_friend_profile_cache.erase(psn_friend_profile_cache.begin());
        psn_friend_profile_cache.insert(cacheKey, entry);

        if (!settings || settings->GetActivePsnAccountId() != accountId)
            return;
        if (psn_selected_friend.value("accountId").toString() != friendAccountId)
            return;
        psn_friend_profile = profile;
        if (psn_friend_profile.value("gameIconUrl").toString().isEmpty()
                && !psn_selected_friend.value("gameIconUrl").toString().isEmpty()) {
            psn_friend_profile["gameIconUrl"] = psn_selected_friend.value("gameIconUrl").toString();
        }
        psn_friend_trophy_summary = trophySummary;
        psn_friend_games = games;
        psn_friend_trophies_private = trophiesPrivate;
        psn_friend_profile_loading = false;
        psn_friend_profile_error.clear();
        emit psnFriendProfileChanged();
    });

    connect(psn_api, &PsnApiClient::friendProfileError, this,
            [this](const QString &accountId, const QString &friendAccountId, const QString &err, bool unauthorized) {
        if (!settings || settings->GetActivePsnAccountId() != accountId)
            return;
        if (psn_selected_friend.value("accountId").toString() != friendAccountId)
            return;
        const PsnAccountEntry acc = settings->GetActivePsnAccountEntry();
        if (unauthorized && !psn_history_retry_auth) {
            psn_history_retry_auth = true;
            psn_friend_profile_pending_auth = true;
            psn_pending_friend_account_id = friendAccountId;
            if (!app_token_in_flight) {
                if (!acc.app_refresh_token.isEmpty()) {
                    app_token_in_flight = true;
                    psn_api->refreshAppTokens(acc.account_id, acc.app_refresh_token);
                    return;
                }
                if (!acc.npsso.isEmpty()) {
                    app_token_in_flight = true;
                    psn_api->exchangeNpssoForAppTokens(acc.account_id, acc.npsso);
                    return;
                }
            }
            return;
        }
        psn_friend_profile_loading = false;
        psn_friend_profile_error = err;
        emit psnFriendProfileChanged();
    });

    connect(psn_api, &PsnApiClient::canClientsReady, this,
            [this](const QString &accountId, const QVariantList &clients) {
        psn_can_clients_cache.insert(accountId, clients);
        const bool isActive = (settings && settings->GetActivePsnAccountId() == accountId);
        if (isActive)
            emit psnCanClientsChanged();
        if (!isActive || psn_pending_join_request.isEmpty() || psn_pending_join_request.value("accountId").toString() != accountId)
            return;
        if (!psn_pending_join_request.value("waitingClients").toBool())
            return;
        const QVariantMap req = psn_pending_join_request;
        psn_pending_join_request.clear();
        const QString duid = selectBestCanDuid(clients, psn_hosts, req.value("gameTitleId").toString());
        const PsnAccountEntry acc = settings->GetActivePsnAccountEntry();
        psn_api->sendJoinGameCommand(accountId,
                                     acc.app_access_token,
                                     duid,
                                     req.value("gameIntent"),
                                     req.value("friendName").toString(),
                                     req.value("playingGame").toString(),
                                     req.value("autoStream").toBool());
    });

    connect(psn_api, &PsnApiClient::joinGameCommandFinished, this,
            [this](const QString &accountId,
                   const QString &friendName,
                   const QString &playingGame,
                   bool ok,
                   const QString &err,
                   bool autoStream,
                   const QString &targetDuid) {
        if (!settings || settings->GetActivePsnAccountId() != accountId)
            return;
        psn_join_in_progress = false;
        if (ok) {
            psn_join_status_error = false;
            const QString gameLabel = !playingGame.isEmpty() ? playingGame : QStringLiteral("游戏对局");
            if (autoStream) {
                psn_join_status_message = QStringLiteral("已通知 PS5 加入 %1 的《%2》，正在连接串流...").arg(friendName, gameLabel);
            } else {
                psn_join_status_message = QStringLiteral("已向 PS5 发送加入 %1 的《%2》对局指令").arg(friendName, gameLabel);
            }
            emit psnJoinStateChanged();
            if (autoStream) {
                const QVariantList hostList = hosts();
                int bestIdx = -1;
                int bestScore = -1;
                QString bestName;
                for (int i = 0; i < hostList.size(); ++i) {
                    const QVariantMap hm = hostList.at(i).toMap();
                    if (!hm.value("registered").toBool() || !hm.value("display").toBool())
                        continue;
                    int score = 1;
                    if (hm.value("ps5").toBool())
                        score += 2;
                    if (hm.value("discovered").toBool())
                        score += 1;
                    if (!targetDuid.isEmpty() && hm.value("duid").toString().compare(targetDuid, Qt::CaseInsensitive) == 0)
                        score += 10;
                    if (score > bestScore) {
                        bestScore = score;
                        bestIdx = i;
                        bestName = hm.value("name").toString();
                    }
                }
                if (bestIdx >= 0) {
                    QTimer::singleShot(1200, this, [this, bestIdx, bestName]() {
                        connectToHost(bestIdx, bestName);
                    });
                } else {
                    psn_join_status_message = QStringLiteral("已通知 PS5 加入《%1》，但未找到已注册的可串流主机").arg(gameLabel);
                    emit psnJoinStateChanged();
                }
            }
            return;
        }
        psn_join_status_error = true;
        psn_join_status_message = !err.isEmpty() ? err : QStringLiteral("发送加入游戏指令失败");
        emit psnJoinStateChanged();
    });

    connect(psn_api, &PsnApiClient::storeHomeReady, this,
            [this](const QString &storeRegion, const QVariantMap &homeData) {
        if (storeRegion != psn_store_region)
            return;
        psn_store_home = homeData;
        psn_store_home_loading = false;
        psn_store_home_error.clear();
        emit psnStoreChanged();
    });

    connect(psn_api, &PsnApiClient::storeHomeError, this,
            [this](const QString &storeRegion, const QString &err) {
        if (storeRegion != psn_store_region)
            return;
        psn_store_home_loading = false;
        psn_store_home_error = err;
        emit psnStoreChanged();
    });

    connect(psn_api, &PsnApiClient::storeSearchReady, this,
            [this](const QString &query, const QString &storeRegion, const QVariantList &results) {
        if (query != psn_store_query || storeRegion != psn_store_region)
            return;
        psn_store_results = results;
        psn_store_searching = false;
        psn_store_search_error.clear();
        const bool autoOpen = psn_store_auto_open_first;
        const QString targetName = psn_store_auto_open_target_name;
        psn_store_auto_open_first = false;
        psn_store_auto_open_target_name.clear();
        emit psnStoreChanged();

        if (autoOpen && !results.isEmpty()) {
            const QString normTarget = targetName.trimmed().toLower();
            int bestIdx = 0;
            int bestScore = -1;
            for (int i = 0; i < results.size(); ++i) {
                const QString cand = results.at(i).toMap().value("title").toString().trimmed().toLower();
                int score = 0;
                if (cand == normTarget)
                    score = 100;
                else if (cand.startsWith(normTarget) || normTarget.startsWith(cand))
                    score = 50;
                else if (cand.contains(normTarget))
                    score = 20;
                if (score > bestScore) {
                    bestScore = score;
                    bestIdx = i;
                }
            }
            openPsnStoreGame(results.at(bestIdx).toMap(), false);
        }
    });

    connect(psn_api, &PsnApiClient::storeSearchError, this,
            [this](const QString &query, const QString &err) {
        if (query != psn_store_query)
            return;
        psn_store_searching = false;
        psn_store_auto_open_first = false;
        psn_store_search_error = err;
        emit psnStoreChanged();
    });

    connect(psn_api, &PsnApiClient::storeSearchItemPriceReady, this,
            [this](const QString &query, const QString &storeRegion, const QString &conceptId, const QVariantMap &priceInfo) {
        if (query != psn_store_query || storeRegion != psn_store_region)
            return;
        for (int i = 0; i < psn_store_results.size(); ++i) {
            QVariantMap m = psn_store_results.at(i).toMap();
            if (m.value("conceptId").toString() == conceptId) {
                for (auto it = priceInfo.constBegin(); it != priceInfo.constEnd(); ++it)
                    m.insert(it.key(), it.value());
                psn_store_results[i] = m;
                emit psnStoreChanged();
                break;
            }
        }
    });

    connect(psn_api, &PsnApiClient::storeDetailReady, this,
            [this](const QString &conceptId, const QString &storeRegion, const QVariantMap &detail) {
        const QStringList tids = detail.value("titleIds").toStringList();
        for (const QString &tid : tids) {
            if (!tid.isEmpty())
                psn_store_title_concept_map.insert(tid, conceptId);
        }
        if (psn_store_selected_game.value("conceptId").toString() != conceptId
                || storeRegion != psn_store_region)
            return;
        psn_store_detail = detail;
        psn_store_detail_loading = false;
        psn_store_detail_error.clear();
        emit psnStoreChanged();
    });

    connect(psn_api, &PsnApiClient::storeDetailError, this,
            [this](const QString &conceptId, const QString &err) {
        if (psn_store_selected_game.value("conceptId").toString() != conceptId)
            return;
        psn_store_detail_loading = false;
        psn_store_detail_error = err;
        emit psnStoreChanged();
    });

    connect(psn_api, &PsnApiClient::storeSubPageReady, this,
            [this](const QString &pageKey, const QVariantMap &data) {
        if (pageKey != psn_store_sub_page)
            return;
        psn_store_sub_data = data;
        psn_store_sub_loading = false;
        psn_store_sub_error.clear();
        emit psnStoreChanged();
    });

    connect(psn_api, &PsnApiClient::storeSubPageError, this,
            [this](const QString &pageKey, const QString &err) {
        if (pageKey != psn_store_sub_page)
            return;
        psn_store_sub_loading = false;
        psn_store_sub_error = err;
        emit psnStoreChanged();
    });

    connect(psn_api, &PsnApiClient::storeTitleConceptReady, this,
            [this](const QString &titleId, const QString &conceptId, const QString &conceptName, const QString &coverUrl) {
        if (psn_store_pending_jump_game.isEmpty() || psn_store_pending_jump_game.value("titleId").toString() != titleId)
            return;
        const QVariantMap pending = psn_store_pending_jump_game;
        psn_store_pending_jump_game.clear();
        psn_store_jump_pending_auth = false;

        const QString cleanName = pending.value("cleanName").toString();
        const QString fallbackCover = !pending.value("imageUrl").toString().isEmpty()
                                        ? pending.value("imageUrl").toString()
                                        : coverUrl;
        if (!conceptId.isEmpty()) {
            psn_store_title_concept_map.insert(titleId, conceptId);
            psn_store_searching = false;
            psn_store_search_error.clear();
            psn_store_query.clear();
            psn_store_results.clear();
            QVariantMap item;
            item["conceptId"] = conceptId;
            item["title"] = !cleanName.isEmpty() ? cleanName : conceptName;
            item["coverUrl"] = fallbackCover;
            psn_store_auto_open_first = false;
            openPsnStoreGame(item, false);
            return;
        }

        const QString fallbackQuery = !conceptName.isEmpty() ? conceptName : cleanName;
        if (!fallbackQuery.isEmpty()) {
            psn_store_auto_open_first = true;
            psn_store_auto_open_target_name = fallbackQuery;
            searchPsnStore(fallbackQuery, psn_store_region);
        } else {
            psn_store_searching = false;
            emit psnStoreChanged();
        }
    });

    connect(psn_api, &PsnApiClient::storeZhTitleReady, this,
            [this](const QString &conceptId, const QString &zhTitle) {
        if (conceptId.isEmpty() || zhTitle.isEmpty())
            return;
        if (psn_store_zh_titles.value(conceptId).toString() != zhTitle) {
            psn_store_zh_titles.insert(conceptId, zhTitle);
            emit psnStoreZhTitlesChanged();
        }
    });
}

QVariantList QmlBackend::psnPlayHistory() const
{
    if (!settings)
        return {};
    const QString aid = settings->GetActivePsnAccountId();
    return aid.isEmpty() ? QVariantList{} : psn_history_cache.value(aid);
}

QVariantMap QmlBackend::psnTrophySummary() const
{
    if (!settings)
        return {};
    const QString aid = settings->GetActivePsnAccountId();
    return aid.isEmpty() ? QVariantMap{} : psn_summary_cache.value(aid);
}

QVariantList QmlBackend::psnFriends() const
{
    if (!settings)
        return {};
    const QString aid = settings->GetActivePsnAccountId();
    return aid.isEmpty() ? QVariantList{} : psn_friends_cache.value(aid).first;
}

int QmlBackend::psnFriendsOnlineCount() const
{
    if (!settings)
        return 0;
    const QString aid = settings->GetActivePsnAccountId();
    return aid.isEmpty() ? 0 : psn_friends_cache.value(aid).second;
}

QVariantList QmlBackend::psnCanClients() const
{
    if (!settings)
        return {};
    const QString aid = settings->GetActivePsnAccountId();
    return aid.isEmpty() ? QVariantList{} : psn_can_clients_cache.value(aid);
}

void QmlBackend::ensureAppTokenAndFetch(const PsnAccountEntry &acc, int targetMode)
{
    if (!psn_api)
        return;
    const QDateTime now = QDateTime::currentDateTime().addSecs(60);
    const QDateTime appExp = QDateTime::fromString(acc.app_expiry, Qt::ISODate);
    const bool hasValidAppToken = !acc.app_access_token.isEmpty() && (!appExp.isValid() || now < appExp);

    if (hasValidAppToken) {
        psn_api->fetchUserProfileAndPresence(acc.account_id, acc.app_access_token);
        if (!psn_can_clients_cache.contains(acc.account_id))
            psn_api->fetchCanClients(acc.account_id, acc.app_access_token);
        if (targetMode == 1) {
            psn_api->fetchTitleTrophies(acc.account_id,
                                        acc.app_access_token,
                                        psn_pending_detail_game.value("npCommunicationId").toString(),
                                        psn_pending_detail_game.value("npServiceName").toString(),
                                        psn_pending_detail_game.value("titleId").toString(),
                                        psn_pending_detail_game.value("targetUserId").toString(),
                                        psn_pending_detail_game.value("fallbackTrophyQuery").toString(),
                                        psn_pending_detail_game.value("platform").toString());
            psn_pending_detail_game.clear();
        } else if (targetMode == 2) {
            psn_api->fetchFriendsAndPresences(acc.account_id, acc.app_access_token);
        } else if (targetMode == 4) {
            const QString fid = psn_pending_friend_account_id;
            psn_pending_friend_account_id.clear();
            psn_api->fetchFriendProfileAndTrophies(acc.account_id, acc.app_access_token, fid);
        } else if (targetMode == 3) {
            const QVariantMap req = psn_pending_join_request;
            const QString duid = selectBestCanDuid(psn_can_clients_cache.value(acc.account_id),
                                                   psn_hosts,
                                                   req.value("gameTitleId").toString());
            if (!duid.isEmpty()) {
                psn_pending_join_request.clear();
                psn_api->sendJoinGameCommand(acc.account_id,
                                             acc.app_access_token,
                                             duid,
                                             req.value("gameIntent"),
                                             req.value("friendName").toString(),
                                             req.value("playingGame").toString(),
                                             req.value("autoStream").toBool());
            } else {
                psn_pending_join_request["waitingClients"] = true;
                psn_api->fetchCanClients(acc.account_id, acc.app_access_token);
            }
        } else if (targetMode == 5) {
            if (!psn_store_pending_jump_game.isEmpty()) {
                psn_api->resolveStoreConceptByTitleId(psn_store_pending_jump_game.value("titleId").toString(),
                                                      acc.app_access_token,
                                                      psn_store_region);
            }
        } else {
            psn_api->fetchUserPlayHistoryAndTrophies(acc.account_id, acc.app_access_token);
        }
        return;
    }

    if (targetMode == 1)
        psn_detail_pending_auth = true;
    else if (targetMode == 2)
        psn_friends_pending_auth = true;
    else if (targetMode == 4)
        psn_friend_profile_pending_auth = true;
    else if (targetMode == 5)
        psn_store_jump_pending_auth = true;
    else if (targetMode == 0)
        psn_history_pending_auth = true;

    if (app_token_in_flight)
        return;

    if (!acc.app_refresh_token.isEmpty()) {
        app_token_in_flight = true;
        psn_api->refreshAppTokens(acc.account_id, acc.app_refresh_token);
        return;
    }

    if (!acc.npsso.isEmpty()) {
        app_token_in_flight = true;
        psn_api->exchangeNpssoForAppTokens(acc.account_id, acc.npsso);
        return;
    }

    if (targetMode == 1) {
        psn_detail_pending_auth = false;
        psn_title_trophy_loading = false;
        psn_title_trophy_error = QStringLiteral("尚未完成游玩记录/奖杯授权");
        emit psnTrophyDetailChanged();
    } else if (targetMode == 2) {
        psn_friends_pending_auth = false;
        psn_friends_loading = false;
        psn_friends_needs_auth = true;
        psn_friends_error.clear();
        emit psnFriendsChanged();
    } else if (targetMode == 4) {
        psn_friend_profile_pending_auth = false;
        psn_pending_friend_account_id.clear();
        psn_friend_profile_loading = false;
        psn_friend_profile_error = QStringLiteral("尚未完成 PSN 移动授权");
        emit psnFriendProfileChanged();
    } else if (targetMode == 3) {
        psn_pending_join_request.clear();
        psn_join_in_progress = false;
        psn_join_status_error = true;
        psn_join_status_message = QStringLiteral("当前账号尚未完成 PSN 移动授权，无法远程加入游戏");
        emit psnJoinStateChanged();
    } else if (targetMode == 5) {
        psn_store_jump_pending_auth = false;
        const QVariantMap pending = psn_store_pending_jump_game;
        psn_store_pending_jump_game.clear();
        const QString cleanName = pending.value("cleanName").toString();
        if (!cleanName.isEmpty()) {
            psn_store_auto_open_first = true;
            psn_store_auto_open_target_name = cleanName;
            searchPsnStore(cleanName, psn_store_region);
        } else {
            psn_store_searching = false;
            emit psnStoreChanged();
        }
    } else {
        psn_history_loading = false;
        psn_history_needs_auth = true;
        psn_history_error.clear();
        emit psnHistoryChanged();
    }
}

void QmlBackend::joinFriendGame(const QVariantMap &friendItem, bool autoStream)
{
    if (!settings || !psn_api)
        return;
    const PsnAccountEntry acc = settings->GetActivePsnAccountEntry();
    if (acc.account_id.isEmpty()) {
        psn_join_status_error = true;
        psn_join_status_message = QStringLiteral("请先登录 PSN 账号");
        emit psnJoinStateChanged();
        return;
    }
    const QVariant gameIntent = friendItem.value("gameIntent");
    const bool hasIntent = gameIntent.isValid() && !gameIntent.isNull()
                           && (!gameIntent.toString().isEmpty() || !gameIntent.toMap().isEmpty());
    if (!hasIntent) {
        psn_join_status_error = true;
        psn_join_status_message = QStringLiteral("该好友当前对局未开放直接加入凭证");
        emit psnJoinStateChanged();
        return;
    }

    const QString friendName = friendItem.value("onlineId").toString();
    const QString playingGame = friendItem.value("playingGame").toString();
    const QString gameTid = friendItem.value("gameTitleId").toString();

    psn_join_in_progress = true;
    psn_join_status_error = false;
    psn_join_status_message = QStringLiteral("正在向 PS5 发送加入 %1 的《%2》指令...").arg(friendName, playingGame);
    emit psnJoinStateChanged();

    psn_pending_join_request.clear();
    psn_pending_join_request["accountId"] = acc.account_id;
    psn_pending_join_request["friendName"] = friendName;
    psn_pending_join_request["playingGame"] = playingGame;
    psn_pending_join_request["gameTitleId"] = gameTid;
    psn_pending_join_request["gameIntent"] = gameIntent;
    psn_pending_join_request["autoStream"] = autoStream;
    psn_pending_join_request["waitingClients"] = false;

    ensureAppTokenAndFetch(acc, 3);
}

void QmlBackend::clearPsnJoinStatus()
{
    psn_join_in_progress = false;
    psn_join_status_error = false;
    psn_join_status_message.clear();
    emit psnJoinStateChanged();
}

void QmlBackend::refreshPsnPlayHistory(bool force)
{
    if (!settings || !psn_api)
        return;
    const PsnAccountEntry acc = settings->GetActivePsnAccountEntry();
    if (acc.account_id.isEmpty()) {
        psn_history_loading = false;
        psn_history_needs_auth = false;
        psn_history_error.clear();
        emit psnHistoryChanged();
        return;
    }

    psn_api->invalidateHistoryRequests();
    psn_history_retry_auth = false;

    if (!force && psn_history_cache.contains(acc.account_id)) {
        psn_history_needs_auth = false;
        psn_history_loading = false;
        psn_history_error.clear();
        emit psnHistoryChanged();
        return;
    }

    if (force) {
        psn_presence_cache.remove(acc.account_id);
        const QString prefix = acc.account_id + QLatin1Char('|');
        for (auto it = psn_trophy_detail_cache.begin(); it != psn_trophy_detail_cache.end();) {
            if (it.key().startsWith(prefix))
                it = psn_trophy_detail_cache.erase(it);
            else
                ++it;
        }
        enrichActivePsnProfileIfNeeded();
    }

    psn_history_loading = true;
    psn_history_needs_auth = false;
    psn_history_error.clear();
    emit psnHistoryChanged();

    ensureAppTokenAndFetch(acc, 0);
}

void QmlBackend::refreshPsnFriends(bool force)
{
    if (!settings || !psn_api)
        return;
    const PsnAccountEntry acc = settings->GetActivePsnAccountEntry();
    if (acc.account_id.isEmpty()) {
        psn_friends_loading = false;
        psn_friends_needs_auth = false;
        psn_friends_error.clear();
        emit psnFriendsChanged();
        return;
    }

    psn_api->invalidateFriendsRequests();
    psn_history_retry_auth = false;

    if (!force && psn_friends_cache.contains(acc.account_id)) {
        psn_friends_needs_auth = false;
        psn_friends_loading = false;
        psn_friends_error.clear();
        emit psnFriendsChanged();
        return;
    }

    psn_friends_loading = true;
    psn_friends_needs_auth = false;
    psn_friends_error.clear();
    emit psnFriendsChanged();

    ensureAppTokenAndFetch(acc, 2);
}

void QmlBackend::authorizePsnHistoryWithNpsso(const QString &npsso)
{
    if (!settings || !psn_api)
        return;
    QString clean = npsso.trimmed();
    if (clean.startsWith('{')) {
        const QJsonDocument doc = QJsonDocument::fromJson(clean.toUtf8());
        if (doc.isObject())
            clean = doc.object().value("npsso").toString().trimmed();
    }
    if (clean.length() < 32) {
        psn_history_needs_auth = true;
        psn_history_error = QStringLiteral("NPSSO 格式无效（应为 64 位字符串或包含 npsso 的 JSON）");
        psn_friends_needs_auth = true;
        psn_friends_error = psn_history_error;
        emit psnHistoryChanged();
        emit psnFriendsChanged();
        return;
    }

    const PsnAccountEntry acc = settings->GetActivePsnAccountEntry();
    if (acc.account_id.isEmpty())
        return;

    settings->UpdatePsnAccountAppData(acc.account_id, QString(), clean, QString(), QString(), QString());
    psn_history_retry_auth = false;
    psn_history_loading = true;
    psn_history_needs_auth = false;
    psn_history_error.clear();
    psn_friends_loading = true;
    psn_friends_needs_auth = false;
    psn_friends_error.clear();
    psn_history_pending_auth = true;
    psn_friends_pending_auth = true;
    app_token_in_flight = true;
    emit psnHistoryChanged();
    emit psnFriendsChanged();

    psn_api->exchangeNpssoForAppTokens(acc.account_id, clean);
}

void QmlBackend::openNpssoLink()
{
    QDesktopServices::openUrl(QUrl(QStringLiteral("https://ca.account.sony.com/api/v1/ssocookie")));
}

void QmlBackend::openGameTrophies(const QVariantMap &game, bool force)
{
    if (!settings || !psn_api)
        return;
    const PsnAccountEntry acc = settings->GetActivePsnAccountEntry();
    const bool keepCandidates = game.value("fromCandidateSwitch").toBool();
    if (!keepCandidates) {
        psn_trophy_set_candidates.clear();
        psn_bundle_resolving = false;
        psn_api->invalidateBundleTrophyRequests();
    }
    psn_trophy_set_search_results.clear();
    psn_trophy_set_search_error.clear();
    psn_trophy_set_searching = false;
    emit psnTrophySearchChanged();

    psn_selected_game = game;
    psn_title_trophy_groups.clear();
    psn_title_trophies.clear();
    psn_title_trophy_error.clear();

    const QString commId = game.value("npCommunicationId").toString();
    const QString targetUid = game.value("targetUserId").toString();
    const QString cacheKey = (!acc.account_id.isEmpty() && !commId.isEmpty())
        ? QStringLiteral("%1|%2|%3").arg(acc.account_id, targetUid, commId)
        : QString();

    if (!force && !cacheKey.isEmpty() && psn_trophy_detail_cache.contains(cacheKey)) {
        const auto &cached = psn_trophy_detail_cache.value(cacheKey);
        psn_title_trophy_groups = cached.first;
        psn_title_trophies = cached.second;
        psn_title_trophy_loading = false;
        emit psnTrophyDetailChanged();
        return;
    }

    psn_api->invalidateTrophyDetailRequests();
    psn_title_trophy_loading = true;
    psn_history_retry_auth = false;
    psn_pending_detail_game = game;
    emit psnTrophyDetailChanged();

    ensureAppTokenAndFetch(acc, 1);
}

void QmlBackend::openFriendProfile(const QVariantMap &friendItem, bool force)
{
    if (!settings || !psn_api)
        return;
    const PsnAccountEntry acc = settings->GetActivePsnAccountEntry();
    const QString friendAccountId = friendItem.value("accountId").toString();
    psn_selected_friend = friendItem;
    psn_friend_profile = friendItem;
    psn_friend_trophy_summary.clear();
    psn_friend_games.clear();
    psn_friend_trophies_private = false;
    psn_friend_profile_error.clear();

    if (acc.account_id.isEmpty() || friendAccountId.isEmpty()) {
        psn_friend_profile_loading = false;
        psn_friend_profile_error = QStringLiteral("缺少好友账号信息");
        emit psnFriendProfileChanged();
        return;
    }

    const QString cacheKey = QStringLiteral("%1|%2").arg(acc.account_id, friendAccountId);
    if (!force && psn_friend_profile_cache.contains(cacheKey)) {
        const auto &cached = psn_friend_profile_cache.value(cacheKey);
        psn_friend_profile = cached.profile;
        if (psn_friend_profile.value("gameIconUrl").toString().isEmpty()
                && !friendItem.value("gameIconUrl").toString().isEmpty()) {
            psn_friend_profile["gameIconUrl"] = friendItem.value("gameIconUrl").toString();
        }
        psn_friend_trophy_summary = cached.trophySummary;
        psn_friend_games = cached.games;
        psn_friend_trophies_private = cached.trophiesPrivate;
        psn_friend_profile_loading = false;
        emit psnFriendProfileChanged();
        return;
    }

    psn_api->invalidateFriendProfileRequests();
    psn_friend_profile_loading = true;
    psn_history_retry_auth = false;
    psn_pending_friend_account_id = friendAccountId;
    emit psnFriendProfileChanged();

    ensureAppTokenAndFetch(acc, 4);
}

void QmlBackend::setPsnStoreRegion(const QString &region)
{
    const QString norm = region.trimmed().toUpper();
    if (norm.isEmpty() || norm == psn_store_region)
        return;
    psn_store_region = norm;
    psn_store_home.clear();
    psn_store_home_error.clear();
    emit psnStoreChanged();
    loadPsnStoreHome(true);
    if (psn_store_detail_open && !psn_store_selected_game.value("conceptId").toString().isEmpty())
        openPsnStoreGame(psn_store_selected_game, false);
    if (!psn_store_query.isEmpty())
        searchPsnStore(psn_store_query, psn_store_region);
    if (psn_store_sub_page == QLatin1String("deals")
            || psn_store_sub_page == QLatin1String("top-rated")
            || psn_store_sub_page == QLatin1String("best-sellers")) {
        openPsnStoreSubPage(psn_store_sub_page, psn_store_sub_params);
    }
}

void QmlBackend::loadPsnStoreHome(bool force)
{
    if (!psn_api)
        return;
    if (!force && (psn_store_home_loading || (!psn_store_home.isEmpty() && psn_store_home.value("storeRegion").toString() == psn_store_region)))
        return;
    psn_store_home_loading = true;
    psn_store_home_error.clear();
    emit psnStoreChanged();
    psn_api->fetchStoreHome(psn_store_region);
}

void QmlBackend::searchPsnStore(const QString &query, const QString &region)
{
    if (!psn_api)
        return;
    psn_store_jump_pending_auth = false;
    psn_store_pending_jump_game.clear();
    const QString reg = region.trimmed().isEmpty() ? psn_store_region : region.trimmed().toUpper();
    const QString trimmed = query.trimmed();
    psn_store_region = reg;
    psn_store_query = trimmed;
    psn_store_search_error.clear();
    if (psn_store_sub_page != QLatin1String("compare")) {
        psn_store_sub_page.clear();
        psn_store_sub_data.clear();
        psn_store_sub_loading = false;
        psn_store_sub_error.clear();
    }
    if (trimmed.isEmpty()) {
        psn_store_results.clear();
        psn_store_searching = false;
        psn_store_detail_open = false;
        emit psnStoreChanged();
        return;
    }
    psn_store_detail_open = false;
    psn_store_searching = true;
    emit psnStoreChanged();
    psn_api->searchStoreGames(trimmed, reg);
}

void QmlBackend::clearPsnStoreSearch()
{
    psn_store_jump_pending_auth = false;
    psn_store_pending_jump_game.clear();
    psn_store_query.clear();
    psn_store_results.clear();
    psn_store_search_error.clear();
    psn_store_searching = false;
    psn_store_detail_open = false;
    emit psnStoreChanged();
    loadPsnStoreHome(false);
}

void QmlBackend::openPsnStoreGame(const QVariantMap &item, bool force)
{
    Q_UNUSED(force);
    if (!psn_api)
        return;
    const QString cid = item.value("conceptId").toString().trimmed();
    if (cid.isEmpty())
        return;
    psn_store_selected_game = item;
    psn_store_detail.clear();
    psn_store_detail_error.clear();
    psn_store_detail_open = true;
    psn_store_detail_loading = true;
    emit psnStoreChanged();
    psn_api->fetchStoreGameDetail(cid,
                                  psn_store_region,
                                  item.value("title").toString(),
                                  item.value("coverUrl").toString());
}

void QmlBackend::closePsnStoreDetail()
{
    psn_store_detail_open = false;
    psn_store_detail_loading = false;
    psn_store_detail.clear();
    psn_store_selected_game.clear();
    psn_store_detail_error.clear();
    emit psnStoreChanged();
    if (psn_store_sub_page.isEmpty() && psn_store_query.isEmpty() && psn_store_home.isEmpty())
        loadPsnStoreHome(false);
}

void QmlBackend::openPsnStoreSubPage(const QString &pageKey, const QVariantMap &params)
{
    if (!psn_api)
        return;
    const QString key = pageKey.trimmed();
    if (key.isEmpty()) {
        closePsnStoreSubPage();
        return;
    }
    psn_store_detail_open = false;
    psn_store_sub_page = key;
    psn_store_sub_params = params;
    psn_store_sub_loading = true;
    psn_store_sub_error.clear();
    emit psnStoreChanged();
    psn_api->fetchStoreSubPage(key, params, psn_store_region);
}

void QmlBackend::closePsnStoreSubPage()
{
    psn_store_sub_page.clear();
    psn_store_sub_params.clear();
    psn_store_sub_data.clear();
    psn_store_sub_loading = false;
    psn_store_sub_error.clear();
    emit psnStoreChanged();
    if (psn_store_query.isEmpty() && psn_store_home.isEmpty())
        loadPsnStoreHome(false);
}

void QmlBackend::jumpToPsnStoreForGame(const QVariantMap &game)
{
    QString rawName = game.value("name").toString().trimmed();
    if (rawName.isEmpty())
        rawName = game.value("playingGame").toString().trimmed();
    if (rawName.isEmpty())
        rawName = game.value("title").toString().trimmed();

    QString cleanName = rawName;
    cleanName.replace(QRegularExpression(QStringLiteral("[™®©]")), QString());
    cleanName.replace(QRegularExpression(QStringLiteral("\\s*\\((?:PS4|PS5|PlayStation®?\\d?|简體中文|簡體中文|繁體中文|英文|韓文|日文).*?\\)$"),
                                         QRegularExpression::CaseInsensitiveOption),
                      QString());
    cleanName = cleanName.simplified();

    const QString titleId = game.value("titleId").toString().trimmed();
    const QString mappedConceptId = !titleId.isEmpty() ? psn_store_title_concept_map.value(titleId) : QString();

    psn_store_sub_page.clear();
    psn_store_sub_data.clear();
    psn_store_sub_loading = false;
    psn_store_sub_error.clear();
    psn_store_jump_pending_auth = false;
    psn_store_pending_jump_game.clear();

    emit openPsnStoreRequested();

    if (!mappedConceptId.isEmpty()) {
        QVariantMap item;
        item["conceptId"] = mappedConceptId;
        item["title"] = cleanName;
        item["coverUrl"] = game.value("imageUrl").toString();
        psn_store_auto_open_first = false;
        psn_store_query.clear();
        psn_store_results.clear();
        psn_store_searching = false;
        psn_store_search_error.clear();
        openPsnStoreGame(item, false);
        return;
    }

    if (!titleId.isEmpty() && settings) {
        QVariantMap pending;
        pending["titleId"] = titleId;
        pending["cleanName"] = cleanName;
        pending["imageUrl"] = game.value("imageUrl").toString();
        psn_store_pending_jump_game = pending;
        psn_store_auto_open_first = false;
        psn_store_query = cleanName;
        psn_store_results.clear();
        psn_store_searching = true;
        psn_store_search_error.clear();
        psn_store_detail_open = false;
        psn_store_selected_game.clear();
        psn_store_detail.clear();
        psn_store_detail_error.clear();
        psn_store_detail_loading = false;
        emit psnStoreChanged();
        ensureAppTokenAndFetch(settings->GetActivePsnAccountEntry(), 5);
        return;
    }

    if (!cleanName.isEmpty()) {
        psn_store_auto_open_first = true;
        psn_store_auto_open_target_name = cleanName;
        psn_store_selected_game.clear();
        psn_store_detail.clear();
        psn_store_detail_error.clear();
        psn_store_detail_loading = false;
        searchPsnStore(cleanName, psn_store_region);
    }
}

void QmlBackend::openPsnStoreGameTrophies(const QVariantMap &detail)
{
    const QVariantMap d = detail.isEmpty() ? psn_store_detail : detail;
    QStringList tids = d.value("titleIds").toStringList();
    if (tids.isEmpty()) {
        static const QRegularExpression prodRe(QStringLiteral("[A-Z]{2}\\d{4}-([A-Z]{4}\\d{5}_\\d{2})-"));
        for (const QString &uStr : { d.value("buyUrl").toString(), d.value("storeUrl").toString() }) {
            const auto m = prodRe.match(uStr);
            if (m.hasMatch() && !tids.contains(m.captured(1)))
                tids.append(m.captured(1));
        }
    }
    // Prefer PS5 PPSA titleIds first, then PS4 CUSA, then others
    std::stable_sort(tids.begin(), tids.end(), [](const QString &a, const QString &b) {
        auto rank = [](const QString &s) {
            if (s.startsWith(QLatin1String("PPSA"))) return 0;
            if (s.startsWith(QLatin1String("CUSA"))) return 1;
            return 2;
        };
        return rank(a) < rank(b);
    });
    if (tids.size() > 5)
        tids = tids.mid(0, 5);

    QVariantMap game;
    QString title = d.value("title").toString().trimmed();
    if (title.isEmpty())
        title = psn_store_selected_game.value("title").toString().trimmed();
    const QString enTitle = d.value("psdbTitle").toString().trimmed();
    QString cover = d.value("coverUrl").toString().trimmed();
    if (cover.isEmpty())
        cover = psn_store_selected_game.value("coverUrl").toString().trimmed();
    const QStringList plats = d.value("platforms").toStringList();
    game["name"] = title;
    game["imageUrl"] = cover;
    game["platform"] = plats.join(QStringLiteral(" / "));
    game["titleId"] = tids.join(QLatin1Char(','));
    game["conceptId"] = d.value("conceptId").toString().trimmed();
    game["fromStore"] = true;
    game["playDurationText"] = QStringLiteral("商店奖杯预览");
    QStringList fbQueries;
    if (!title.isEmpty()) fbQueries.append(title);
    if (!enTitle.isEmpty() && enTitle != title) fbQueries.append(enTitle);
    game["fallbackTrophyQuery"] = fbQueries.join(QLatin1Char('|'));
    if (!title.isEmpty())
        game["bundleTitle"] = title;

    auto extractBundleSubQueries = [](const QString &bTitle, const QString &bEnTitle, const QString &desc) {
        QStringList subs;
        static const QRegularExpression bulletRe(QStringLiteral("^\\s*(?:[•·●▪\\-*]|\\d+[.、\\)])\\s*(.+)$"));
        static const QRegularExpression nonGameRe(
            QStringLiteral("^(?:PS4|PS5|DualSense|DualShock|HDR|4K|120\\s*Hz|FPS|支持|包含|需要|必须|注意|警告|语言|语音|字幕|下载|容量|空间|在线|线上|多人|单人|网络|会员|特典|奖励|预购|升级|版本|存档|适用|兼容性|内容|以下|请|若|如|免责|Available|Includes|Requires|Features|Compatible|Internet|PlayStation\\s*Plus)"),
            QRegularExpression::CaseInsensitiveOption);

        const QStringList lines = desc.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &rawLine : lines) {
            const auto bm = bulletRe.match(rawLine);
            if (!bm.hasMatch())
                continue;
            const QString body = bm.captured(1).simplified().trimmed();
            if (body.isEmpty())
                continue;

            QString cand;
            const int fullColon = body.indexOf(QChar(0xFF1A));
            if (fullColon >= 2 && fullColon <= 80) {
                cand = body.left(fullColon).trimmed();
            } else {
                static const QRegularExpression sepRe(QStringLiteral(":\\s+|\\s+[—–-]\\s+"));
                QList<int> sepPositions;
                auto it = sepRe.globalMatch(body);
                while (it.hasNext()) {
                    const int pos = it.next().capturedStart();
                    if (pos >= 2 && pos <= 80)
                        sepPositions.append(pos);
                }
                if (sepPositions.size() >= 2) {
                    cand = body.left(sepPositions.at(1)).trimmed();
                } else if (sepPositions.size() == 1) {
                    const int p0 = sepPositions.first();
                    const QString tail = body.mid(p0 + 1).trimmed();
                    cand = (tail.size() > 24 || tail.contains(QRegularExpression(QStringLiteral("[\\x{4E00}-\\x{9FFF}]"))))
                               ? body.left(p0).trimmed()
                               : body;
                } else if (body.size() <= 60) {
                    cand = body;
                }
            }

            cand.remove(QRegularExpression(QStringLiteral("[™®©《》]")));
            cand = cand.simplified().trimmed();
            if (cand.size() < 3 || cand.size() > 70)
                continue;
            if (nonGameRe.match(cand).hasMatch())
                continue;
            if (!subs.contains(cand))
                subs.append(cand);
            if (subs.size() >= 6)
                break;
        }

        if (subs.size() >= 2)
            return subs;

        static const QRegularExpression bundleTitleRe(
            QStringLiteral("(三部曲|合集|合辑|套装|组合包|trilogy|collection|anthology|bundle)"),
            QRegularExpression::CaseInsensitiveOption);
        if (bundleTitleRe.match(bTitle).hasMatch() || bundleTitleRe.match(bEnTitle).hasMatch()) {
            QString base = !bEnTitle.isEmpty() ? bEnTitle : bTitle;
            base.remove(QRegularExpression(QStringLiteral("\\s*\\([^\\)]*\\)\\s*$")));
            const int colonPos = base.indexOf(QRegularExpression(QStringLiteral("[：:]")));
            QString series;
            if (colonPos >= 3) {
                series = base.left(colonPos).trimmed();
            } else {
                series = base;
                series.replace(bundleTitleRe, QString());
                series.remove(QRegularExpression(QStringLiteral("(最终版|最终|终极版|终极|重制版|重制|Definitive Edition|Remastered|The\\s+|–|—|-)+$"),
                                                 QRegularExpression::CaseInsensitiveOption));
                series = series.simplified().trimmed();
            }
            if (series.size() >= 3)
                return QStringList{ QStringLiteral("__SERIES__:") + series };
        }
        return QStringList{};
    };
    const QStringList bundleSubs = extractBundleSubQueries(title, enTitle, d.value("description").toString());

    // Check active account's play history & currently loaded friend games for an already-known npCommunicationId
    auto normTitleKey = [](QString s) {
        s.remove(QRegularExpression(QStringLiteral("[™®©《》：:·\\-\\s\\(\\)]")));
        return s.toLower();
    };
    const QString kZh = normTitleKey(title);
    const QString kEn = normTitleKey(enTitle);
    QList<QVariantList> candidateLists;
    if (settings) {
        const QString aid = settings->GetActivePsnAccountId();
        if (!aid.isEmpty() && psn_history_cache.contains(aid))
            candidateLists.append(psn_history_cache.value(aid));
    }
    if (!psn_friend_games.isEmpty())
        candidateLists.append(psn_friend_games);

    for (const QVariantList &clist : candidateLists) {
        bool matched = false;
        for (const QVariant &cv : clist) {
            const QVariantMap cm = cv.toMap();
            const QString commId = cm.value("npCommunicationId").toString().trimmed();
            if (commId.isEmpty())
                continue;
            const QString cTid = cm.value("titleId").toString().trimmed();
            const QString cName = normTitleKey(cm.value("name").toString());
            if ((!cTid.isEmpty() && tids.contains(cTid))
                    || (!kZh.isEmpty() && cName == kZh)
                    || (!kEn.isEmpty() && cName == kEn)) {
                game["npCommunicationId"] = commId;
                game["npServiceName"] = cm.value("npServiceName").toString().trimmed();
                if (!cm.value("targetUserId").toString().isEmpty())
                    game["targetUserId"] = cm.value("targetUserId").toString();
                if (!cTid.isEmpty())
                    game["titleId"] = cTid;
                matched = true;
                break;
            }
        }
        if (matched)
            break;
    }

    openGameTrophies(game, true);
    if (!bundleSubs.isEmpty()) {
        psn_bundle_resolving = true;
        psn_api->resolveBundleTrophySets(title, bundleSubs, plats.join(QStringLiteral(" / ")));
    }
    emit openGameTrophiesRequested();
}

void QmlBackend::searchPsnTrophySets(const QString &query)
{
    if (!psn_api)
        return;
    const QString q = query.trimmed();
    if (q.isEmpty()) {
        psn_trophy_set_searching = false;
        psn_trophy_set_search_results.clear();
        psn_trophy_set_search_error.clear();
        emit psnTrophySearchChanged();
        return;
    }
    psn_trophy_set_searching = true;
    psn_trophy_set_search_error.clear();
    emit psnTrophySearchChanged();
    psn_api->searchTrophySets(q);
}

void QmlBackend::selectPsnTrophySet(const QVariantMap &setItem)
{
    const QString commId = setItem.value("npCommunicationId").toString().trimmed();
    if (commId.isEmpty())
        return;
    QVariantMap nextGame = psn_selected_game;
    if (nextGame.value("bundleTitle").toString().isEmpty() && !nextGame.value("name").toString().isEmpty())
        nextGame["bundleTitle"] = nextGame.value("name").toString();
    const QString itemTitle = setItem.value("title").toString().trimmed();
    if (!itemTitle.isEmpty())
        nextGame["name"] = itemTitle;
    const QString iconUrl = setItem.value("iconUrl").toString().trimmed();
    if (!iconUrl.isEmpty())
        nextGame["imageUrl"] = iconUrl;
    const QString plat = setItem.value("platform").toString().trimmed();
    if (!plat.isEmpty())
        nextGame["platform"] = plat;
    nextGame["npCommunicationId"] = commId;
    nextGame["npServiceName"] = setItem.value("npServiceName").toString().trimmed();
    nextGame["fromCandidateSwitch"] = true;
    nextGame.remove("titleId");
    nextGame.remove("fallbackTrophyQuery");
    openGameTrophies(nextGame, false);
}

void QmlBackend::openExternalUrl(const QString &url)
{
    const QUrl u(url.trimmed());
    if (u.isValid() && (u.scheme() == QLatin1String("https") || u.scheme() == QLatin1String("http")))
        QDesktopServices::openUrl(u);
}

void PsnConnectionWorker::ConnectPsnConnection(StreamSession *session, const QString &duid, const bool &ps5)
{
    ChiakiErrorCode result = session->ConnectPsnConnection(duid, ps5);
    emit resultReady(result);
}
