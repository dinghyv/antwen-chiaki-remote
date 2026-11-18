#pragma once

#include "streamsession.h"
#include "discoverymanager.h"
#include "qmlmainwindow.h"
#include "qmlcontroller.h"
#include "qmlsettings.h"
#include "psnapiclient.h"
#ifdef Q_OS_WINDOWS
#include "webview2_login.h"
#endif

#include <QObject>
#include <QMutex>
#include <QThread>
#include <QJSValue>
#include <QSet>
#include <QUrl>
#include <QFutureWatcher>
#include <QFuture>
#include <QAtomicInteger>
#ifdef CHIAKI_HAVE_WEBENGINE
#include <QQuickWebEngineProfile>
#include <QWebEngineUrlRequestInterceptor>
#endif

class SystemdInhibit;
#ifdef Q_OS_MACOS
    class MacWakeSleep;
#elif defined(Q_OS_WINDOWS)
    class WindowsWakeSleep;
#endif

class QmlRegist : public QObject
{
    Q_OBJECT

public:
    QmlRegist(const ChiakiRegistInfo &regist_info, uint32_t log_mask, QObject *parent = nullptr);

signals:
    void log(ChiakiLogLevel level, const QString &msg);
    void failed();
    void success(const RegisteredHost& host);

private:
    static void log_cb(ChiakiLogLevel level, const char *msg, void *user);
    static void regist_cb(ChiakiRegistEvent *event, void *user);

    ChiakiLog chiaki_log;
    ChiakiRegist chiaki_regist;
};

class PsnConnectionWorker : public QObject
{
    Q_OBJECT

public:
    void ConnectPsnConnection(StreamSession *session, const QString &duid, const bool &ps5);

signals:
    void resultReady(const ChiakiErrorCode &err);
};

