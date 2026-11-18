#ifndef CHIAKI_PSN_API_CLIENT_H
#define CHIAKI_PSN_API_CLIENT_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QHash>
#include <QJsonDocument>
#include <QSet>
#include <QStringList>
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
	                        const QString &targetUserId = QString(),
	                        const QString &fallbackTitle = QString(),
	                        const QString &preferredPlatform = QString());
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
	void searchTrophySets(const QString &query);
	void resolveBundleTrophySets(const QString &bundleTitle,
	                             const QStringList &subQueries,
	                             const QString &preferredPlatform = QString());
	void invalidateBundleTrophyRequests();
	void invalidateFriendsRequests();
	void invalidateFriendProfileRequests();
	void invalidateStoreRequests();

	void fetchStoreHome(const QString &storeRegion);
	void searchStoreGames(const QString &query, const QString &storeRegion);
	void fetchStoreGameDetail(const QString &conceptId,
	                          const QString &storeRegion,
	                          const QString &fallbackTitle = QString(),
	                          const QString &fallbackCoverUrl = QString());
	void fetchStoreSubPage(const QString &pageKey, const QVariantMap &params, const QString &storeRegion);
	void resolveStoreConceptByTitleId(const QString &titleId, const QString &accessToken, const QString &storeRegion);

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
	void trophySetSearchReady(const QString &query, const QVariantList &sets, const QString &error);
	void bundleTrophySetsReady(const QString &bundleTitle, const QVariantList &sets);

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

	void storeHomeReady(const QString &storeRegion, const QVariantMap &homeData);
	void storeHomeError(const QString &storeRegion, const QString &error);
	void storeSearchReady(const QString &query, const QString &storeRegion, const QVariantList &results);
	void storeSearchItemPriceReady(const QString &query,
	                               const QString &storeRegion,
	                               const QString &conceptId,
	                               const QVariantMap &priceInfo);
	void storeSearchError(const QString &query, const QString &error);
	void storeDetailReady(const QString &conceptId, const QString &storeRegion, const QVariantMap &detail);
	void storeDetailError(const QString &conceptId, const QString &error);
	void storeSubPageReady(const QString &pageKey, const QVariantMap &data);
	void storeSubPageError(const QString &pageKey, const QString &error);
	void storeZhTitleReady(const QString &conceptId, const QString &zhTitle);
	void storeTitleConceptReady(const QString &titleId,
	                            const QString &conceptId,
	                            const QString &conceptName,
	                            const QString &coverUrl);

private:
	using JsonCallback = std::function<void(bool ok, int httpStatus, const QJsonDocument &doc, const QString &errText)>;
	using RawCallback = std::function<void(bool ok, int httpStatus, const QByteArray &rawBody, const QString &errText)>;

	void sendPublicGet(const QString &url, const QByteArray &accept, const QByteArray &acceptLang, RawCallback cb);
	void loadZhTitleCache();
	void saveZhTitleCache();
	void enqueueZhTitleLookups(const QStringList &conceptIds);
	void pumpZhTitleQueue();
	void applyCachedZhTitlesToHome(QVariantMap &homeData) const;
	void applyCachedZhTitlesToList(QVariantList &items) const;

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
	quint64 trophy_search_gen_ = 0;
	quint64 bundle_trophy_gen_ = 0;
	quint64 friends_gen_ = 0;
	quint64 friend_profile_gen_ = 0;
	quint64 store_home_gen_ = 0;
	quint64 store_search_gen_ = 0;
	quint64 store_detail_gen_ = 0;
	quint64 store_sub_gen_ = 0;
	quint64 store_title_resolve_gen_ = 0;

	struct CachedStoreHome {
		qint64 fetchedAtMs = 0;
		QVariantMap homeData;
	};
	struct CachedStoreSearch {
		qint64 fetchedAtMs = 0;
		QVariantList results;
	};
	struct CachedStoreDetail {
		qint64 fetchedAtMs = 0;
		QVariantMap detail;
	};
	struct CachedStoreSubPage {
		qint64 fetchedAtMs = 0;
		QVariantMap data;
	};
	QHash<QString, CachedStoreHome> store_home_cache_;
	QHash<QString, CachedStoreSearch> store_search_cache_;
	QHash<QString, CachedStoreDetail> store_detail_cache_;
	QHash<QString, CachedStoreSubPage> store_sub_cache_;
	QHash<QString, QString> store_zh_title_cache_;
	QSet<QString> store_zh_title_inflight_;
	QStringList store_zh_title_queue_;
	int store_zh_title_active_ = 0;
	bool zh_title_cache_dirty_ = false;
};

#endif // CHIAKI_PSN_API_CLIENT_H
