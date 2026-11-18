#ifndef CHIAKI_PSN_API_CLIENT_H
#define CHIAKI_PSN_API_CLIENT_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

class PsnApiClient : public QObject
{
	Q_OBJECT

public:
	explicit PsnApiClient(QObject *parent = nullptr);

	void exchangeNpssoForAppTokens(const QString &accountId, const QString &npsso);
	void refreshAppTokens(const QString &accountId, const QString &refreshToken);
	void fetchUserProfileAndPresence(const QString &accountId, const QString &accessToken);
	void fetchUserPlayHistoryAndTrophies(const QString &accountId, const QString &accessToken);
	void fetchTitleTrophies(const QString &accountId,
	                        const QString &accessToken,
	                        const QString &npCommunicationId,
	                        const QString &npServiceName,
	                        const QString &titleId = QString(),
	                        const QString &targetUserId = QString());
	void fetchFriendsAndPresences(const QString &accountId, const QString &accessToken);
	void fetchFriendProfileAndTrophies(const QString &accountId,
	                                   const QString &accessToken,
	                                   const QString &friendAccountId);
	void fetchCanClients(const QString &accountId, const QString &accessToken);
	void sendJoinGameCommand(const QString &accountId,
	                         const QString &accessToken,
	                         const QString &duid,
	                         const QVariant &gameIntent,
	                         const QString &friendName,
	                         const QString &playingGame,
	                         bool autoStream);

	void invalidateHistoryRequests();
	void invalidateTrophyDetailRequests();
	void invalidateFriendsRequests();
	void invalidateFriendProfileRequests();

	static QString formatPlayDurationIso(const QString &isoDuration, qint64 *outSeconds = nullptr);
	static QString formatIsoDateTimeLocal(const QString &isoDateTime);

signals:
	void appTokensReady(const QString &accountId,
	                    const QString &accessToken,
	                    const QString &refreshToken,
	                    const QString &expiryStr);
	void appAuthError(const QString &accountId, const QString &error, bool unauthorized);

	void userStatusReady(const QString &accountId,
	                     const QString &onlineId,
	                     const QString &avatarUrl,
	                     bool hasPlusInfo,
	                     bool isPlus,
	                     const QString &onlineStatus,
	                     const QString &playingGame);

	void playHistoryReady(const QString &accountId,
	                      const QVariantMap &trophySummary,
	                      const QVariantList &games);
	void playHistoryError(const QString &accountId, const QString &error, bool unauthorized);

	void titleTrophiesReady(const QString &accountId,
	                        const QString &npCommunicationId,
	                        const QVariantList &groups,
	                        const QVariantList &trophies);
	void titleTrophiesError(const QString &accountId, const QString &error, bool unauthorized);

	void friendsReady(const QString &accountId, const QVariantList &friends, int onlineCount);
	void friendsError(const QString &accountId, const QString &error, bool unauthorized);

	void friendProfileReady(const QString &accountId,
	                        const QString &friendAccountId,
	                        const QVariantMap &profile,
	                        const QVariantMap &trophySummary,
	                        const QVariantList &games,
	                        bool trophiesPrivate);
	void friendProfileError(const QString &accountId,
	                        const QString &friendAccountId,
	                        const QString &error,
	                        bool unauthorized);

	void canClientsReady(const QString &accountId, const QVariantList &clients);
	void joinGameCommandFinished(const QString &accountId,
	                             const QString &friendName,
	                             const QString &playingGame,
	                             bool ok,
	                             const QString &error,
	                             bool autoStream,
	                             const QString &targetDuid);

private:
	using JsonCallback = std::function<void(bool ok, int httpStatus, const QJsonDocument &doc, const QString &errText)>;

	void sendGetJson(const QString &url, const QString &bearerToken, JsonCallback cb);
	void sendGetJsonWithHeaders(const QString &url,
	                            const QString &bearerToken,
	                            const QList<QPair<QByteArray, QByteArray>> &extraHeaders,
	                            JsonCallback cb);
	void sendPostJsonWithHeaders(const QString &url,
	                             const QString &bearerToken,
	                             const QByteArray &jsonBody,
	                             const QList<QPair<QByteArray, QByteArray>> &extraHeaders,
	                             JsonCallback cb);
	void sendPostForm(const QString &url, const QString &basicAuthHeader, const QByteArray &formBody, JsonCallback cb);
	void exchangeAuthCodeForAppTokens(const QString &accountId, const QString &code);

	struct AccountGamesTrophiesResult {
		bool unauthorized = false;
		bool trophiesPrivate = false;
		QString fatalError;
		QVariantMap trophySummary;
		QVariantList games;
	};
	void fetchAccountGamesAndTrophies(const QString &targetUserId,
	                                  const QString &accessToken,
	                                  bool isFriend,
	                                  std::function<bool()> isAlive,
	                                  std::function<void(const AccountGamesTrophiesResult &)> onDone);

	QNetworkAccessManager *nam_ = nullptr;
	quint64 history_gen_ = 0;
	quint64 detail_gen_ = 0;
	quint64 friends_gen_ = 0;
	quint64 friend_profile_gen_ = 0;
};

#endif // CHIAKI_PSN_API_CLIENT_H