#ifdef CHIAKI_HAVE_WEBENGINE
class SecUaRequestInterceptor : public QWebEngineUrlRequestInterceptor {
    Q_OBJECT

public:
    SecUaRequestInterceptor(QString version, QObject *p = Q_NULLPTR) : QWebEngineUrlRequestInterceptor(p) { chrome_version = version; };
    void interceptRequest(QWebEngineUrlRequestInfo &info) override {
#ifdef Q_OS_WINDOWS
        info.setHttpHeader("Sec-Ch-Ua", QString("\"Not(A:Brand\";v=\"99\", \"Microsoft Edge\";v=\"%1\", \"Chromium\";v=\"%1\"").arg(chrome_version).toUtf8());
#else
        info.setHttpHeader("Sec-Ch-Ua", QString("\"Not(A:Brand\";v=\"99\", \"Google Chrome\";v=\"%1\", \"Chromium\";v=\"%1\"").arg(chrome_version).toUtf8());
#endif
    }
private:
    QString chrome_version;
};
#endif
class QmlBackend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QmlMainWindow* window READ qmlWindow CONSTANT)
    Q_PROPERTY(QmlSettings* settings READ qmlSettings CONSTANT)
    Q_PROPERTY(StreamSession* session READ qmlSession NOTIFY sessionChanged)
    Q_PROPERTY(QList<QmlController*> controllers READ qmlControllers NOTIFY controllersChanged)
    Q_PROPERTY(bool discoveryEnabled READ discoveryEnabled WRITE setDiscoveryEnabled NOTIFY discoveryEnabledChanged)
    Q_PROPERTY(QVariantList hosts READ hosts NOTIFY hostsChanged)
    Q_PROPERTY(QVariantList hiddenHosts READ hiddenHosts NOTIFY hiddenHostsChanged)
    Q_PROPERTY(bool autoConnect READ autoConnect NOTIFY autoConnectChanged)
    Q_PROPERTY(PsnConnectState connectState READ connectState WRITE setConnectState NOTIFY connectStateChanged)
    Q_PROPERTY(QVariantList currentControllerMapping READ currentControllerMapping NOTIFY currentControllerMappingChanged)
    Q_PROPERTY(QString currentControllerType READ currentControllerType NOTIFY currentControllerTypeChanged)
    Q_PROPERTY(bool controllerMappingDefaultMapping READ controllerMappingDefaultMapping NOTIFY controllerMappingDefaultMappingChanged)
    Q_PROPERTY(bool controllerMappingInProgress READ controllerMappingInProgress NOTIFY controllerMappingInProgressChanged)
    Q_PROPERTY(bool controllerMappingAltered READ controllerMappingAltered NOTIFY controllerMappingAlteredChanged)
    Q_PROPERTY(bool enableAnalogStickMapping READ enableAnalogStickMapping WRITE setEnableAnalogStickMapping NOTIFY enableAnalogStickMappingChanged)
    Q_PROPERTY(QVariantList psnAccounts READ psnAccounts NOTIFY psnAccountsChanged)
    Q_PROPERTY(QString activePsnAccountId READ activePsnAccountId NOTIFY psnAccountsChanged)
    Q_PROPERTY(bool updatingPsnHosts READ isUpdatingPsnHosts NOTIFY updatingPsnHostsChanged)
    Q_PROPERTY(QVariantList psnPlayHistory READ psnPlayHistory NOTIFY psnHistoryChanged)
    Q_PROPERTY(QVariantMap psnTrophySummary READ psnTrophySummary NOTIFY psnHistoryChanged)
    Q_PROPERTY(bool psnHistoryLoading READ psnHistoryLoading NOTIFY psnHistoryChanged)
    Q_PROPERTY(bool psnHistoryNeedsAuth READ psnHistoryNeedsAuth NOTIFY psnHistoryChanged)
    Q_PROPERTY(QString psnHistoryError READ psnHistoryError NOTIFY psnHistoryChanged)
    Q_PROPERTY(QVariantMap psnSelectedGame READ psnSelectedGame NOTIFY psnTrophyDetailChanged)
    Q_PROPERTY(QVariantList psnTitleTrophyGroups READ psnTitleTrophyGroups NOTIFY psnTrophyDetailChanged)
    Q_PROPERTY(QVariantList psnTitleTrophies READ psnTitleTrophies NOTIFY psnTrophyDetailChanged)
    Q_PROPERTY(bool psnTitleTrophyLoading READ psnTitleTrophyLoading NOTIFY psnTrophyDetailChanged)
    Q_PROPERTY(QString psnTitleTrophyError READ psnTitleTrophyError NOTIFY psnTrophyDetailChanged)
    Q_PROPERTY(QVariantList psnTrophySetCandidates READ psnTrophySetCandidates NOTIFY psnTrophyDetailChanged)
    Q_PROPERTY(QVariantList psnTrophySetSearchResults READ psnTrophySetSearchResults NOTIFY psnTrophySearchChanged)
    Q_PROPERTY(bool psnTrophySetSearching READ psnTrophySetSearching NOTIFY psnTrophySearchChanged)
    Q_PROPERTY(QString psnTrophySetSearchError READ psnTrophySetSearchError NOTIFY psnTrophySearchChanged)
    Q_PROPERTY(QVariantList psnFriends READ psnFriends NOTIFY psnFriendsChanged)
    Q_PROPERTY(int psnFriendsOnlineCount READ psnFriendsOnlineCount NOTIFY psnFriendsChanged)
    Q_PROPERTY(bool psnFriendsLoading READ psnFriendsLoading NOTIFY psnFriendsChanged)
    Q_PROPERTY(bool psnFriendsNeedsAuth READ psnFriendsNeedsAuth NOTIFY psnFriendsChanged)
    Q_PROPERTY(QString psnFriendsError READ psnFriendsError NOTIFY psnFriendsChanged)
    Q_PROPERTY(QVariantList psnCanClients READ psnCanClients NOTIFY psnCanClientsChanged)
    Q_PROPERTY(bool psnJoinInProgress READ psnJoinInProgress NOTIFY psnJoinStateChanged)
    Q_PROPERTY(QString psnJoinStatusMessage READ psnJoinStatusMessage NOTIFY psnJoinStateChanged)
    Q_PROPERTY(bool psnJoinStatusError READ psnJoinStatusError NOTIFY psnJoinStateChanged)
    Q_PROPERTY(QVariantMap psnSelectedFriend READ psnSelectedFriend NOTIFY psnFriendProfileChanged)
    Q_PROPERTY(QVariantMap psnFriendProfile READ psnFriendProfile NOTIFY psnFriendProfileChanged)
    Q_PROPERTY(QVariantMap psnFriendTrophySummary READ psnFriendTrophySummary NOTIFY psnFriendProfileChanged)
    Q_PROPERTY(QVariantList psnFriendGames READ psnFriendGames NOTIFY psnFriendProfileChanged)
    Q_PROPERTY(bool psnFriendProfileLoading READ psnFriendProfileLoading NOTIFY psnFriendProfileChanged)
    Q_PROPERTY(bool psnFriendTrophiesPrivate READ psnFriendTrophiesPrivate NOTIFY psnFriendProfileChanged)
    Q_PROPERTY(QString psnFriendProfileError READ psnFriendProfileError NOTIFY psnFriendProfileChanged)
    Q_PROPERTY(QString psnStoreRegion READ psnStoreRegion NOTIFY psnStoreChanged)
    Q_PROPERTY(QVariantMap psnStoreHome READ psnStoreHome NOTIFY psnStoreChanged)
    Q_PROPERTY(bool psnStoreHomeLoading READ psnStoreHomeLoading NOTIFY psnStoreChanged)
    Q_PROPERTY(QString psnStoreHomeError READ psnStoreHomeError NOTIFY psnStoreChanged)
    Q_PROPERTY(QString psnStoreQuery READ psnStoreQuery NOTIFY psnStoreChanged)
    Q_PROPERTY(QVariantList psnStoreResults READ psnStoreResults NOTIFY psnStoreChanged)
    Q_PROPERTY(bool psnStoreSearching READ psnStoreSearching NOTIFY psnStoreChanged)
    Q_PROPERTY(QString psnStoreSearchError READ psnStoreSearchError NOTIFY psnStoreChanged)
    Q_PROPERTY(bool psnStoreDetailOpen READ psnStoreDetailOpen NOTIFY psnStoreChanged)
    Q_PROPERTY(QVariantMap psnStoreSelectedGame READ psnStoreSelectedGame NOTIFY psnStoreChanged)
    Q_PROPERTY(QVariantMap psnStoreDetail READ psnStoreDetail NOTIFY psnStoreChanged)
    Q_PROPERTY(bool psnStoreDetailLoading READ psnStoreDetailLoading NOTIFY psnStoreChanged)
    Q_PROPERTY(QString psnStoreDetailError READ psnStoreDetailError NOTIFY psnStoreChanged)
    Q_PROPERTY(QString psnStoreSubPage READ psnStoreSubPage NOTIFY psnStoreChanged)
    Q_PROPERTY(QVariantMap psnStoreSubData READ psnStoreSubData NOTIFY psnStoreChanged)
    Q_PROPERTY(bool psnStoreSubLoading READ psnStoreSubLoading NOTIFY psnStoreChanged)
    Q_PROPERTY(QString psnStoreSubError READ psnStoreSubError NOTIFY psnStoreChanged)
    Q_PROPERTY(QVariantMap psnStoreZhTitles READ psnStoreZhTitles NOTIFY psnStoreZhTitlesChanged)

public:

    enum class PsnConnectState
    {
        NotStarted,
        WaitingForInternet,
        InitiatingConnection,
        LinkingConsole,
        RegisteringConsole,
        RegistrationFinished,
        DataConnectionStart,
        DataConnectionFinished,
        ConnectFailed,
        ConnectFailedStart,
        ConnectFailedConsoleUnreachable,
    };
    Q_ENUM(PsnConnectState);
    QmlBackend(Settings *settings, QmlMainWindow *window);
    ~QmlBackend();

    QmlMainWindow *qmlWindow() const;
    QmlSettings *qmlSettings() const;
    StreamSession *qmlSession() const;
    QList<QmlController*> qmlControllers() const;

    bool discoveryEnabled() const;
    void setDiscoveryEnabled(bool enabled);
    void refreshAuth();

    PsnConnectState connectState() const;
    void setConnectState(PsnConnectState connect_state);
    QVariantList hosts() const;

    QVariantList hiddenHosts() const;

    QVariantList psnAccounts() const;
    QString activePsnAccountId() const { return settings ? settings->GetActivePsnAccountId() : QString(); }
    bool isUpdatingPsnHosts() const { return updating_psn_hosts; }
    QVariantList psnPlayHistory() const;
    QVariantMap psnTrophySummary() const;
    bool psnHistoryLoading() const { return psn_history_loading; }
    bool psnHistoryNeedsAuth() const { return psn_history_needs_auth; }
    QString psnHistoryError() const { return psn_history_error; }
    QVariantMap psnSelectedGame() const { return psn_selected_game; }
    QVariantList psnTitleTrophyGroups() const { return psn_title_trophy_groups; }
    QVariantList psnTitleTrophies() const { return psn_title_trophies; }
    bool psnTitleTrophyLoading() const { return psn_title_trophy_loading; }
    QString psnTitleTrophyError() const { return psn_title_trophy_error; }
    QVariantList psnTrophySetCandidates() const { return psn_trophy_set_candidates; }
    QVariantList psnTrophySetSearchResults() const { return psn_trophy_set_search_results; }
    bool psnTrophySetSearching() const { return psn_trophy_set_searching; }
    QString psnTrophySetSearchError() const { return psn_trophy_set_search_error; }
    QVariantList psnFriends() const;
    int psnFriendsOnlineCount() const;
    bool psnFriendsLoading() const { return psn_friends_loading; }
    bool psnFriendsNeedsAuth() const { return psn_friends_needs_auth; }
    QString psnFriendsError() const { return psn_friends_error; }
    QVariantList psnCanClients() const;
    bool psnJoinInProgress() const { return psn_join_in_progress; }
    QString psnJoinStatusMessage() const { return psn_join_status_message; }
    bool psnJoinStatusError() const { return psn_join_status_error; }

    QVariantList currentControllerMapping() const;

    QString currentControllerType() const { return controller_mapping_controller_type; }

    void controllerMappingChangeButton(QString button);

    void controllerMappingUpdate(Controller *controller);

    bool controllerMappingDefaultMapping() const { return controller_mapping_default_mapping; }
    void setControllerMappingDefaultMapping(bool is_default_mapping);

    bool controllerMappingAltered() const { return controller_mapping_altered; }
    void setControllerMappingAltered(bool altered);

    bool controllerMappingInProgress() const  {return controller_mapping_in_progress; }
    void setControllerMappingInProgress(bool is_in_progress);

    bool enableAnalogStickMapping() const { return enable_analog_stick_mapping; }
    void setEnableAnalogStickMapping(bool enabled);

    void finishAutoRegister(const ChiakiRegisteredHost &host);

    bool autoConnect() const;

    void psnConnector();

    void createSession(const StreamSessionConnectInfo &connect_info);

    void psnSessionStart();
    void startSession(bool emit_session_changed = true);

    void checkPsnConnection(const ChiakiErrorCode &err);

    void checkNickname(QString nickname);

    bool closeRequested();

    void setAllowJoystickBackgroundEvents();

    void setIsAppActive();

    void profileChanged();
    bool prepareFrameForPresentation(ChiakiFfmpegFrame &frame, bool use_opengl_renderer);
    void prepareStartupPresentation(bool present_warmup);
    void applyStartupWindowSizing();

    void goToSleep();

    bool zeroCopy()        { return !disable_zero_copy; };
    void disableZeroCopy() { disable_zero_copy = true; };
    void enableZeroCopy()  { disable_zero_copy = false; };

    Q_INVOKABLE void deleteHost(int index);
    Q_INVOKABLE void wakeUpHost(int index, QString nickname = QString());
    Q_INVOKABLE void addManualHost(int index, const QString &address);
    Q_INVOKABLE void hideHost(const QString &mac_string, const QString &host_nickname);
    Q_INVOKABLE void unhideHost(const QString &mac_string);
    Q_INVOKABLE bool registerHost(const QString &host, const QString &psn_id, const QString &pin, const QString &cpin, bool broadcast, int target, const QJSValue &callback);
    Q_INVOKABLE void connectToHost(int index, QString nickname = QString());
    Q_INVOKABLE void stopSession(bool sleep);
    Q_INVOKABLE void sessionGoHome();
    Q_INVOKABLE void enterPin(const QString &pin);
    Q_INVOKABLE QUrl psnLoginUrl() const;
    Q_INVOKABLE QUrl psnQrLoginUrl() const;
    Q_INVOKABLE bool openWebView2Login(bool token_mode, bool fresh_session = true);
    Q_INVOKABLE void cancelWebView2Login();
    Q_INVOKABLE bool checkPsnRedirectURL(const QUrl &url) const;
    Q_INVOKABLE bool handlePsnLoginRedirect(const QUrl &url);
    Q_INVOKABLE void switchPsnAccount(const QString &account_id);
    Q_INVOKABLE void removePsnAccount(const QString &account_id);
    Q_INVOKABLE void refreshPsnHosts();
    Q_INVOKABLE void refreshAllHosts();
    Q_INVOKABLE void refreshPsnPlayHistory(bool force = true);
    Q_INVOKABLE void authorizePsnHistoryWithNpsso(const QString &npsso);
    Q_INVOKABLE void openNpssoLink();
    Q_INVOKABLE void openGameTrophies(const QVariantMap &game, bool force = false);
    Q_INVOKABLE void searchPsnTrophySets(const QString &query);
    Q_INVOKABLE void selectPsnTrophySet(const QVariantMap &setItem);
    Q_INVOKABLE void refreshPsnFriends(bool force = true);
    Q_INVOKABLE void openFriendProfile(const QVariantMap &friendItem, bool force = false);
    Q_INVOKABLE void joinFriendGame(const QVariantMap &friendItem, bool autoStream = false);
    Q_INVOKABLE void clearPsnJoinStatus();
    Q_INVOKABLE void setPsnStoreRegion(const QString &region);
    Q_INVOKABLE void loadPsnStoreHome(bool force = false);
    Q_INVOKABLE void searchPsnStore(const QString &query, const QString &region = QString());
    Q_INVOKABLE void clearPsnStoreSearch();
    Q_INVOKABLE void openPsnStoreGame(const QVariantMap &item, bool force = false);
    Q_INVOKABLE void closePsnStoreDetail();
    Q_INVOKABLE void openPsnStoreSubPage(const QString &pageKey, const QVariantMap &params = QVariantMap());
    Q_INVOKABLE void closePsnStoreSubPage();
    Q_INVOKABLE void jumpToPsnStoreForGame(const QVariantMap &game);
    Q_INVOKABLE void openPsnStoreGameTrophies(const QVariantMap &detail = QVariantMap());
    Q_INVOKABLE void openExternalUrl(const QString &url);

    QVariantMap psnSelectedFriend() const { return psn_selected_friend; }
    QVariantMap psnFriendProfile() const { return psn_friend_profile; }
    QVariantMap psnFriendTrophySummary() const { return psn_friend_trophy_summary; }
    QVariantList psnFriendGames() const { return psn_friend_games; }
    bool psnFriendProfileLoading() const { return psn_friend_profile_loading; }
    bool psnFriendTrophiesPrivate() const { return psn_friend_trophies_private; }
    QString psnFriendProfileError() const { return psn_friend_profile_error; }
    QString psnStoreRegion() const { return psn_store_region; }
    QVariantMap psnStoreHome() const { return psn_store_home; }
    bool psnStoreHomeLoading() const { return psn_store_home_loading; }
    QString psnStoreHomeError() const { return psn_store_home_error; }
    QString psnStoreQuery() const { return psn_store_query; }
    QVariantList psnStoreResults() const { return psn_store_results; }
    bool psnStoreSearching() const { return psn_store_searching; }
    QString psnStoreSearchError() const { return psn_store_search_error; }
    bool psnStoreDetailOpen() const { return psn_store_detail_open; }
    QVariantMap psnStoreSelectedGame() const { return psn_store_selected_game; }
    QVariantMap psnStoreDetail() const { return psn_store_detail; }
    bool psnStoreDetailLoading() const { return psn_store_detail_loading; }
    QString psnStoreDetailError() const { return psn_store_detail_error; }
    QString psnStoreSubPage() const { return psn_store_sub_page; }
    QVariantMap psnStoreSubData() const { return psn_store_sub_data; }
    bool psnStoreSubLoading() const { return psn_store_sub_loading; }
    QString psnStoreSubError() const { return psn_store_sub_error; }
    QVariantMap psnStoreZhTitles() const { return psn_store_zh_titles; }
    Q_INVOKABLE bool navigateFocus(int qt_key);
    Q_INVOKABLE void stopAutoConnect();
    Q_INVOKABLE void setConsolePin(int index, QString console_pin);
    Q_INVOKABLE QString openPsnLink();
    Q_INVOKABLE QString openPlaceboOptionsLink();
    Q_INVOKABLE void initPsnAuth(const QUrl &url, const QJSValue &callback);
    Q_INVOKABLE void psnCancel(bool stop_thread);
    Q_INVOKABLE void refreshPsnToken();
    Q_INVOKABLE void beginControllerMapping(bool reset_mapping);
    Q_INVOKABLE void creatingControllerMapping(bool creating_controller_mapping);
    Q_INVOKABLE void updateButton(int chiaki_button, QString physical_button, int new_index);
    Q_INVOKABLE void controllerMappingSelectButton();
    Q_INVOKABLE void controllerMappingReset();
    Q_INVOKABLE void controllerMappingQuit();
    Q_INVOKABLE void controllerMappingButtonQuit();
    Q_INVOKABLE void controllerMappingApply();
    Q_INVOKABLE void autoRegister();
#if CHIAKI_GUI_ENABLE_STEAM_SHORTCUT
    Q_INVOKABLE void createSteamShortcut(QString shortcutName, QString launchOptions, const QJSValue &callback, QString steamDir);
#endif
#ifdef CHIAKI_HAVE_WEBENGINE
    Q_INVOKABLE void setWebEngineHints(QQuickWebEngineProfile *profile);
    Q_INVOKABLE void clearCookies(QQuickWebEngineProfile *profile);
#endif

signals:
    void sessionChanged(StreamSession *session);
    void psnConnect(StreamSession *session, const QString &duid, const bool &ps5);
    void showPsnView();
    void connectStateChanged();
    void controllersChanged();
    void currentControllerMappingChanged();
    void currentControllerTypeChanged();
    void controllerMappingInProgressChanged();
    void controllerMappingDefaultMappingChanged();
    void controllerMappingButtonSelected(QString button);
    void controllerMappingAlteredChanged();
    void controllerMappingSteamControllerSelected();
    void enableAnalogStickMappingChanged();
    void discoveryEnabledChanged();
    void hostsChanged();
    void hiddenHostsChanged();
    void psnTokenChanged();
    void psnAccountsChanged();
    void updatingPsnHostsChanged();
    void psnHistoryChanged();
    void psnTrophyDetailChanged();
    void psnTrophySearchChanged();
    void psnFriendsChanged();
    void psnFriendProfileChanged();
    void psnCanClientsChanged();
    void psnJoinStateChanged();
    void psnStoreChanged();
    void psnStoreZhTitlesChanged();
    void openPsnStoreRequested();
    void openGameTrophiesRequested();
    void psnCredsExpired();
    void autoConnectChanged();
    void wakeupStartInitiated();
    void wakeupStartFailed();
    void windowTypeUpdated(WindowType type);

    void error(const QString &title, const QString &text);
    void sessionError(const QString &title, const QString &text);
    void sessionPinDialogRequested();
    void sessionStopDialogRequested();
    void registDialogRequested(const QString &host, bool ps5, const QString &duid);
    void psnLoginAccountIdDone(const QString &accountId);
    void psnLoginAccountIdError(const QString &error);
    void webView2LoginUrlCaptured(const QString &url, bool tokenMode);
    void webView2LoginFailed(const QString &error, bool tokenMode);
    void webView2LoginCancelled(bool tokenMode);

private:
    struct DisplayServer {
        bool valid = false;

        DiscoveryHost discovery_host;
        ManualHost manual_host;
        bool discovered;

        PsnHost psn_host;
        QString duid;
        RegisteredHost registered_host;
        bool registered;

        QString GetHostAddr() const { return discovered ? discovery_host.host_addr : manual_host.GetHost(); }
        bool IsPS5() const { return !duid.isEmpty() ? psn_host.IsPS5() : (discovered ? discovery_host.ps5 :
            (registered ? chiaki_target_is_ps5(registered_host.GetTarget()) : true)); }
    };

    DisplayServer displayServerAt(int index) const;
    bool sendWakeup(const DisplayServer &server);
    bool sendWakeup(const QString &host, const QByteArray &regist_key, bool ps5);
    void updateControllers();
    void updateControllerMappings();
    void updateDiscoveryHosts();
    void updatePsnHosts();
    void updatePsnHostsThread();
    void enrichActivePsnProfileIfNeeded();
    void updateAudioVolume();
    void resumeFromSleep();
    uint32_t getStreamShortcut() const;
    void updateStreamShortcut();
    QString getExecutable();
    void teardownSession();

    Settings *settings = {};
    QmlSettings *settings_qml = {};
    QmlMainWindow *window = {};
    StreamSession *session = {};
    QThread *frame_thread = {};
    QTimer *psn_reconnect_timer = {};
    QTimer *psn_auto_connect_timer = {};
    QTimer *wakeup_start_timer = {};
    QTimer *wakeup_resend_timer = {};
    int psn_reconnect_tries = 0;
    QThread psn_connection_thread;
    PsnConnectState psn_connect_state;
    DiscoveryManager discovery_manager;
    QList<QString> waking_sleeping_nicknames;
    QHash<int, QmlController*> controllers;
    DisplayServer regist_dialog_server;
    StreamSessionConnectInfo session_info = {};
    SystemdInhibit *sleep_inhibit = {};
#ifdef Q_OS_MACOS
    MacWakeSleep *mac_wake_sleep = {};
#elif defined(Q_OS_WINDOWS)
    WindowsWakeSleep *windows_wake_sleep = {};
#endif
    bool controller_mapping_default_mapping = false;
    bool controller_mapping_altered = false;
    bool updating_psn_hosts = false;
    QFutureWatcher<void> psn_hosts_watcher;
    QFuture<void> psn_hosts_future;
    bool disable_zero_copy = false;
    QMutex hw_transfer_state_mutex;
    QSet<int> logged_hw_transfer_formats;
    QSet<int> logged_hw_transfer_failures;
    QAtomicInteger<int> pending_recovered_frame = 0;
    Controller *controller_mapping_controller = {};
    QMap<QString, QStringList> controller_guids_to_update = {};
    int controller_mapping_id = -1;
    QString controller_mapping_controller_guid = "";
    QString controller_mapping_controller_vid_pid = "";
    QString controller_mapping_controller_type = "";
    QMap<QString, QStringList> controller_mapping_controller_mappings = {};
    QMap<QString, QStringList> controller_mapping_applied_controller_mappings = {};
    QMap<QString, QString> controller_mapping_physical_button_mappings = {};
    QMap<QString, QString> controller_mapping_original_controller_mappings = {};
    bool controller_mapping_reset_requested = false;
    bool controller_mapping_in_progress = false;
    bool enable_analog_stick_mapping = false;
    bool resume_session = false;
    bool settings_allocd = false;
    HostMAC auto_connect_mac = {};
    QString auto_connect_nickname = "";
    QString wakeup_nickname = "";
    bool wakeup_start = false;
    QMap<QString, PsnHost> psn_hosts = {};
    QMap<QString, PsnHost> psn_nickname_hosts = {};
    PsnApiClient *psn_api = {};
    QString pending_webview2_npsso;
    QHash<QString, QVariantList> psn_history_cache;
    QHash<QString, QVariantMap> psn_summary_cache;
    QHash<QString, QPair<QVariantList, QVariantList>> psn_trophy_detail_cache;
    QHash<QString, QPair<QString, QString>> psn_presence_cache;
    QHash<QString, QPair<QVariantList, int>> psn_friends_cache;
    QHash<QString, QVariantList> psn_can_clients_cache;
    bool psn_join_in_progress = false;
    QString psn_join_status_message;
    bool psn_join_status_error = false;
    QVariantMap psn_pending_join_request;
    bool psn_history_loading = false;
    bool psn_history_needs_auth = false;
    bool psn_history_pending_auth = false;
    bool psn_history_retry_auth = false;
    bool app_token_in_flight = false;
    QString psn_history_error;
    bool psn_friends_loading = false;
    bool psn_friends_needs_auth = false;
    bool psn_friends_pending_auth = false;
    QString psn_friends_error;
    QVariantMap psn_selected_game;
    QVariantList psn_title_trophy_groups;
    QVariantList psn_title_trophies;
    bool psn_title_trophy_loading = false;
    bool psn_detail_pending_auth = false;
    QString psn_title_trophy_error;
    QVariantMap psn_pending_detail_game;
    QVariantList psn_trophy_set_candidates;
    bool psn_bundle_resolving = false;
    QVariantList psn_trophy_set_search_results;
    bool psn_trophy_set_searching = false;
    QString psn_trophy_set_search_error;
    struct FriendProfileCacheEntry {
        QVariantMap profile;
        QVariantMap trophySummary;
        QVariantList games;
        bool trophiesPrivate = false;
    };
    QHash<QString, FriendProfileCacheEntry> psn_friend_profile_cache;
    QVariantMap psn_selected_friend;
    QVariantMap psn_friend_profile;
    QVariantMap psn_friend_trophy_summary;
    QVariantList psn_friend_games;
    bool psn_friend_profile_loading = false;
    bool psn_friend_trophies_private = false;
    bool psn_friend_profile_pending_auth = false;
    QString psn_friend_profile_error;
    QString psn_pending_friend_account_id;
    QString psn_store_region = QStringLiteral("HK");
    QVariantMap psn_store_home;
    bool psn_store_home_loading = false;
    QString psn_store_home_error;
    QString psn_store_query;
    QVariantList psn_store_results;
    bool psn_store_searching = false;
    QString psn_store_search_error;
    bool psn_store_detail_open = false;
    QVariantMap psn_store_selected_game;
    QVariantMap psn_store_detail;
    bool psn_store_detail_loading = false;
    QString psn_store_detail_error;
    QString psn_store_sub_page;
    QVariantMap psn_store_sub_params;
    QVariantMap psn_store_sub_data;
    bool psn_store_sub_loading = false;
    QString psn_store_sub_error;
    QVariantMap psn_store_zh_titles;
    bool psn_store_auto_open_first = false;
    QString psn_store_auto_open_target_name;
    bool psn_store_jump_pending_auth = false;
    QVariantMap psn_store_pending_jump_game;
    QHash<QString, QString> psn_store_title_concept_map;
    void setupPsnApiClient();
    void ensureAppTokenAndFetch(const PsnAccountEntry &acc, int targetMode); // 0=history, 1=detail, 2=friends, 3=join, 4=friend_profile, 5=store_jump
#ifdef Q_OS_WINDOWS
    WebView2LoginSession webview2_login;
    QTimer *webview2_poll_timer = {};
    bool webview2_token_mode = false;
#endif
#ifdef CHIAKI_HAVE_WEBENGINE
    SecUaRequestInterceptor * request_interceptor = {};
#endif
};
