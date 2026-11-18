#include "psnapiclient.h"

#include <functional>

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSet>
#include <QSharedPointer>
#include <QStandardPaths>
#include <QTimeZone>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

namespace {

constexpr const char *kMobileClientId = "09515159-7237-4370-9b40-3806e67c0891";
constexpr const char *kMobileBasicAuth = "Basic MDk1MTUxNTktNzIzNy00MzcwLTliNDAtMzgwNmU2N2MwODkxOnVjUGprYTV0bnRCMktxc1A=";
constexpr const char *kMobileRedirectUri = "com.scee.psxandroid.scecompcall://redirect";
constexpr const char *kMobileScope = "psn:mobile.v2.core psn:clientapp";
constexpr const char *kAuthorizeUrl = "https://ca.account.sony.com/api/authz/v3/oauth/authorize";
constexpr const char *kTokenUrl = "https://ca.account.sony.com/api/authz/v3/oauth/token";
constexpr int kTimeoutMs = 45000;

QString decodePsdbHtmlText(QString s);

QString extractSubFromJwt(const QString &jwt)
{
	const QStringList parts = jwt.split('.');
	if (parts.size() < 2)
		return {};
	const QByteArray payload = QByteArray::fromBase64(parts[1].toUtf8(), QByteArray::Base64UrlEncoding);
	const QJsonDocument doc = QJsonDocument::fromJson(payload);
	if (!doc.isObject())
		return {};
	const QJsonObject obj = doc.object();
	QString sub = obj.value("sub").toString();
	if (sub.isEmpty())
		sub = obj.value("account_id").toString();
	return sub;
}

QString extractBestAvatar(const QJsonObject &obj)
{
	QString bestUrl;
	int bestRank = -1;
	auto rankOf = [](const QString &sz) -> int {
		const QString s = sz.trimmed().toLower();
		if (s == "xl" || s == "extralarge") return 4;
		if (s == "l" || s == "large") return 3;
		if (s == "m" || s == "medium") return 2;
		if (s == "s" || s == "small") return 1;
		return 0;
	};
	const QJsonArray arr = obj.contains("avatarUrls") ? obj.value("avatarUrls").toArray() : obj.value("avatars").toArray();
	for (const QJsonValue &v : arr) {
		if (!v.isObject())
			continue;
		const QJsonObject item = v.toObject();
		QString url = item.value("avatarUrl").toString();
		if (url.isEmpty())
			url = item.value("url").toString();
		if (url.isEmpty())
			continue;
		const int r = rankOf(item.value("size").toString());
		if (r >= bestRank) {
			bestRank = r;
			bestUrl = url;
		}
	}
	return bestUrl;
}

QString normalizeTitleKey(const QString &name)
{
	QString s = name.toLower().trimmed();
	s.remove(QRegularExpression(QStringLiteral("\\s*[\\(\\[（]?(?:playstation\\s*[®]?\\s*[345]|ps[345]|ps\\s*vita)[\\)\\]）]?\\s*$")));
	s.remove(QRegularExpression(QStringLiteral("[\\s\\-_:：·•™®©\\(\\)（）]+")));
	return s;
}

QString platformBadgeLabel(const QString &platformOrCat)
{
	const QString u = platformOrCat.toUpper();
	if (u.contains("PS5"))
		return QStringLiteral("PS5");
	if (u.contains("PS4"))
		return QStringLiteral("PS4");
	if (u.contains("PS3"))
		return QStringLiteral("PS3");
	if (u.contains("VITA") || u.contains("PSP2"))
		return QStringLiteral("PS Vita");
	if (u.contains("PSPC") || u.contains("PC"))
		return QStringLiteral("PC");
	return platformOrCat;
}

QString trophyTypeLabelCn(const QString &type)
{
	const QString t = type.toLower();
	if (t == "platinum") return QStringLiteral("白金");
	if (t == "gold") return QStringLiteral("金杯");
	if (t == "silver") return QStringLiteral("银杯");
	if (t == "bronze") return QStringLiteral("铜杯");
	return type;
}

QString rarityLabelCn(int rare)
{
	switch (rare) {
	case 0: return QStringLiteral("极稀有");
	case 1: return QStringLiteral("很稀有");
	case 2: return QStringLiteral("稀有");
	case 3: return QStringLiteral("常见");
	default: return {};
	}
}

void attachTimeout(QNetworkReply *reply, int ms)
{
	QTimer *timer = new QTimer(reply);
	timer->setSingleShot(true);
	QObject::connect(timer, &QTimer::timeout, reply, [reply]() {
		if (reply && !reply->isFinished()) {
			reply->setProperty("timed_out", true);
			reply->abort();
		}
	});
	timer->start(ms);
}

QVariantMap parseTrophyCounts(const QJsonObject &obj)
{
	QVariantMap m;
	m["platinum"] = obj.value("platinum").toInt();
	m["gold"] = obj.value("gold").toInt();
	m["silver"] = obj.value("silver").toInt();
	m["bronze"] = obj.value("bronze").toInt();
	return m;
}

QVariantMap makeTrophyTitleRecord(const QJsonObject &tt)
{
	QVariantMap rec;
	rec["npCommunicationId"] = tt.value("npCommunicationId").toString();
	rec["npServiceName"] = tt.value("npServiceName").toString();
	rec["trophyTitleName"] = tt.value("trophyTitleName").toString();
	rec["trophyTitleIconUrl"] = tt.value("trophyTitleIconUrl").toString();
	rec["trophyTitlePlatform"] = tt.value("trophyTitlePlatform").toString();
	rec["progress"] = tt.value("progress").toInt();
	const QJsonObject earned = tt.value("earnedTrophies").toObject();
	const QJsonObject defined = tt.value("definedTrophies").toObject();
	rec["earnedPlatinum"] = earned.value("platinum").toInt();
	rec["earnedGold"] = earned.value("gold").toInt();
	rec["earnedSilver"] = earned.value("silver").toInt();
	rec["earnedBronze"] = earned.value("bronze").toInt();
	rec["earnedTotal"] = earned.value("platinum").toInt() + earned.value("gold").toInt()
	                     + earned.value("silver").toInt() + earned.value("bronze").toInt();
	rec["definedTotal"] = defined.value("platinum").toInt() + defined.value("gold").toInt()
	                      + defined.value("silver").toInt() + defined.value("bronze").toInt();
	rec["lastUpdatedDateTime"] = tt.value("lastUpdatedDateTime").toString();
	return rec;
}

QList<QPair<QByteArray, QByteArray>> buildCanHeaders()
{
	const QByteArray reqId = QUuid::createUuid().toString(QUuid::WithoutBraces).toLatin1();
	const QByteArray traceId = QUuid::createUuid().toString(QUuid::Id128).toLatin1();
	const QByteArray spanId = traceId.left(16);
	return {
		{ "X-Psn-Request-Id", reqId },
		{ "X-Psn-Sampled", "0" },
		{ "X-Psn-Span-Id", spanId },
		{ "X-Psn-Trace-Id", traceId },
		{ "X-Psn-App-Ver", "24.8.0" },
	};
}

QString extractConceptIconUrl(const QJsonObject &concept)
{
	auto pickFromImages = [](const QJsonArray &images) -> QString {
		QString bestUrl;
		int bestRank = -1;
		for (const QJsonValue &iv : images) {
			if (!iv.isObject())
				continue;
			const QJsonObject img = iv.toObject();
			const QString url = img.value("url").toString();
			if (url.isEmpty())
				continue;
			const QString t = img.value("type").toString().toUpper();
			int rank = 1;
			if (t == QLatin1String("MASTER"))
				rank = 5;
			else if (t == QLatin1String("GAMEHUB_COVER_ART"))
				rank = 4;
			else if (t == QLatin1String("ICON") || t == QLatin1String("LOGO"))
				rank = 3;
			else if (t.contains(QLatin1String("COVER")) || t.contains(QLatin1String("ART")))
				rank = 2;
			if (rank > bestRank) {
				bestRank = rank;
				bestUrl = url;
			}
		}
		return bestUrl;
	};

	const QJsonObject media = concept.value("media").toObject();
	QString url = pickFromImages(media.value("images").toArray());
	if (!url.isEmpty())
		return url;
	const QJsonObject defProd = concept.value("defaultProduct").toObject();
	url = pickFromImages(defProd.value("media").toObject().value("images").toArray());
	if (!url.isEmpty())
		return url;
	return concept.value("iconUrl").toString();
}

} // namespace

PsnApiClient::PsnApiClient(QObject *parent)
    : QObject(parent)
    , nam_(new QNetworkAccessManager(this))
{
	loadZhTitleCache();
}

void PsnApiClient::invalidateHistoryRequests()
{
	++history_gen_;
}

void PsnApiClient::invalidateTrophyDetailRequests()
{
	++detail_gen_;
	++trophy_search_gen_;
}

void PsnApiClient::invalidateBundleTrophyRequests()
{
	++bundle_trophy_gen_;
}

QString PsnApiClient::formatPlayDurationIso(const QString &isoDuration, qint64 *outSeconds)
{
	if (outSeconds)
		*outSeconds = 0;
	if (isoDuration.isEmpty())
		return {};
	static const QRegularExpression re(QStringLiteral("^PT(?:(\\d+)H)?(?:(\\d+)M)?(?:(\\d+)S)?$"));
	const QRegularExpressionMatch match = re.match(isoDuration.trimmed().toUpper());
	if (!match.hasMatch())
		return isoDuration;
	const qint64 hours = match.captured(1).toLongLong();
	const qint64 mins = match.captured(2).toLongLong();
	const qint64 secs = match.captured(3).toLongLong();
	const qint64 totalSecs = hours * 3600 + mins * 60 + secs;
	if (outSeconds)
		*outSeconds = totalSecs;
	if (totalSecs <= 0)
		return QStringLiteral("不足 1 分钟");
	if (hours > 0) {
		const double totalHours = static_cast<double>(totalSecs) / 3600.0;
		return QStringLiteral("%1 小时").arg(totalHours, 0, 'f', totalHours >= 100.0 ? 0 : 1);
	}
	const qint64 totalMins = qMax<qint64>(1, (totalSecs + 30) / 60);
	return QStringLiteral("%1 分钟").arg(totalMins);
}

QString PsnApiClient::formatIsoDateTimeLocal(const QString &isoDateTime)
{
	if (isoDateTime.isEmpty())
		return {};
	QDateTime dt = QDateTime::fromString(isoDateTime, Qt::ISODateWithMs);
	if (!dt.isValid())
		dt = QDateTime::fromString(isoDateTime, Qt::ISODate);
	if (!dt.isValid())
		return isoDateTime;
	return dt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

namespace {
void attachJsonReplyHandler(QObject *owner, QNetworkReply *reply, std::function<void(bool, int, const QJsonDocument &, const QString &)> cb)
{
	attachTimeout(reply, kTimeoutMs);
	QObject::connect(reply, &QNetworkReply::finished, owner, [reply, cb = std::move(cb)]() {
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		const QByteArray raw = reply->readAll();
		const QJsonDocument doc = QJsonDocument::fromJson(raw);
		const bool timedOut = reply->property("timed_out").toBool();
		const bool ok = (reply->error() == QNetworkReply::NoError && status >= 200 && status < 300);
		QString errText;
		if (!ok) {
			errText = timedOut ? QStringLiteral("请求超时") : reply->errorString();
			if (doc.isObject() && doc.object().contains("error")) {
				const QJsonValue ev = doc.object().value("error");
				if (ev.isObject()) {
					const QString msg = ev.toObject().value("message").toString();
					if (!msg.isEmpty())
						errText = msg;
				} else if (ev.isString()) {
					const QString desc = doc.object().value("error_description").toString();
					errText = !desc.isEmpty() ? desc : ev.toString();
				}
			}
			if (doc.isObject() && doc.object().contains("message")) {
				const QString msg = doc.object().value("message").toString();
				if (!msg.isEmpty())
					errText = msg;
			}
		}
		reply->deleteLater();
		cb(ok, status, doc, errText);
	});
}
void configureStatelessRequest(QNetworkRequest &req)
{
	req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
	req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
}
} // namespace

void PsnApiClient::sendGetJson(const QString &url, const QString &bearerToken, JsonCallback cb)
{
	sendGetJsonWithHeaders(url, bearerToken, {}, std::move(cb));
}

void PsnApiClient::sendGetJsonWithHeaders(const QString &url,
                                          const QString &bearerToken,
                                          const QList<QPair<QByteArray, QByteArray>> &extraHeaders,
                                          JsonCallback cb)
{
	QNetworkRequest req{QUrl(url)};
	configureStatelessRequest(req);
	req.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(bearerToken).toUtf8());
	req.setRawHeader("Accept", "application/json");
	req.setRawHeader("Accept-Language", "zh-Hans,zh-Hant;q=0.9,zh-CN;q=0.8,zh-HK;q=0.7,zh-TW;q=0.6,en;q=0.4");
	req.setRawHeader("User-Agent", "PlayStationApp/24.8.0 (Android)");
	for (const auto &hdr : extraHeaders)
		req.setRawHeader(hdr.first, hdr.second);

	QNetworkReply *reply = nam_->get(req);
	attachJsonReplyHandler(this, reply, std::move(cb));
}

void PsnApiClient::sendPostJsonWithHeaders(const QString &url,
                                           const QString &bearerToken,
                                           const QByteArray &jsonBody,
                                           const QList<QPair<QByteArray, QByteArray>> &extraHeaders,
                                           JsonCallback cb)
{
	QNetworkRequest req{QUrl(url)};
	configureStatelessRequest(req);
	req.setRawHeader("Authorization", QStringLiteral("Bearer %1").arg(bearerToken).toUtf8());
	req.setRawHeader("Content-Type", "application/json");
	req.setRawHeader("Accept", "application/json");
	req.setRawHeader("Accept-Language", "zh-Hans,zh-Hant;q=0.9,zh-CN;q=0.8,zh-HK;q=0.7,zh-TW;q=0.6,en;q=0.4");
	req.setRawHeader("User-Agent", "PlayStationApp/24.8.0 (Android)");
	for (const auto &hdr : extraHeaders)
		req.setRawHeader(hdr.first, hdr.second);

	QNetworkReply *reply = nam_->post(req, jsonBody);
	attachJsonReplyHandler(this, reply, std::move(cb));
}

void PsnApiClient::sendPostForm(const QString &url, const QString &basicAuthHeader, const QByteArray &formBody, JsonCallback cb)
{
	QNetworkRequest req{QUrl(url)};
	configureStatelessRequest(req);
	req.setRawHeader("Authorization", basicAuthHeader.toUtf8());
	req.setRawHeader("Content-Type", "application/x-www-form-urlencoded");
	req.setRawHeader("Accept", "application/json");

	QNetworkReply *reply = nam_->post(req, formBody);
	attachTimeout(reply, kTimeoutMs);
	connect(reply, &QNetworkReply::finished, this, [reply, cb = std::move(cb)]() {
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		const QByteArray raw = reply->readAll();
		const QJsonDocument doc = QJsonDocument::fromJson(raw);
		const bool timedOut = reply->property("timed_out").toBool();
		const bool ok = (reply->error() == QNetworkReply::NoError && status >= 200 && status < 300);
		QString errText;
		if (!ok) {
			errText = timedOut ? QStringLiteral("请求超时") : reply->errorString();
			if (doc.isObject()) {
				const QString desc = doc.object().value("error_description").toString();
				if (!desc.isEmpty())
					errText = desc;
			}
		}
		reply->deleteLater();
		cb(ok, status, doc, errText);
	});
}

void PsnApiClient::exchangeNpssoForAppTokens(const QString &accountId, const QString &npsso)
{
	const QString cleanNpsso = npsso.trimmed();
	if (cleanNpsso.isEmpty()) {
		emit appAuthError(accountId, QStringLiteral("NPSSO 不能为空"), true);
		return;
	}

	QUrl url{QString::fromLatin1(kAuthorizeUrl)};
	QUrlQuery query;
	query.addQueryItem(QStringLiteral("access_type"), QStringLiteral("offline"));
	query.addQueryItem(QStringLiteral("client_id"), QString::fromLatin1(kMobileClientId));
	query.addQueryItem(QStringLiteral("response_type"), QStringLiteral("code"));
	query.addQueryItem(QStringLiteral("scope"), QString::fromLatin1(kMobileScope));
	query.addQueryItem(QStringLiteral("redirect_uri"), QString::fromLatin1(kMobileRedirectUri));
	url.setQuery(query);

	QNetworkRequest req(url);
	configureStatelessRequest(req);
	req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
	req.setRawHeader("Cookie", QStringLiteral("npsso=%1").arg(cleanNpsso).toUtf8());

	QNetworkReply *reply = nam_->get(req);
	attachTimeout(reply, kTimeoutMs);
	connect(reply, &QNetworkReply::finished, this, [this, reply, accountId]() {
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		const QString location = reply->header(QNetworkRequest::LocationHeader).toString();
		const QString redirectAttr = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl().toString();
		const QString locUrlStr = !location.isEmpty() ? location : redirectAttr;
		const bool timedOut = reply->property("timed_out").toBool();
		const QString netErr = reply->errorString();
		reply->deleteLater();

		if (locUrlStr.isEmpty()) {
			emit appAuthError(accountId,
			                  timedOut ? QStringLiteral("获取授权码超时")
			                           : QStringLiteral("无法从 NPSSO 获取授权码（HTTP %1: %2）").arg(status).arg(netErr),
			                  status == 401 || status == 403);
			return;
		}

		const QUrlQuery locQuery(QUrl(locUrlStr).query());
		const QString code = locQuery.queryItemValue(QStringLiteral("code"));
		const QString authErr = locQuery.queryItemValue(QStringLiteral("error"));
		if (code.isEmpty()) {
			const QString desc = locQuery.queryItemValue(QStringLiteral("error_description"));
			const bool expired = (authErr == QStringLiteral("login_required"));
			emit appAuthError(accountId,
			                  expired ? QStringLiteral("NPSSO 已失效，请重新登录 PSN 或重新复制 NPSSO")
			                          : (!desc.isEmpty() ? desc : QStringLiteral("PSN 未返回授权码")),
			                  true);
			return;
		}

		exchangeAuthCodeForAppTokens(accountId, code);
	});
}

void PsnApiClient::exchangeAuthCodeForAppTokens(const QString &accountId, const QString &code)
{
	QUrlQuery body;
	body.addQueryItem(QStringLiteral("code"), code);
	body.addQueryItem(QStringLiteral("redirect_uri"), QString::fromLatin1(kMobileRedirectUri));
	body.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("authorization_code"));
	body.addQueryItem(QStringLiteral("token_format"), QStringLiteral("jwt"));
	body.addQueryItem(QStringLiteral("scope"), QString::fromLatin1(kMobileScope));

	sendPostForm(QString::fromLatin1(kTokenUrl),
	             QString::fromLatin1(kMobileBasicAuth),
	             body.toString(QUrl::FullyEncoded).toUtf8(),
	             [this, accountId](bool ok, int status, const QJsonDocument &doc, const QString &errText) {
		if (!ok || !doc.isObject()) {
			emit appAuthError(accountId,
			                  !errText.isEmpty() ? errText : QStringLiteral("换取游玩记录 Token 失败（HTTP %1）").arg(status),
			                  status == 400 || status == 401 || status == 403);
			return;
		}
		const QJsonObject obj = doc.object();
		const QString accessToken = obj.value("access_token").toString();
		const QString refreshToken = obj.value("refresh_token").toString();
		const int expiresIn = obj.value("expires_in").toInt(3600);
		if (accessToken.isEmpty()) {
			emit appAuthError(accountId, QStringLiteral("Token 响应缺少 access_token"), true);
			return;
		}
		QString resolvedId = accountId;
		if (resolvedId.isEmpty())
			resolvedId = extractSubFromJwt(accessToken);
		const QString expiryStr = QDateTime::currentDateTime().addSecs(expiresIn).toString(Qt::ISODate);
		emit appTokensReady(resolvedId, accessToken, refreshToken, expiryStr);
	});
}

void PsnApiClient::refreshAppTokens(const QString &accountId, const QString &refreshToken)
{
	if (refreshToken.trimmed().isEmpty()) {
		emit appAuthError(accountId, QStringLiteral("缺少 Refresh Token"), true);
		return;
	}
	QUrlQuery body;
	body.addQueryItem(QStringLiteral("refresh_token"), refreshToken);
	body.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("refresh_token"));
	body.addQueryItem(QStringLiteral("redirect_uri"), QString::fromLatin1(kMobileRedirectUri));
	body.addQueryItem(QStringLiteral("scope"), QString::fromLatin1(kMobileScope));
	body.addQueryItem(QStringLiteral("token_format"), QStringLiteral("jwt"));

	sendPostForm(QString::fromLatin1(kTokenUrl),
	             QString::fromLatin1(kMobileBasicAuth),
	             body.toString(QUrl::FullyEncoded).toUtf8(),
	             [this, accountId](bool ok, int status, const QJsonDocument &doc, const QString &errText) {
		if (!ok || !doc.isObject()) {
			emit appAuthError(accountId,
			                  !errText.isEmpty() ? errText : QStringLiteral("刷新游玩记录 Token 失败（HTTP %1）").arg(status),
			                  status == 400 || status == 401 || status == 403);
			return;
		}
		const QJsonObject obj = doc.object();
		const QString accessToken = obj.value("access_token").toString();
		const QString newRefresh = obj.value("refresh_token").toString();
		const int expiresIn = obj.value("expires_in").toInt(3600);
		if (accessToken.isEmpty()) {
			emit appAuthError(accountId, QStringLiteral("刷新 Token 响应为空"), true);
			return;
		}
		const QString expiryStr = QDateTime::currentDateTime().addSecs(expiresIn).toString(Qt::ISODate);
		emit appTokensReady(accountId, accessToken, newRefresh, expiryStr);
	});
}

void PsnApiClient::fetchUserProfileAndPresence(const QString &accountId, const QString &accessToken)
{
	if (accessToken.isEmpty())
		return;

	const QString targetId = !accountId.isEmpty() ? accountId : QStringLiteral("me");
	struct StatusState {
		int done = 0;
		QString accountId;
		QString onlineId;
		QString avatarUrl;
		bool hasPlus = false;
		bool isPlus = false;
		QString onlineStatus;
		QString playingGame;
	};
	auto st = QSharedPointer<StatusState>::create();
	st->accountId = accountId;

	auto finish = [this, st]() {
		if (st->done < 2)
			return;
		if (!st->onlineId.isEmpty() || !st->avatarUrl.isEmpty() || st->hasPlus || !st->onlineStatus.isEmpty()) {
			emit userStatusReady(st->accountId,
			                     st->onlineId,
			                     st->avatarUrl,
			                     st->hasPlus,
			                     st->isPlus,
			                     st->onlineStatus,
			                     st->playingGame);
		}
	};

	const QString mProfileUrl = QStringLiteral("https://m.np.playstation.com/api/userProfile/v1/internal/users/%1/profiles")
	                                .arg(targetId);
	sendGetJson(mProfileUrl, accessToken, [st, finish](bool ok, int, const QJsonDocument &doc, const QString &) {
		if (ok && doc.isObject()) {
			const QJsonObject obj = doc.object();
			if (st->onlineId.isEmpty())
				st->onlineId = obj.value("onlineId").toString();
			const QString av = extractBestAvatar(obj);
			if (!av.isEmpty())
				st->avatarUrl = av;
			if (obj.contains("isPlus")) {
				st->hasPlus = true;
				st->isPlus = obj.value("isPlus").toBool(false);
			}
		}
		st->done++;
		finish();
	});

	const QString presUrl = QStringLiteral("https://m.np.playstation.com/api/userProfile/v1/internal/users/%1/basicPresences?type=primary")
	                            .arg(targetId);
	sendGetJson(presUrl, accessToken, [this, st, accessToken, finish](bool ok, int, const QJsonDocument &doc, const QString &) {
		if (ok && doc.isObject()) {
			const QJsonObject bp = doc.object().value("basicPresence").toObject();
			const QJsonObject ppi = bp.value("primaryPlatformInfo").toObject();
			const QString avail = bp.value("availability").toString();
			QString online = ppi.value("onlineStatus").toString();
			if (online.isEmpty() && !avail.isEmpty())
				online = (avail == QStringLiteral("availableToPlay")) ? QStringLiteral("online") : QStringLiteral("offline");
			if (!online.isEmpty())
				st->onlineStatus = online.toLower();
			const QJsonArray games = bp.value("gameTitleInfoList").toArray();
			if (!games.isEmpty() && games.first().isObject())
				st->playingGame = games.first().toObject().value("titleName").toString();
		}
		if (st->avatarUrl.isEmpty() || !st->hasPlus || st->onlineStatus.isEmpty()) {
			// Fallback to profile2 endpoint for any missing fields
			const QString url2 = QStringLiteral("https://us-prof.np.community.playstation.net/userProfile/v1/users/me/profile2?fields=accountId,onlineId,npId,avatarUrls,plus,primaryOnlineStatus,presences(@titleInfo)");
			sendGetJson(url2, accessToken, [st, finish](bool ok2, int, const QJsonDocument &doc2, const QString &) {
				if (ok2 && doc2.isObject()) {
					const QJsonObject root = doc2.object();
					const QJsonObject prof = (root.contains("profile") && root.value("profile").isObject())
					    ? root.value("profile").toObject()
					    : root;
					if (st->onlineId.isEmpty())
						st->onlineId = prof.value("onlineId").toString();
					if (st->avatarUrl.isEmpty())
						st->avatarUrl = extractBestAvatar(prof);
					if (!st->hasPlus && prof.contains("plus")) {
						st->hasPlus = true;
						st->isPlus = (prof.value("plus").toInt(0) > 0 || prof.value("plus").toBool(false));
					}
					if (st->onlineStatus.isEmpty()) {
						const QString ps = prof.value("primaryOnlineStatus").toString().toLower();
						if (!ps.isEmpty())
							st->onlineStatus = ps;
					}
					if (st->playingGame.isEmpty()) {
						const QJsonArray pres = prof.value("presences").toArray();
						for (const QJsonValue &pv : pres) {
							if (!pv.isObject()) continue;
							const QJsonObject ti = pv.toObject().value("titleInfo").toObject();
							const QString tn = ti.value("name").toString();
							if (!tn.isEmpty()) {
								st->playingGame = tn;
								break;
							}
						}
					}
				}
				st->done++;
				finish();
			});
			return;
		}
		st->done++;
		finish();
	});
}

void PsnApiClient::fetchAccountGamesAndTrophies(const QString &targetUserId,
                                                 const QString &accessToken,
                                                 bool isFriend,
                                                 std::function<bool()> isAlive,
                                                 std::function<void(const AccountGamesTrophiesResult &)> onDone)
{
	const QString userSegment = (targetUserId.isEmpty() || targetUserId == QLatin1String("me"))
	                                ? QStringLiteral("me")
	                                : QString::fromUtf8(QUrl::toPercentEncoding(targetUserId));

	struct State {
		QString targetUserId;
		QString userSegment;
		QString accessToken;
		bool isFriend = false;
		std::function<bool()> isAlive;
		std::function<void(const AccountGamesTrophiesResult &)> onDone;

		int primaryDone = 0;
		int pendingTitleMappings = 0;
		bool finalized = false;

		bool unauthorized = false;
		bool trophiesPrivate = false;
		QString fatalError;

		QVariantMap trophySummary;
		QJsonArray gamelistTitles;
		QHash<QString, QVariantMap> trophyByNpCommId;
		QHash<QString, QVariantMap> trophyByPlatAndName;
		QHash<QString, QVariantMap> trophyByNormName;
		QHash<QString, QList<QVariantMap>> trophyByTitleId;
	};

	auto st = QSharedPointer<State>::create();
	st->targetUserId = targetUserId;
	st->userSegment = userSegment;
	st->accessToken = accessToken;
	st->isFriend = isFriend;
	st->isAlive = std::move(isAlive);
	st->onDone = std::move(onDone);

	auto pickTrophyForPlatform = [](const QList<QVariantMap> &candidates, const QString &expectedPlat) -> QVariantMap {
		if (candidates.isEmpty())
			return {};
		if (!expectedPlat.isEmpty()) {
			for (const QVariantMap &cand : candidates) {
				const QString cPlat = platformBadgeLabel(cand.value("trophyTitlePlatform").toString());
				if (cPlat == expectedPlat)
					return cand;
			}
		}
		return candidates.first();
	};

	auto finish = [st, pickTrophyForPlatform]() {
		if (st->finalized || (st->isAlive && !st->isAlive()))
			return;
		st->finalized = true;

		AccountGamesTrophiesResult res;
		res.unauthorized = st->unauthorized;
		res.trophiesPrivate = st->trophiesPrivate;
		res.fatalError = st->fatalError;
		res.trophySummary = st->trophySummary;

		if (res.unauthorized || (st->gamelistTitles.isEmpty() && st->trophyByNpCommId.isEmpty() && !res.fatalError.isEmpty())) {
			if (st->onDone)
				st->onDone(res);
			return;
		}

		QSet<QString> seenCommIds;

		for (const QJsonValue &val : std::as_const(st->gamelistTitles)) {
			if (!val.isObject())
				continue;
			const QJsonObject t = val.toObject();
			const QString cat = t.value("category").toString();
			if (cat.contains("media", Qt::CaseInsensitive))
				continue;

			const QString titleId = t.value("titleId").toString();
			QString name = t.value("localizedName").toString();
			if (name.isEmpty())
				name = t.value("name").toString();
			QString imageUrl = t.value("localizedImageUrl").toString();
			if (imageUrl.isEmpty())
				imageUrl = t.value("imageUrl").toString();

			const QString itemPlat = platformBadgeLabel(cat);
			qint64 playSecs = 0;
			const QString playDurationText = formatPlayDurationIso(t.value("playDuration").toString(), &playSecs);
			const QString lastPlayedRaw = t.value("lastPlayedDateTime").toString();
			const QString lastPlayedText = formatIsoDateTimeLocal(lastPlayedRaw);

			QVariantMap trophyMatch;
			if (!titleId.isEmpty() && st->trophyByTitleId.contains(titleId)) {
				trophyMatch = pickTrophyForPlatform(st->trophyByTitleId.value(titleId), itemPlat);
			}
			if (trophyMatch.isEmpty()) {
				const QString norm = normalizeTitleKey(name);
				if (!norm.isEmpty()) {
					const QString platKey = QStringLiteral("%1|%2").arg(itemPlat, norm);
					if (st->trophyByPlatAndName.contains(platKey))
						trophyMatch = st->trophyByPlatAndName.value(platKey);
					else if (st->trophyByNormName.contains(norm))
						trophyMatch = st->trophyByNormName.value(norm);
				}
			}

			QVariantMap item;
			if (st->isFriend)
				item["targetUserId"] = st->targetUserId;
			item["titleId"] = titleId;
			item["name"] = !name.isEmpty() ? name : trophyMatch.value("trophyTitleName").toString();
			item["imageUrl"] = !imageUrl.isEmpty() ? imageUrl : trophyMatch.value("trophyTitleIconUrl").toString();
			item["platform"] = !itemPlat.isEmpty() ? itemPlat : platformBadgeLabel(trophyMatch.value("trophyTitlePlatform").toString());
			item["playDurationText"] = !playDurationText.isEmpty() ? playDurationText : QStringLiteral("暂无时长");
			item["playDurationSeconds"] = playSecs;
			item["playCount"] = t.value("playCount").toInt();
			item["lastPlayedRaw"] = lastPlayedRaw;
			item["lastPlayedText"] = lastPlayedText;
			item["hasTrophies"] = !trophyMatch.value("npCommunicationId").toString().isEmpty();
			item["npCommunicationId"] = trophyMatch.value("npCommunicationId").toString();
			item["npServiceName"] = trophyMatch.value("npServiceName").toString();
			item["trophyProgress"] = trophyMatch.value("progress").toInt();
			item["earnedPlatinum"] = trophyMatch.value("earnedPlatinum").toInt();
			item["earnedGold"] = trophyMatch.value("earnedGold").toInt();
			item["earnedSilver"] = trophyMatch.value("earnedSilver").toInt();
			item["earnedBronze"] = trophyMatch.value("earnedBronze").toInt();
			item["earnedTotal"] = trophyMatch.value("earnedTotal").toInt();
			item["definedTotal"] = trophyMatch.value("definedTotal").toInt();

			if (!item["npCommunicationId"].toString().isEmpty())
				seenCommIds.insert(item["npCommunicationId"].toString());
			res.games.append(item);
		}

		// Append remaining trophy-only titles (sorted by latest trophy update, no artificial 20-item cut)
		QList<QVariantMap> extraTrophies;
		for (auto it = st->trophyByNpCommId.constBegin(); it != st->trophyByNpCommId.constEnd(); ++it) {
			if (!seenCommIds.contains(it.key()))
				extraTrophies.append(it.value());
		}
		std::sort(extraTrophies.begin(), extraTrophies.end(), [](const QVariantMap &a, const QVariantMap &b) {
			return a.value("lastUpdatedDateTime").toString() > b.value("lastUpdatedDateTime").toString();
		});
		for (const QVariantMap &tm : std::as_const(extraTrophies)) {
			QVariantMap item;
			if (st->isFriend)
				item["targetUserId"] = st->targetUserId;
			item["titleId"] = QString();
			item["name"] = tm.value("trophyTitleName").toString();
			item["imageUrl"] = tm.value("trophyTitleIconUrl").toString();
			item["platform"] = platformBadgeLabel(tm.value("trophyTitlePlatform").toString());
			item["playDurationText"] = QStringLiteral("奖杯记录");
			item["playDurationSeconds"] = 0;
			item["playCount"] = 0;
			item["lastPlayedRaw"] = tm.value("lastUpdatedDateTime").toString();
			item["lastPlayedText"] = formatIsoDateTimeLocal(tm.value("lastUpdatedDateTime").toString());
			item["hasTrophies"] = true;
			item["npCommunicationId"] = tm.value("npCommunicationId").toString();
			item["npServiceName"] = tm.value("npServiceName").toString();
			item["trophyProgress"] = tm.value("progress").toInt();
			item["earnedPlatinum"] = tm.value("earnedPlatinum").toInt();
			item["earnedGold"] = tm.value("earnedGold").toInt();
			item["earnedSilver"] = tm.value("earnedSilver").toInt();
			item["earnedBronze"] = tm.value("earnedBronze").toInt();
			item["earnedTotal"] = tm.value("earnedTotal").toInt();
			item["definedTotal"] = tm.value("definedTotal").toInt();
			res.games.append(item);
		}

		if (st->onDone)
			st->onDone(res);
	};

	auto maybeNextOrFinish = [st, finish]() {
		if (st->isAlive && !st->isAlive())
			return;
		if (st->primaryDone < 3)
			return;
		if (st->pendingTitleMappings <= 0)
			finish();
	};

	// 1. Trophy Summary
	sendGetJson(QStringLiteral("https://m.np.playstation.com/api/trophy/v1/users/%1/trophySummary").arg(st->userSegment),
	            accessToken,
	            [st, maybeNextOrFinish](bool ok, int status, const QJsonDocument &doc, const QString &err) {
		if (st->isAlive && !st->isAlive()) return;
		if (status == 401 || (status == 403 && !st->isFriend)) {
			st->unauthorized = true;
		} else if (status == 403 && st->isFriend) {
			st->trophiesPrivate = true;
		} else if (ok && doc.isObject()) {
			const QJsonObject obj = doc.object();
			QVariantMap sum;
			sum["trophyLevel"] = obj.value("trophyLevel").toInt();
			sum["progress"] = obj.value("progress").toInt();
			sum["tier"] = obj.value("tier").toInt();
			const QJsonObject earned = obj.value("earnedTrophies").toObject();
			sum["platinum"] = earned.value("platinum").toInt();
			sum["gold"] = earned.value("gold").toInt();
			sum["silver"] = earned.value("silver").toInt();
			sum["bronze"] = earned.value("bronze").toInt();
			sum["total"] = earned.value("platinum").toInt() + earned.value("gold").toInt()
			               + earned.value("silver").toInt() + earned.value("bronze").toInt();
			st->trophySummary = sum;
		} else if (!err.isEmpty() && st->fatalError.isEmpty()) {
			st->fatalError = err;
		}
		st->primaryDone++;
		maybeNextOrFinish();
	});

	// 2. Paginated Trophy Titles list (matching koishi-app2 fetchAllUserTitles)
	auto fetchTrophyPage = std::make_shared<std::function<void(int, int)>>();
	*fetchTrophyPage = [this, st, maybeNextOrFinish, fetchTrophyPage](int offset, int pageIdx) {
		const QString url = QStringLiteral("https://m.np.playstation.com/api/trophy/v1/users/%1/trophyTitles?limit=100&offset=%2")
		                        .arg(st->userSegment)
		                        .arg(offset);
		sendGetJson(url, st->accessToken, [st, maybeNextOrFinish, fetchTrophyPage, offset, pageIdx](bool ok, int status, const QJsonDocument &doc, const QString &err) {
			if (st->isAlive && !st->isAlive()) return;
			if (status == 401 || (status == 403 && !st->isFriend)) {
				st->unauthorized = true;
			} else if (status == 403 && st->isFriend) {
				st->trophiesPrivate = true;
			} else if (ok && doc.isObject()) {
				const QJsonObject rootObj = doc.object();
				const QJsonArray arr = rootObj.value("trophyTitles").toArray();
				for (const QJsonValue &v : arr) {
					if (!v.isObject())
						continue;
					const QVariantMap rec = makeTrophyTitleRecord(v.toObject());
					const QString commId = rec.value("npCommunicationId").toString();
					if (!commId.isEmpty())
						st->trophyByNpCommId.insert(commId, rec);
					const QString norm = normalizeTitleKey(rec.value("trophyTitleName").toString());
					const QString plat = platformBadgeLabel(rec.value("trophyTitlePlatform").toString());
					if (!norm.isEmpty()) {
						if (!plat.isEmpty()) {
							const QString pKey = QStringLiteral("%1|%2").arg(plat, norm);
							if (!st->trophyByPlatAndName.contains(pKey))
								st->trophyByPlatAndName.insert(pKey, rec);
						}
						if (!st->trophyByNormName.contains(norm))
							st->trophyByNormName.insert(norm, rec);
					}
				}
				const int totalItemCount = rootObj.value("totalItemCount").toInt(st->trophyByNpCommId.size());
				const int nextOffset = rootObj.value("nextOffset").toInt(-1);
				if (!arr.isEmpty() && nextOffset > offset && st->trophyByNpCommId.size() < totalItemCount && pageIdx + 1 < 10) {
					(*fetchTrophyPage)(nextOffset, pageIdx + 1);
					return;
				}
			} else if (!err.isEmpty() && st->fatalError.isEmpty()) {
				st->fatalError = err;
			}
			st->primaryDone++;
			maybeNextOrFinish();
		});
	};
	(*fetchTrophyPage)(0, 0);

	// 3. Paginated Played Games (gamelist/v2, matching koishi-app2 fetchAllPlayedGames) + titleId->trophy mapping
	auto fetchGamelistPage = std::make_shared<std::function<void(int, int)>>();
	*fetchGamelistPage = [this, st, maybeNextOrFinish, fetchGamelistPage](int offset, int pageIdx) {
		const QString url = QStringLiteral("https://m.np.playstation.com/api/gamelist/v2/users/%1/titles?categories=ps4_game,ps5_native_game&limit=100&offset=%2")
		                        .arg(st->userSegment)
		                        .arg(offset);
		sendGetJson(url, st->accessToken, [this, st, maybeNextOrFinish, fetchGamelistPage, offset, pageIdx](bool ok, int status, const QJsonDocument &doc, const QString &err) {
			if (st->isAlive && !st->isAlive()) return;
			if (status == 401 || (status == 403 && !st->isFriend)) {
				st->unauthorized = true;
			} else if (status == 403 && st->isFriend) {
				// Friend restricts played game list; fall back cleanly to trophyTitles
			} else if (ok && doc.isObject()) {
				const QJsonObject rootObj = doc.object();
				const QJsonArray arr = rootObj.value("titles").toArray();
				for (const QJsonValue &v : arr)
					st->gamelistTitles.append(v);
				const int totalItemCount = rootObj.value("totalItemCount").toInt(st->gamelistTitles.size());
				const int nextOffset = rootObj.value("nextOffset").toInt(-1);
				if (!arr.isEmpty() && nextOffset > offset && st->gamelistTitles.size() < totalItemCount && pageIdx + 1 < 5) {
					(*fetchGamelistPage)(nextOffset, pageIdx + 1);
					return;
				}

				// Batch titleId -> npCommunicationId lookup for accurate PS4 vs PS5 trophy pairing
				QStringList gameTitleIds;
				for (const QJsonValue &v : std::as_const(st->gamelistTitles)) {
					if (!v.isObject()) continue;
					const QJsonObject t = v.toObject();
					if (t.value("category").toString().contains("media", Qt::CaseInsensitive))
						continue;
					const QString tid = t.value("titleId").toString();
					if (!tid.isEmpty() && !gameTitleIds.contains(tid)) {
						gameTitleIds.append(tid);
						if (gameTitleIds.size() >= 100)
							break;
					}
				}

				for (int i = 0; i < gameTitleIds.size(); i += 5) {
					const QStringList batch = gameTitleIds.mid(i, 5);
					const QString mapUrl = QStringLiteral("https://m.np.playstation.com/api/trophy/v1/users/%1/titles/trophyTitles?npTitleIds=%2")
					                           .arg(st->userSegment, batch.join(','));
					st->pendingTitleMappings++;
					sendGetJson(mapUrl, st->accessToken, [st, maybeNextOrFinish](bool mapOk, int, const QJsonDocument &mapDoc, const QString &) {
						if (st->isAlive && !st->isAlive()) return;
						if (mapOk && mapDoc.isObject()) {
							const QJsonArray titles = mapDoc.object().value("titles").toArray();
							for (const QJsonValue &tv : titles) {
								if (!tv.isObject()) continue;
								const QJsonObject to = tv.toObject();
								const QString tid = to.value("npTitleId").toString();
								const QJsonArray tlist = to.value("trophyTitles").toArray();
								if (tid.isEmpty() || tlist.isEmpty())
									continue;
								QList<QVariantMap> recs;
								for (const QJsonValue &ttv : tlist) {
									if (ttv.isObject())
										recs.append(makeTrophyTitleRecord(ttv.toObject()));
								}
								if (!recs.isEmpty())
									st->trophyByTitleId.insert(tid, recs);
							}
						}
						st->pendingTitleMappings--;
						maybeNextOrFinish();
					});
				}
			} else if (!err.isEmpty() && st->fatalError.isEmpty() && !st->isFriend) {
				st->fatalError = err;
			}
			st->primaryDone++;
			maybeNextOrFinish();
		});
	};
	(*fetchGamelistPage)(0, 0);
}

void PsnApiClient::fetchUserPlayHistoryAndTrophies(const QString &accountId, const QString &accessToken)
{
	if (accessToken.isEmpty()) {
		emit playHistoryError(accountId, QStringLiteral("缺少游玩历史访问凭证"), true);
		return;
	}

	const quint64 gen = ++history_gen_;
	fetchAccountGamesAndTrophies(QStringLiteral("me"),
	                             accessToken,
	                             false,
	                             [this, gen]() { return gen == history_gen_; },
	                             [this, accountId](const AccountGamesTrophiesResult &res) {
		if (res.unauthorized) {
			emit playHistoryError(accountId, QStringLiteral("游玩历史凭证已过期或权限不足"), true);
			return;
		}
		if (res.games.isEmpty() && res.trophySummary.isEmpty() && !res.fatalError.isEmpty()) {
			emit playHistoryError(accountId, res.fatalError, false);
			return;
		}
		emit playHistoryReady(accountId, res.trophySummary, res.games);
	});
}

namespace {

struct PsnineTrophyRow {
	QString npCommunicationId;
	QString npServiceName;
	QString title;
	QString platform;
	QString iconUrl;
	QString countsText;

	QVariantMap toVariantMap() const
	{
		QVariantMap m;
		m["npCommunicationId"] = npCommunicationId;
		m["npServiceName"] = npServiceName;
		m["title"] = title;
		m["platform"] = platform;
		m["iconUrl"] = iconUrl;
		m["countsText"] = countsText;
		return m;
	}
};

QString stripPsnineStoreSuffix(QString q)
{
	q.remove(QRegularExpression(QStringLiteral("[™®©《》]")));
	q.replace(QChar(0x2019), QLatin1Char('\''));
	q.replace(QRegularExpression(QStringLiteral("\\s*\\((?:PS4|PS5|PS4\\s*&\\s*PS5|PS5\\s*&\\s*PS4|简体中文|簡體中文|繁體中文|英文|日文|韓文)[^\\)]*\\)$"),
	                             QRegularExpression::CaseInsensitiveOption),
	          QString());
	return q.simplified().trimmed();
}

QString normPsnineTitleKey(QString s)
{
	s = stripPsnineStoreSuffix(s);
	s.remove(QRegularExpression(QStringLiteral("[：:·\\-–—\\s\\(\\)'’]")));
	return s.toLower();
}

bool hasPsnineBundleKeyword(const QString &s)
{
	return s.contains(QRegularExpression(QStringLiteral("(三部曲|合集|合辑|套装|组合包|trilogy|collection|anthology|bundle)"),
	                                     QRegularExpression::CaseInsensitiveOption));
}

QString detectPsnineEditionHint(const QString &s)
{
	if (s.contains(QStringLiteral("最终")) || s.contains(QStringLiteral("最終"))
	        || s.contains(QLatin1String("definitive"), Qt::CaseInsensitive))
		return QStringLiteral("definitive");
	if (s.contains(QStringLiteral("重制")) || s.contains(QStringLiteral("重製"))
	        || s.contains(QLatin1String("remaster"), Qt::CaseInsensitive))
		return QStringLiteral("remaster");
	if (s.contains(QStringLiteral("传奇")) || s.contains(QStringLiteral("傳奇"))
	        || s.contains(QLatin1String("legendary"), Qt::CaseInsensitive))
		return QStringLiteral("legendary");
	if (s.contains(QStringLiteral("终极")) || s.contains(QStringLiteral("終極"))
	        || s.contains(QLatin1String("ultimate"), Qt::CaseInsensitive))
		return QStringLiteral("ultimate");
	return {};
}

bool matchesPsnineEditionHint(const QString &rowTitle, const QString &hint)
{
	if (hint.isEmpty())
		return false;
	if (hint == QLatin1String("definitive"))
		return rowTitle.contains(QStringLiteral("最终")) || rowTitle.contains(QStringLiteral("最終"))
		        || rowTitle.contains(QLatin1String("definitive"), Qt::CaseInsensitive);
	if (hint == QLatin1String("remaster"))
		return rowTitle.contains(QStringLiteral("重制")) || rowTitle.contains(QStringLiteral("重製"))
		        || rowTitle.contains(QLatin1String("remaster"), Qt::CaseInsensitive);
	if (hint == QLatin1String("legendary"))
		return rowTitle.contains(QStringLiteral("传奇")) || rowTitle.contains(QStringLiteral("傳奇"))
		        || rowTitle.contains(QLatin1String("legendary"), Qt::CaseInsensitive);
	if (hint == QLatin1String("ultimate"))
		return rowTitle.contains(QStringLiteral("终极")) || rowTitle.contains(QStringLiteral("終極"))
		        || rowTitle.contains(QLatin1String("ultimate"), Qt::CaseInsensitive);
	return false;
}

QList<PsnineTrophyRow> parsePsnineTrophyRows(const QString &html)
{
	QList<PsnineTrophyRow> rows;
	static const QRegularExpression trRe(QStringLiteral("<tr[^>]*>(.*?)</tr>"), QRegularExpression::DotMatchesEverythingOption);
	static const QRegularExpression idTitleRe(QStringLiteral("psngame/(\\d+)\"[^>]*>([^<]+)</a>"), QRegularExpression::DotMatchesEverythingOption);
	static const QRegularExpression npwrRe(QStringLiteral("(NPWR\\d{5}_\\d{2})"));
	static const QRegularExpression imgRe(QStringLiteral("<img[^>]+src=\"(https?://[^\"]+)\""));
	static const QRegularExpression pfRe(QStringLiteral("<span[^>]+class=\"pf_[^\"]+\"[^>]*>([^<]+)</span>"));
	static const QRegularExpression countRe(QStringLiteral("<span[^>]+class=\"text-(?:platinum|gold|silver|bronze|strong)\"[^>]*>([^<]+)</span>"));

	auto it = trRe.globalMatch(html);
	while (it.hasNext()) {
		const QString rowHtml = it.next().captured(1);
		if (!rowHtml.contains(QLatin1String("/psngame/")))
			continue;
		const auto nm = idTitleRe.match(rowHtml);
		if (!nm.hasMatch())
			continue;
		const QString idNum = nm.captured(1).trimmed();
		const QString rowTitle = decodePsdbHtmlText(nm.captured(2));
		QString npwr = npwrRe.match(rowHtml).captured(1);
		if (npwr.isEmpty() && !idNum.isEmpty())
			npwr = QStringLiteral("NPWR%1_00").arg(idNum.rightJustified(5, QLatin1Char('0')));
		if (npwr.isEmpty() || rowTitle.isEmpty())
			continue;

		QStringList pfParts;
		auto pfIt = pfRe.globalMatch(rowHtml);
		while (pfIt.hasNext()) {
			const QString p = decodePsdbHtmlText(pfIt.next().captured(1)).trimmed().toUpper();
			if (!p.isEmpty() && !pfParts.contains(p))
				pfParts.append(p);
		}
		const bool isPs5 = pfParts.contains(QLatin1String("PS5"))
		        || rowHtml.contains(QLatin1String("pf_ps5"))
		        || rowHtml.contains(QLatin1String("psnobj.prod.dl.playstation.net"));
		const bool isPs4 = pfParts.contains(QLatin1String("PS4")) || rowHtml.contains(QLatin1String("pf_ps4"));
		if (pfParts.isEmpty()) {
			if (isPs5) pfParts.append(QStringLiteral("PS5"));
			else if (isPs4) pfParts.append(QStringLiteral("PS4"));
		}

		QString iconUrl;
		const auto im = imgRe.match(rowHtml);
		if (im.hasMatch())
			iconUrl = im.captured(1).trimmed();

		QStringList countParts;
		auto cIt = countRe.globalMatch(rowHtml);
		while (cIt.hasNext()) {
			const QString cp = decodePsdbHtmlText(cIt.next().captured(1)).trimmed();
			if (!cp.isEmpty())
				countParts.append(cp);
		}

		PsnineTrophyRow row;
		row.npCommunicationId = npwr;
		row.npServiceName = (isPs5 && !isPs4) ? QStringLiteral("trophy2") : (isPs5 ? QStringLiteral("trophy2") : QStringLiteral("trophy"));
		row.title = rowTitle;
		row.platform = pfParts.join(QLatin1Char('/'));
		row.iconUrl = iconUrl;
		row.countsText = countParts.join(QLatin1Char(' '));
		rows.append(row);
	}
	return rows;
}

int scorePsnineRowMatch(const PsnineTrophyRow &row,
                        const QStringList &targetNorms,
                        const QString &editionHint,
                        const QString &preferredPlatform,
                        bool hasCjkQuery,
                        bool isBundleQuery)
{
	const QString rn = normPsnineTitleKey(row.title);
	bool titleMatched = false;
	int score = 0;
	for (const QString &tn : targetNorms) {
		if (rn == tn) {
			score += 200;
			titleMatched = true;
			break;
		}
		if (tn.size() >= 4 && rn.size() >= 4 && (rn.contains(tn) || tn.contains(rn))) {
			score += 90;
			titleMatched = true;
			break;
		}
	}
	if (hasCjkQuery && !titleMatched)
		return -10000;
	if (isBundleQuery && !titleMatched && !hasPsnineBundleKeyword(row.title))
		return -10000;

	if (!editionHint.isEmpty() && matchesPsnineEditionHint(row.title, editionHint))
		score += 120;

	const bool preferPs5 = preferredPlatform.contains(QLatin1String("PS5"), Qt::CaseInsensitive) || preferredPlatform.isEmpty();
	const bool isPs5 = row.platform.contains(QLatin1String("PS5"), Qt::CaseInsensitive);
	const bool isPs4 = row.platform.contains(QLatin1String("PS4"), Qt::CaseInsensitive);
	if (preferPs5 && isPs5)
		score += 25;
	else if (isPs4)
		score += 10;

	score -= qMin(30, row.title.size());
	return score;
}

} // namespace

void PsnApiClient::searchTrophySets(const QString &query)
{
	const QString cleanQuery = stripPsnineStoreSuffix(query);
	const quint64 gen = ++trophy_search_gen_;
	if (cleanQuery.isEmpty()) {
		emit trophySetSearchReady(query, QVariantList(), QString());
		return;
	}
	const QString url = QStringLiteral("https://psnine.com/psngame?title=%1")
	                        .arg(QString::fromUtf8(QUrl::toPercentEncoding(cleanQuery)));
	sendPublicGet(url, QByteArrayLiteral("text/html,application/xhtml+xml"), QByteArrayLiteral("zh-CN,zh;q=0.9,en;q=0.8"),
	              [this, gen, query](bool ok, int, const QByteArray &raw, const QString &err) {
		if (gen != trophy_search_gen_)
			return;
		if (!ok || raw.isEmpty()) {
			emit trophySetSearchReady(query, QVariantList(), !err.isEmpty() ? err : QStringLiteral("搜索奖杯组失败"));
			return;
		}
		const QList<PsnineTrophyRow> parsed = parsePsnineTrophyRows(QString::fromUtf8(raw));
		QVariantList sets;
		QSet<QString> seen;
		for (const PsnineTrophyRow &row : parsed) {
			const QString k = QStringLiteral("%1|%2").arg(row.npCommunicationId, row.npServiceName);
			if (seen.contains(k))
				continue;
			seen.insert(k);
			sets.append(row.toVariantMap());
			if (sets.size() >= 25)
				break;
		}
		emit trophySetSearchReady(query, sets, QString());
	});
}

void PsnApiClient::resolveBundleTrophySets(const QString &bundleTitle,
                                          const QStringList &subQueries,
                                          const QString &preferredPlatform)
{
	const quint64 gen = ++bundle_trophy_gen_;
	if (subQueries.isEmpty()) {
		emit bundleTrophySetsReady(bundleTitle, QVariantList());
		return;
	}

	const QString editionHint = detectPsnineEditionHint(bundleTitle);
	auto results = QSharedPointer<QVariantList>::create();
	auto seenIds = QSharedPointer<QSet<QString>>::create();
	auto queue = QSharedPointer<QStringList>::create(subQueries);
	auto runNext = QSharedPointer<std::function<void()>>::create();

	*runNext = [this, gen, bundleTitle, editionHint, preferredPlatform, results, seenIds, queue, runNext]() {
		if (gen != bundle_trophy_gen_)
			return;
		if (queue->isEmpty()) {
			emit bundleTrophySetsReady(bundleTitle, *results);
			return;
		}
		const QString rawItem = queue->takeFirst().trimmed();
		const bool seriesMode = rawItem.startsWith(QLatin1String("__SERIES__:"));
		const QString baseSub = stripPsnineStoreSuffix(seriesMode ? rawItem.mid(11) : rawItem);
		if (baseSub.isEmpty()) {
			(*runNext)();
			return;
		}

		QStringList attempts;
		attempts.append(baseSub);
		QString spaced = baseSub;
		spaced.replace(QRegularExpression(QStringLiteral("[：:\\-–—·]+")), QStringLiteral(" "));
		spaced = spaced.simplified().trimmed();
		if (!spaced.isEmpty() && !attempts.contains(spaced))
			attempts.append(spaced);

		auto attemptQueue = QSharedPointer<QStringList>::create(attempts);
		auto runAttempt = QSharedPointer<std::function<void()>>::create();
		const QStringList targetNorms = { normPsnineTitleKey(baseSub) };

		*runAttempt = [this, gen, seriesMode, editionHint, preferredPlatform, results, seenIds, targetNorms, attemptQueue, runAttempt, runNext]() {
			if (gen != bundle_trophy_gen_)
				return;
			if (attemptQueue->isEmpty()) {
				(*runNext)();
				return;
			}
			const QString qTerm = attemptQueue->takeFirst();
			const QString url = QStringLiteral("https://psnine.com/psngame?title=%1")
			                        .arg(QString::fromUtf8(QUrl::toPercentEncoding(qTerm)));
			sendPublicGet(url, QByteArrayLiteral("text/html,application/xhtml+xml"), QByteArrayLiteral("zh-CN,zh;q=0.9,en;q=0.8"),
			              [this, gen, seriesMode, editionHint, preferredPlatform, results, seenIds, targetNorms, runAttempt, runNext](bool ok, int, const QByteArray &raw, const QString &) {
				if (gen != bundle_trophy_gen_)
					return;
				if (ok && !raw.isEmpty()) {
					const QList<PsnineTrophyRow> parsed = parsePsnineTrophyRows(QString::fromUtf8(raw));
					if (seriesMode) {
						QList<QPair<int, PsnineTrophyRow>> scored;
						for (const PsnineTrophyRow &row : parsed) {
							int s = 0;
							if (!editionHint.isEmpty() && matchesPsnineEditionHint(row.title, editionHint))
								s += 120;
							if (row.platform.contains(QLatin1String("PS5"), Qt::CaseInsensitive))
								s += 25;
							else if (row.platform.contains(QLatin1String("PS4"), Qt::CaseInsensitive))
								s += 10;
							scored.append(qMakePair(s, row));
						}
						std::stable_sort(scored.begin(), scored.end(), [](const auto &a, const auto &b) {
							return a.first > b.first;
						});
						for (const auto &entry : scored) {
							const PsnineTrophyRow &row = entry.second;
							if (seenIds->contains(row.npCommunicationId))
								continue;
							seenIds->insert(row.npCommunicationId);
							results->append(row.toVariantMap());
							if (results->size() >= 8)
								break;
						}
						if (!parsed.isEmpty()) {
							(*runNext)();
							return;
						}
					} else {
						PsnineTrophyRow bestRow;
						int bestScore = -10000;
						for (const PsnineTrophyRow &row : parsed) {
							const int s = scorePsnineRowMatch(row, targetNorms, editionHint, preferredPlatform, false, false);
							if (s > bestScore) {
								bestScore = s;
								bestRow = row;
							}
						}
						if (!bestRow.npCommunicationId.isEmpty()) {
							if (!seenIds->contains(bestRow.npCommunicationId)) {
								seenIds->insert(bestRow.npCommunicationId);
								results->append(bestRow.toVariantMap());
							}
							(*runNext)();
							return;
						}
					}
				}
				(*runAttempt)();
			});
		};
		(*runAttempt)();
	};
	(*runNext)();
}

void PsnApiClient::fetchTitleTrophies(const QString &accountId,
                                      const QString &accessToken,
                                      const QString &npCommunicationId,
                                      const QString &npServiceName,
                                      const QString &titleId,
                                      const QString &targetUserId,
                                      const QString &fallbackTitle,
                                      const QString &preferredPlatform)
{
	if (accessToken.isEmpty()) {
		emit titleTrophiesError(accountId, QStringLiteral("缺少游玩历史访问凭证"), true);
		return;
	}

	const quint64 gen = ++detail_gen_;
	const QString userSegment = targetUserId.isEmpty()
	                                ? QStringLiteral("me")
	                                : QString::fromUtf8(QUrl::toPercentEncoding(targetUserId));

	auto tryPsnineFallback = [this, gen, accountId, accessToken, npServiceName, targetUserId, fallbackTitle, preferredPlatform](const QString &primaryErr) {
		if (gen != detail_gen_)
			return;
		if (fallbackTitle.trimmed().isEmpty() || !targetUserId.isEmpty()) {
			emit titleTrophiesError(accountId,
			                        !primaryErr.isEmpty() ? primaryErr : QStringLiteral("未找到该游戏的 PSN 奖杯组"),
			                        false);
			return;
		}

		// Build strict full-title candidate search terms for psnine.com/psngame?title=
		// (Never search broad franchise prefixes before ':' so series games never cross-match)
		QStringList candList;
		auto pushCand = [&candList](QString q) {
			q = q.simplified().trimmed();
			if (!q.isEmpty() && !candList.contains(q))
				candList.append(q);
		};
		const QStringList rawParts = fallbackTitle.split(QLatin1Char('|'), Qt::SkipEmptyParts);
		bool isBundleQuery = false;
		QString editionHint;
		for (const QString &p : rawParts) {
			if (hasPsnineBundleKeyword(p))
				isBundleQuery = true;
			if (editionHint.isEmpty())
				editionHint = detectPsnineEditionHint(p);
			const QString clean = stripPsnineStoreSuffix(p);
			pushCand(clean);
			QString sp = clean;
			sp.replace(QRegularExpression(QStringLiteral("[：:\\-–—·]+")), QStringLiteral(" "));
			pushCand(sp);
		}
		if (candList.isEmpty()) {
			emit titleTrophiesError(accountId, QStringLiteral("未找到该游戏的 PSN 奖杯组"), false);
			return;
		}

		QStringList targetNorms;
		for (const QString &p : rawParts) {
			const QString nk = normPsnineTitleKey(p);
			if (!nk.isEmpty())
				targetNorms.append(nk);
		}

		auto qQueue = QSharedPointer<QStringList>::create(candList);
		auto runNext = QSharedPointer<std::function<void()>>::create();
		*runNext = [this, gen, accountId, accessToken, npServiceName, preferredPlatform, targetNorms, editionHint, isBundleQuery, qQueue, runNext, primaryErr]() {
			if (gen != detail_gen_)
				return;
			if (qQueue->isEmpty()) {
				emit titleTrophiesError(accountId,
				                        !primaryErr.isEmpty() ? primaryErr : QStringLiteral("未精确匹配到该游戏的独立 PSN 奖杯组（若为多游戏合集/三部曲/捆绑包，请切换子游戏或手动搜索奖杯组）"),
				                        false);
				return;
			}
			const QString qTerm = qQueue->takeFirst();
			const bool hasCjkQuery = qTerm.contains(QRegularExpression(QStringLiteral("[\\x{4E00}-\\x{9FFF}]")));
			const QString psnUrl = QStringLiteral("https://psnine.com/psngame?title=%1")
			                           .arg(QString::fromUtf8(QUrl::toPercentEncoding(qTerm)));
			sendPublicGet(psnUrl, QByteArrayLiteral("text/html,application/xhtml+xml"), QByteArrayLiteral("zh-CN,zh;q=0.9,en;q=0.8"),
			              [this, gen, accountId, accessToken, npServiceName, preferredPlatform, targetNorms, editionHint, hasCjkQuery, isBundleQuery, runNext](bool ok, int, const QByteArray &raw, const QString &) {
				if (gen != detail_gen_)
					return;
				if (ok && !raw.isEmpty()) {
					const QList<PsnineTrophyRow> parsed = parsePsnineTrophyRows(QString::fromUtf8(raw));
					PsnineTrophyRow bestRow;
					int bestScore = -10000;
					for (const PsnineTrophyRow &row : parsed) {
						const int s = scorePsnineRowMatch(row, targetNorms, editionHint, preferredPlatform, hasCjkQuery, isBundleQuery);
						if (s > bestScore) {
							bestScore = s;
							bestRow = row;
						}
					}
					if (!bestRow.npCommunicationId.isEmpty()) {
						fetchTitleTrophies(accountId, accessToken, bestRow.npCommunicationId,
						                   !bestRow.npServiceName.isEmpty() ? bestRow.npServiceName : npServiceName,
						                   QString(), QString(), QString(), QString());
						return;
					}
				}
				(*runNext)();
			});
		};
		(*runNext)();
	};

	if (npCommunicationId.isEmpty() && !titleId.isEmpty()) {
		QStringList tidList;
		for (const QString &part : titleId.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
			const QString clean = part.trimmed();
			if (!clean.isEmpty() && !tidList.contains(clean))
				tidList.append(clean);
			if (tidList.size() >= 5)
				break;
		}
		const QString mapUrl = QStringLiteral("https://m.np.playstation.com/api/trophy/v1/users/%1/titles/trophyTitles?npTitleIds=%2")
		                           .arg(userSegment, tidList.join(QLatin1Char(',')));
		sendGetJson(mapUrl, accessToken, [this, gen, accountId, accessToken, npServiceName, targetUserId, tryPsnineFallback](bool ok, int status, const QJsonDocument &doc, const QString &err) {
			if (gen != detail_gen_) return;
			if (status == 401 || (status == 403 && targetUserId.isEmpty())) {
				emit titleTrophiesError(accountId, QStringLiteral("凭证已过期，请重新刷新授权"), true);
				return;
			}
			if (status == 403 && !targetUserId.isEmpty()) {
				emit titleTrophiesError(accountId, QStringLiteral("该好友已设置奖杯隐私限制，无法查看明细"), false);
				return;
			}
			if (ok && doc.isObject()) {
				const QJsonArray titles = doc.object().value("titles").toArray();
				QString resolvedCommId;
				QString resolvedSvc;
				for (const QJsonValue &tv : titles) {
					if (!tv.isObject()) continue;
					const QJsonArray tlist = tv.toObject().value("trophyTitles").toArray();
					for (const QJsonValue &ttv : tlist) {
						if (!ttv.isObject()) continue;
						const QJsonObject firstTt = ttv.toObject();
						const QString cid = firstTt.value("npCommunicationId").toString();
						if (!cid.isEmpty()) {
							resolvedCommId = cid;
							resolvedSvc = firstTt.value("npServiceName").toString();
							break;
						}
					}
					if (!resolvedCommId.isEmpty())
						break;
				}
				if (!resolvedCommId.isEmpty()) {
					fetchTitleTrophies(accountId, accessToken, resolvedCommId, !resolvedSvc.isEmpty() ? resolvedSvc : npServiceName, QString(), targetUserId);
					return;
				}
			}
			tryPsnineFallback(err);
		});
		return;
	}

	if (npCommunicationId.isEmpty()) {
		tryPsnineFallback(QString());
		return;
	}

	const QString svc = !npServiceName.isEmpty() ? npServiceName : QStringLiteral("trophy2");
	const QString svcQuery = QStringLiteral("?npServiceName=%1").arg(QString::fromUtf8(QUrl::toPercentEncoding(svc)));

	struct DetailState {
		quint64 gen = 0;
		QString accountId;
		QString commId;
		int done = 0;
		bool unauthorized = false;
		QString error;
		QJsonArray groupDefs;
		QJsonArray defs;
		QJsonArray earned;
	};

	auto dst = QSharedPointer<DetailState>::create();
	dst->gen = gen;
	dst->accountId = accountId;
	dst->commId = npCommunicationId;

	auto finish = [this, dst]() {
		if (dst->gen != detail_gen_ || dst->done < 3)
			return;
		if (dst->unauthorized) {
			emit titleTrophiesError(dst->accountId, QStringLiteral("凭证已过期，请重新刷新授权"), true);
			return;
		}
		if (dst->defs.isEmpty() && !dst->error.isEmpty()) {
			emit titleTrophiesError(dst->accountId, dst->error, false);
			return;
		}

		// Map earned status by trophyGroupId + "#" + trophyId (or trophyId fallback)
		QHash<QString, QJsonObject> earnedMap;
		QHash<int, QJsonObject> earnedById;
		for (const QJsonValue &v : std::as_const(dst->earned)) {
			if (!v.isObject()) continue;
			const QJsonObject eo = v.toObject();
			const int tid = eo.value("trophyId").toInt(-1);
			const QString gid = eo.value("trophyGroupId").toString(QStringLiteral("default"));
			earnedMap.insert(QStringLiteral("%1#%2").arg(gid).arg(tid), eo);
			if (!earnedById.contains(tid))
				earnedById.insert(tid, eo);
		}

		QVariantList groups;
		for (const QJsonValue &gv : std::as_const(dst->groupDefs)) {
			if (!gv.isObject()) continue;
			const QJsonObject go = gv.toObject();
			QVariantMap gm;
			const QString gid = go.value("trophyGroupId").toString(QStringLiteral("default"));
			QString gname = go.value("trophyGroupName").toString();
			if (gid == QStringLiteral("default") &&
			    (gname.isEmpty() || gname.compare(QStringLiteral("Base Game"), Qt::CaseInsensitive) == 0 ||
			     gname.compare(QStringLiteral("default"), Qt::CaseInsensitive) == 0)) {
				gname = QStringLiteral("本体游戏");
			}
			gm["trophyGroupId"] = gid;
			gm["trophyGroupName"] = gname;
			gm["trophyGroupIconUrl"] = go.value("trophyGroupIconUrl").toString();
			gm["definedTrophies"] = parseTrophyCounts(go.value("definedTrophies").toObject());
			groups.append(gm);
		}

		QVariantList trophies;
		for (const QJsonValue &dv : std::as_const(dst->defs)) {
			if (!dv.isObject()) continue;
			const QJsonObject defObj = dv.toObject();
			const int tid = defObj.value("trophyId").toInt(-1);
			const QString gid = defObj.value("trophyGroupId").toString(QStringLiteral("default"));
			const QString key = QStringLiteral("%1#%2").arg(gid).arg(tid);
			const QJsonObject eo = earnedMap.contains(key) ? earnedMap.value(key) : earnedById.value(tid);

			QString type = defObj.value("trophyType").toString();
			if (type.isEmpty())
				type = eo.value("trophyType").toString();

			const bool isEarned = eo.value("earned").toBool(false);
			const bool isHidden = defObj.value("trophyHidden").toBool(eo.value("trophyHidden").toBool(false));
			const QString earnedAtRaw = eo.value("earnedDateTime").toString();
			const QString earnedRate = eo.value("trophyEarnedRate").toString();
			const int rare = eo.value("trophyRare").toInt(-1);

			QString name = defObj.value("trophyName").toString();
			if (name.isEmpty() && isHidden && !isEarned)
				name = QStringLiteral("隐藏奖杯");
			QString detail = defObj.value("trophyDetail").toString();
			if (detail.isEmpty() && isHidden && !isEarned)
				detail = QStringLiteral("此奖杯为隐藏奖杯，达成条件后解锁。");

			QVariantMap tm;
			tm["trophyId"] = tid;
			tm["trophyGroupId"] = gid;
			tm["trophyType"] = type.toLower();
			tm["trophyTypeLabel"] = trophyTypeLabelCn(type);
			tm["trophyName"] = name;
			tm["trophyDetail"] = detail;
			tm["trophyIconUrl"] = defObj.value("trophyIconUrl").toString();
			tm["trophyHidden"] = isHidden;
			tm["earned"] = isEarned;
			tm["earnedDateTime"] = earnedAtRaw;
			tm["earnedDateText"] = isEarned ? formatIsoDateTimeLocal(earnedAtRaw) : QString();
			tm["trophyEarnedRate"] = earnedRate;
			tm["trophyRare"] = rare;
			tm["rarityLabel"] = rarityLabelCn(rare);
			trophies.append(tm);
		}

		emit titleTrophiesReady(dst->accountId, dst->commId, groups, trophies);
	};

	const QString groupsUrl = QStringLiteral("https://m.np.playstation.com/api/trophy/v1/npCommunicationIds/%1/trophyGroups%2")
	                              .arg(npCommunicationId, svcQuery);
	const QString defsUrl = QStringLiteral("https://m.np.playstation.com/api/trophy/v1/npCommunicationIds/%1/trophyGroups/all/trophies%2")
	                            .arg(npCommunicationId, svcQuery);
	const QString earnedUrl = QStringLiteral("https://m.np.playstation.com/api/trophy/v1/users/%1/npCommunicationIds/%2/trophyGroups/all/trophies%3")
	                              .arg(userSegment, npCommunicationId, svcQuery);

	sendGetJson(groupsUrl, accessToken, [dst, finish](bool ok, int status, const QJsonDocument &doc, const QString &) {
		if (status == 401 || status == 403) dst->unauthorized = true;
		if (ok && doc.isObject())
			dst->groupDefs = doc.object().value("trophyGroups").toArray();
		dst->done++;
		finish();
	});

	sendGetJson(defsUrl, accessToken, [dst, finish](bool ok, int status, const QJsonDocument &doc, const QString &err) {
		if (status == 401 || status == 403) dst->unauthorized = true;
		if (ok && doc.isObject())
			dst->defs = doc.object().value("trophies").toArray();
		else if (!err.isEmpty() && dst->error.isEmpty())
			dst->error = err;
		dst->done++;
		finish();
	});

	sendGetJson(earnedUrl, accessToken, [dst, finish, targetUserId](bool ok, int status, const QJsonDocument &doc, const QString &err) {
		if (status == 401 || (status == 403 && targetUserId.isEmpty()))
			dst->unauthorized = true;
		else if (status == 403 && !targetUserId.isEmpty())
			dst->error = QStringLiteral("该好友已设置奖杯隐私限制，无法查看明细");
		if (ok && doc.isObject())
			dst->earned = doc.object().value("trophies").toArray();
		else if (status != 404 && !err.isEmpty() && dst->error.isEmpty())
			dst->error = err;
		dst->done++;
		finish();
	});
}

void PsnApiClient::invalidateFriendsRequests()
{
	++friends_gen_;
}

void PsnApiClient::fetchFriendsAndPresences(const QString &accountId, const QString &accessToken)
{
	if (accessToken.isEmpty()) {
		emit friendsError(accountId, QStringLiteral("缺少好友状态访问凭证"), true);
		return;
	}

	const quint64 gen = ++friends_gen_;
	constexpr int kFriendsPageLimit = 500;
	constexpr int kMaxFriendsSafetyCap = 5000;

	struct FriendListPagesState {
		quint64 gen = 0;
		QString accountId;
		QStringList friendIds;
		QSet<QString> seenIds;
	};
	auto lp = QSharedPointer<FriendListPagesState>::create();
	lp->gen = gen;
	lp->accountId = accountId;

	auto startEnrichBatches = [this, gen, accountId, accessToken](const QStringList &friendIds) {
		if (gen != friends_gen_)
			return;
		if (friendIds.isEmpty()) {
			emit friendsReady(accountId, QVariantList(), 0);
			return;
		}

		struct FriendsState {
			quint64 gen = 0;
			QString accountId;
			QStringList friendIds;
			int pendingBatches = 0;
			bool unauthorized = false;
			QHash<QString, QJsonObject> profilesById;
			QHash<QString, QJsonObject> presencesById;
		};

		auto fst = QSharedPointer<FriendsState>::create();
		fst->gen = gen;
		fst->accountId = accountId;
		fst->friendIds = friendIds;

		auto finalize = [this, fst, accessToken]() {
			if (fst->gen != friends_gen_ || fst->pendingBatches > 0)
				return;
			if (fst->unauthorized) {
				emit friendsError(fst->accountId, QStringLiteral("好友状态凭证已过期或权限不足"), true);
				return;
			}

			struct EnrichState {
				quint64 gen = 0;
				QString accountId;
				QList<QVariantMap> entries;
				int onlineCount = 0;
				int pending = 0;
				bool emitted = false;
				QHash<QString, QString> titleIcons;
			};

			auto est = QSharedPointer<EnrichState>::create();
			est->gen = fst->gen;
			est->accountId = fst->accountId;
			est->entries.reserve(fst->friendIds.size());

			QStringList missingIconTitleIds;
			QList<int> inGameIndices;

			for (const QString &fid : std::as_const(fst->friendIds)) {
				const QJsonObject prof = fst->profilesById.value(fid);
				const QJsonObject pres = fst->presencesById.value(fid);

				const QString onlineId = prof.value("onlineId").toString();
				const QString avatarUrl = extractBestAvatar(prof);
				const bool isPlus = prof.value("isPlus").toBool(false);

				const QString avail = pres.value("availability").toString();
				const QJsonObject ppi = pres.value("primaryPlatformInfo").toObject();
				QString onlineStatus = ppi.value("onlineStatus").toString().toLower();
				if (onlineStatus.isEmpty() && !avail.isEmpty())
					onlineStatus = (avail == QStringLiteral("availableToPlay")) ? QStringLiteral("online") : QStringLiteral("offline");
				const bool isOnline = (onlineStatus == QStringLiteral("online") || avail == QStringLiteral("availableToPlay"));
				if (isOnline)
					est->onlineCount++;

				const QString platformRaw = ppi.value("platform").toString();
				const QString lastOnlineRaw = ppi.value("lastOnlineDate").toString();

				QString playingGame;
				QString gameTitleId;
				QString gameIconUrl;
				QString gameStatus;
				QString gameFormat;
				const QJsonArray titles = pres.value("gameTitleInfoList").toArray();
				if (!titles.isEmpty() && titles.first().isObject()) {
					const QJsonObject g = titles.first().toObject();
					playingGame = g.value("titleName").toString();
					gameTitleId = g.value("npTitleId").toString();
					gameStatus = g.value("gameStatus").toString();
					gameFormat = g.value("format").toString();
					gameIconUrl = g.value("npTitleIconUrl").toString();
					if (gameIconUrl.isEmpty())
						gameIconUrl = g.value("conceptIconUrl").toString();
					if (gameIconUrl.isEmpty())
						gameIconUrl = g.value("titleIconUrl").toString();
				}

				if (!gameTitleId.isEmpty() && gameIconUrl.isEmpty() && !missingIconTitleIds.contains(gameTitleId))
					missingIconTitleIds.append(gameTitleId);

				const QString plat = platformBadgeLabel(!gameFormat.isEmpty() ? gameFormat : platformRaw);

				QVariantMap item;
				item["accountId"] = fid;
				item["onlineId"] = !onlineId.isEmpty() ? onlineId : QStringLiteral("PSN-%1").arg(fid.right(6));
				item["avatarUrl"] = avatarUrl;
				item["isPlus"] = isPlus;
				item["isOnline"] = isOnline;
				item["onlineStatus"] = onlineStatus;
				item["platform"] = plat;
				item["playingGame"] = playingGame;
				item["gameTitleId"] = gameTitleId;
				item["gameIconUrl"] = gameIconUrl;
				item["gameStatus"] = gameStatus;
				item["lastOnlineRaw"] = lastOnlineRaw;
				item["lastOnlineText"] = formatIsoDateTimeLocal(lastOnlineRaw);
				item["hasSession"] = false;
				item["canJoin"] = false;
				item["sessionFull"] = false;
				item["sessionPlayers"] = 0;
				item["sessionMaxPlayers"] = 0;

				const int idx = est->entries.size();
				est->entries.append(item);
				if (isOnline && !playingGame.isEmpty() && inGameIndices.size() < 24)
					inGameIndices.append(idx);
			}

			auto finishPhase2 = [this, est]() {
				if (est->emitted || est->gen != friends_gen_ || est->pending > 0)
					return;
				est->emitted = true;

				for (QVariantMap &m : est->entries) {
					if (m.value("gameIconUrl").toString().isEmpty()) {
						const QString tid = m.value("gameTitleId").toString();
						if (!tid.isEmpty() && est->titleIcons.contains(tid))
							m["gameIconUrl"] = est->titleIcons.value(tid);
					}
				}

				std::sort(est->entries.begin(), est->entries.end(), [](const QVariantMap &a, const QVariantMap &b) {
					const bool aJoin = a.value("canJoin").toBool();
					const bool bJoin = b.value("canJoin").toBool();
					if (aJoin != bJoin)
						return aJoin;
					const bool aOn = a.value("isOnline").toBool();
					const bool bOn = b.value("isOnline").toBool();
					if (aOn != bOn)
						return aOn;
					const bool aPlaying = !a.value("playingGame").toString().isEmpty();
					const bool bPlaying = !b.value("playingGame").toString().isEmpty();
					if (aPlaying != bPlaying)
						return aPlaying;
					if (!aOn && !bOn) {
						const QString al = a.value("lastOnlineRaw").toString();
						const QString bl = b.value("lastOnlineRaw").toString();
						if (al != bl)
							return al > bl;
					}
					return a.value("onlineId").toString().toLower() < b.value("onlineId").toString().toLower();
				});

				QVariantList out;
				out.reserve(est->entries.size());
				for (const QVariantMap &m : std::as_const(est->entries))
					out.append(m);
				emit friendsReady(est->accountId, out, est->onlineCount);
			};

			// 1. Batch resolve missing game icons via Catalog v2 concepts endpoint (HK -> US fallback)
			auto ingestConceptsDoc = [](const QJsonDocument &cDoc, const QStringList &tBatch, QHash<QString, QString> &titleIcons) {
				auto ingestConcept = [&titleIcons](const QJsonObject &cObj, const QString &explicitTid) {
					const QString icon = extractConceptIconUrl(cObj);
					if (icon.isEmpty())
						return;
					if (!explicitTid.isEmpty() && !titleIcons.contains(explicitTid))
						titleIcons.insert(explicitTid, icon);
					const QJsonArray tids = cObj.value("titleIds").toArray();
					for (const QJsonValue &tv : tids) {
						const QString tStr = tv.toString();
						if (!tStr.isEmpty() && !titleIcons.contains(tStr))
							titleIcons.insert(tStr, icon);
					}
				};
				if (cDoc.isArray()) {
					const QJsonArray arr = cDoc.array();
					for (int k = 0; k < arr.size(); ++k) {
						if (arr[k].isObject())
							ingestConcept(arr[k].toObject(), k < tBatch.size() ? tBatch.at(k) : QString());
					}
				} else if (cDoc.isObject()) {
					const QJsonObject root = cDoc.object();
					const QJsonArray arr = root.value("concepts").toArray();
					for (const QJsonValue &v : arr) {
						if (v.isObject())
							ingestConcept(v.toObject(), QString());
					}
					const QJsonObject conceptsMap = root.value("concepts").toObject();
					const QJsonObject tidMap = root.value("titleIdsMap").toObject();
					for (auto it = tidMap.constBegin(); it != tidMap.constEnd(); ++it) {
						const QString cid = it.value().toString();
						if (!cid.isEmpty() && conceptsMap.value(cid).isObject())
							ingestConcept(conceptsMap.value(cid).toObject(), it.key());
					}
					for (const QString &tid : tBatch) {
						if (root.value(tid).isObject())
							ingestConcept(root.value(tid).toObject(), tid);
					}
				}
			};

			for (int cStart = 0; cStart < missingIconTitleIds.size(); cStart += 15) {
				const QStringList tBatch = missingIconTitleIds.mid(cStart, 15);
				const QString conceptUrl = QStringLiteral(
				    "https://m.np.playstation.com/api/catalog/v2/titles/%1/concepts?age=99&country=HK&language=zh-Hans")
				                               .arg(QString::fromLatin1(QUrl::toPercentEncoding(tBatch.join(','))));
				est->pending++;
				sendGetJson(conceptUrl, accessToken, [this, est, tBatch, accessToken, ingestConceptsDoc, finishPhase2](bool cOk, int, const QJsonDocument &cDoc, const QString &) {
					if (est->gen != friends_gen_)
						return;
					if (cOk)
						ingestConceptsDoc(cDoc, tBatch, est->titleIcons);

					QStringList stillMissing;
					for (const QString &tid : tBatch) {
						if (!est->titleIcons.contains(tid))
							stillMissing.append(tid);
					}
					if (!stillMissing.isEmpty()) {
						const QString usUrl = QStringLiteral(
						    "https://m.np.playstation.com/api/catalog/v2/titles/%1/concepts?age=99&country=US&language=en")
						                          .arg(QString::fromLatin1(QUrl::toPercentEncoding(stillMissing.join(','))));
						sendGetJson(usUrl, accessToken, [this, est, stillMissing, ingestConceptsDoc, finishPhase2](bool uOk, int, const QJsonDocument &uDoc, const QString &) {
							if (est->gen != friends_gen_)
								return;
							if (uOk)
								ingestConceptsDoc(uDoc, stillMissing, est->titleIcons);
							est->pending--;
							finishPhase2();
						});
						return;
					}
					est->pending--;
					finishPhase2();
				});
			}

			// 2. Check active multiplayer Player Sessions for online in-game friends
			for (int idx : inGameIndices) {
				const QString fid = est->entries.at(idx).value("accountId").toString();
				const QString targetTitleId = est->entries.at(idx).value("gameTitleId").toString();
				const QString sessionsUrl = QStringLiteral("https://m.np.playstation.com/api/sessionManager/v1/users/%1/playerSessions").arg(fid);

				est->pending++;
				sendGetJson(sessionsUrl, accessToken, [this, est, idx, targetTitleId, accessToken, finishPhase2](bool sOk, int, const QJsonDocument &sDoc, const QString &) {
					if (est->gen != friends_gen_)
						return;
					QString pickedSessionId;
					if (sOk && sDoc.isObject()) {
						const QJsonArray sessions = sDoc.object().value("playerSessions").toArray();
						for (const QJsonValue &sv : sessions) {
							if (!sv.isObject())
								continue;
							const QJsonObject so = sv.toObject();
							const QString sid = so.value("sessionId").toString();
							if (sid.isEmpty())
								continue;
							if (pickedSessionId.isEmpty())
								pickedSessionId = sid;
							const QJsonArray rel = so.value("relatedCreatorNpTitleIds").toArray();
							for (const QJsonValue &rv : rel) {
								if (!targetTitleId.isEmpty() && rv.toString() == targetTitleId) {
									pickedSessionId = sid;
									break;
								}
							}
						}
					}

					if (pickedSessionId.isEmpty()) {
						est->pending--;
						finishPhase2();
						return;
					}

					const QString detailUrl = QStringLiteral(
					    "https://m.np.playstation.com/api/sessionManager/v1/playerSessions/%1"
					    "?fields=sessionId,createdTimestamp,maxPlayers,member(players),member(nonPsnPlayers),member(spectators),"
					    "supportedPlatforms,sessionName,leader,joinableUserType,invitableUserType,tokenizedPlayerGameIntent,tokenizedSpectatorGameIntent")
					                              .arg(pickedSessionId);
					sendGetJson(detailUrl, accessToken, [this, est, idx, pickedSessionId, finishPhase2](bool dOk, int, const QJsonDocument &dDoc, const QString &) {
						if (est->gen != friends_gen_)
							return;
						if (dOk && dDoc.isObject()) {
							QJsonObject root = dDoc.object();
							if (root.value("playerSessions").isArray() && !root.value("playerSessions").toArray().isEmpty())
								root = root.value("playerSessions").toArray().first().toObject();

							const QJsonObject member = root.value("member").toObject();
							const int psnPlayers = member.value("players").toArray().size();
							const int nonPsnPlayers = member.value("nonPsnPlayers").toArray().size();
							const int playersCount = psnPlayers + nonPsnPlayers;
							const int maxPlayers = root.value("maxPlayers").toInt();
							const QString joinableType = root.value("joinableUserType").toString();
							const QString sessionName = root.value("sessionName").toString();
							const QJsonValue intentVal = root.value("tokenizedPlayerGameIntent");
							const bool hasIntent = !intentVal.isNull() && !intentVal.isUndefined()
							                       && ((intentVal.isString() && !intentVal.toString().isEmpty())
							                           || (intentVal.isObject() && !intentVal.toObject().isEmpty()));
							const bool isFull = (maxPlayers > 0 && playersCount >= maxPlayers);

							QVariantMap &entry = est->entries[idx];
							entry["hasSession"] = true;
							entry["sessionId"] = pickedSessionId;
							entry["sessionName"] = sessionName;
							entry["sessionPlayers"] = playersCount;
							entry["sessionMaxPlayers"] = maxPlayers;
							entry["joinableUserType"] = joinableType;
							entry["sessionFull"] = isFull;
							entry["gameIntent"] = intentVal.toVariant();
							entry["canJoin"] = (hasIntent && !isFull);
						}
						est->pending--;
						finishPhase2();
					});
				});
			}

			finishPhase2();
		};

		// Batch queries in chunks of 50
		for (int i = 0; i < friendIds.size(); i += 50) {
			const QStringList batch = friendIds.mid(i, 50);
			const QString csv = batch.join(',');

			const QString profBatchUrl = QStringLiteral("https://m.np.playstation.com/api/userProfile/v1/internal/users/profiles?accountIds=%1").arg(csv);
			const QString presBatchUrl = QStringLiteral("https://m.np.playstation.com/api/userProfile/v1/internal/users/basicPresences?accountIds=%1&type=primary").arg(csv);

			fst->pendingBatches += 2;

			sendGetJson(profBatchUrl, accessToken, [this, fst, batch, finalize](bool bOk, int bStatus, const QJsonDocument &bDoc, const QString &) {
				if (fst->gen != friends_gen_) return;
				if (bStatus == 401 || bStatus == 403)
					fst->unauthorized = true;
				else if (bOk && bDoc.isObject()) {
					const QJsonArray profs = bDoc.object().value("profiles").toArray();
					for (int k = 0; k < profs.size(); ++k) {
						if (!profs[k].isObject()) continue;
						const QJsonObject po = profs[k].toObject();
						QString pid = po.value("accountId").toString();
						if (pid.isEmpty() && k < batch.size())
							pid = batch.at(k);
						if (!pid.isEmpty())
							fst->profilesById.insert(pid, po);
					}
				}
				fst->pendingBatches--;
				finalize();
			});

			sendGetJson(presBatchUrl, accessToken, [this, fst, batch, finalize](bool bOk, int bStatus, const QJsonDocument &bDoc, const QString &) {
				if (fst->gen != friends_gen_) return;
				if (bStatus == 401 || bStatus == 403)
					fst->unauthorized = true;
				else if (bOk && bDoc.isObject()) {
					const QJsonArray pres = bDoc.object().value("basicPresences").toArray();
					for (int k = 0; k < pres.size(); ++k) {
						if (!pres[k].isObject()) continue;
						const QJsonObject pr = pres[k].toObject();
						QString pid = pr.value("accountId").toString();
						if (pid.isEmpty() && k < batch.size())
							pid = batch.at(k);
						if (!pid.isEmpty())
							fst->presencesById.insert(pid, pr);
					}
				}
				fst->pendingBatches--;
				finalize();
			});
		}
	};

	auto fetchPage = QSharedPointer<std::function<void(int)>>::create();
	*fetchPage = [this, lp, accessToken, kFriendsPageLimit, kMaxFriendsSafetyCap, startEnrichBatches, fetchPage](int offset) {
		if (lp->gen != friends_gen_)
			return;
		const QString friendsUrl = QStringLiteral("https://m.np.playstation.com/api/userProfile/v1/internal/users/me/friends?limit=%1&offset=%2")
		                               .arg(kFriendsPageLimit)
		                               .arg(offset);
		sendGetJson(friendsUrl, accessToken, [this, lp, offset, kFriendsPageLimit, kMaxFriendsSafetyCap, startEnrichBatches, fetchPage](bool ok, int status, const QJsonDocument &doc, const QString &err) {
			if (lp->gen != friends_gen_)
				return;
			if (status == 401 || status == 403) {
				emit friendsError(lp->accountId, QStringLiteral("好友读取凭证已过期或权限不足"), true);
				return;
			}
			if (!ok || !doc.isObject()) {
				if (lp->friendIds.isEmpty())
					emit friendsError(lp->accountId, !err.isEmpty() ? err : QStringLiteral("获取好友列表失败"), false);
				else
					startEnrichBatches(lp->friendIds);
				return;
			}
			const QJsonObject root = doc.object();
			const QJsonArray arr = root.value("friends").toArray();
			int addedThisPage = 0;
			for (const QJsonValue &v : arr) {
				QString fid;
				if (v.isString())
					fid = v.toString().trimmed();
				else if (v.isObject())
					fid = v.toObject().value("accountId").toString().trimmed();
				if (!fid.isEmpty() && !lp->seenIds.contains(fid)) {
					lp->seenIds.insert(fid);
					lp->friendIds.append(fid);
					addedThisPage++;
				}
			}
			const int nextOffset = root.value("nextOffset").toInt(-1);
			const int totalItemCount = root.value("totalItemCount").toInt(-1);
			const int fallbackNext = offset + arr.size();
			const int targetNext = (nextOffset > offset) ? nextOffset : fallbackNext;
			const bool hasMore = addedThisPage > 0
			                     && lp->friendIds.size() < kMaxFriendsSafetyCap
			                     && ((nextOffset > offset)
			                         || (arr.size() >= kFriendsPageLimit && (totalItemCount < 0 || fallbackNext < totalItemCount)));
			if (hasMore)
				(*fetchPage)(targetNext);
			else
				startEnrichBatches(lp->friendIds);
		});
	};
	(*fetchPage)(0);
}

void PsnApiClient::invalidateFriendProfileRequests()
{
	++friend_profile_gen_;
}

void PsnApiClient::fetchFriendProfileAndTrophies(const QString &accountId,
                                                 const QString &accessToken,
                                                 const QString &friendAccountId)
{
	if (accessToken.isEmpty()) {
		emit friendProfileError(accountId, friendAccountId, QStringLiteral("缺少游玩历史/好友访问凭证"), true);
		return;
	}
	if (friendAccountId.isEmpty()) {
		emit friendProfileError(accountId, friendAccountId, QStringLiteral("缺少好友账号 ID"), false);
		return;
	}

	const quint64 gen = ++friend_profile_gen_;
	const QString encodedFriend = QString::fromUtf8(QUrl::toPercentEncoding(friendAccountId));

	struct State {
		quint64 gen = 0;
		QString accountId;
		QString friendAccountId;
		int done = 0;
		bool unauthorized = false;
		bool trophiesPrivate = false;
		QString error;
		bool finalized = false;

		QJsonObject profileObj;
		QJsonObject presenceObj;
		QVariantMap trophySummary;
		QVariantList games;
	};

	auto st = QSharedPointer<State>::create();
	st->gen = gen;
	st->accountId = accountId;
	st->friendAccountId = friendAccountId;

	auto finish = [this, st]() {
		if (st->finalized || st->gen != friend_profile_gen_)
			return;
		if (st->done < 3)
			return;
		st->finalized = true;

		if (st->unauthorized) {
			emit friendProfileError(st->accountId, st->friendAccountId, QStringLiteral("凭证已过期，请重新刷新授权"), true);
			return;
		}
		if (st->profileObj.isEmpty() && st->presenceObj.isEmpty() && st->trophySummary.isEmpty()
		        && st->games.isEmpty() && !st->error.isEmpty()) {
			emit friendProfileError(st->accountId, st->friendAccountId, st->error, false);
			return;
		}

		QVariantMap profile;
		profile["accountId"] = st->friendAccountId;
		const QString onlineId = st->profileObj.value("onlineId").toString();
		if (!onlineId.isEmpty())
			profile["onlineId"] = onlineId;
		const QString avatarUrl = extractBestAvatar(st->profileObj);
		if (!avatarUrl.isEmpty())
			profile["avatarUrl"] = avatarUrl;
		profile["aboutMe"] = st->profileObj.value("aboutMe").toString().trimmed();
		profile["isPlus"] = st->profileObj.value("isPlus").toBool(false);
		profile["isOfficiallyVerified"] = st->profileObj.value("isOfficiallyVerified").toBool(false);

		const QJsonObject pd = st->profileObj.value("personalDetail").toObject();
		const QString firstName = pd.value("firstName").toString().trimmed();
		const QString middleName = pd.value("middleName").toString().trimmed();
		const QString lastName = pd.value("lastName").toString().trimmed();
		QStringList nameParts;
		if (!firstName.isEmpty()) nameParts.append(firstName);
		if (!middleName.isEmpty()) nameParts.append(middleName);
		if (!lastName.isEmpty()) nameParts.append(lastName);
		profile["realName"] = nameParts.join(' ');

		QStringList langs;
		const QJsonArray langArr = st->profileObj.value("languages").toArray();
		for (const QJsonValue &lv : langArr) {
			const QString ls = lv.toString().trimmed();
			if (!ls.isEmpty())
				langs.append(ls);
		}
		profile["languagesText"] = langs.join(QStringLiteral(", "));

		const QString avail = st->presenceObj.value("availability").toString();
		const QJsonObject ppi = st->presenceObj.value("primaryPlatformInfo").toObject();
		QString onlineStatus = ppi.value("onlineStatus").toString().toLower();
		if (onlineStatus.isEmpty() && !avail.isEmpty())
			onlineStatus = (avail == QStringLiteral("availableToPlay")) ? QStringLiteral("online") : QStringLiteral("offline");
		const bool isOnline = (onlineStatus == QStringLiteral("online") || avail == QStringLiteral("availableToPlay"));
		profile["isOnline"] = isOnline;
		profile["onlineStatus"] = onlineStatus;

		const QString platformRaw = ppi.value("platform").toString();
		const QString lastOnlineRaw = ppi.value("lastOnlineDate").toString();
		profile["lastOnlineRaw"] = lastOnlineRaw;
		profile["lastOnlineText"] = formatIsoDateTimeLocal(lastOnlineRaw);

		QString playingGame;
		QString gameTitleId;
		QString gameIconUrl;
		QString gameStatus;
		QString gameFormat;
		const QJsonArray titles = st->presenceObj.value("gameTitleInfoList").toArray();
		if (!titles.isEmpty() && titles.first().isObject()) {
			const QJsonObject g = titles.first().toObject();
			playingGame = g.value("titleName").toString();
			gameTitleId = g.value("npTitleId").toString();
			gameStatus = g.value("gameStatus").toString();
			gameFormat = g.value("format").toString();
			gameIconUrl = g.value("npTitleIconUrl").toString();
			if (gameIconUrl.isEmpty())
				gameIconUrl = g.value("conceptIconUrl").toString();
			if (gameIconUrl.isEmpty())
				gameIconUrl = g.value("titleIconUrl").toString();
		}
		profile["platform"] = platformBadgeLabel(!gameFormat.isEmpty() ? gameFormat : platformRaw);
		profile["playingGame"] = playingGame;
		profile["gameTitleId"] = gameTitleId;
		profile["gameIconUrl"] = gameIconUrl;
		profile["gameStatus"] = gameStatus;

		emit friendProfileReady(st->accountId, st->friendAccountId, profile, st->trophySummary, st->games, st->trophiesPrivate);
	};

	const QString profUrl = QStringLiteral("https://m.np.playstation.com/api/userProfile/v1/internal/users/%1/profiles").arg(encodedFriend);
	const QString presUrl = QStringLiteral("https://m.np.playstation.com/api/userProfile/v1/internal/users/%1/basicPresences?type=primary").arg(encodedFriend);

	sendGetJson(profUrl, accessToken, [this, st, finish](bool ok, int status, const QJsonDocument &doc, const QString &err) {
		if (st->gen != friend_profile_gen_) return;
		if (status == 401)
			st->unauthorized = true;
		else if (ok && doc.isObject())
			st->profileObj = doc.object();
		else if (!err.isEmpty() && st->error.isEmpty())
			st->error = err;
		st->done++;
		finish();
	});

	sendGetJson(presUrl, accessToken, [this, st, finish](bool ok, int status, const QJsonDocument &doc, const QString &) {
		if (st->gen != friend_profile_gen_) return;
		if (status == 401)
			st->unauthorized = true;
		else if (ok && doc.isObject()) {
			const QJsonObject rootObj = doc.object();
			const QJsonObject bp = rootObj.value("basicPresence").toObject();
			st->presenceObj = !bp.isEmpty() ? bp : rootObj;
		}
		st->done++;
		finish();
	});

	fetchAccountGamesAndTrophies(friendAccountId,
	                             accessToken,
	                             true,
	                             [this, gen]() { return gen == friend_profile_gen_; },
	                             [st, finish](const AccountGamesTrophiesResult &res) {
		if (res.unauthorized)
			st->unauthorized = true;
		st->trophiesPrivate = res.trophiesPrivate;
		st->trophySummary = res.trophySummary;
		st->games = res.games;
		if (!res.fatalError.isEmpty() && st->error.isEmpty())
			st->error = res.fatalError;
		st->done++;
		finish();
	});
}

void PsnApiClient::fetchCanClients(const QString &accountId, const QString &accessToken)
{
	if (accessToken.isEmpty())
		return;
	const QString url = QStringLiteral("https://m.np.playstation.com/api/cloudAssistedNavigation/v2/users/me/clients");
	sendGetJsonWithHeaders(url, accessToken, buildCanHeaders(), [this, accountId](bool ok, int, const QJsonDocument &doc, const QString &) {
		if (!ok || !doc.isObject())
			return;
		QVariantList out;
		const QJsonArray arr = doc.object().value("clients").toArray();
		for (const QJsonValue &v : arr) {
			if (!v.isObject())
				continue;
			const QJsonObject c = v.toObject();
			const QString duid = c.value("duid").toString();
			if (duid.isEmpty())
				continue;
			const QJsonObject dev = c.value("device").toObject();
			const QString devType = dev.value("deviceType").toString();
			const QString plat = platformBadgeLabel(!devType.isEmpty() ? devType : dev.value("platform").toString());
			QString devName = dev.value("name").toString();
			if (devName.isEmpty())
				devName = dev.value("deviceName").toString();
			if (devName.isEmpty())
				devName = plat;

			QStringList installedTitleIds;
			const QJsonArray titles = c.value("systemData").toObject().value("installedTitles").toObject().value("titles").toArray();
			for (const QJsonValue &tv : titles) {
				if (tv.isObject()) {
					const QString tid = tv.toObject().value("titleId").toString();
					if (!tid.isEmpty())
						installedTitleIds.append(tid);
				} else if (tv.isString()) {
					installedTitleIds.append(tv.toString());
				}
			}

			QVariantMap m;
			m["duid"] = duid;
			m["platform"] = plat;
			m["deviceType"] = devType;
			m["deviceName"] = devName;
			m["updatedDateTime"] = c.value("updatedDateTime").toString();
			m["installedTitleIds"] = installedTitleIds;
			out.append(m);
		}
		emit canClientsReady(accountId, out);
	});
}

void PsnApiClient::sendJoinGameCommand(const QString &accountId,
                                       const QString &accessToken,
                                       const QString &duid,
                                       const QVariant &gameIntent,
                                       const QString &friendName,
                                       const QString &playingGame,
                                       bool autoStream)
{
	if (accessToken.isEmpty()) {
		emit joinGameCommandFinished(accountId, friendName, playingGame, false, QStringLiteral("缺少有效 PSN 访问令牌"), autoStream, duid);
		return;
	}
	if (duid.isEmpty()) {
		emit joinGameCommandFinished(accountId, friendName, playingGame, false, QStringLiteral("未找到可用的绑定主机 DUID（请确认已在 PS5 登录并开启远程功能）"), autoStream, duid);
		return;
	}

	QJsonObject params;
	params["gameIntent"] = QJsonValue::fromVariant(gameIntent);

	QJsonObject detail;
	detail["duid"] = duid;
	detail["commandType"] = QStringLiteral("sendGameIntent");
	detail["parameters"] = params;

	QJsonObject root;
	root["commandDetail"] = detail;

	const QByteArray body = QJsonDocument(root).toJson(QJsonDocument::Compact);
	const QString url = QStringLiteral("https://m.np.playstation.com/api/cloudAssistedNavigation/v2/users/me/commands");

	sendPostJsonWithHeaders(url, accessToken, body, buildCanHeaders(), [this, accountId, friendName, playingGame, autoStream, duid](bool ok, int status, const QJsonDocument &doc, const QString &err) {
		if (ok) {
			emit joinGameCommandFinished(accountId, friendName, playingGame, true, QString(), autoStream, duid);
			return;
		}
		QString msg = err;
		if (status == 401 || status == 403)
			msg = QStringLiteral("权限受限或凭证不支持远程指令（HTTP %1）%2").arg(status).arg(err.isEmpty() ? QString() : QStringLiteral("：") + err);
		else if (doc.isObject() && !doc.object().value("error").toObject().value("code").toString().isEmpty())
			msg = QStringLiteral("%1 (%2)").arg(err, doc.object().value("error").toObject().value("code").toString());
		emit joinGameCommandFinished(accountId, friendName, playingGame, false, !msg.isEmpty() ? msg : QStringLiteral("发送加入指令失败（HTTP %1）").arg(status), autoStream, duid);
	});
}

namespace {

struct StoreLocaleInfo {
	QString region;
	QString label;
	QString sonyLocale;
	QString acceptLang;
	QString currencyPrefix;
};

StoreLocaleInfo resolveStoreLocale(const QString &regionRaw)
{
	const QString r = regionRaw.trimmed().toUpper();
	if (r == QLatin1String("TW"))
		return { QStringLiteral("TW"), QStringLiteral("台湾地区 (TW)"), QStringLiteral("zh-hant-tw"), QStringLiteral("zh-TW,zh;q=0.9,en;q=0.8"), QStringLiteral("NT$") };
	if (r == QLatin1String("US"))
		return { QStringLiteral("US"), QStringLiteral("美国 (US)"), QStringLiteral("en-us"), QStringLiteral("en-US,en;q=0.9"), QStringLiteral("$") };
	if (r == QLatin1String("JP"))
		return { QStringLiteral("JP"), QStringLiteral("日本 (JP)"), QStringLiteral("ja-jp"), QStringLiteral("ja-JP,ja;q=0.9,en;q=0.8"), QStringLiteral("¥") };
	if (r == QLatin1String("GB"))
		return { QStringLiteral("GB"), QStringLiteral("英国 (GB)"), QStringLiteral("en-gb"), QStringLiteral("en-GB,en;q=0.9"), QStringLiteral("£") };
	return { QStringLiteral("HK"), QStringLiteral("香港特别行政区 (HK)"), QStringLiteral("zh-hans-hk"), QStringLiteral("zh-CN,zh-Hans;q=0.9,zh;q=0.8,en;q=0.7"), QStringLiteral("HK$") };
}

QString extractBalancedJsonSpan(const QString &text, int openPos, QChar openCh, QChar closeCh)
{
	if (openPos < 0 || openPos >= text.size() || text.at(openPos) != openCh)
		return {};
	int depth = 0;
	bool inString = false;
	bool escaped = false;
	const int maxScan = qMin(text.size(), openPos + 65536);
	for (int i = openPos; i < maxScan; ++i) {
		const QChar c = text.at(i);
		if (escaped) {
			escaped = false;
			continue;
		}
		if (inString) {
			if (c == QLatin1Char('\\'))
				escaped = true;
			else if (c == QLatin1Char('"'))
				inString = false;
			continue;
		}
		if (c == QLatin1Char('"')) {
			inString = true;
		} else if (c == openCh) {
			depth++;
		} else if (c == closeCh) {
			depth--;
			if (depth == 0)
				return text.mid(openPos, i - openPos + 1);
		}
	}
	return {};
}

QString stripStoreHtmlDescription(QString html)
{
	html.replace(QRegularExpression(QStringLiteral("<br\\s*/?>"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("\n"));
	html.replace(QRegularExpression(QStringLiteral("</p>|</div>|</li>"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("\n"));
	html.replace(QRegularExpression(QStringLiteral("<[^>]+>")), QString());
	html.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
	html.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
	html.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
	html.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
	html.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
	html.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
	html.replace(QRegularExpression(QStringLiteral("\\n{3,}")), QStringLiteral("\n\n"));
	return html.trimmed();
}

QString translateClassification(const QString &raw)
{
	const QString u = raw.trimmed().toUpper();
	if (u == QLatin1String("FULL_GAME"))
		return QStringLiteral("完整游戏");
	if (u == QLatin1String("GAME_BUNDLE") || u == QLatin1String("BUNDLE"))
		return QStringLiteral("游戏同捆包");
	if (u == QLatin1String("PREMIUM_EDITION") || u == QLatin1String("EDITION"))
		return QStringLiteral("特别版 / 豪华版");
	if (u == QLatin1String("ADD_ON") || u == QLatin1String("ADD_ON_PACK"))
		return QStringLiteral("追加内容 (DLC)");
	if (u == QLatin1String("DEMO"))
		return QStringLiteral("试玩版");
	if (u == QLatin1String("VIRTUAL_CURRENCY"))
		return QStringLiteral("游戏货币");
	return raw;
}

QString formatDiscountEndInfo(const QString &endTimeMsStr, QString *outCountdown)
{
	if (outCountdown)
		outCountdown->clear();
	bool ok = false;
	const qint64 ms = endTimeMsStr.trimmed().toLongLong(&ok);
	if (!ok || ms <= 0)
		return {};
	const QDateTime endDt = QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::utc()).toLocalTime();
	const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
	const qint64 remSecs = (ms - nowMs) / 1000;
	if (outCountdown && remSecs > 0) {
		const qint64 days = remSecs / 86400;
		const qint64 hours = (remSecs % 86400) / 3600;
		const qint64 mins = (remSecs % 3600) / 60;
		if (days > 0)
			*outCountdown = QStringLiteral("剩余 %1 天 %2 小时").arg(days).arg(hours);
		else if (hours > 0)
			*outCountdown = QStringLiteral("剩余 %1 小时 %2 分钟").arg(hours).arg(mins);
		else
			*outCountdown = QStringLiteral("剩余 %1 分钟").arg(qMax<qint64>(1, mins));
	}
	return endDt.toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

QVariantMap parseSonyConceptHtml(const QString &rawHtml,
                                 const QString &conceptId,
                                 const StoreLocaleInfo &locInfo,
                                 const QString &fallbackTitle,
                                 const QString &fallbackCoverUrl)
{
	QString norm = rawHtml;
	norm.replace(QStringLiteral("\\\""), QStringLiteral("\""));
	norm.replace(QStringLiteral("\\/"), QStringLiteral("/"));

	QVariantMap detail;
	detail["conceptId"] = conceptId;
	detail["storeRegion"] = locInfo.region;
	detail["storeRegionLabel"] = locInfo.label;
	detail["storeUrl"] = QStringLiteral("https://store.playstation.com/%1/concept/%2").arg(locInfo.sonyLocale, conceptId);
	detail["psStoreDbUrl"] = QStringLiteral("https://ps-store-db.live/games/%1").arg(conceptId);
	detail["fetchedAtText"] = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));

	// Localized title: prefer <title> tag or Concept JSON "name"
	QString title = fallbackTitle;
	{
		static const QRegularExpression titleTagRe(QStringLiteral("<title[^>]*>([^<]+)</title>"));
		const QRegularExpressionMatch tm = titleTagRe.match(rawHtml);
		if (tm.hasMatch()) {
			QString t = tm.captured(1).trimmed();
			t.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
			t.replace(QStringLiteral("&#x27;"), QStringLiteral("'"));
			t.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
			t.replace(QStringLiteral("&trade;"), QStringLiteral("™"));
			t.replace(QStringLiteral("&reg;"), QStringLiteral("®"));
			const QString suffixPlay = QStringLiteral(" | PlayStation Store");
			if (t.endsWith(suffixPlay))
				t.chop(suffixPlay.size());
			t.remove(QRegularExpression(QStringLiteral("\\s*\\([^)]*(?:簡體中文|简体中文|繁體中文|繁体中文|英文|英语|韓文|韩语|日文|日语|泰文|泰语)[^)]*\\)$")));
			t = t.trimmed();
			if (!t.isEmpty()
			        && !t.contains(QLatin1String("PlayStation™Store 官方"))
			        && !t.contains(QLatin1String("Page Not Found"), Qt::CaseInsensitive)
			        && t.compare(QLatin1String("PlayStation Store"), Qt::CaseInsensitive) != 0) {
				title = t;
			}
		}
	}
	detail["title"] = title;

	// Publisher / releaseDate / storeDisplayClassification / platforms
	auto captureFirstString = [&norm](const QString &pattern) -> QString {
		const QRegularExpression re(pattern);
		const QRegularExpressionMatch m = re.match(norm);
		return m.hasMatch() ? m.captured(1).trimmed() : QString();
	};
	detail["publisherName"] = captureFirstString(QStringLiteral("\"publisherName\":\"([^\"]+)\""));
	const QString relRaw = captureFirstString(QStringLiteral("\"releaseDate\":\"([^\"]+)\""));
	if (!relRaw.isEmpty()) {
		const QDateTime dt = QDateTime::fromString(relRaw, Qt::ISODate);
		detail["releaseDate"] = dt.isValid() ? dt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd")) : relRaw.left(10);
	} else {
		detail["releaseDate"] = QString();
	}
	const QString classRaw = captureFirstString(QStringLiteral("\"storeDisplayClassification\":\"([^\"]+)\""));
	detail["classificationRaw"] = classRaw;
	detail["classificationLabel"] = translateClassification(classRaw);

	QStringList platforms;
	const int platIdx = norm.indexOf(QStringLiteral("\"platforms\":["));
	if (platIdx >= 0) {
		const QString arrSpan = extractBalancedJsonSpan(norm, platIdx + 12, QLatin1Char('['), QLatin1Char(']'));
		const QJsonDocument pdoc = QJsonDocument::fromJson(arrSpan.toUtf8());
		if (pdoc.isArray()) {
			for (const QJsonValue &pv : pdoc.array()) {
				const QString ps = pv.toString().trimmed();
				if (!ps.isEmpty() && !platforms.contains(ps))
					platforms.append(ps);
			}
		}
	}
	detail["platforms"] = platforms;
	detail["platformsText"] = platforms.join(QStringLiteral(" / "));

	// Star rating
	const int srIdx = norm.indexOf(QStringLiteral("\"starRating\":{\"__typename\":\"StarRating\""));
	if (srIdx >= 0) {
		const QString srSpan = extractBalancedJsonSpan(norm, srIdx + 13, QLatin1Char('{'), QLatin1Char('}'));
		const QJsonDocument srDoc = QJsonDocument::fromJson(srSpan.toUtf8());
		if (srDoc.isObject()) {
			const QJsonObject srObj = srDoc.object();
			detail["averageRating"] = srObj.value("averageRating").toDouble(0.0);
			detail["totalRatingsCount"] = srObj.value("totalRatingsCount").toVariant().toLongLong();
		}
	}

	// Descriptions (prefer LONG over SHORT)
	QString description;
	int descPos = 0;
	while ((descPos = norm.indexOf(QStringLiteral("\"descriptions\":["), descPos)) >= 0) {
		const QString arrSpan = extractBalancedJsonSpan(norm, descPos + 15, QLatin1Char('['), QLatin1Char(']'));
		const QJsonDocument ddoc = QJsonDocument::fromJson(arrSpan.toUtf8());
		if (ddoc.isArray()) {
			QString longDesc, shortDesc;
			for (const QJsonValue &dv : ddoc.array()) {
				if (!dv.isObject())
					continue;
				const QJsonObject dobj = dv.toObject();
				const QString t = dobj.value("type").toString().toUpper();
				const QString val = stripStoreHtmlDescription(dobj.value("value").toString());
				if (t == QLatin1String("LONG") && longDesc.isEmpty())
					longDesc = val;
				else if (!val.isEmpty() && shortDesc.isEmpty())
					shortDesc = val;
			}
			description = !longDesc.isEmpty() ? longDesc : shortDesc;
			if (!description.isEmpty())
				break;
		}
		descPos += 16;
	}
	detail["description"] = description;

	// Media (cover, banner, screenshots)
	QString coverUrl = fallbackCoverUrl;
	QString bannerUrl;
	QStringList screenshots;
	int mediaPos = 0;
	while ((mediaPos = norm.indexOf(QStringLiteral("\"media\":["), mediaPos)) >= 0) {
		const QString arrSpan = extractBalancedJsonSpan(norm, mediaPos + 8, QLatin1Char('['), QLatin1Char(']'));
		const QJsonDocument mdoc = QJsonDocument::fromJson(arrSpan.toUtf8());
		if (mdoc.isArray()) {
			for (const QJsonValue &mv : mdoc.array()) {
				if (!mv.isObject())
					continue;
				const QJsonObject mo = mv.toObject();
				if (mo.value("type").toString().toUpper() != QLatin1String("IMAGE"))
					continue;
				const QString url = mo.value("url").toString().trimmed();
				if (url.isEmpty())
					continue;
				const QString role = mo.value("role").toString().toUpper();
				if (role == QLatin1String("MASTER") || role == QLatin1String("EDITION_KEY_ART") || role == QLatin1String("GAMEHUB_COVER_ART")) {
					if (coverUrl.isEmpty() || role == QLatin1String("EDITION_KEY_ART"))
						coverUrl = url;
				} else if (role == QLatin1String("BACKGROUND") && bannerUrl.isEmpty()) {
					bannerUrl = url;
				} else if (role == QLatin1String("SCREENSHOT") && !screenshots.contains(url) && screenshots.size() < 6) {
					screenshots.append(url);
				}
			}
		}
		if (!bannerUrl.isEmpty() && !coverUrl.isEmpty() && !screenshots.isEmpty())
			break;
		mediaPos += 9;
	}
	detail["coverUrl"] = coverUrl;
	detail["bannerUrl"] = bannerUrl;
	detail["screenshots"] = screenshots;

	// Price block: prefer non-subscription direct purchase Price over PS Plus / Trial UPSELL blocks
	QString basePrice, discountedPrice, endTimeRaw, currencyCode;
	qint64 basePriceValue = 0, discountedValue = 0;
	bool isFree = false;
	bool isPlusDiscount = false;
	bool foundDirectPrice = false;
	QVariantMap fallbackUpsell;
	int pricePos = 0;
	while ((pricePos = norm.indexOf(QStringLiteral("\"price\":{\"__typename\":\"Price\""), pricePos)) >= 0) {
		const QString pSpan = extractBalancedJsonSpan(norm, pricePos + 8, QLatin1Char('{'), QLatin1Char('}'));
		const QJsonDocument pdoc = QJsonDocument::fromJson(pSpan.toUtf8());
		if (pdoc.isObject()) {
			const QJsonObject po = pdoc.object();
			const QString bp = po.value("basePrice").toString().trimmed();
			const QString dp = po.value("discountedPrice").toString().trimmed();
			const qint64 bpVal = po.value("basePriceValue").toVariant().toLongLong();
			const qint64 dpVal = po.value("discountedValue").toVariant().toLongLong();
			const bool freeFlag = po.value("isFree").toBool(false);
			const bool tiedSub = po.value("isTiedToSubscription").toBool(false);
			const QString app = po.value("applicability").toString().trimmed();
			const bool isIncludedText = dp.contains(QStringLiteral("包含"))
			                            || dp.contains(QStringLiteral("Included"), Qt::CaseInsensitive)
			                            || dp.contains(QStringLiteral("试用"))
			                            || dp.contains(QStringLiteral("試用"))
			                            || dp.contains(QStringLiteral("Trial"), Qt::CaseInsensitive);
			const bool isUpsell = tiedSub
			                      || (app.compare(QLatin1String("UPSELL"), Qt::CaseInsensitive) == 0)
			                      || isIncludedText;

			if (!bp.isEmpty() || !dp.isEmpty() || freeFlag) {
				if (!isUpsell) {
					basePrice = bp;
					discountedPrice = !dp.isEmpty() ? dp : bp;
					basePriceValue = bpVal;
					discountedValue = dpVal;
					currencyCode = po.value("currencyCode").toString();
					endTimeRaw = po.value("endTime").toString();
					isFree = (bpVal == 0 && dpVal == 0)
					         && (freeFlag
					             || dp.contains(QStringLiteral("免费"))
					             || dp.contains(QStringLiteral("免費"))
					             || dp.compare(QStringLiteral("Free"), Qt::CaseInsensitive) == 0);
					const QJsonArray branding = po.value("serviceBranding").toArray();
					for (const QJsonValue &bv : branding) {
						if (bv.toString().contains(QStringLiteral("PLUS"), Qt::CaseInsensitive))
							isPlusDiscount = true;
					}
					foundDirectPrice = true;
					break;
				}
				if (fallbackUpsell.isEmpty() || (fallbackUpsell.value("basePrice").toString().isEmpty() && !bp.isEmpty())) {
					QVariantMap fb;
					fb["basePrice"] = bp;
					fb["discountedPrice"] = isIncludedText ? QString() : dp;
					fb["basePriceValue"] = bpVal;
					fb["discountedValue"] = dpVal;
					fb["currencyCode"] = po.value("currencyCode").toString();
					fallbackUpsell = fb;
				}
			}
		}
		pricePos += 10;
	}
	if (!foundDirectPrice && !fallbackUpsell.isEmpty()) {
		basePrice = fallbackUpsell.value("basePrice").toString();
		discountedPrice = fallbackUpsell.value("discountedPrice").toString();
		basePriceValue = fallbackUpsell.value("basePriceValue").toLongLong();
		discountedValue = fallbackUpsell.value("discountedValue").toLongLong();
		currencyCode = fallbackUpsell.value("currencyCode").toString();
		isFree = false;
	}

	int discountPercent = 0;
	bool isOnSale = false;
	if (!isFree && basePriceValue > 0 && discountedValue > 0 && discountedValue < basePriceValue) {
		isOnSale = true;
		discountPercent = qRound((basePriceValue - discountedValue) * 100.0 / static_cast<double>(basePriceValue));
	}
	QString countdown;
	const QString endTimeFormatted = isOnSale ? formatDiscountEndInfo(endTimeRaw, &countdown) : QString();

	detail["basePrice"] = basePrice;
	detail["discountedPrice"] = discountedPrice;
	detail["currencyCode"] = currencyCode;
	detail["isFree"] = isFree;
	detail["isOnSale"] = isOnSale;
	detail["discountPercent"] = discountPercent;
	detail["isPlusDiscount"] = isPlusDiscount;
	detail["discountEndText"] = endTimeFormatted;
	detail["discountCountdown"] = countdown;

	// Extract npTitleIds embedded inside Sony product IDs (e.g. UP1004-PPSA03420_00-GTAV...)
	QStringList titleIds;
	static const QRegularExpression prodTitleRe(QStringLiteral("[A-Z]{2}\\d{4}-([A-Z]{4}\\d{5}_\\d{2})-"));
	auto it = prodTitleRe.globalMatch(norm);
	while (it.hasNext() && titleIds.size() < 12) {
		const QString tid = it.next().captured(1);
		if (!titleIds.contains(tid))
			titleIds.append(tid);
	}
	detail["titleIds"] = titleIds;

	return detail;
}

QString decodePsdbHtmlText(QString s)
{
	s.replace(QRegularExpression(QStringLiteral("<[^>]+>")), QStringLiteral(" "));
	s.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
	s.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
	s.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
	s.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
	s.replace(QStringLiteral("&#34;"), QStringLiteral("\""));
	s.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
	s.replace(QStringLiteral("&#x27;"), QStringLiteral("'"));
	s.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
	s.replace(QStringLiteral("\\u00ae"), QStringLiteral("®"));
	s.replace(QStringLiteral("&reg;"), QStringLiteral("®"));
	s.replace(QStringLiteral("&trade;"), QStringLiteral("™"));
	s.replace(QChar(0x00A0), QLatin1Char(' '));
	return s.simplified();
}

QString normalizePsdbUrl(QString url)
{
	url = url.trimmed();
	url.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
	if (url.startsWith(QLatin1Char('/')))
		return QStringLiteral("https://ps-store-db.live") + url;
	return url;
}

int parseEnglishMonthNum(const QString &mon)
{
	const QString m = mon.trimmed().left(3).toLower();
	if (m == QLatin1String("jan")) return 1;
	if (m == QLatin1String("feb")) return 2;
	if (m == QLatin1String("mar")) return 3;
	if (m == QLatin1String("apr")) return 4;
	if (m == QLatin1String("may")) return 5;
	if (m == QLatin1String("jun")) return 6;
	if (m == QLatin1String("jul")) return 7;
	if (m == QLatin1String("aug")) return 8;
	if (m == QLatin1String("sep")) return 9;
	if (m == QLatin1String("oct")) return 10;
	if (m == QLatin1String("nov")) return 11;
	if (m == QLatin1String("dec")) return 12;
	return 0;
}

QString translatePsdbDateZh(const QString &raw)
{
	const QString s = raw.trimmed();
	if (s.isEmpty())
		return {};
	// "18 Nov 2014"
	static const QRegularExpression dmyRe(QStringLiteral("^(\\d{1,2})\\s+([A-Za-z]{3,9})\\s+(\\d{4})$"));
	const auto m1 = dmyRe.match(s);
	if (m1.hasMatch()) {
		const int mon = parseEnglishMonthNum(m1.captured(2));
		if (mon > 0)
			return QStringLiteral("%1年%2月%3日").arg(m1.captured(3)).arg(mon).arg(m1.captured(1).toInt());
	}
	// "31 Aug"
	static const QRegularExpression dmRe(QStringLiteral("^(\\d{1,2})\\s+([A-Za-z]{3,9})$"));
	const auto m2 = dmRe.match(s);
	if (m2.hasMatch()) {
		const int mon = parseEnglishMonthNum(m2.captured(2));
		if (mon > 0)
			return QStringLiteral("%1月%2日").arg(mon).arg(m2.captured(1).toInt());
	}
	return s;
}

QDate parseShortPsdbDate(const QString &raw, int refYear)
{
	static const QRegularExpression dmRe(QStringLiteral("^(\\d{1,2})\\s+([A-Za-z]{3,9})(?:\\s+(\\d{4}))?$"));
	const auto m = dmRe.match(raw.trimmed());
	if (!m.hasMatch())
		return {};
	const int day = m.captured(1).toInt();
	const int mon = parseEnglishMonthNum(m.captured(2));
	const int yr = m.captured(3).isEmpty() ? refYear : m.captured(3).toInt();
	if (mon <= 0 || day <= 0)
		return {};
	return QDate(yr, mon, day);
}

QStringList buildPsdbXAxisTicksZh(const QString &xStartRaw, const QString &xEndRaw)
{
	const int curYear = QDate::currentDate().year();
	QDate dEnd = parseShortPsdbDate(xEndRaw, curYear);
	QDate dStart = parseShortPsdbDate(xStartRaw, curYear);
	if (dStart.isValid() && dEnd.isValid() && dStart > dEnd)
		dStart = dStart.addYears(-1);
	if (!dStart.isValid() || !dEnd.isValid() || dStart >= dEnd) {
		const QString sZh = translatePsdbDateZh(xStartRaw);
		const QString eZh = translatePsdbDateZh(xEndRaw);
		if (!sZh.isEmpty() && !eZh.isEmpty())
			return { sZh, eZh };
		return {};
	}
	const qint64 spanDays = dStart.daysTo(dEnd);
	QStringList out;
	for (int i = 0; i < 5; ++i) {
		const QDate d = (i == 4) ? dEnd : dStart.addDays(qRound(spanDays * i / 4.0));
		out.append(QStringLiteral("%1/%2").arg(d.month()).arg(d.day()));
	}
	return out;
}

QString translateStoreCountryZh(const QString &code, const QString &fallbackName)
{
	static const QHash<QString, QString> kMap = {
		{ QStringLiteral("HK"), QStringLiteral("中国香港") },
		{ QStringLiteral("TW"), QStringLiteral("中国台湾") },
		{ QStringLiteral("CN"), QStringLiteral("中国大陆") },
		{ QStringLiteral("US"), QStringLiteral("美国") },
		{ QStringLiteral("JP"), QStringLiteral("日本") },
		{ QStringLiteral("GB"), QStringLiteral("英国") },
		{ QStringLiteral("UK"), QStringLiteral("英国") },
		{ QStringLiteral("KR"), QStringLiteral("韩国") },
		{ QStringLiteral("TR"), QStringLiteral("土耳其") },
		{ QStringLiteral("IN"), QStringLiteral("印度") },
		{ QStringLiteral("BR"), QStringLiteral("巴西") },
		{ QStringLiteral("ID"), QStringLiteral("印度尼西亚") },
		{ QStringLiteral("MX"), QStringLiteral("墨西哥") },
		{ QStringLiteral("NZ"), QStringLiteral("新西兰") },
		{ QStringLiteral("TH"), QStringLiteral("泰国") },
		{ QStringLiteral("SG"), QStringLiteral("新加坡") },
		{ QStringLiteral("MY"), QStringLiteral("马来西亚") },
		{ QStringLiteral("AU"), QStringLiteral("澳大利亚") },
		{ QStringLiteral("CA"), QStringLiteral("加拿大") },
		{ QStringLiteral("DE"), QStringLiteral("德国") },
		{ QStringLiteral("FR"), QStringLiteral("法国") },
		{ QStringLiteral("ES"), QStringLiteral("西班牙") },
		{ QStringLiteral("IT"), QStringLiteral("意大利") },
		{ QStringLiteral("PT"), QStringLiteral("葡萄牙") },
		{ QStringLiteral("NL"), QStringLiteral("荷兰") },
		{ QStringLiteral("BE"), QStringLiteral("比利时") },
		{ QStringLiteral("CH"), QStringLiteral("瑞士") },
		{ QStringLiteral("AT"), QStringLiteral("奥地利") },
		{ QStringLiteral("SE"), QStringLiteral("瑞典") },
		{ QStringLiteral("NO"), QStringLiteral("挪威") },
		{ QStringLiteral("DK"), QStringLiteral("丹麦") },
		{ QStringLiteral("FI"), QStringLiteral("芬兰") },
		{ QStringLiteral("PL"), QStringLiteral("波兰") },
		{ QStringLiteral("CZ"), QStringLiteral("捷克") },
		{ QStringLiteral("HU"), QStringLiteral("匈牙利") },
		{ QStringLiteral("GR"), QStringLiteral("希腊") },
		{ QStringLiteral("RO"), QStringLiteral("罗马尼亚") },
		{ QStringLiteral("BG"), QStringLiteral("保加利亚") },
		{ QStringLiteral("SK"), QStringLiteral("斯洛伐克") },
		{ QStringLiteral("SI"), QStringLiteral("斯洛文尼亚") },
		{ QStringLiteral("HR"), QStringLiteral("克罗地亚") },
		{ QStringLiteral("IS"), QStringLiteral("冰岛") },
		{ QStringLiteral("LU"), QStringLiteral("卢森堡") },
		{ QStringLiteral("IE"), QStringLiteral("爱尔兰") },
		{ QStringLiteral("UA"), QStringLiteral("乌克兰") },
		{ QStringLiteral("RU"), QStringLiteral("俄罗斯") },
		{ QStringLiteral("SA"), QStringLiteral("沙特阿拉伯") },
		{ QStringLiteral("AE"), QStringLiteral("阿联酋") },
		{ QStringLiteral("KW"), QStringLiteral("科威特") },
		{ QStringLiteral("QA"), QStringLiteral("卡塔尔") },
		{ QStringLiteral("BH"), QStringLiteral("巴林") },
		{ QStringLiteral("OM"), QStringLiteral("阿曼") },
		{ QStringLiteral("LB"), QStringLiteral("黎巴嫩") },
		{ QStringLiteral("IL"), QStringLiteral("以色列") },
		{ QStringLiteral("ZA"), QStringLiteral("南非") },
		{ QStringLiteral("AR"), QStringLiteral("阿根廷") },
		{ QStringLiteral("CL"), QStringLiteral("智利") },
		{ QStringLiteral("CO"), QStringLiteral("哥伦比亚") },
		{ QStringLiteral("PE"), QStringLiteral("秘鲁") },
		{ QStringLiteral("UY"), QStringLiteral("乌拉圭") },
		{ QStringLiteral("CR"), QStringLiteral("哥斯达黎加") },
		{ QStringLiteral("PA"), QStringLiteral("巴拿马") },
		{ QStringLiteral("EC"), QStringLiteral("厄瓜多尔") },
		{ QStringLiteral("GT"), QStringLiteral("危地马拉") },
		{ QStringLiteral("HN"), QStringLiteral("洪都拉斯") },
		{ QStringLiteral("NI"), QStringLiteral("尼加拉瓜") },
		{ QStringLiteral("PY"), QStringLiteral("巴拉圭") },
		{ QStringLiteral("BO"), QStringLiteral("玻利维亚") },
		{ QStringLiteral("SV"), QStringLiteral("萨尔瓦多") },
		{ QStringLiteral("CY"), QStringLiteral("塞浦路斯") },
		{ QStringLiteral("MT"), QStringLiteral("马耳他") }
	};
	const QString u = code.trimmed().toUpper();
	if (kMap.contains(u))
		return kMap.value(u);
	return fallbackName;
}

QString translateRegionNameZh(const QString &name)
{
	const QString s = name.trimmed();
	if (s.compare(QLatin1String("Worldwide"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("全球总榜");
	if (s.compare(QLatin1String("North America"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("北美洲");
	if (s.compare(QLatin1String("Europe"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("欧洲");
	if (s.compare(QLatin1String("Latin America"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("拉丁美洲");
	if (s.compare(QLatin1String("Middle East & Africa"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("中东与非洲");
	if (s.compare(QLatin1String("East Asia"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("东亚");
	if (s.compare(QLatin1String("Asia Pacific"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("亚太地区");
	return s;
}

QString translatePsdbTagZh(const QString &tag)
{
	const QString s = tag.trimmed();
	if (s.startsWith(QLatin1String("Released "), Qt::CaseInsensitive))
		return QStringLiteral("发售于 ") + translatePsdbDateZh(s.mid(9));
	if (s.startsWith(QLatin1String("Releases "), Qt::CaseInsensitive))
		return QStringLiteral("预计 ") + translatePsdbDateZh(s.mid(9)) + QStringLiteral(" 发售");
	static const QHash<QString, QString> kTagMap = {
		{ QStringLiteral("PS5 Pro Enhanced"), QStringLiteral("PS5 Pro 画质增强") },
		{ QStringLiteral("Action"), QStringLiteral("动作") },
		{ QStringLiteral("Adventure"), QStringLiteral("冒险") },
		{ QStringLiteral("Role Playing Games"), QStringLiteral("角色扮演") },
		{ QStringLiteral("RPG"), QStringLiteral("角色扮演") },
		{ QStringLiteral("Shooter"), QStringLiteral("射击") },
		{ QStringLiteral("Sports"), QStringLiteral("体育") },
		{ QStringLiteral("Racing"), QStringLiteral("竞速") },
		{ QStringLiteral("Driving/Racing"), QStringLiteral("驾驶 / 竞速") },
		{ QStringLiteral("Simulation"), QStringLiteral("模拟") },
		{ QStringLiteral("Strategy"), QStringLiteral("策略") },
		{ QStringLiteral("Fighting"), QStringLiteral("格斗") },
		{ QStringLiteral("Horror"), QStringLiteral("恐怖") },
		{ QStringLiteral("Puzzle"), QStringLiteral("益智") },
		{ QStringLiteral("Casual"), QStringLiteral("休闲") },
		{ QStringLiteral("Arcade"), QStringLiteral("街机") },
		{ QStringLiteral("Family"), QStringLiteral("家庭") },
		{ QStringLiteral("Music/Rhythm"), QStringLiteral("音乐节奏") },
		{ QStringLiteral("Party"), QStringLiteral("派对") },
		{ QStringLiteral("Unique"), QStringLiteral("创意独特") },
		{ QStringLiteral("Indie"), QStringLiteral("独立游戏") },
		{ QStringLiteral("PS Plus Extra"), QStringLiteral("PS Plus 二档升级库") },
		{ QStringLiteral("PS Plus Premium"), QStringLiteral("PS Plus 三档尊贵库") },
		{ QStringLiteral("PS Plus Essential"), QStringLiteral("PS Plus 基础会免") }
	};
	return kTagMap.value(s, s);
}

QString translatePlacesTextZh(QString s)
{
	static const QList<QPair<const char *, const char *>> kPairs = {
		{ "United Kingdom", "英国" },
		{ "United States", "美国" },
		{ "United Arab Emirates", "阿联酋" },
		{ "Saudi Arabia", "沙特阿拉伯" },
		{ "New Zealand", "新西兰" },
		{ "South Africa", "南非" },
		{ "Hong Kong", "中国香港" },
		{ "Taiwan", "中国台湾" },
		{ "US and Canada", "美国与加拿大" },
		{ "North America", "北美洲" },
		{ "Latin America", "拉丁美洲" },
		{ "Middle East & Africa", "中东与非洲" },
		{ "Asia Pacific", "亚太地区" },
		{ "East Asia", "东亚" },
		{ "Europe", "欧洲" },
		{ "Korea", "韩国" },
		{ "Japan", "日本" },
		{ "China", "中国" },
		{ "France", "法国" },
		{ "Germany", "德国" },
		{ "Spain", "西班牙" },
		{ "Portugal", "葡萄牙" },
		{ "Italy", "意大利" },
		{ "Canada", "加拿大" },
		{ "Australia", "澳大利亚" },
		{ "Belgium", "比利时" },
		{ "Netherlands", "荷兰" },
		{ "Switzerland", "瑞士" },
		{ "Austria", "奥地利" },
		{ "Hungary", "匈牙利" },
		{ "Thailand", "泰国" },
		{ "India", "印度" },
		{ "Brazil", "巴西" },
		{ "Mexico", "墨西哥" },
		{ "Colombia", "哥伦比亚" },
		{ "Turkey", "土耳其" },
		{ "Singapore", "新加坡" },
		{ "Malaysia", "马来西亚" },
		{ "Indonesia", "印度尼西亚" },
		{ "Iceland", "冰岛" },
		{ "Uruguay", "乌拉圭" },
		{ "Costa Rica", "哥斯达黎加" },
		{ "Poland", "波兰" },
		{ "Sweden", "瑞典" },
		{ "Norway", "挪威" },
		{ "Denmark", "丹麦" },
		{ "Finland", "芬兰" },
		{ "UAE", "阿联酋" }
	};
	for (const auto &p : kPairs)
		s.replace(QRegularExpression(QStringLiteral("\\b%1\\b").arg(QLatin1String(p.first))), QString::fromUtf8(p.second));
	s.replace(QStringLiteral(" and "), QStringLiteral("、"));
	s.replace(QStringLiteral(", "), QStringLiteral("、"));
	return s;
}

QString translatePsdbLabelZh(const QString &lbl)
{
	const QString l = lbl.trimmed();
	if (l.compare(QLatin1String("Global hit"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("全球热门大作");
	if (l.compare(QLatin1String("Massive hit"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("全球爆款大作");
	if (l.compare(QLatin1String("Strong preorders"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("预购热度强劲");
	if (l.compare(QLatin1String("Medium"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("中等水平");
	if (l.compare(QLatin1String("High"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("较高水平");
	if (l.compare(QLatin1String("Low"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("较低水平");
	return l;
}

QString translateMonthYearZh(QString s)
{
	static const QRegularExpression myRe(QStringLiteral("\\b(January|February|March|April|May|June|July|August|September|October|November|December)\\s+(\\d{4})\\b"),
	                                     QRegularExpression::CaseInsensitiveOption);
	auto it = myRe.globalMatch(s);
	QString out = s;
	QList<QPair<QString, QString>> repls;
	while (it.hasNext()) {
		const auto m = it.next();
		const int mon = parseEnglishMonthNum(m.captured(1));
		if (mon > 0)
			repls.append({ m.captured(0), QStringLiteral("%1年%2月").arg(m.captured(2)).arg(mon) });
	}
	for (const auto &r : repls)
		out.replace(r.first, r.second);

	static const QRegularExpression dmyRe(QStringLiteral("\\b(\\d{1,2})\\s+(Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec)(?:\\s+(\\d{4}))?\\b"),
	                                      QRegularExpression::CaseInsensitiveOption);
	QString out2 = out;
	auto it2 = dmyRe.globalMatch(out);
	QList<QPair<QString, QString>> repls2;
	while (it2.hasNext()) {
		const auto m = it2.next();
		repls2.append({ m.captured(0), translatePsdbDateZh(m.captured(0)) });
	}
	for (const auto &r : repls2)
		out2.replace(r.first, r.second);
	return out2;
}

QString translateEnglishTextToZh(QString s)
{
	s = s.trimmed();
	if (s.isEmpty())
		return s;

	// Known kickers & badges
	if (s.compare(QLatin1String("Best seller worldwide"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("全球畅销榜首");
	if (s.compare(QLatin1String("Global hit"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("全球热门大作");
	if (s.startsWith(QLatin1String("Top rated in "), Qt::CaseInsensitive))
		return s.mid(13) + QStringLiteral(" 高分佳作");
	if (s.startsWith(QLatin1String("Best deal in "), Qt::CaseInsensitive))
		return QStringLiteral("本周最佳特惠");
	if (s.compare(QLatin1String("Hidden gem"), Qt::CaseInsensitive) == 0 || s.compare(QLatin1String("Gem"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("冷门宝藏佳作");

	// "4.88 from 109k ratings"
	static const QRegularExpression ratLineRe(QStringLiteral("^([0-9.]+)\\s+from\\s+([0-9.,kKmM]+)\\s+ratings$"), QRegularExpression::CaseInsensitiveOption);
	const auto rlm = ratLineRe.match(s);
	if (rlm.hasMatch())
		return QStringLiteral("%1 分 · %2 条评价").arg(rlm.captured(1), rlm.captured(2));

	// "109k ratings"
	static const QRegularExpression revRe(QStringLiteral("^([0-9.,kKmM]+)\\s+ratings$"), QRegularExpression::CaseInsensitiveOption);
	const auto rvm = revRe.match(s);
	if (rvm.hasMatch())
		return QStringLiteral("%1 条评价").arg(rvm.captured(1));

	// "Out Thursday 19 Nov" / "Out 19 Nov"
	if (s.startsWith(QLatin1String("Out "), Qt::CaseInsensitive)) {
		QString rest = s.mid(4);
		rest.remove(QRegularExpression(QStringLiteral("^(Monday|Tuesday|Wednesday|Thursday|Friday|Saturday|Sunday)\\s+"), QRegularExpression::CaseInsensitiveOption));
		return translatePsdbDateZh(rest) + QStringLiteral(" 发售");
	}

	// Highlight 1: "The highest star rating ... is 3.90 out of 5."
	static const QRegularExpression hiStarRe(QStringLiteral("highest star rating.*?is\\s+([0-9.]+)\\s+out\\s+of\\s+5"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = hiStarRe.match(s); m.hasMatch())
		return QStringLiteral("PlayStation Store 历史记录最高评分为 %1 / 5 分。").arg(m.captured(1));

	// Highlight 2: "It was already number 1 in France when we started saving the charts on 24 Aug."
	static const QRegularExpression alreadyRe(QStringLiteral("^It was already number (\\d+) in (.+?) when we started saving the charts on (.+?)\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = alreadyRe.match(s); m.hasMatch())
		return QStringLiteral("自 %1 开始收录榜单数据时，本作在 %2 已位列第 %3 名。")
		    .arg(translatePsdbDateZh(m.captured(3)), translatePlacesTextZh(m.captured(2)), m.captured(1));

	// Highlight 3: "It first reached number 1 on 8 Oct, in Hungary."
	static const QRegularExpression firstRe(QStringLiteral("^It first reached number (\\d+) on (.+?), in (.+?)\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = firstRe.match(s); m.hasMatch())
		return QStringLiteral("于 %1 在 %2 首次登顶第 %3 名。")
		    .arg(translatePsdbDateZh(m.captured(2)), translatePlacesTextZh(m.captured(3)), m.captured(1));

	// Highlight 4: "On its best day, 29 Oct, it ranked in the top 3 across 98% of the PlayStation stores."
	static const QRegularExpression bestDayRe(QStringLiteral("^On its best day,\\s*(.+?),\\s*it ranked in the top (\\d+) across (\\d+%) of the PlayStation stores\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = bestDayRe.match(s); m.hasMatch())
		return QStringLiteral("巅峰表现日（%1）在 %2 的 PlayStation 商店区服进入前 %3 名。")
		    .arg(translatePsdbDateZh(m.captured(1)), m.captured(3), m.captured(2));

	// Highlight 5: "The game had been number 1 in Korea since 19 Oct, before release."
	static const QRegularExpression sincePreRe(QStringLiteral("^The game had been number (\\d+) in (.+?) since (.+?),\\s*before release\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = sincePreRe.match(s); m.hasMatch())
		return QStringLiteral("发售前自 %1 起，便持续位居 %2 榜单第 %3 名。")
		    .arg(translatePsdbDateZh(m.captured(3)), translatePlacesTextZh(m.captured(2)), m.captured(1));

	// Highlight 6: "On 23 Oct, its release day, Call of Duty was number 1 in Korea, Canada, Australia and Belgium and other stores."
	static const QRegularExpression relDay1Re(QStringLiteral("^On (.+?),\\s*its release day,\\s*.+? was number (\\d+) in (.+?)\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = relDay1Re.match(s); m.hasMatch()) {
		QString places = translatePlacesTextZh(m.captured(3));
		places.replace(QLatin1String("、other stores"), QStringLiteral("等多个区服"));
		places.replace(QLatin1String("other stores"), QStringLiteral("等多个区服"));
		return QStringLiteral("发售日（%1）当日在 %2 登上第 %3 名。")
		    .arg(translatePsdbDateZh(m.captured(1)), places, m.captured(2));
	}

	// Highlight 7: "On its release day, 29 Oct, Phantom Blade Zero was number 1 in Hong Kong, Thailand and China."
	static const QRegularExpression relDay2Re(QStringLiteral("^On its release day,\\s*(.+?),\\s*.+? was number (\\d+) in (.+?)\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = relDay2Re.match(s); m.hasMatch())
		return QStringLiteral("发售日（%1）在 %2 拿下第 %3 名。")
		    .arg(translatePsdbDateZh(m.captured(1)), translatePlacesTextZh(m.captured(3)), m.captured(2));

	// Highlight 8: "Across the week (23 to 29 Oct), the game was in the top 10 in 54 stores, every store with a chart for it."
	static const QRegularExpression weekAllRe(QStringLiteral("^Across the week \\((.+?)\\),\\s*the game was in the top (\\d+) in (\\d+) stores(?:,\\s*every store with a chart for it)?\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = weekAllRe.match(s); m.hasMatch()) {
		QString range = m.captured(1);
		range.replace(QLatin1String(" to "), QStringLiteral("日至"));
		range = translateMonthYearZh(range);
		return QStringLiteral("在 %1 这一周内，所有 %2 个上榜区服均进入前 %3 名。")
		    .arg(range, m.captured(3), m.captured(2));
	}

	// Highlight 9: "Call of Duty was in the top 3 in 54 stores on 29 Oct, so we gave it our \"Global hit\" label."
	static const QRegularExpression gaveLabel1Re(QStringLiteral("top (\\d+) in (\\d+) stores on (.+?),\\s*(?:so we gave it|which gave it) our \"([^\"]+)\" label"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = gaveLabel1Re.match(s); m.hasMatch())
		return QStringLiteral("%1 在全球 %2 个区服跻身前 %3 名，获评「%4」标签。")
		    .arg(translatePsdbDateZh(m.captured(3)), m.captured(2), m.captured(1), translatePsdbLabelZh(m.captured(4)));

	// Highlight 10: "We gave EA Sports FC 27 the \"Massive hit\" label because it was number 1 in 51 stores on 25 Sep."
	static const QRegularExpression gaveLabel2Re(QStringLiteral("the \"([^\"]+)\" label because it was number (\\d+) in (\\d+) stores on (.+?)\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = gaveLabel2Re.match(s); m.hasMatch())
		return QStringLiteral("%1 在 %2 个区服夺得第 %3 名，获评「%4」标签。")
		    .arg(translatePsdbDateZh(m.captured(4)), m.captured(3), m.captured(2), translatePsdbLabelZh(m.captured(1)));

	// Highlight 11: "We rate how a game moves on the charts ... reading for its launch week (29 Oct to 4 Nov) was \"Medium\"."
	static const QRegularExpression readingRe(QStringLiteral("launch week \\((.+?)\\) was \"([^\"]+)\""), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = readingRe.match(s); m.hasMatch()) {
		QString range = m.captured(1);
		range.replace(QLatin1String(" to "), QStringLiteral(" 至 "));
		range = translateMonthYearZh(range);
		return QStringLiteral("对比同周期新游榜单表现，本作首发周（%1）热度评级为：%2。")
		    .arg(range, translatePsdbLabelZh(m.captured(2)));
	}

	// Highlight 12: Sony top downloads (multi-region)
	static const QRegularExpression sonyDl2Re(QStringLiteral("Sony's (PS\\d) top downloads list for (.+?), at number (\\d+) in (.+?) and number (\\d+) in (.+?)\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = sonyDl2Re.match(s); m.hasMatch())
		return QStringLiteral("入选 Sony 官方 %1 %2 热门下载榜：%3 第 %4 名，%5 第 %6 名。")
		    .arg(translateMonthYearZh(m.captured(2)), m.captured(1),
		         translatePlacesTextZh(m.captured(4)), m.captured(3),
		         translatePlacesTextZh(m.captured(6)), m.captured(5));

	// Highlight 13: Sony top downloads (single) / free to play
	static const QRegularExpression sonyDl1Re(QStringLiteral("number (\\d+) on Sony's (PS\\d|free to play) top downloads list for (.+?) in (.+?)\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = sonyDl1Re.match(s); m.hasMatch()) {
		const QString cat = m.captured(2).compare(QLatin1String("free to play"), Qt::CaseInsensitive) == 0 ? QStringLiteral("免费游戏") : m.captured(2);
		return QStringLiteral("登上 %1 Sony 官方 %2 下载榜（%3）第 %4 名。")
		    .arg(translateMonthYearZh(m.captured(4)), cat, translatePlacesTextZh(m.captured(3)), m.captured(1));
	}

	static const QRegularExpression sonyNoDlRe(QStringLiteral("was not on Sony's top downloads lists? for (.+?)\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = sonyNoDlRe.match(s); m.hasMatch())
		return QStringLiteral("未出现在 %1 Sony 官方热门下载榜单中。").arg(translateMonthYearZh(m.captured(1)));

	// Regional highlight: "The strongest regions for X are A and B."
	static const QRegularExpression strongRe(QStringLiteral("strongest regions? for .*? (?:are|is)\\s+(.+?)\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto stm = strongRe.match(s); stm.hasMatch())
		return QStringLiteral("当前在各大区中表现最强的地区为：%1。").arg(translatePlacesTextZh(stm.captured(1)));

	// Price aria-label: "Price in Hong Kong from 31 Aug to 18 Nov, between HK$77.50 and HK$194.00"
	static const QRegularExpression phSumRe(QStringLiteral("Price in .*? from (.+?) to (.+?), between (.+?) and (.+)$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto phm = phSumRe.match(s); phm.hasMatch()) {
		return QStringLiteral("%1 至 %2 价格波动区间：%3 ～ %4")
		    .arg(translatePsdbDateZh(phm.captured(1)),
		         translatePsdbDateZh(phm.captured(2)),
		         phm.captured(3).trimmed(),
		         phm.captured(4).trimmed());
	}

	// Preorder streak: "38 of those stores have had it at number 1 on the preorder chart on each of the last 35 days ... including ..."
	static const QRegularExpression preStreakRe(QStringLiteral("^(\\d+) of those stores have had it at number (\\d+) on the preorder chart on each of the last (\\d+) days.*?including (.+?)\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = preStreakRe.match(s); m.hasMatch())
		return QStringLiteral("在最近连续 %1 天中，共有 %2 个区服将其排在预购榜第 %3 名（含 %4 等地区）。")
		    .arg(m.captured(3), m.captured(1), m.captured(2), translatePlacesTextZh(m.captured(4)));

	// Behind it in X stores: "Forza Horizon 6 is number 2 behind it in 41 stores."
	static const QRegularExpression behindRe(QStringLiteral("^(.+?) is number (\\d+) behind it in (\\d+) stores\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = behindRe.match(s); m.hasMatch())
		return QStringLiteral("《%1》在 %2 个区服紧随其后位列第 %3 名。")
		    .arg(m.captured(1), m.captured(3), m.captured(2));

	// On all N days: "... was on a store chart on all 60 days ... (13 Sep to 15 Nov), typically at number 10."
	static const QRegularExpression allDaysRe(QStringLiteral("(?:was on|charted on|listed .*? on) (?:a store chart )?(?:on )?all (\\d+) days.*?(?:\\(([^)]+)\\)|over ([^,.]+)).*?(?:number (\\d+))?"), QRegularExpression::CaseInsensitiveOption);
	if (s.contains(QRegularExpression(QStringLiteral("all \\d+ days"), QRegularExpression::CaseInsensitiveOption))) {
		static const QRegularExpression dCntRe(QStringLiteral("all (\\d+) days"));
		static const QRegularExpression rngRe(QStringLiteral("(\\d{1,2}\\s+[A-Za-z]{3}\\s+to\\s+\\d{1,2}\\s+[A-Za-z]{3})"));
		static const QRegularExpression typRe(QStringLiteral("number (\\d+)"));
		const QString days = dCntRe.match(s).captured(1);
		QString rng = rngRe.match(s).captured(1);
		rng.replace(QLatin1String(" to "), QStringLiteral(" 至 "));
		rng = translateMonthYearZh(rng);
		const QString typ = typRe.match(s).captured(1);
		QString out = !rng.isEmpty() ? QStringLiteral("%1 期间全部 %2 天均稳定在榜").arg(rng, days)
		                             : QStringLiteral("统计周期全部 %1 天均保持在榜").arg(days);
		if (!typ.isEmpty())
			out += QStringLiteral("（常规排名约第 %1 名）。").arg(typ);
		else
			out += QStringLiteral("。");
		return out;
	}

	// "The average star rating was 4.76 from 498,538 ratings."
	static const QRegularExpression avgRatRe(QStringLiteral("^The average star rating was ([0-9.]+) from ([0-9,]+) ratings\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = avgRatRe.match(s); m.hasMatch())
		return QStringLiteral("玩家平均评分为 %1 分（共 %2 条评价）。").arg(m.captured(1), m.captured(2));

	// "The average star rating rose from 3.48 to 3.79."
	static const QRegularExpression roseRe(QStringLiteral("^The average star rating rose from ([0-9.]+) to ([0-9.]+)\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = roseRe.match(s); m.hasMatch())
		return QStringLiteral("平均评分从 %1 分上升至 %2 分。").arg(m.captured(1), m.captured(2));

	// "Players added 9,906 star ratings to ..., and the average stayed at 4.88."
	static const QRegularExpression addStayedRe(QStringLiteral("Players added ([0-9,]+) star ratings.*?average stayed at ([0-9.]+)"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = addStayedRe.match(s); m.hasMatch())
		return QStringLiteral("近期新增 %1 条玩家评分，平均分稳定在 %2 分。").arg(m.captured(1), m.captured(2));

	// Journey points translations
	static const QRegularExpression top10JRe(QStringLiteral("was in the top 10 in (\\d+%) of the stores where it was on the chart from (.+?) to (.+?), which includes (.+?)\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto t10m = top10JRe.match(s); t10m.hasMatch()) {
		return QStringLiteral("%1 至 %2 期间，在 %3 的上榜区服进入前十（包括 %4 等地区）。")
		    .arg(translatePsdbDateZh(t10m.captured(2)), translatePsdbDateZh(t10m.captured(3)), t10m.captured(1), translatePlacesTextZh(t10m.captured(4)));
	}

	static const QRegularExpression bestPlRe(QStringLiteral("highest place was number (\\d+) in (.+?) on (.+?)(?:,|$)"), QRegularExpression::CaseInsensitiveOption);
	if (const auto bpm = bestPlRe.match(s); bpm.hasMatch()) {
		return QStringLiteral("近期最高榜单成绩：于 %1 在 %2 地区达到第 %3 名。")
		    .arg(translatePsdbDateZh(bpm.captured(3)), translatePlacesTextZh(bpm.captured(2)), bpm.captured(1));
	}

	static const QRegularExpression saleRunRe(QStringLiteral("a sale ran in (\\d+%) of the stores"), QRegularExpression::CaseInsensitiveOption);
	if (const auto srm = saleRunRe.match(s); srm.hasMatch())
		return QStringLiteral("历史追踪期间曾在 %1 的全球区服同步开启促销折扣。").arg(srm.captured(1));

	static const QRegularExpression addRatRe(QStringLiteral("Players added ([0-9,]+) star ratings from (.+?) to (.+?), which took the total to ([0-9,]+), and the average held at ([0-9.]+)"), QRegularExpression::CaseInsensitiveOption);
	if (const auto arm = addRatRe.match(s); arm.hasMatch()) {
		return QStringLiteral("%1 至 %2 玩家新增 %3 条评分（总计达 %4 条），平均评分稳定在 %5 分。")
		    .arg(translatePsdbDateZh(arm.captured(2)), translatePsdbDateZh(arm.captured(3)), arm.captured(1), arm.captured(4), arm.captured(5));
	}

	// Generic store count highlight: "The game reached the top 10 in 9 stores." / "reached number 1 on the best sellers chart in 51 stores."
	static const QRegularExpression topStoresRe(QStringLiteral("(?:reached|made) (?:the )?top (\\d+) in (\\d+) stores"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = topStoresRe.match(s); m.hasMatch())
		return QStringLiteral("在全球 %1 个 PlayStation 商店区服进入前 %2 名。").arg(m.captured(2), m.captured(1));

	static const QRegularExpression num1StoresRe(QStringLiteral("reached number (\\d+) on the best sellers chart in (\\d+) stores"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = num1StoresRe.match(s); m.hasMatch())
		return QStringLiteral("在 %1 个区服登上畅销榜第 %2 名。").arg(m.captured(2), m.captured(1));

	static const QRegularExpression onDayPlaceRe(QStringLiteral("^On (.+?),\\s*(?:the game|it|.+?) was number (\\d+) in (.+?)(?: store)?\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = onDayPlaceRe.match(s); m.hasMatch())
		return QStringLiteral("%1 在 %2 商店位列第 %3 名。")
		    .arg(translatePsdbDateZh(m.captured(1)), translatePlacesTextZh(m.captured(3)), m.captured(2));

	static const QRegularExpression bestWeekPlaceRe(QStringLiteral("^By the week to (.+?), the best place .*? was number (\\d+)\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = bestWeekPlaceRe.match(s); m.hasMatch())
		return QStringLiteral("截至 %1 当周，全区服最高单榜成绩为第 %2 名。").arg(translatePsdbDateZh(m.captured(1)), m.captured(2));

	static const QRegularExpression beforePreRe(QStringLiteral("^Before its release it was in the top (\\d+) across (\\d+%) of the stores"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = beforePreRe.match(s); m.hasMatch())
		return QStringLiteral("正式发售前已在 %1 的上榜区服中进入前 %2 名。").arg(m.captured(2), m.captured(1));

	static const QRegularExpression inLatAvgRe(QStringLiteral("^In (.+?), the best place in each store averaged number (\\d+)\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = inLatAvgRe.match(s); m.hasMatch())
		return QStringLiteral("在 %1 各区服的平均最高排名达到第 %2 名。").arg(translatePlacesTextZh(m.captured(1)), m.captured(2));

	static const QRegularExpression daysNum1Re(QStringLiteral("was number (\\d+) in (.+?) on (\\d+) days\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = daysNum1Re.match(s); m.hasMatch())
		return QStringLiteral("共有 %1 天在 %2 排名第 %3 名。").arg(m.captured(3), translatePlacesTextZh(m.captured(2)), m.captured(1));

	static const QRegularExpression lessThanRe(QStringLiteral("^On (.+?), (.+?) listed .+? for (\\d+%) (less|more) than the (.+?) store\\.?$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = lessThanRe.match(s); m.hasMatch()) {
		const QString cmp = m.captured(4).compare(QLatin1String("less"), Qt::CaseInsensitive) == 0 ? QStringLiteral("便宜") : QStringLiteral("高出");
		return QStringLiteral("%1 时，%2 区服定价比 %3 区服%4 %5。")
		    .arg(translatePsdbDateZh(m.captured(1)), translatePlacesTextZh(m.captured(2)), translatePlacesTextZh(m.captured(5)), cmp, m.captured(3));
	}

	static const QRegularExpression preorderRuleRe(QStringLiteral("^By the end of (.+?) it met the rule for \"([^\"]+)\", because it was in the top (\\d+) across (\\d+%)"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = preorderRuleRe.match(s); m.hasMatch())
		return QStringLiteral("截至 %1，已在 %2 的区服进入前 %3 名，达成「%4」评级。")
		    .arg(translatePsdbDateZh(m.captured(1)), m.captured(4), m.captured(3), translatePsdbLabelZh(m.captured(2)));

	// Last-resort gentle localization for any remaining rare template (translate dates, countries & keywords)
	QString fb = translateMonthYearZh(translatePlacesTextZh(s));
	fb.replace(QRegularExpression(QStringLiteral("\\bPlayStation stores\\b"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("PlayStation 商店区服"));
	fb.replace(QRegularExpression(QStringLiteral("\\bbest sellers chart\\b"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("畅销榜"));
	fb.replace(QRegularExpression(QStringLiteral("\\bpreorder chart\\b"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("预购榜"));
	return fb;
}

QVariantList parsePsdbSvgStepPoints(const QString &svgPath)
{
	QVariantList pts;
	if (svgPath.trimmed().isEmpty())
		return pts;

	// Extract command letter + float number pairs even when written compactly like "M0 10.0 H66.8 V110.0"
	QString spaced = svgPath;
	spaced.replace(QRegularExpression(QStringLiteral("([MHVLmhvl])")), QStringLiteral(" \\1 "));
	const QStringList tokens = spaced.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);

	double cx = 0.0, cy = 0.0;
	int idx = 0;
	auto appendPt = [&pts](double x, double y) {
		QVariantMap p;
		p["x"] = x;
		p["y"] = y;
		pts.append(p);
	};

	while (idx < tokens.size()) {
		const QString cmd = tokens.at(idx++);
		if (cmd == QLatin1String("M") && idx + 1 < tokens.size()) {
			cx = tokens.at(idx++).toDouble();
			cy = tokens.at(idx++).toDouble();
			appendPt(cx, cy);
		} else if (cmd == QLatin1String("L") && idx + 1 < tokens.size()) {
			cx = tokens.at(idx++).toDouble();
			cy = tokens.at(idx++).toDouble();
			appendPt(cx, cy);
		} else if (cmd == QLatin1String("H") && idx < tokens.size()) {
			cx = tokens.at(idx++).toDouble();
			appendPt(cx, cy);
		} else if (cmd == QLatin1String("V") && idx < tokens.size()) {
			cy = tokens.at(idx++).toDouble();
			appendPt(cx, cy);
		} else {
			bool ok1 = false;
			const double x = cmd.toDouble(&ok1);
			if (ok1 && idx < tokens.size()) {
				bool ok2 = false;
				const double y = tokens.at(idx).toDouble(&ok2);
				if (ok2) {
					idx++;
					cx = x;
					cy = y;
					appendPt(cx, cy);
				}
			}
		}
	}
	return pts;
}

static bool parsePsdbPriceValue(const QString &text, QString *prefixOut, double *valOut, int *decimalsOut)
{
	static const QRegularExpression pRe(QStringLiteral("^([^0-9\\-]*)([0-9][0-9,]*(?:\\.(\\d+))?)(.*)$"));
	const auto m = pRe.match(text.trimmed());
	if (!m.hasMatch())
		return false;
	QString numStr = m.captured(2);
	numStr.remove(QLatin1Char(','));
	bool ok = false;
	const double v = numStr.toDouble(&ok);
	if (!ok)
		return false;
	if (prefixOut)
		*prefixOut = m.captured(1);
	if (valOut)
		*valOut = v;
	if (decimalsOut)
		*decimalsOut = m.captured(3).length();
	return true;
}

static QVariantList buildPsdbChartNodes(const QVariantList &pts,
                                        const QVariantList &stepsDesc,
                                        const QVariantList &saleRects,
                                        const QString &yHighStr,
                                        const QString &yLowStr,
                                        const QString &xStartRaw,
                                        const QString &xEndRaw,
                                        QStringList *yTicksOut)
{
	QString prefix;
	double hiVal = 0.0, loVal = 0.0;
	int decimals = 2;
	int loDecimals = 2;
	const bool hiOk = parsePsdbPriceValue(yHighStr, &prefix, &hiVal, &decimals);
	const bool loOk = parsePsdbPriceValue(yLowStr, nullptr, &loVal, &loDecimals);
	decimals = qMax(decimals, loDecimals);

	if (yTicksOut) {
		QString midStr;
		if (hiOk && loOk) {
			if (qFuzzyCompare(hiVal + 1.0, loVal + 1.0)) {
				midStr = yHighStr;
			} else {
				const double midVal = (hiVal + loVal) * 0.5;
				midStr = prefix + QString::number(midVal, 'f', decimals);
			}
		}
		*yTicksOut = QStringList{ yHighStr, midStr, yLowStr };
	}

	if (pts.isEmpty())
		return {};

	const int curYear = QDate::currentDate().year();
	QDate dEnd = parseShortPsdbDate(xEndRaw, curYear);
	QDate dStart = parseShortPsdbDate(xStartRaw, curYear);
	if (dStart.isValid() && dEnd.isValid() && dStart > dEnd)
		dStart = dStart.addYears(-1);

	auto dateForX = [&](double x) -> QString {
		if (dStart.isValid() && dEnd.isValid() && dStart < dEnd) {
			const double t = qBound(0.0, x / 600.0, 1.0);
			const QDate d = dStart.addDays(qRound(dStart.daysTo(dEnd) * t));
			return QStringLiteral("%1月%2日").arg(d.month()).arg(d.day());
		}
		if (x <= 1.0)
			return translatePsdbDateZh(xStartRaw);
		if (x >= 599.0)
			return translatePsdbDateZh(xEndRaw);
		return QString();
	};

	auto priceForY = [&](double y) -> QString {
		if (!hiOk || !loOk)
			return QString();
		if (qAbs(hiVal - loVal) < 1e-6)
			return yHighStr;
		const double ratio = qBound(0.0, (110.0 - y) / 100.0, 1.0);
		const double val = loVal + ratio * (hiVal - loVal);
		return prefix + QString::number(val, 'f', decimals);
	};

	auto isOnSaleAt = [&](double x) -> bool {
		for (const QVariant &rv : saleRects) {
			const QVariantMap rm = rv.toMap();
			const double rx = rm.value("x").toDouble();
			const double rw = rm.value("width").toDouble();
			if (x >= rx - 0.8 && x <= rx + rw + 0.8)
				return true;
		}
		return false;
	};

	// Reverse steps to chronological order (oldest -> newest)
	QVariantList stepsAsc;
	stepsAsc.reserve(stepsDesc.size());
	for (int i = stepsDesc.size() - 1; i >= 0; --i)
		stepsAsc.append(stepsDesc.at(i));

	// Extract plateau start vertices: first point + each point where y changed vertically
	QList<QPair<double, double>> plateaus;
	for (int i = 0; i < pts.size(); ++i) {
		const QVariantMap pm = pts.at(i).toMap();
		const double px = pm.value("x").toDouble();
		const double py = pm.value("y").toDouble();
		if (plateaus.isEmpty()) {
			plateaus.append({ px, py });
		} else if (qAbs(py - plateaus.last().second) > 0.01) {
			plateaus.append({ px, py });
		}
	}

	QVariantList nodes;
	const bool exactStepsMatch = (!stepsAsc.isEmpty() && plateaus.size() == stepsAsc.size());
	for (int i = 0; i < plateaus.size(); ++i) {
		const double px = plateaus.at(i).first;
		const double py = plateaus.at(i).second;
		QVariantMap node;
		node["x"] = px;
		node["y"] = py;
		if (exactStepsMatch) {
			const QVariantMap sm = stepsAsc.at(i).toMap();
			node["date"] = sm.value("date").toString();
			node["price"] = sm.value("price").toString();
			node["discountText"] = sm.value("discountText").toString();
			node["stepIndex"] = stepsDesc.size() - 1 - i;
		} else if (i < stepsAsc.size()) {
			const QVariantMap sm = stepsAsc.at(i).toMap();
			node["date"] = sm.value("date").toString();
			node["price"] = sm.value("price").toString();
			node["discountText"] = sm.value("discountText").toString();
			node["stepIndex"] = stepsDesc.size() - 1 - i;
		} else {
			node["date"] = dateForX(px);
			node["price"] = priceForY(py);
			node["discountText"] = QString();
			node["stepIndex"] = -1;
		}
		node["onSale"] = !node.value("discountText").toString().isEmpty() || isOnSaleAt(px + 0.5);
		node["isLatest"] = false;
		nodes.append(node);
	}

	// Add final right-edge current point if it extends past the last plateau vertex
	const QVariantMap lastPt = pts.last().toMap();
	const double lastX = lastPt.value("x").toDouble();
	const double lastY = lastPt.value("y").toDouble();
	if (nodes.isEmpty() || qAbs(lastX - nodes.last().toMap().value("x").toDouble()) > 4.0) {
		QVariantMap tail;
		tail["x"] = lastX;
		tail["y"] = lastY;
		tail["date"] = translatePsdbDateZh(xEndRaw);
		if (!nodes.isEmpty()) {
			const QVariantMap prev = nodes.last().toMap();
			tail["price"] = prev.value("price").toString();
			tail["discountText"] = prev.value("discountText").toString();
			tail["onSale"] = prev.value("onSale").toBool();
			tail["stepIndex"] = prev.value("stepIndex").toInt();
		} else {
			tail["price"] = priceForY(lastY);
			tail["discountText"] = QString();
			tail["onSale"] = isOnSaleAt(lastX);
			tail["stepIndex"] = -1;
		}
		tail["isLatest"] = true;
		nodes.append(tail);
	} else if (!nodes.isEmpty()) {
		QVariantMap lastNode = nodes.last().toMap();
		lastNode["isLatest"] = true;
		nodes[nodes.size() - 1] = lastNode;
	}

	return nodes;
}

QVariantList parsePsdbStoreCells(const QString &sectionHtml)
{
	QVariantList out;
	static const QRegularExpression cellRe(QStringLiteral("<a\\s+class=\"coverage-cell\\s+([^\"]*)\"\\s+href=\"/charts/([A-Z0-9]+)\"[^>]*>(.*?)</a>"),
	                                       QRegularExpression::DotMatchesEverythingOption);
	auto it = cellRe.globalMatch(sectionHtml);
	while (it.hasNext()) {
		const auto m = it.next();
		const QString cls = m.captured(1);
		const QString code = m.captured(2);
		const QString inner = m.captured(3);

		QString tier;
		static const QRegularExpression tierRe(QStringLiteral("tile-(t\\d+)"));
		const auto tm = tierRe.match(cls);
		if (tm.hasMatch())
			tier = tm.captured(1);

		static const QRegularExpression nameRe(QStringLiteral("<span\\s+class=\"name\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
		const QString name = decodePsdbHtmlText(nameRe.match(inner).captured(1));

		static const QRegularExpression pillRe(QStringLiteral("<span\\s+class=\"pill\">(.*?)</span>"));
		const QString rank = decodePsdbHtmlText(pillRe.match(inner).captured(1));

		QString moveDir = QStringLiteral("same");
		QString moveDelta;
		static const QRegularExpression mvRe(QStringLiteral("<span\\s+class=\"mv\\s+mv-(up|down|same|new)\"[^>]*>(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
		const auto mm = mvRe.match(inner);
		if (mm.hasMatch()) {
			moveDir = mm.captured(1);
			moveDelta = decodePsdbHtmlText(mm.captured(2));
		}

		if (name.isEmpty() && rank.isEmpty())
			continue;

		QVariantMap item;
		item["storeCode"] = code;
		item["storeName"] = translateStoreCountryZh(code, name);
		item["rank"] = rank;
		item["moveDir"] = moveDir;
		item["moveDelta"] = moveDelta;
		item["tier"] = tier;
		out.append(item);
	}
	return out;
}

QVariantMap parsePsdbHomeHtml(const QString &html, const StoreLocaleInfo &locInfo)
{
	QVariantMap home;
	home["storeRegion"] = locInfo.region;
	home["storeRegionLabel"] = locInfo.label;
	home["fetchedAtText"] = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));

	// Spotlights: h3-lead, h3-month, h3-door cards
	QVariantList spotlights;
	{
		static const QRegularExpression leadRe(QStringLiteral("<a\\s+class=\"h3-lead\"\\s+href=\"/games/(\\d+)\"[^>]*>(.*?)</a>"),
		                                       QRegularExpression::DotMatchesEverythingOption);
		const auto m = leadRe.match(html);
		if (m.hasMatch()) {
			const QString inner = m.captured(2);
			static const QRegularExpression imgRe(QStringLiteral("<img[^>]+src=\"([^\"]+)\""));
			static const QRegularExpression flagRe(QStringLiteral("<span\\s+class=\"ft-flag[^\"]*\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
			static const QRegularExpression kRe(QStringLiteral("<span\\s+class=\"h3-k\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
			static const QRegularExpression nameRe(QStringLiteral("<span\\s+class=\"h3-lead-name\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
			QVariantMap card;
			card["conceptId"] = m.captured(1);
			card["coverUrl"] = normalizePsdbUrl(imgRe.match(inner).captured(1));
			card["title"] = decodePsdbHtmlText(nameRe.match(inner).captured(1));
			card["kicker"] = translateEnglishTextToZh(decodePsdbHtmlText(kRe.match(inner).captured(1)));
			card["badge"] = translateEnglishTextToZh(decodePsdbHtmlText(flagRe.match(inner).captured(1)));
			card["kind"] = QStringLiteral("lead");
			if (!card["title"].toString().isEmpty())
				spotlights.append(card);
		}
	}
	{
		static const QRegularExpression monthRe(QStringLiteral("<a\\s+class=\"h3-month\"\\s+href=\"/games/(\\d+)\"[^>]*>(.*?)</a>"),
		                                        QRegularExpression::DotMatchesEverythingOption);
		const auto m = monthRe.match(html);
		if (m.hasMatch()) {
			const QString inner = m.captured(2);
			static const QRegularExpression imgRe(QStringLiteral("<img[^>]+src=\"([^\"]+)\""));
			static const QRegularExpression flagRe(QStringLiteral("<span\\s+class=\"ft-flag[^\"]*\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
			static const QRegularExpression kRe(QStringLiteral("<span\\s+class=\"h3-k\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
			static const QRegularExpression capRe(QStringLiteral("<span\\s+class=\"h3-c(?:ap|n|name)[^\"]*\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
			static const QRegularExpression altRe(QStringLiteral("alt=\"([^\"]+?)(?: cover art)?\""));
			QString title = decodePsdbHtmlText(capRe.match(inner).captured(1));
			if (title.isEmpty())
				title = decodePsdbHtmlText(altRe.match(inner).captured(1));
			QVariantMap card;
			card["conceptId"] = m.captured(1);
			card["coverUrl"] = normalizePsdbUrl(imgRe.match(inner).captured(1));
			card["title"] = title;
			card["kicker"] = translateEnglishTextToZh(decodePsdbHtmlText(kRe.match(inner).captured(1)));
			card["badge"] = translateEnglishTextToZh(decodePsdbHtmlText(flagRe.match(inner).captured(1)));
			card["kind"] = QStringLiteral("month");
			if (!card["title"].toString().isEmpty())
				spotlights.append(card);
		}
	}
	{
		static const QRegularExpression doorRe(QStringLiteral("<a\\s+class=\"h3-door\"\\s+href=\"/games/(\\d+)\"[^>]*>(.*?)</a>"),
		                                       QRegularExpression::DotMatchesEverythingOption);
		auto it = doorRe.globalMatch(html);
		while (it.hasNext() && spotlights.size() < 6) {
			const auto m = it.next();
			const QString inner = m.captured(2);
			static const QRegularExpression imgRe(QStringLiteral("<img[^>]+src=\"([^\"]+)\""));
			static const QRegularExpression kRe(QStringLiteral("<span\\s+class=\"h3-k\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
			static const QRegularExpression dnRe(QStringLiteral("<span\\s+class=\"h3-dn\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
			static const QRegularExpression lnRe(QStringLiteral("<span\\s+class=\"h3-ln[^\"]*\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
			QVariantMap card;
			card["conceptId"] = m.captured(1);
			card["coverUrl"] = normalizePsdbUrl(imgRe.match(inner).captured(1));
			card["kicker"] = translateEnglishTextToZh(decodePsdbHtmlText(kRe.match(inner).captured(1)));
			card["title"] = decodePsdbHtmlText(dnRe.match(inner).captured(1));
			card["badge"] = translateEnglishTextToZh(decodePsdbHtmlText(lnRe.match(inner).captured(1)));
			card["kind"] = QStringLiteral("door");
			if (!card["title"].toString().isEmpty())
				spotlights.append(card);
		}
	}
	home["spotlights"] = spotlights;

	// World regions: "What the world is buying" tabs
	QVariantList worldRegions;
	{
		QHash<QString, QString> regionNames;
		static const QRegularExpression optRe(QStringLiteral("<option\\s+value=\"(h3-w-\\d+)\"[^>]*>(.*?)</option>"));
		auto optIt = optRe.globalMatch(html);
		while (optIt.hasNext()) {
			const auto m = optIt.next();
			regionNames.insert(m.captured(1), decodePsdbHtmlText(m.captured(2)));
		}

		static const QRegularExpression viewRe(QStringLiteral("<div\\s+class=\"h3-wview\"\\s+id=\"(h3-w-\\d+)\"[^>]*>(.*?)</div>"),
		                                       QRegularExpression::DotMatchesEverythingOption);
		auto vIt = viewRe.globalMatch(html);
		while (vIt.hasNext()) {
			const auto vm = vIt.next();
			const QString vid = vm.captured(1);
			const QString vBody = vm.captured(2);
			QVariantList games;
			static const QRegularExpression itemRe(QStringLiteral("<li><a\\s+href=\"/games/(\\d+)\"[^>]*>(.*?)</a></li>"),
			                                       QRegularExpression::DotMatchesEverythingOption);
			auto gIt = itemRe.globalMatch(vBody);
			while (gIt.hasNext() && games.size() < 24) {
				const auto gm = gIt.next();
				const QString gInner = gm.captured(2);
				static const QRegularExpression imgRe(QStringLiteral("<img[^>]+src=\"([^\"]+)\""));
				static const QRegularExpression rankRe(QStringLiteral("<b\\s+class=\"num\">(\\d+)</b>"));
				static const QRegularExpression nameRe(QStringLiteral("<span\\s+class=\"h3-wn\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
				QVariantMap g;
				g["conceptId"] = gm.captured(1);
				g["coverUrl"] = normalizePsdbUrl(imgRe.match(gInner).captured(1));
				g["rank"] = rankRe.match(gInner).captured(1).toInt();
				g["title"] = decodePsdbHtmlText(nameRe.match(gInner).captured(1));
				if (!g["title"].toString().isEmpty())
					games.append(g);
			}
			if (!games.isEmpty()) {
				QVariantMap regMap;
				regMap["id"] = vid;
				regMap["label"] = translateRegionNameZh(regionNames.value(vid, vid));
				regMap["games"] = games;
				worldRegions.append(regMap);
			}
		}
	}
	home["worldRegions"] = worldRegions;

	// Local store top sellers ("What {Store} is buying", id="sc-buy")
	QVariantList localBestSellers;
	const int buyIdx = html.indexOf(QStringLiteral("id=\"sc-buy\""));
	if (buyIdx >= 0) {
		const int endIdx = html.indexOf(QStringLiteral("</section>"), buyIdx);
		const QString sub = html.mid(buyIdx, endIdx > buyIdx ? endIdx - buyIdx : 8000);
		static const QRegularExpression rowRe(QStringLiteral("<li><a\\s+href=\"/games/(\\d+)\"[^>]*>(.*?)</a></li>"),
		                                      QRegularExpression::DotMatchesEverythingOption);
		auto it = rowRe.globalMatch(sub);
		while (it.hasNext() && localBestSellers.size() < 15) {
			const auto m = it.next();
			const QString inner = m.captured(2);
			static const QRegularExpression nRe(QStringLiteral("<span\\s+class=\"sc-n\">(\\d+)</span>"));
			static const QRegularExpression imgRe(QStringLiteral("<img[^>]+src=\"([^\"]+)\""));
			static const QRegularExpression nameRe(QStringLiteral("<span\\s+class=\"sc-name\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
			QVariantMap item;
			item["conceptId"] = m.captured(1);
			item["rank"] = nRe.match(inner).captured(1).toInt();
			item["coverUrl"] = normalizePsdbUrl(imgRe.match(inner).captured(1));
			item["title"] = decodePsdbHtmlText(nameRe.match(inner).captured(1));
			if (!item["title"].toString().isEmpty())
				localBestSellers.append(item);
		}
	}
	home["localBestSellers"] = localBestSellers;

	// Best deals in store ("Best deals in {Store} this week", data-k-off / sc-rows)
	QVariantList localBestDeals;
	const int dealsIdx = html.indexOf(QStringLiteral("data-track=\"home-story-deals-game\""));
	if (dealsIdx >= 0) {
		const int secStart = qMax(0, dealsIdx - 600);
		const int secEnd = html.indexOf(QStringLiteral("</section>"), dealsIdx);
		const QString sub = html.mid(secStart, secEnd > secStart ? secEnd - secStart : 12000);
		static const QRegularExpression rowRe(QStringLiteral("<li><a\\s+href=\"/games/(\\d+)\"[^>]*>(.*?)</a></li>"),
		                                      QRegularExpression::DotMatchesEverythingOption);
		auto it = rowRe.globalMatch(sub);
		while (it.hasNext() && localBestDeals.size() < 20) {
			const auto m = it.next();
			const QString inner = m.captured(2);
			static const QRegularExpression imgRe(QStringLiteral("<img[^>]+src=\"([^\"]+)\""));
			static const QRegularExpression nameRe(QStringLiteral("<span\\s+class=\"sc-name\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
			static const QRegularExpression priceRe(QStringLiteral("<b>(.*?)</b>"), QRegularExpression::DotMatchesEverythingOption);
			static const QRegularExpression discRe(QStringLiteral("data-badge=\"discount\"[^>]*>(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
			QVariantMap item;
			item["conceptId"] = m.captured(1);
			item["coverUrl"] = normalizePsdbUrl(imgRe.match(inner).captured(1));
			item["title"] = decodePsdbHtmlText(nameRe.match(inner).captured(1));
			item["priceText"] = decodePsdbHtmlText(priceRe.match(inner).captured(1));
			item["discountText"] = decodePsdbHtmlText(discRe.match(inner).captured(1));
			if (!item["title"].toString().isEmpty())
				localBestDeals.append(item);
		}
	}
	home["localBestDeals"] = localBestDeals;

	// Top rated in 2026
	QVariantList topRated;
	const int ratedIdx = html.indexOf(QStringLiteral("class=\"h3-rated-list\""));
	if (ratedIdx >= 0) {
		const int endIdx = html.indexOf(QStringLiteral("</ol>"), ratedIdx);
		const QString sub = html.mid(ratedIdx, endIdx > ratedIdx ? endIdx - ratedIdx : 12000);
		static const QRegularExpression rowRe(QStringLiteral("<li><a\\s+href=\"/games/(\\d+)\"[^>]*>(.*?)</a></li>"),
		                                      QRegularExpression::DotMatchesEverythingOption);
		auto it = rowRe.globalMatch(sub);
		while (it.hasNext() && topRated.size() < 20) {
			const auto m = it.next();
			const QString inner = m.captured(2);
			static const QRegularExpression imgRe(QStringLiteral("<img[^>]+src=\"([^\"]+)\""));
			static const QRegularExpression rtRe(QStringLiteral("<b\\s+class=\"h3-rt[^\"]*\">(.*?)</b>"), QRegularExpression::DotMatchesEverythingOption);
			static const QRegularExpression rnRe(QStringLiteral("<span\\s+class=\"h3-rn\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
			static const QRegularExpression rcRe(QStringLiteral("<small\\s+class=\"h3-rc[^\"]*\">(.*?)</small>"), QRegularExpression::DotMatchesEverythingOption);
			QVariantMap item;
			item["conceptId"] = m.captured(1);
			item["coverUrl"] = normalizePsdbUrl(imgRe.match(inner).captured(1));
			item["ratingText"] = decodePsdbHtmlText(rtRe.match(inner).captured(1));
			item["title"] = decodePsdbHtmlText(rnRe.match(inner).captured(1));
			item["reviewsText"] = translateEnglishTextToZh(decodePsdbHtmlText(rcRe.match(inner).captured(1)));
			if (!item["title"].toString().isEmpty())
				topRated.append(item);
		}
	}
	home["topRated"] = topRated;

	return home;
}

QVariantMap parsePsdbGameHtml(const QString &html, const QString &conceptId, const StoreLocaleInfo &locInfo)
{
	QVariantMap psdb;
	psdb["conceptId"] = conceptId;
	psdb["psStoreDbUrl"] = QStringLiteral("https://ps-store-db.live/games/%1?store=%2").arg(conceptId, locInfo.region);

	// Title & cover inside <article class="gh">
	static const QRegularExpression h1Re(QStringLiteral("<h1\\s+class=\"gh-title\">(.*?)</h1>"), QRegularExpression::DotMatchesEverythingOption);
	psdb["psdbTitle"] = decodePsdbHtmlText(h1Re.match(html).captured(1));

	static const QRegularExpression coverRe(QStringLiteral("<img\\s+src=\"([^\"]+)\"[^>]*class=\"gh-cover\""));
	psdb["psdbCoverUrl"] = normalizePsdbUrl(coverRe.match(html).captured(1));

	// Facts (Developer, Publisher, Platform, Genres, Released)
	QString developer;
	QString publisher;
	QStringList psdbTags;
	const int factsIdx = html.indexOf(QStringLiteral("class=\"gh-facts\""));
	if (factsIdx >= 0) {
		const int factsEnd = html.indexOf(QStringLiteral("</div>"), factsIdx);
		const QString sub = html.mid(factsIdx, factsEnd > factsIdx ? factsEnd - factsIdx : 2500);
		static const QRegularExpression kvRe(
			QStringLiteral("<span\\s+class=\"gh-fact[^\"]*\"[^>]*>\\s*<span\\s+class=\"gh-fact-k\">(.*?)</span>\\s*<span\\s+class=\"gh-fact-v\">(.*?)</span>\\s*</span>"),
			QRegularExpression::DotMatchesEverythingOption);
		auto kvIt = kvRe.globalMatch(sub);
		while (kvIt.hasNext()) {
			const auto m = kvIt.next();
			const QString k = decodePsdbHtmlText(m.captured(1));
			const QString v = decodePsdbHtmlText(m.captured(2));
			if (k.compare(QLatin1String("Developer"), Qt::CaseInsensitive) == 0)
				developer = v;
			else if (k.compare(QLatin1String("Publisher"), Qt::CaseInsensitive) == 0)
				publisher = v;
		}
		static const QRegularExpression plainFactRe(
			QStringLiteral("<span\\s+class=\"gh-fact(?:\\s+(?!is-pub)[^\"]*)?\">([^<]+)</span>"));
		auto pfIt = plainFactRe.globalMatch(sub);
		while (pfIt.hasNext()) {
			const QString rawTag = decodePsdbHtmlText(pfIt.next().captured(1));
			const QString zhTag = translatePsdbTagZh(rawTag);
			if (!zhTag.isEmpty() && !psdbTags.contains(zhTag))
				psdbTags.append(zhTag);
		}
	}
	psdb["developer"] = developer;
	psdb["psdbPublisher"] = publisher;
	psdb["psdbTags"] = psdbTags;

	// Buy link & psdb price hint
	static const QRegularExpression buyRe(QStringLiteral("<a\\s+class=\"btn-primary\\s+gh-buy\"\\s+href=\"([^\"]+)\"[^>]*>.*?<span\\s+class=\"buy-price\"[^>]*>(.*?)</span></a>"),
	                                      QRegularExpression::DotMatchesEverythingOption);
	const auto bm = buyRe.match(html);
	if (bm.hasMatch()) {
		psdb["buyUrl"] = normalizePsdbUrl(bm.captured(1));
		const QString priceHtml = bm.captured(2);
		static const QRegularExpression sRe(QStringLiteral("<s>(.*?)</s>"), QRegularExpression::DotMatchesEverythingOption);
		const auto sm = sRe.match(priceHtml);
		QString wasStr;
		if (sm.hasMatch()) {
			wasStr = decodePsdbHtmlText(sm.captured(1));
			wasStr.remove(QRegularExpression(QStringLiteral("^was\\s+"), QRegularExpression::CaseInsensitiveOption));
		}
		QString nowHtml = priceHtml;
		nowHtml.remove(sRe);
		psdb["psdbNowPrice"] = decodePsdbHtmlText(nowHtml);
		psdb["psdbWasPrice"] = wasStr.trimmed();
	}

	// Board stats ("Chart status", "Top 10 today")
	QVariantList chartStats;
	{
		static const QRegularExpression statRe(QStringLiteral("<div\\s+class=\"gh-stat[^\"]*\">.*?<i>(.*?)</i><b>(.*?)</b></div>"),
		                                       QRegularExpression::DotMatchesEverythingOption);
		auto it = statRe.globalMatch(html);
		while (it.hasNext() && chartStats.size() < 4) {
			const auto m = it.next();
			QString lbl = decodePsdbHtmlText(m.captured(1));
			QString val = decodePsdbHtmlText(m.captured(2));
			if (lbl.compare(QLatin1String("Chart status"), Qt::CaseInsensitive) == 0)
				lbl = QStringLiteral("榜单状态");
			else if (lbl.compare(QLatin1String("Top 10 today"), Qt::CaseInsensitive) == 0)
				lbl = QStringLiteral("今日前十覆盖率");
			else if (lbl.compare(QLatin1String("Peak rank"), Qt::CaseInsensitive) == 0)
				lbl = QStringLiteral("历史最高排名");
			else if (lbl.compare(QLatin1String("Preorder status"), Qt::CaseInsensitive) == 0)
				lbl = QStringLiteral("预购热度");
			else if (lbl.compare(QLatin1String("Most anticipated"), Qt::CaseInsensitive) == 0)
				lbl = QStringLiteral("最受期待排名");
			else if (lbl.compare(QLatin1String("Top 10 on preorders"), Qt::CaseInsensitive) == 0)
				lbl = QStringLiteral("预购前十覆盖率");
			else if (lbl.compare(QLatin1String("Preload"), Qt::CaseInsensitive) == 0)
				lbl = QStringLiteral("预载开放时间");

			if (val.compare(QLatin1String("Selling widely"), Qt::CaseInsensitive) == 0)
				val = QStringLiteral("全球多区热销中");
			else if (val.compare(QLatin1String("Hot right now"), Qt::CaseInsensitive) == 0)
				val = QStringLiteral("当前火热畅销");
			else if (val.compare(QLatin1String("Steady seller"), Qt::CaseInsensitive) == 0)
				val = QStringLiteral("长期稳定在榜");
			else if (val.compare(QLatin1String("Rising"), Qt::CaseInsensitive) == 0)
				val = QStringLiteral("排名上升中");
			else if (val.compare(QLatin1String("Extremely strong preorders"), Qt::CaseInsensitive) == 0)
				val = QStringLiteral("预购极其火爆");
			else if (val.compare(QLatin1String("Strong preorders"), Qt::CaseInsensitive) == 0)
				val = QStringLiteral("预购热度强劲");
			else if (val.contains(QLatin1String("days before release"), Qt::CaseInsensitive))
				val.replace(QRegularExpression(QStringLiteral("^(\\d+)\\s+days before release$"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("发售前 \\1 天开放"));
			else if (val.contains(QLatin1String("of stores"), Qt::CaseInsensitive))
				val.replace(QLatin1String("of stores"), QStringLiteral("的区服"), Qt::CaseInsensitive);

			QVariantMap sm;
			sm["label"] = lbl;
			sm["value"] = val;
			chartStats.append(sm);
		}
	}
	psdb["chartStats"] = chartStats;

	// PlayStation rating on psdb
	const int ratIdx = html.indexOf(QStringLiteral("class=\"gh-rating\""));
	if (ratIdx >= 0) {
		const QString rSub = html.mid(ratIdx, 900);
		static const QRegularExpression bRe(QStringLiteral("<b>([0-9.]+)"));
		static const QRegularExpression cntRe(QStringLiteral("<small>([0-9,]+)\\s+ratings</small>"));
		const auto rm = bRe.match(rSub);
		if (rm.hasMatch())
			psdb["psdbRating"] = rm.captured(1).toDouble();
		const auto cm = cntRe.match(rSub);
		if (cm.hasMatch()) {
			QString numStr = cm.captured(1);
			numStr.remove(QLatin1Char(','));
			psdb["psdbRatingCount"] = numStr.toLongLong();
		}
	}

	// Key highlights
	QStringList keyHighlights;
	const int khIdx = html.indexOf(QStringLiteral("class=\"story-points\""));
	if (khIdx >= 0) {
		const int khEnd = html.indexOf(QStringLiteral("</ul>"), khIdx);
		const QString sub = html.mid(khIdx, khEnd > khIdx ? khEnd - khIdx : 3000);
		static const QRegularExpression liRe(QStringLiteral("<li>(.*?)</li>"), QRegularExpression::DotMatchesEverythingOption);
		auto it = liRe.globalMatch(sub);
		while (it.hasNext()) {
			const QString txt = translateEnglishTextToZh(decodePsdbHtmlText(it.next().captured(1)));
			if (!txt.isEmpty())
				keyHighlights.append(txt);
		}
	}
	psdb["keyHighlights"] = keyHighlights;

	// Official sales
	static const QRegularExpression salesRe(QStringLiteral("<p\\s+class=\"official-sales\">(.*?)</p>"), QRegularExpression::DotMatchesEverythingOption);
	const auto osm = salesRe.match(html);
	if (osm.hasMatch()) {
		QString txt = decodePsdbHtmlText(osm.captured(1));
		txt.remove(QRegularExpression(QStringLiteral("^Official sales:\\s*"), QRegularExpression::CaseInsensitiveOption));
		static const QRegularExpression osRe(QStringLiteral("^([0-9.]+)\\s+million\\s+(shipped|sold).*?(?:as of\\s+([^,]+))?(?:,\\s*stated by\\s+(.+))?$"), QRegularExpression::CaseInsensitiveOption);
		const auto m = osRe.match(txt);
		if (m.hasMatch()) {
			const QString milStr = m.captured(1);
			const QString verbZh = (m.captured(2).compare(QLatin1String("shipped"), Qt::CaseInsensitive) == 0) ? QStringLiteral("出货") : QStringLiteral("售出");
			const QString dateZh = !m.captured(3).isEmpty() ? translatePsdbDateZh(m.captured(3)) : QString();
			const QString srcStr = m.captured(4).trimmed();
			QString zh = QStringLiteral("全平台累计%1约 %2 百万份").arg(verbZh, milStr);
			if (!dateZh.isEmpty())
				zh += QStringLiteral("（截至 %1").arg(dateZh) + (!srcStr.isEmpty() ? QStringLiteral("，来源：%1）").arg(srcStr) : QStringLiteral("）"));
			else if (!srcStr.isEmpty())
				zh += QStringLiteral("（来源：%1）").arg(srcStr);
			txt = zh;
		}
		psdb["officialSales"] = txt;
	}

	// Where it sells (Continent tiles)
	static const QRegularExpression rgLineRe(QStringLiteral("<p\\s+class=\"rg-line\">(.*?)</p>"), QRegularExpression::DotMatchesEverythingOption);
	psdb["whereItSellsLine"] = translateEnglishTextToZh(decodePsdbHtmlText(rgLineRe.match(html).captured(1)));

	QVariantList regionTiles;
	const int rgMapIdx = html.indexOf(QStringLiteral("class=\"rg-map\""));
	if (rgMapIdx >= 0) {
		const int rgEnd = html.indexOf(QStringLiteral("<script>"), rgMapIdx);
		const QString sub = html.mid(rgMapIdx, rgEnd > rgMapIdx ? rgEnd - rgMapIdx : 8000);
		static const QRegularExpression tileRe(QStringLiteral("<div\\s+class=\"rg-tile\\s+([^\"]*)\"[^>]*>(.*?)</div>"),
		                                       QRegularExpression::DotMatchesEverythingOption);
		auto it = tileRe.globalMatch(sub);
		while (it.hasNext()) {
			const auto tm = it.next();
			const QString cls = tm.captured(1);
			const QString inner = tm.captured(2);
			static const QRegularExpression nmRe(QStringLiteral("<span\\s+class=\"rg-tile-name\">(.*?)</span>"));
			static const QRegularExpression rkRe(QStringLiteral("<b>(.*?)</b>"));
			static const QRegularExpression subRe(QStringLiteral("<small>(.*?)</small>"));
			static const QRegularExpression dotRe(QStringLiteral("aria-label=\"([^\"]+)\""));
			QStringList tipList;
			const int dotsPos = inner.indexOf(QStringLiteral("class=\"rg-dots\""));
			if (dotsPos >= 0) {
				auto dit = dotRe.globalMatch(inner.mid(dotsPos));
				while (dit.hasNext() && tipList.size() < 6) {
					const QString lbl = dit.next().captured(1).trimmed();
					if (!lbl.endsWith(QLatin1String("stores")))
						tipList.append(lbl);
				}
			}
			QVariantMap tile;
			tile["name"] = translateRegionNameZh(decodePsdbHtmlText(nmRe.match(inner).captured(1)));
			tile["rankText"] = decodePsdbHtmlText(rkRe.match(inner).captured(1));
			const QString subTxt = decodePsdbHtmlText(subRe.match(inner).captured(1));
			tile["sublabel"] = (subTxt.compare(QLatin1String("average"), Qt::CaseInsensitive) == 0) ? QStringLiteral("平均排名") : subTxt;
			tile["tier"] = cls.contains(QLatin1String("is-t1")) ? QStringLiteral("t1")
			             : (cls.contains(QLatin1String("is-t2")) ? QStringLiteral("t2") : QStringLiteral("t3"));
			tile["topStores"] = translatePlacesTextZh(tipList.join(QStringLiteral(" · ")));
			if (!tile["name"].toString().isEmpty())
				regionTiles.append(tile);
		}
	}
	psdb["regionSummaryTiles"] = regionTiles;

	// Featured stores & Other stores chart ranks
	const int featIdx = html.indexOf(QStringLiteral("Featured stores</h3>"));
	const int otherIdx = html.indexOf(QStringLiteral("Other stores</h3>"));
	const int journeyIdx = html.indexOf(QStringLiteral("journey and insights"));
	if (featIdx >= 0) {
		const int featEnd = (otherIdx > featIdx) ? otherIdx : ((journeyIdx > featIdx) ? journeyIdx : featIdx + 16000);
		psdb["featuredStores"] = parsePsdbStoreCells(html.mid(featIdx, featEnd - featIdx));
	}
	if (otherIdx >= 0) {
		const int otherEnd = (journeyIdx > otherIdx) ? journeyIdx : (otherIdx + 24000);
		psdb["otherStores"] = parsePsdbStoreCells(html.mid(otherIdx, otherEnd - otherIdx));
	}

	// Journey & insights points
	QStringList journeyPoints;
	const int dpIdx = html.indexOf(QStringLiteral("class=\"dp-points\""));
	if (dpIdx >= 0) {
		const int dpEnd = html.indexOf(QStringLiteral("</ul>"), dpIdx);
		const QString sub = html.mid(dpIdx, dpEnd > dpIdx ? dpEnd - dpIdx : 4000);
		static const QRegularExpression liRe(QStringLiteral("<li>(.*?)</li>"), QRegularExpression::DotMatchesEverythingOption);
		auto it = liRe.globalMatch(sub);
		while (it.hasNext()) {
			const QString txt = translateEnglishTextToZh(decodePsdbHtmlText(it.next().captured(1)));
			if (!txt.isEmpty())
				journeyPoints.append(txt);
		}
	}
	psdb["journeyPoints"] = journeyPoints;

	// Launch stage milestone & competitor comparison (<section class="ev" id="launch">)
	const int evIdx = html.indexOf(QStringLiteral("<section class=\"ev\""));
	if (evIdx >= 0) {
		const int evEnd = html.indexOf(QStringLiteral("</section>"), evIdx);
		const QString evSub = html.mid(evIdx, evEnd > evIdx ? evEnd - evIdx : 6000);
		QVariantMap launch;

		QVariantList steps;
		static const QRegularExpression stepLiRe(QStringLiteral("<li\\s+class=\"([^\"]*)\"[^>]*><b>(.*?)</b>(.*?)</li>"),
		                                         QRegularExpression::DotMatchesEverythingOption);
		auto sit = stepLiRe.globalMatch(evSub);
		while (sit.hasNext()) {
			const auto sm = sit.next();
			const QString cls = sm.captured(1);
			QString lbl = decodePsdbHtmlText(sm.captured(2));
			if (lbl.compare(QLatin1String("Preorders"), Qt::CaseInsensitive) == 0)
				lbl = QStringLiteral("预购期");
			else if (lbl.compare(QLatin1String("Launch week"), Qt::CaseInsensitive) == 0)
				lbl = QStringLiteral("发售首周");
			else if (lbl.compare(QLatin1String("After launch"), Qt::CaseInsensitive) == 0)
				lbl = QStringLiteral("发售后");
			QString dt = decodePsdbHtmlText(sm.captured(3));
			dt.replace(QRegularExpression(QStringLiteral("^Until\\s+"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("截至 "));
			dt.replace(QRegularExpression(QStringLiteral("^From\\s+"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("起自 "));
			dt.replace(QStringLiteral(" to "), QStringLiteral(" 至 "), Qt::CaseInsensitive);
			dt = translateMonthYearZh(dt);
			QVariantMap stMap;
			stMap["label"] = lbl;
			stMap["dateText"] = dt;
			stMap["state"] = cls.contains(QLatin1String("is-now")) ? QStringLiteral("now")
			               : (cls.contains(QLatin1String("is-done")) ? QStringLiteral("done") : QStringLiteral("todo"));
			steps.append(stMap);
		}
		launch["steps"] = steps;

		static const QRegularExpression evHRe(QStringLiteral("<h2[^>]*id=\"ev-h\"[^>]*>(.*?)</h2>"), QRegularExpression::DotMatchesEverythingOption);
		QString evH = decodePsdbHtmlText(evHRe.match(evSub).captured(1));
		static const QRegularExpression num1DayRe(QStringLiteral("^Number\\s+1\\s+in\\s+(\\d+)\\s+of\\s+(\\d+)\\s+stores\\s+on\\s+day\\s+(\\d+)$"),
		                                          QRegularExpression::CaseInsensitiveOption);
		if (const auto nhm = num1DayRe.match(evH); nhm.hasMatch())
			evH = QStringLiteral("发售第 %3 天在 %2 个区服中的 %1 个登顶第 1").arg(nhm.captured(1), nhm.captured(2), nhm.captured(3));
		else
			evH = translateEnglishTextToZh(evH);
		launch["headline"] = evH;

		static const QRegularExpression evSubRe(QStringLiteral("<p\\s+class=\"ev-sub\"[^>]*>(.*?)</p>"), QRegularExpression::DotMatchesEverythingOption);
		QString evSubTxt = decodePsdbHtmlText(evSubRe.match(evSub).captured(1));
		evSubTxt.replace(QStringLiteral("Compared with "), QStringLiteral("对比作品："), Qt::CaseInsensitive);
		evSubTxt.replace(QStringLiteral(", released "), QStringLiteral("（发售于 "), Qt::CaseInsensitive);
		evSubTxt.replace(QRegularExpression(QStringLiteral("^Released\\s+"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("发售于 "));
		if (evSubTxt.contains(QStringLiteral("（发售于 ")) && evSubTxt.endsWith(QLatin1Char('.'))) {
			evSubTxt.chop(1);
			evSubTxt.append(QStringLiteral("）"));
		}
		launch["subtitle"] = translateMonthYearZh(evSubTxt);

		const int figIdx = evSub.indexOf(QStringLiteral("class=\"cmp-table\""));
		if (figIdx >= 0) {
			const int figEnd = evSub.indexOf(QStringLiteral("</table>"), figIdx);
			const QString tblSub = evSub.mid(figIdx, figEnd > figIdx ? figEnd - figIdx : 3000);
			static const QRegularExpression thHeadRe(QStringLiteral("<thead>\\s*<tr>\\s*<th>.*?</th>\\s*<th>(.*?)</th>\\s*<th>(.*?)</th>"),
			                                         QRegularExpression::DotMatchesEverythingOption);
			if (const auto thm = thHeadRe.match(tblSub); thm.hasMatch()) {
				launch["gameA"] = decodePsdbHtmlText(thm.captured(1));
				launch["gameB"] = decodePsdbHtmlText(thm.captured(2));
			}
			QVariantList cmpRows;
			const int tbPos = tblSub.indexOf(QStringLiteral("<tbody>"));
			const QString tbSub = tbPos >= 0 ? tblSub.mid(tbPos) : tblSub;
			static const QRegularExpression rowRe(QStringLiteral("<tr>\\s*<th>(.*?)</th>\\s*<td([^>]*)>(.*?)</td>\\s*<td([^>]*)>(.*?)</td>\\s*</tr>"),
			                                      QRegularExpression::DotMatchesEverythingOption);
			auto formatCell = [](QString rawTd, QString &outMain, QString &outSub) {
				static const QRegularExpression smRe(QStringLiteral("<small>(.*?)</small>"), QRegularExpression::DotMatchesEverythingOption);
				outSub = decodePsdbHtmlText(smRe.match(rawTd).captured(1));
				outSub.replace(QStringLiteral("stores"), QStringLiteral("个区服"), Qt::CaseInsensitive);
				outSub.replace(QRegularExpression(QStringLiteral("^days\\s+(\\d+)\\s+to\\s+(\\d+)$"), QRegularExpression::CaseInsensitiveOption),
				               QStringLiteral("第 \\1 - \\2 天"));
				outSub.replace(QRegularExpression(QStringLiteral("^days\\s+(\\d+)\\s+and\\s+(\\d+)$"), QRegularExpression::CaseInsensitiveOption),
				               QStringLiteral("第 \\1、\\2 天"));
				outSub.replace(QRegularExpression(QStringLiteral("^day\\s+(\\d+)$"), QRegularExpression::CaseInsensitiveOption),
				               QStringLiteral("第 \\1 天"));
				rawTd.remove(smRe);
				outMain = decodePsdbHtmlText(rawTd);
			};
			auto rit = rowRe.globalMatch(tbSub);
			while (rit.hasNext()) {
				const auto rm = rit.next();
				QString measure = decodePsdbHtmlText(rm.captured(1));
				if (measure.compare(QLatin1String("Number 1 on day 1"), Qt::CaseInsensitive) == 0)
					measure = QStringLiteral("首日登顶区服数");
				else if (measure.compare(QLatin1String("Most stores at number 1"), Qt::CaseInsensitive) == 0)
					measure = QStringLiteral("单日最多登顶数");
				else if (measure.contains(QLatin1String("Days with a number 1"), Qt::CaseInsensitive)) {
					measure.replace(QRegularExpression(QStringLiteral("^Days with a number 1,\\s*of the first\\s*(\\d+)$"), QRegularExpression::CaseInsensitiveOption),
					                QStringLiteral("前 \\1 天登顶天数"));
					measure.replace(QStringLiteral("Days with a number 1"), QStringLiteral("登顶第 1 天数"), Qt::CaseInsensitive);
				}
				QString vA, sA, vB, sB;
				formatCell(rm.captured(3), vA, sA);
				formatCell(rm.captured(5), vB, sB);
				QVariantMap cr;
				cr["label"] = measure;
				cr["valA"] = vA;
				cr["subA"] = sA;
				cr["leadA"] = rm.captured(2).contains(QLatin1String("is-lead"));
				cr["valB"] = vB;
				cr["subB"] = sB;
				cr["leadB"] = rm.captured(4).contains(QLatin1String("is-lead"));
				cmpRows.append(cr);
			}
			launch["rows"] = cmpRows;
		}

		static const QRegularExpression footRe(QStringLiteral("<div\\s+class=\"ev-foot\">\\s*<span>(.*?)</span>\\s*<a\\s+href=\"/games/(\\d+)[^\"]*\"[^>]*>(.*?)</a>"),
		                                       QRegularExpression::DotMatchesEverythingOption);
		if (const auto fm = footRe.match(evSub); fm.hasMatch()) {
			QString fn = decodePsdbHtmlText(fm.captured(1));
			fn.replace(QStringLiteral("Best sellers charts,"), QStringLiteral("畅销榜统计 ·"), Qt::CaseInsensitive);
			launch["footNote"] = translateMonthYearZh(fn);
			launch["compareConceptId"] = fm.captured(2);
			launch["compareGameTitle"] = decodePsdbHtmlText(fm.captured(3));
		}

		if (!steps.isEmpty() || !launch.value("headline").toString().isEmpty())
			psdb["launchMilestone"] = launch;
	}

	// Price history chart (SVG path + sale bands + steps)
	const int phIdx = html.indexOf(QStringLiteral("<div class=\"ph\">"));
	if (phIdx >= 0) {
		const int phEnd = html.indexOf(QStringLiteral("</section>"), phIdx);
		const QString sub = html.mid(phIdx, phEnd > phIdx ? phEnd - phIdx : 6000);

		QVariantMap ph;
		static const QRegularExpression ariaRe(QStringLiteral("aria-label=\"([^\"]+)\""));
		static const QRegularExpression pathRe(QStringLiteral("<path\\s+class=\"ph-line\"\\s+d=\"([^\"]+)\""));
		static const QRegularExpression rectRe(QStringLiteral("<rect\\s+class=\"ph-sale\"\\s+x=\"([0-9.]+)\"[^>]*width=\"([0-9.]+)\""));
		static const QRegularExpression hiRe(QStringLiteral("<span\\s+class=\"ph-y\\s+ph-hi\">(.*?)</span>"));
		static const QRegularExpression loRe(QStringLiteral("<span\\s+class=\"ph-y\\s+ph-lo\">(.*?)</span>"));
		static const QRegularExpression stRe(QStringLiteral("<span\\s+class=\"ph-x\\s+ph-start\">(.*?)</span>"));
		static const QRegularExpression enRe(QStringLiteral("<span\\s+class=\"ph-x\\s+ph-end\">(.*?)</span>"));

		const QString svgPath = pathRe.match(sub).captured(1).trimmed();
		const QString xStartRaw = decodePsdbHtmlText(stRe.match(sub).captured(1));
		const QString xEndRaw = decodePsdbHtmlText(enRe.match(sub).captured(1));

		const QVariantList chartPts = parsePsdbSvgStepPoints(svgPath);
		const QString yHighStr = decodePsdbHtmlText(hiRe.match(sub).captured(1));
		const QString yLowStr = decodePsdbHtmlText(loRe.match(sub).captured(1));
		ph["summary"] = translateEnglishTextToZh(decodePsdbHtmlText(ariaRe.match(sub).captured(1)));
		ph["svgPath"] = svgPath;
		ph["chartPoints"] = chartPts;
		ph["yHigh"] = yHighStr;
		ph["yLow"] = yLowStr;
		ph["xStart"] = translatePsdbDateZh(xStartRaw);
		ph["xEnd"] = translatePsdbDateZh(xEndRaw);
		ph["xTicks"] = buildPsdbXAxisTicksZh(xStartRaw, xEndRaw);

		QVariantList saleRects;
		auto rit = rectRe.globalMatch(sub);
		while (rit.hasNext()) {
			const auto rm = rit.next();
			QVariantMap r;
			r["x"] = rm.captured(1).toDouble();
			r["width"] = rm.captured(2).toDouble();
			saleRects.append(r);
		}
		ph["saleRects"] = saleRects;

		QVariantList steps;
		static const QRegularExpression stepRe(QStringLiteral("<li><time>(.*?)</time>\\s*<b>(.*?)</b>(?:\\s*<span\\s+class=\"ph-pct\">(.*?)</span>)?</li>"),
		                                       QRegularExpression::DotMatchesEverythingOption);
		auto sit = stepRe.globalMatch(sub);
		while (sit.hasNext()) {
			const auto sm = sit.next();
			QVariantMap stp;
			stp["date"] = translatePsdbDateZh(decodePsdbHtmlText(sm.captured(1)));
			stp["price"] = decodePsdbHtmlText(sm.captured(2));
			stp["discountText"] = decodePsdbHtmlText(sm.captured(3));
			steps.append(stp);
		}
		ph["steps"] = steps;
		QStringList yTicks;
		ph["chartNodes"] = buildPsdbChartNodes(chartPts, steps, saleRects, yHighStr, yLowStr, xStartRaw, xEndRaw, &yTicks);
		ph["yTicks"] = yTicks;
		if (!svgPath.isEmpty() || !steps.isEmpty())
			psdb["priceHistory"] = ph;
	}

	// Global prices table (all ~49 stores!)
	QVariantList globalPrices;
	const int prIdx = html.indexOf(QStringLiteral("id=\"price-rows\""));
	if (prIdx >= 0) {
		const int prEnd = html.indexOf(QStringLiteral("</details>"), prIdx);
		const QString sub = html.mid(prIdx, prEnd > prIdx ? prEnd - prIdx : 32000);
		static const QRegularExpression ptRe(
			QStringLiteral("<div\\s+class=\"coverage-cell\\s+pt-tile[^\"]*\"\\s+data-store=\"([A-Z0-9]+)\"\\s+data-where=\"([^\"]*)\"[^>]*>(.*?)</div>"),
			QRegularExpression::DotMatchesEverythingOption);
		auto it = ptRe.globalMatch(sub);
		while (it.hasNext()) {
			const auto m = it.next();
			const QString code = m.captured(1);
			const QString where = decodePsdbHtmlText(m.captured(2));
			const QString inner = m.captured(3);
			static const QRegularExpression pctRe(QStringLiteral("<span\\s+class=\"ph-pct\">(.*?)</span>"));
			static const QRegularExpression boldRe(QStringLiteral("<b>(.*?)</b>"), QRegularExpression::DotMatchesEverythingOption);
			static const QRegularExpression usdRe(QStringLiteral("<span\\s+class=\"pt-usd\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);

			const QString disc = decodePsdbHtmlText(pctRe.match(inner).captured(1));
			const QString priceTxt = decodePsdbHtmlText(boldRe.match(inner).captured(1));
			QString usdTxt = decodePsdbHtmlText(usdRe.match(inner).captured(1));
			if (usdTxt.isEmpty() && code == QLatin1String("US") && priceTxt.startsWith(QLatin1Char('$')))
				usdTxt = QStringLiteral("US") + priceTxt;
			if (priceTxt.isEmpty())
				continue;

			QVariantMap gp;
			gp["storeCode"] = code;
			gp["storeName"] = translateStoreCountryZh(code, where);
			gp["discountText"] = disc;
			gp["isOnSale"] = !disc.isEmpty();
			gp["priceText"] = priceTxt;
			gp["usdText"] = usdTxt;
			globalPrices.append(gp);
		}
	}
	psdb["globalPrices"] = globalPrices;

	// Related games ("Games like ...")
	QVariantList relatedGames;
	const int likeIdx = html.indexOf(QStringLiteral("class=\"k-wall is-like\""));
	if (likeIdx >= 0) {
		const int likeEnd = html.indexOf(QStringLiteral("</ul>"), likeIdx);
		const QString sub = html.mid(likeIdx, likeEnd > likeIdx ? likeEnd - likeIdx : 8000);
		static const QRegularExpression cardRe(QStringLiteral("<li><a\\s+class=\"k-card\"\\s+href=\"/games/(\\d+)\"[^>]*>(.*?)</a></li>"),
		                                       QRegularExpression::DotMatchesEverythingOption);
		auto it = cardRe.globalMatch(sub);
		while (it.hasNext() && relatedGames.size() < 12) {
			const auto m = it.next();
			const QString inner = m.captured(2);
			static const QRegularExpression imgRe(QStringLiteral("<img[^>]+src=\"([^\"]+)\""));
			static const QRegularExpression nmRe(QStringLiteral("<span\\s+class=\"k-card-name\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
			QVariantMap rg;
			rg["conceptId"] = m.captured(1);
			rg["coverUrl"] = normalizePsdbUrl(imgRe.match(inner).captured(1));
			rg["title"] = decodePsdbHtmlText(nmRe.match(inner).captured(1));
			if (!rg["title"].toString().isEmpty())
				relatedGames.append(rg);
		}
	}
	psdb["relatedGames"] = relatedGames;

	return psdb;
}

} // namespace

void PsnApiClient::invalidateStoreRequests()
{
	++store_home_gen_;
	++store_search_gen_;
	++store_detail_gen_;
	++store_sub_gen_;
	++store_title_resolve_gen_;
}

void PsnApiClient::loadZhTitleCache()
{
	const QString dirPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	if (dirPath.isEmpty())
		return;
	QFile f(dirPath + QStringLiteral("/ps_store_zh_hans_titles.json"));
	if (!f.open(QIODevice::ReadOnly))
		return;
	const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
	if (!doc.isObject())
		return;
	const QJsonObject obj = doc.object();
	for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
		const QString val = it.value().toString().trimmed();
		if (!it.key().isEmpty() && !val.isEmpty())
			store_zh_title_cache_.insert(it.key(), val);
	}
}

void PsnApiClient::saveZhTitleCache()
{
	if (!zh_title_cache_dirty_)
		return;
	const QString dirPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	if (dirPath.isEmpty())
		return;
	QDir().mkpath(dirPath);
	QJsonObject obj;
	for (auto it = store_zh_title_cache_.constBegin(); it != store_zh_title_cache_.constEnd(); ++it) {
		if (!it.value().isEmpty())
			obj.insert(it.key(), it.value());
	}
	QFile f(dirPath + QStringLiteral("/ps_store_zh_hans_titles.json"));
	if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		f.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
		zh_title_cache_dirty_ = false;
	}
}

void PsnApiClient::applyCachedZhTitlesToList(QVariantList &items) const
{
	for (int i = 0; i < items.size(); ++i) {
		QVariantMap m = items.at(i).toMap();
		const QString cid = m.value("conceptId").toString();
		const QString zh = store_zh_title_cache_.value(cid);
		if (!zh.isEmpty()) {
			m["title"] = zh;
			items[i] = m;
		}
	}
}

void PsnApiClient::applyCachedZhTitlesToHome(QVariantMap &homeData) const
{
	for (const QString &key : { QStringLiteral("spotlights"), QStringLiteral("localBestSellers"), QStringLiteral("localBestDeals"), QStringLiteral("topRated") }) {
		QVariantList list = homeData.value(key).toList();
		if (!list.isEmpty()) {
			applyCachedZhTitlesToList(list);
			homeData[key] = list;
		}
	}
	QVariantList regs = homeData.value("worldRegions").toList();
	for (int r = 0; r < regs.size(); ++r) {
		QVariantMap rm = regs.at(r).toMap();
		QVariantList games = rm.value("games").toList();
		if (!games.isEmpty()) {
			applyCachedZhTitlesToList(games);
			rm["games"] = games;
			regs[r] = rm;
		}
	}
	if (!regs.isEmpty())
		homeData["worldRegions"] = regs;
}

void PsnApiClient::enqueueZhTitleLookups(const QStringList &conceptIds)
{
	for (const QString &rawId : conceptIds) {
		const QString cid = rawId.trimmed();
		if (cid.isEmpty()
		        || store_zh_title_cache_.contains(cid)
		        || store_zh_title_inflight_.contains(cid)
		        || store_zh_title_queue_.contains(cid)) {
			continue;
		}
		store_zh_title_queue_.append(cid);
	}
	pumpZhTitleQueue();
}

void PsnApiClient::pumpZhTitleQueue()
{
	while (store_zh_title_active_ < 3 && !store_zh_title_queue_.isEmpty()) {
		const QString cid = store_zh_title_queue_.takeFirst();
		if (store_zh_title_cache_.contains(cid) || store_zh_title_inflight_.contains(cid))
			continue;
		store_zh_title_inflight_.insert(cid);
		store_zh_title_active_++;

		const QString url = QStringLiteral("https://store.playstation.com/zh-hans-hk/concept/%1").arg(cid);
		QNetworkRequest req{QUrl(url)};
		configureStatelessRequest(req);
		req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
		req.setRawHeader("Accept", "text/html,application/xhtml+xml");
		req.setRawHeader("Accept-Language", "zh-CN,zh-Hans;q=0.9,zh;q=0.8,en;q=0.7");
		req.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/128.0.0.0 Safari/537.36");

		QNetworkReply *reply = nam_->get(req);
		attachTimeout(reply, 12000);

		auto buf = QSharedPointer<QByteArray>::create();
		auto settled = QSharedPointer<bool>::create(false);

		auto tryExtract = [this, cid, reply, buf, settled]() {
			if (*settled)
				return;
			const QString chunk = QString::fromUtf8(*buf);
			static const QRegularExpression titleTagRe(QStringLiteral("<title[^>]*>([^<]+)</title>"));
			const auto tm = titleTagRe.match(chunk);
			if (!tm.hasMatch() && buf->size() < 49152)
				return;

			*settled = true;
			QString zh;
			if (tm.hasMatch()) {
				QString t = tm.captured(1).trimmed();
				t.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
				t.replace(QStringLiteral("&#x27;"), QStringLiteral("'"));
				t.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
				t.replace(QStringLiteral("&trade;"), QStringLiteral("™"));
				t.replace(QStringLiteral("&reg;"), QStringLiteral("®"));
				const QString suffixPlay = QStringLiteral(" | PlayStation Store");
				if (t.endsWith(suffixPlay))
					t.chop(suffixPlay.size());
				t.remove(QRegularExpression(QStringLiteral("\\s*\\([^)]*(?:簡體中文|简体中文|繁體中文|繁体中文|英文|英语|韓文|韩语|日文|日语|泰文|泰语)[^)]*\\)$")));
				t = t.trimmed();
				if (!t.isEmpty()
				        && !t.contains(QLatin1String("PlayStation™Store 官方"))
				        && !t.contains(QLatin1String("Page Not Found"), Qt::CaseInsensitive)
				        && t.compare(QLatin1String("PlayStation Store"), Qt::CaseInsensitive) != 0) {
					zh = t;
				}
			}
			// Record in cache (empty string marks checked-no-localized-title for this session)
			store_zh_title_cache_.insert(cid, zh);
			if (!zh.isEmpty()) {
				zh_title_cache_dirty_ = true;
				if ((store_zh_title_cache_.size() % 5) == 0 || store_zh_title_queue_.isEmpty())
					saveZhTitleCache();
				emit storeZhTitleReady(cid, zh);
			}
			reply->abort();
		};

		connect(reply, &QNetworkReply::readyRead, this, [reply, buf, tryExtract]() {
			buf->append(reply->readAll());
			tryExtract();
		});
		connect(reply, &QNetworkReply::finished, this, [this, cid, reply, buf, settled, tryExtract]() {
			if (!*settled) {
				buf->append(reply->readAll());
				tryExtract();
				if (!*settled) {
					*settled = true;
					store_zh_title_cache_.insert(cid, QString());
				}
			}
			store_zh_title_inflight_.remove(cid);
			store_zh_title_active_ = qMax(0, store_zh_title_active_ - 1);
			if (zh_title_cache_dirty_ && store_zh_title_queue_.isEmpty() && store_zh_title_active_ == 0)
				saveZhTitleCache();
			reply->deleteLater();
			pumpZhTitleQueue();
		});
	}
}

namespace {
template <typename CacheHash>
void insertCappedTimestampCache(CacheHash &cache,
                                const QString &key,
                                typename CacheHash::mapped_type &&value,
                                int maxEntries)
{
	while (cache.size() >= maxEntries && !cache.contains(key)) {
		auto oldestIt = cache.begin();
		for (auto it = cache.begin(); it != cache.end(); ++it) {
			if (it.value().fetchedAtMs < oldestIt.value().fetchedAtMs)
				oldestIt = it;
		}
		cache.erase(oldestIt);
	}
	cache.insert(key, std::move(value));
}
}

void PsnApiClient::fetchStoreHome(const QString &storeRegion)
{
	const StoreLocaleInfo locInfo = resolveStoreLocale(storeRegion);
	auto collectHomeIds = [](const QVariantMap &h) {
		QStringList ids;
		for (const QString &key : { QStringLiteral("spotlights"), QStringLiteral("localBestSellers"), QStringLiteral("localBestDeals"), QStringLiteral("topRated") }) {
			for (const QVariant &v : h.value(key).toList()) {
				const QString cid = v.toMap().value("conceptId").toString();
				if (!cid.isEmpty() && !ids.contains(cid))
					ids.append(cid);
			}
		}
		for (const QVariant &rv : h.value("worldRegions").toList()) {
			for (const QVariant &gv : rv.toMap().value("games").toList()) {
				const QString cid = gv.toMap().value("conceptId").toString();
				if (!cid.isEmpty() && !ids.contains(cid))
					ids.append(cid);
			}
		}
		return ids;
	};

	const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
	if (store_home_cache_.contains(locInfo.region)) {
		CachedStoreHome &c = store_home_cache_[locInfo.region];
		if ((nowMs - c.fetchedAtMs) < 30LL * 60LL * 1000LL) {
			applyCachedZhTitlesToHome(c.homeData);
			emit storeHomeReady(locInfo.region, c.homeData);
			enqueueZhTitleLookups(collectHomeIds(c.homeData));
			return;
		}
	}

	const quint64 gen = ++store_home_gen_;
	const QString url = QStringLiteral("https://ps-store-db.live/?store=%1").arg(locInfo.region);
	sendPublicGet(url, QByteArrayLiteral("text/html,application/xhtml+xml"), QByteArrayLiteral("en-US,en;q=0.9"),
	              [this, gen, locInfo, collectHomeIds](bool ok, int status, const QByteArray &raw, const QString &err) {
		if (gen != store_home_gen_)
			return;
		if (!ok || raw.isEmpty()) {
			emit storeHomeError(locInfo.region, !err.isEmpty() ? err : QStringLiteral("读取商店主页失败（HTTP %1）").arg(status));
			return;
		}
		QVariantMap home = parsePsdbHomeHtml(QString::fromUtf8(raw), locInfo);
		applyCachedZhTitlesToHome(home);
		insertCappedTimestampCache(store_home_cache_, locInfo.region, { QDateTime::currentMSecsSinceEpoch(), home }, 5);
		emit storeHomeReady(locInfo.region, home);
		enqueueZhTitleLookups(collectHomeIds(home));
	});
}

void PsnApiClient::sendPublicGet(const QString &url,
                                 const QByteArray &accept,
                                 const QByteArray &acceptLang,
                                 RawCallback cb)
{
	QNetworkRequest req{QUrl(url)};
	configureStatelessRequest(req);
	req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	req.setRawHeader("Accept", accept);
	if (!acceptLang.isEmpty())
		req.setRawHeader("Accept-Language", acceptLang);
	req.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/128.0.0.0 Safari/537.36");

	QNetworkReply *reply = nam_->get(req);
	attachTimeout(reply, kTimeoutMs);
	connect(reply, &QNetworkReply::finished, this, [reply, cb = std::move(cb)]() {
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		const QByteArray raw = reply->readAll();
		const bool timedOut = reply->property("timed_out").toBool();
		const bool ok = (reply->error() == QNetworkReply::NoError && status >= 200 && status < 300);
		QString errText;
		if (!ok)
			errText = timedOut ? QStringLiteral("请求超时") : reply->errorString();
		reply->deleteLater();
		cb(ok, status, raw, errText);
	});
}

void PsnApiClient::searchStoreGames(const QString &query, const QString &storeRegion)
{
	const QString trimmed = query.trimmed();
	const StoreLocaleInfo locInfo = resolveStoreLocale(storeRegion);
	if (trimmed.isEmpty()) {
		emit storeSearchReady(trimmed, locInfo.region, QVariantList());
		return;
	}

	const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
	const QString cacheKey = QStringLiteral("%1|%2").arg(locInfo.region, trimmed.toLower());
		if (store_search_cache_.contains(cacheKey)) {
		CachedStoreSearch &c = store_search_cache_[cacheKey];
		if ((nowMs - c.fetchedAtMs) < 24LL * 3600LL * 1000LL) {
			applyCachedZhTitlesToList(c.results);
			emit storeSearchReady(trimmed, locInfo.region, c.results);
			QStringList ids;
			for (const QVariant &v : c.results)
				ids.append(v.toMap().value("conceptId").toString());
			enqueueZhTitleLookups(ids);
			return;
		}
	}

	const quint64 gen = ++store_search_gen_;
	const QString encodedQ = QString::fromUtf8(QUrl::toPercentEncoding(trimmed));
	const QString searchUrl = QStringLiteral("https://ps-store-db.live/api/search?q=%1").arg(encodedQ);

	sendPublicGet(searchUrl, QByteArrayLiteral("application/json"), QByteArray(),
	              [this, gen, trimmed, locInfo, cacheKey](bool ok, int status, const QByteArray &raw, const QString &err) {
		if (gen != store_search_gen_)
			return;
		if (!ok) {
			emit storeSearchError(trimmed, !err.isEmpty() ? err : QStringLiteral("商店搜索失败（HTTP %1）").arg(status));
			return;
		}
		const QJsonDocument doc = QJsonDocument::fromJson(raw);
		if (!doc.isObject()) {
			emit storeSearchError(trimmed, QStringLiteral("商店搜索返回格式异常"));
			return;
		}
		const QJsonArray arr = doc.object().value("results").toArray();
		QVariantList results;
		QStringList idsForSale;
		for (const QJsonValue &v : arr) {
			if (!v.isObject())
				continue;
			const QJsonObject obj = v.toObject();
			const QString cid = obj.value("id").toString().trimmed();
			const QString name = obj.value("name").toString().trimmed();
			const QString cover = obj.value("cover").toString().trimmed();
			if (cid.isEmpty() || name.isEmpty())
				continue;
			QVariantMap item;
			item["conceptId"] = cid;
			item["title"] = name;
			item["coverUrl"] = cover;
			item["storeRegion"] = locInfo.region;
			item["onSale"] = false;
			item["discountPercent"] = 0;
			item["localPriceText"] = QString();
			item["basePriceText"] = QString();
			item["priceResolved"] = false;
			results.append(item);
			if (idsForSale.size() < 50)
				idsForSale.append(cid);
		}

		auto enqueueNonSalePriceEnrich = [this, gen, trimmed, locInfo](const QVariantList &resList) {
			QStringList missingIds;
			for (const QVariant &rv : resList) {
				if (missingIds.size() >= 12)
					break;
				const QVariantMap rm = rv.toMap();
				if (!rm.value("priceResolved").toBool())
					missingIds.append(rm.value("conceptId").toString());
			}
			if (missingIds.isEmpty())
				return;

			auto queue = QSharedPointer<QStringList>::create(missingIds);
			auto active = QSharedPointer<int>::create(0);
			auto pump = QSharedPointer<std::function<void()>>::create();
			*pump = [this, gen, trimmed, locInfo, queue, active, pump]() {
				if (gen != store_search_gen_)
					return;
				while (*active < 2 && !queue->isEmpty()) {
					const QString cid = queue->takeFirst();
					const QString detailCacheKey = QStringLiteral("%1|%2").arg(locInfo.region, cid);
					if (store_detail_cache_.contains(detailCacheKey)) {
						const QVariantMap &d = store_detail_cache_[detailCacheKey].detail;
						QVariantMap pInfo;
						pInfo["onSale"] = d.value("isOnSale").toBool();
						pInfo["discountPercent"] = d.value("discountPercent").toInt();
						pInfo["localPriceText"] = d.value("discountedPrice").toString();
						pInfo["basePriceText"] = d.value("basePrice").toString();
						pInfo["isFree"] = d.value("isFree").toBool();
						pInfo["priceResolved"] = true;
						emit storeSearchItemPriceReady(trimmed, locInfo.region, cid, pInfo);
						continue;
					}
					(*active)++;
					const QString url = QStringLiteral("https://ps-store-db.live/games/%1?store=%2").arg(cid, locInfo.region);
					sendPublicGet(url, QByteArrayLiteral("text/html,application/xhtml+xml"), QByteArrayLiteral("en-US,en;q=0.9"),
					              [this, gen, trimmed, locInfo, cid, active, pump](bool ok, int, const QByteArray &raw, const QString &) {
						(*active)--;
						if (gen != store_search_gen_)
							return;
						QVariantMap pInfo;
						pInfo["priceResolved"] = true;
						if (ok && !raw.isEmpty()) {
							const QVariantMap psdb = parsePsdbGameHtml(QString::fromUtf8(raw), cid, locInfo);
							const QString nowP = psdb.value("psdbNowPrice").toString().trimmed();
							const QString wasP = psdb.value("psdbWasPrice").toString().trimmed();
							if (!nowP.isEmpty()) {
								pInfo["localPriceText"] = nowP;
								pInfo["basePriceText"] = wasP.isEmpty() ? nowP : wasP;
								pInfo["onSale"] = !wasP.isEmpty();
								pInfo["isFree"] = (nowP.compare(QStringLiteral("Free"), Qt::CaseInsensitive) == 0);
							} else {
								for (const QVariant &gv : psdb.value("globalPrices").toList()) {
									const QVariantMap gm = gv.toMap();
									if (gm.value("storeCode").toString() == locInfo.region) {
										const QString pt = gm.value("priceText").toString();
										pInfo["localPriceText"] = pt;
										pInfo["basePriceText"] = pt;
										pInfo["onSale"] = gm.value("isOnSale").toBool();
										break;
									}
								}
							}
						}
						emit storeSearchItemPriceReady(trimmed, locInfo.region, cid, pInfo);
						(*pump)();
					});
				}
			};
			(*pump)();
		};

		if (results.isEmpty() || locInfo.region == QLatin1String("CN") || locInfo.region == QLatin1String("TW")) {
			applyCachedZhTitlesToList(results);
			insertCappedTimestampCache(store_search_cache_, cacheKey, { QDateTime::currentMSecsSinceEpoch(), results }, 24);
			emit storeSearchReady(trimmed, locInfo.region, results);
			if (!results.isEmpty()) {
				enqueueZhTitleLookups(idsForSale);
				if (locInfo.region == QLatin1String("TW"))
					enqueueNonSalePriceEnrich(results);
			}
			return;
		}

		// Best-effort batch on-sale query via ps-store-db (degrades gracefully on failure)
		const QString onSaleUrl = QStringLiteral("https://ps-store-db.live/api/watchlist/on-sale?ids=%1&store=%2")
		                              .arg(idsForSale.join(','), locInfo.region);
		sendPublicGet(onSaleUrl, QByteArrayLiteral("application/json"), QByteArray(),
		              [this, gen, trimmed, locInfo, cacheKey, results, idsForSale, enqueueNonSalePriceEnrich](bool sOk, int, const QByteArray &sRaw, const QString &) mutable {
			if (gen != store_search_gen_)
				return;
			if (sOk) {
				const QJsonDocument sDoc = QJsonDocument::fromJson(sRaw);
				if (sDoc.isObject()) {
					const QJsonObject sObj = sDoc.object();
					QSet<QString> onSaleIds;
					for (const QJsonValue &iv : sObj.value("ids").toArray()) {
						const QString id = iv.toString().trimmed();
						if (!id.isEmpty())
							onSaleIds.insert(id);
					}
					const QJsonObject pctMap = sObj.value("pct").toObject();
					const QJsonObject localMap = sObj.value("local").toObject();
					for (int i = 0; i < results.size(); ++i) {
						QVariantMap m = results.at(i).toMap();
						const QString cid = m.value("conceptId").toString();
						if (onSaleIds.contains(cid)) {
							const int pct = pctMap.value(cid).toInt(0);
							m["onSale"] = true;
							m["discountPercent"] = pct;
							const double localVal = localMap.value(cid).toDouble(0.0);
							if (localVal > 0.0) {
								const int decimals = (locInfo.region == QLatin1String("JP")) ? 0 : 2;
								m["localPriceText"] = locInfo.currencyPrefix + QString::number(localVal, 'f', decimals);
								if (pct > 0 && pct < 100) {
									const double baseVal = localVal / (1.0 - static_cast<double>(pct) / 100.0);
									m["basePriceText"] = locInfo.currencyPrefix + QString::number(baseVal, 'f', decimals);
								}
								m["priceResolved"] = true;
							}
							results[i] = m;
						}
					}
				}
			}
			applyCachedZhTitlesToList(results);
			insertCappedTimestampCache(store_search_cache_, cacheKey, { QDateTime::currentMSecsSinceEpoch(), results }, 24);
			emit storeSearchReady(trimmed, locInfo.region, results);
			enqueueZhTitleLookups(idsForSale);
			enqueueNonSalePriceEnrich(results);
		});
	});
}

void PsnApiClient::fetchStoreGameDetail(const QString &conceptId,
                                        const QString &storeRegion,
                                        const QString &fallbackTitle,
                                        const QString &fallbackCoverUrl)
{
	const QString cid = conceptId.trimmed();
	if (cid.isEmpty()) {
		emit storeDetailError(cid, QStringLiteral("无效的商店游戏 ID"));
		return;
	}
	const StoreLocaleInfo locInfo = resolveStoreLocale(storeRegion);
	const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
	const QString cacheKey = QStringLiteral("%1|%2").arg(locInfo.region, cid);
	if (store_detail_cache_.contains(cacheKey)) {
		const CachedStoreDetail &c = store_detail_cache_[cacheKey];
		if ((nowMs - c.fetchedAtMs) < 6LL * 3600LL * 1000LL) {
			emit storeDetailReady(cid, locInfo.region, c.detail);
			return;
		}
	}

	const quint64 gen = ++store_detail_gen_;
	const QString sonyUrl = QStringLiteral("https://store.playstation.com/%1/concept/%2").arg(locInfo.sonyLocale, cid);
	const QString psdbUrl = QStringLiteral("https://ps-store-db.live/games/%1?store=%2").arg(cid, locInfo.region);

	struct DetailFetchState {
		quint64 gen = 0;
		bool sonyDone = false;
		bool sonyOk = false;
		int sonyStatus = 0;
		QString sonyError;
		QVariantMap sonyDetail;

		bool psdbDone = false;
		bool psdbOk = false;
		int psdbStatus = 0;
		QString psdbError;
		QVariantMap psdbDetail;
	};
	auto st = QSharedPointer<DetailFetchState>::create();
	st->gen = gen;

	auto finish = [this, st, cid, locInfo, cacheKey, fallbackTitle, fallbackCoverUrl]() {
		if (st->gen != store_detail_gen_ || !st->sonyDone || !st->psdbDone)
			return;
		if (!st->sonyOk && !st->psdbOk) {
			const QString err = !st->psdbError.isEmpty() ? st->psdbError : st->sonyError;
			emit storeDetailError(cid, !err.isEmpty() ? err : QStringLiteral("读取商店详情失败"));
			return;
		}

		QVariantMap merged = st->sonyDetail;
		if (merged.isEmpty()) {
			merged["conceptId"] = cid;
			merged["storeRegion"] = locInfo.region;
			merged["storeRegionLabel"] = locInfo.label;
			merged["storeUrl"] = QStringLiteral("https://store.playstation.com/%1/concept/%2").arg(locInfo.sonyLocale, cid);
			merged["fetchedAtText"] = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
		}

		// Merge all ps-store-db rich analytics fields
		for (auto it = st->psdbDetail.constBegin(); it != st->psdbDetail.constEnd(); ++it) {
			if (!it.value().isNull())
				merged.insert(it.key(), it.value());
		}

		if (merged.value("title").toString().isEmpty())
			merged["title"] = !merged.value("psdbTitle").toString().isEmpty() ? merged.value("psdbTitle").toString() : fallbackTitle;
		// Prefer ps-store-db canonical game cover (matches ps-store-db.live & search results rather than bundle key art)
		const QString psdbCov = merged.value("psdbCoverUrl").toString();
		if (!psdbCov.isEmpty())
			merged["coverUrl"] = psdbCov;
		else if (!fallbackCoverUrl.isEmpty())
			merged["coverUrl"] = fallbackCoverUrl;
		if (merged.value("publisherName").toString().isEmpty())
			merged["publisherName"] = merged.value("psdbPublisher").toString();
		if (merged.value("averageRating").toDouble() <= 0.0 && merged.value("psdbRating").toDouble() > 0.0)
			merged["averageRating"] = merged.value("psdbRating").toDouble();
		if (merged.value("totalRatingsCount").toLongLong() <= 0 && merged.value("psdbRatingCount").toLongLong() > 0)
			merged["totalRatingsCount"] = merged.value("psdbRatingCount").toLongLong();
		if (!merged.value("buyUrl").toString().isEmpty() && merged.value("storeUrl").toString().isEmpty())
			merged["storeUrl"] = merged.value("buyUrl").toString();
		if (merged.value("titleIds").toStringList().isEmpty()) {
			QStringList fbTids;
			static const QRegularExpression fbProdTitleRe(QStringLiteral("[A-Z]{2}\\d{4}-([A-Z]{4}\\d{5}_\\d{2})-"));
			for (const QString &uStr : { merged.value("buyUrl").toString(), merged.value("storeUrl").toString() }) {
				const auto um = fbProdTitleRe.match(uStr);
				if (um.hasMatch() && !fbTids.contains(um.captured(1)))
					fbTids.append(um.captured(1));
			}
			if (!fbTids.isEmpty())
				merged["titleIds"] = fbTids;
		}

		// Fill current region pricing (and USD reference) from ps-store-db
		const QVariantList gPrices = merged.value("globalPrices").toList();
		for (const QVariant &gv : gPrices) {
			const QVariantMap gm = gv.toMap();
			if (gm.value("storeCode").toString() == locInfo.region) {
				const QString usdTxt = gm.value("usdText").toString().trimmed();
				if (!usdTxt.isEmpty())
					merged["currentStoreUsdText"] = usdTxt;
				break;
			}
		}
		if (!merged.value("isFree").toBool() && merged.value("discountedPrice").toString().isEmpty()) {
			for (const QVariant &gv : gPrices) {
				const QVariantMap gm = gv.toMap();
				if (gm.value("storeCode").toString() == locInfo.region) {
					const QString gpTxt = gm.value("priceText").toString();
					if (!gpTxt.isEmpty()) {
						merged["discountedPrice"] = gpTxt;
						if (gm.value("isOnSale").toBool()) {
							merged["isOnSale"] = true;
							QString pctStr = gm.value("discountText").toString();
							pctStr.remove(QLatin1Char('-')).remove(QLatin1Char('%'));
							const int pct = pctStr.trimmed().toInt();
							if (pct > 0)
								merged["discountPercent"] = pct;
						}
					}
					break;
				}
			}
			if (merged.value("discountedPrice").toString().isEmpty() && !merged.value("psdbNowPrice").toString().isEmpty()) {
				merged["discountedPrice"] = merged.value("psdbNowPrice").toString();
				if (!merged.value("psdbWasPrice").toString().isEmpty()) {
					merged["basePrice"] = merged.value("psdbWasPrice").toString();
					merged["isOnSale"] = true;
				}
			}
		}

		// Record localized HK/TW title if Sony returned one, and apply to related games
		const QString resolvedTitle = merged.value("title").toString().trimmed();
		if (!resolvedTitle.isEmpty() && (locInfo.region == QLatin1String("HK") || locInfo.region == QLatin1String("TW"))) {
			if (store_zh_title_cache_.value(cid) != resolvedTitle) {
				store_zh_title_cache_.insert(cid, resolvedTitle);
				zh_title_cache_dirty_ = true;
				saveZhTitleCache();
				emit storeZhTitleReady(cid, resolvedTitle);
			}
		}
		QVariantList relList = merged.value("relatedGames").toList();
		if (!relList.isEmpty()) {
			applyCachedZhTitlesToList(relList);
			merged["relatedGames"] = relList;
			QStringList relIds;
			for (const QVariant &rv : relList)
				relIds.append(rv.toMap().value("conceptId").toString());
			enqueueZhTitleLookups(relIds);
		}

		insertCappedTimestampCache(store_detail_cache_, cacheKey, { QDateTime::currentMSecsSinceEpoch(), merged }, 16);
		emit storeDetailReady(cid, locInfo.region, merged);
	};

	sendPublicGet(sonyUrl, QByteArrayLiteral("text/html,application/xhtml+xml"), locInfo.acceptLang.toUtf8(),
	              [this, st, cid, locInfo, fallbackTitle, fallbackCoverUrl, finish](bool ok, int status, const QByteArray &raw, const QString &err) {
		if (st->gen != store_detail_gen_)
			return;
		st->sonyDone = true;
		st->sonyOk = ok;
		st->sonyStatus = status;
		st->sonyError = err;
		if (ok && !raw.isEmpty())
			st->sonyDetail = parseSonyConceptHtml(QString::fromUtf8(raw), cid, locInfo, fallbackTitle, fallbackCoverUrl);
		finish();
	});

	sendPublicGet(psdbUrl, QByteArrayLiteral("text/html,application/xhtml+xml"), QByteArrayLiteral("en-US,en;q=0.9"),
	              [this, st, cid, locInfo, finish](bool ok, int status, const QByteArray &raw, const QString &err) {
		if (st->gen != store_detail_gen_)
			return;
		st->psdbDone = true;
		st->psdbOk = ok;
		st->psdbStatus = status;
		st->psdbError = err;
		if (ok && !raw.isEmpty())
			st->psdbDetail = parsePsdbGameHtml(QString::fromUtf8(raw), cid, locInfo);
		finish();
	});
}

namespace {

QString translateDealsSectionZh(const QString &title)
{
	const QString t = title.trimmed();
	if (t.compare(QLatin1String("Ending soon"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("即将截止促销");
	if (t.compare(QLatin1String("Best deals we recommend"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("今日精选推荐特惠");
	if (t.compare(QLatin1String("Released in 2026"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("2026 年新作特惠");
	if (t.compare(QLatin1String("Metroidvanias"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("银河恶魔城专区");
	if (t.compare(QLatin1String("Shooters"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("热门射击专区");
	if (t.compare(QLatin1String("Cozy games"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("轻松休闲专区");
	if (t.compare(QLatin1String("Zombies and the end of the world"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("末日生存与丧尸专区");
	return t;
}

QString translateTopDownloadsLabelZh(const QString &s)
{
	const QString t = s.trimmed();
	if (t == QLatin1String("US & Canada")) return QStringLiteral("美加区");
	if (t == QLatin1String("Europe")) return QStringLiteral("欧洲区");
	if (t == QLatin1String("Asia")) return QStringLiteral("亚洲区");
	if (t == QLatin1String("Japan")) return QStringLiteral("日本区");
	if (t == QLatin1String("Free to play")) return QStringLiteral("免费游戏");
	if (t == QLatin1String("PlayStation Classics")) return QStringLiteral("经典怀旧");
	if (t == QLatin1String("Add ons")) return QStringLiteral("追加内容");
	if (t == QLatin1String("Themes")) return QStringLiteral("主题");
	return t;
}

QString translateCompareMeasureZh(const QString &s)
{
	const QString t = s.trimmed();
	if (t.compare(QLatin1String("Best rank today"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("今日最高排名");
	if (t.compare(QLatin1String("Peak"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("历史峰值排名");
	if (t.compare(QLatin1String("Ahead in"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("领先区服数量");
	if (t.compare(QLatin1String("Top 10"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("进入前十区服数");
	if (t.compare(QLatin1String("Rating"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("玩家评分");
	return t;
}

QString translateCompareCellZh(QString s)
{
	s = s.trimmed();
	static const QRegularExpression ofStoresRe(QStringLiteral("^(\\d+)\\s+of\\s+(\\d+)\\s+stores$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = ofStoresRe.match(s); m.hasMatch())
		return QStringLiteral("%1 / %2 个区服").arg(m.captured(1), m.captured(2));
	static const QRegularExpression storesRe(QStringLiteral("^(\\d+)\\s+stores$"), QRegularExpression::CaseInsensitiveOption);
	if (const auto m = storesRe.match(s); m.hasMatch())
		return QStringLiteral("%1 个区服").arg(m.captured(1));
	s.replace(QStringLiteral(" ratings"), QStringLiteral(" 条评价"));
	return s;
}

QString translateSonyMetricZh(const QString &s)
{
	const QString t = s.trimmed();
	if (t.compare(QLatin1String("Sales"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("部门总营收 (Sales)");
	if (t.compare(QLatin1String("Operating income"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("营业利润 (Operating Income)");
	if (t.compare(QLatin1String("Operating margin"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("营业利润率");
	if (t.compare(QLatin1String("PS5 consoles shipped"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("PS5 主机出货量");
	if (t.compare(QLatin1String("Full games sold"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("全平台完整游戏销量");
	if (t.compare(QLatin1String("First party games sold"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("第一方工作室游戏销量");
	if (t.compare(QLatin1String("Digital download ratio"), Qt::CaseInsensitive) == 0)
		return QStringLiteral("数字下载版占比");
	return t;
}

QVariantMap parsePsdbTopDownloadsHtml(const QString &html, const QString &regionSlug, const QString &platform, const QString &month)
{
	QVariantMap out;
	out["pageKey"] = QStringLiteral("top-downloads");
	out["regionSlug"] = regionSlug;
	out["platform"] = platform;
	out["month"] = month;

	// Platforms bar
	QVariantList platforms;
	const int platGrpIdx = html.indexOf(QStringLiteral("aria-label=\"Platform\""));
	if (platGrpIdx >= 0) {
		const int platEnd = html.indexOf(QStringLiteral("</div>"), platGrpIdx);
		const QString sub = html.mid(platGrpIdx, platEnd > platGrpIdx ? platEnd - platGrpIdx : 3000);
		static const QRegularExpression aRe(QStringLiteral("<a\\s+href=\"([^\"]+)\"[^>]*>(.*?)</a>"));
		auto it = aRe.globalMatch(sub);
		while (it.hasNext()) {
			const auto m = it.next();
			const QString href = decodePsdbHtmlText(m.captured(1));
			const QString rawLbl = decodePsdbHtmlText(m.captured(2));
			QUrl u(QStringLiteral("https://ps-store-db.live") + href);
			const QString pVal = QUrlQuery(u).queryItemValue(QStringLiteral("platform"));
			QVariantMap item;
			item["value"] = pVal;
			item["label"] = translateTopDownloadsLabelZh(rawLbl);
			platforms.append(item);
		}
	}
	out["platforms"] = platforms;

	// Months select
	QVariantList months;
	QString activeMonthLabel;
	const int monIdx = html.indexOf(QStringLiteral("id=\"td-month\""));
	if (monIdx >= 0) {
		const int monEnd = html.indexOf(QStringLiteral("</select>"), monIdx);
		const QString sub = html.mid(monIdx, monEnd > monIdx ? monEnd - monIdx : 8000);
		static const QRegularExpression optRe(QStringLiteral("<option\\s+value=\"([^\"]+)\"([^>]*)>(.*?)</option>"));
		auto it = optRe.globalMatch(sub);
		while (it.hasNext()) {
			const auto m = it.next();
			const QString val = m.captured(1).trimmed();
			const bool sel = m.captured(2).contains(QStringLiteral("selected"));
			const QString lbl = translateMonthYearZh(decodePsdbHtmlText(m.captured(3)));
			QVariantMap mo;
			mo["value"] = val;
			mo["label"] = lbl;
			months.append(mo);
			if (sel || activeMonthLabel.isEmpty())
				activeMonthLabel = lbl;
			if (sel && out["month"].toString().isEmpty())
				out["month"] = val;
		}
	}
	out["months"] = months;
	out["monthLabel"] = activeMonthLabel;

	// Current month ranking table
	QVariantList rows;
	const int listIdx = html.indexOf(QStringLiteral("td-table td-list"));
	if (listIdx >= 0) {
		const int listEnd = html.indexOf(QStringLiteral("</table>"), listIdx);
		const QString sub = html.mid(listIdx, listEnd > listIdx ? listEnd - listIdx : 16000);
		static const QRegularExpression rowRe(QStringLiteral("<tr>\\s*<td[^>]*>(\\d+)</td>\\s*<td>(.*?)</td>\\s*<td[^>]*>(.*?)</td>\\s*</tr>"),
		                                      QRegularExpression::DotMatchesEverythingOption);
		static const QRegularExpression tagRe(QStringLiteral("<span\\s+class=\"td-genre-tag\">(.*?)</span>"));
		auto it = rowRe.globalMatch(sub);
		while (it.hasNext()) {
			const auto m = it.next();
			QString nameCell = m.captured(2);
			const QString genre = decodePsdbHtmlText(tagRe.match(nameCell).captured(1));
			nameCell.remove(tagRe);
			const QString title = decodePsdbHtmlText(nameCell);
			QString delta = decodePsdbHtmlText(m.captured(3));
			QString deltaKind = QStringLiteral("same");
			if (delta.compare(QLatin1String("new"), Qt::CaseInsensitive) == 0) {
				delta = QStringLiteral("新上榜");
				deltaKind = QStringLiteral("new");
			} else if (m.captured(3).contains(QLatin1String("delta-up"))) {
				deltaKind = QStringLiteral("up");
			} else if (m.captured(3).contains(QLatin1String("delta-down"))) {
				deltaKind = QStringLiteral("down");
			}
			QVariantMap r;
			r["rank"] = m.captured(1).toInt();
			r["title"] = title;
			r["genre"] = genre;
			r["delta"] = delta;
			r["deltaKind"] = deltaKind;
			rows.append(r);
		}
	}
	out["rows"] = rows;

	// Month by month summary
	QVariantList monthlyWinners;
	const int mIdx = html.indexOf(QStringLiteral("td-table td-months"));
	if (mIdx >= 0) {
		const int mEnd = html.indexOf(QStringLiteral("</table>"), mIdx);
		const QString sub = html.mid(mIdx, mEnd > mIdx ? mEnd - mIdx : 16000);
		static const QRegularExpression rowRe(QStringLiteral("<tr[^>]*>\\s*<td>(?:<a\\s+href=\"([^\"]*)\"[^>]*>)?(.*?)(?:</a>)?</td>\\s*<td>(.*?)</td>\\s*<td>(.*?)</td>\\s*<td>(.*?)</td>\\s*</tr>"),
		                                      QRegularExpression::DotMatchesEverythingOption);
		auto it = rowRe.globalMatch(sub);
		while (it.hasNext() && monthlyWinners.size() < 18) {
			const auto m = it.next();
			QUrl u(QStringLiteral("https://ps-store-db.live") + decodePsdbHtmlText(m.captured(1)));
			QVariantMap mw;
			mw["monthValue"] = QUrlQuery(u).queryItemValue(QStringLiteral("month"));
			mw["monthLabel"] = translateMonthYearZh(decodePsdbHtmlText(m.captured(2)));
			mw["first"] = decodePsdbHtmlText(m.captured(3));
			mw["second"] = decodePsdbHtmlText(m.captured(4));
			mw["third"] = decodePsdbHtmlText(m.captured(5));
			monthlyWinners.append(mw);
		}
	}
	out["monthlyWinners"] = monthlyWinners;

	// All-time tally
	QVariantList tally;
	const int tIdx = html.indexOf(QStringLiteral("td-table td-tally"));
	if (tIdx >= 0) {
		const int tEnd = html.indexOf(QStringLiteral("</table>"), tIdx);
		const QString sub = html.mid(tIdx, tEnd > tIdx ? tEnd - tIdx : 16000);
		static const QRegularExpression rowRe(QStringLiteral("<tr>\\s*<td[^>]*>(\\d+)</td>\\s*<td>(.*?)</td>\\s*<td[^>]*>(.*?)</td>\\s*<td[^>]*>(\\d+)</td>\\s*<td[^>]*>(\\d+)</td>\\s*<td[^>]*>(\\d+)</td>\\s*<td[^>]*>(\\d+)</td>\\s*</tr>"),
		                                      QRegularExpression::DotMatchesEverythingOption);
		auto it = rowRe.globalMatch(sub);
		while (it.hasNext() && tally.size() < 20) {
			const auto m = it.next();
			QVariantMap tl;
			tl["rank"] = m.captured(1).toInt();
			tl["title"] = decodePsdbHtmlText(m.captured(2));
			tl["genre"] = decodePsdbHtmlText(m.captured(3));
			tl["at1"] = m.captured(4).toInt();
			tl["top3"] = m.captured(5).toInt();
			tl["top10"] = m.captured(6).toInt();
			tl["top20"] = m.captured(7).toInt();
			tally.append(tl);
		}
	}
	out["tally"] = tally;
	return out;
}

QVariantMap parsePsdbDealsHtml(const QString &html, const StoreLocaleInfo &locInfo)
{
	QVariantMap out;
	out["pageKey"] = QStringLiteral("deals");
	out["storeRegion"] = locInfo.region;
	out["storeRegionLabel"] = locInfo.label;

	QVariantList sections;
	static const QRegularExpression secRe(QStringLiteral("<section[^>]*>(.*?)</section>"), QRegularExpression::DotMatchesEverythingOption);
	static const QRegularExpression h2Re(QStringLiteral("<h2[^>]*>(.*?)</h2>"), QRegularExpression::DotMatchesEverythingOption);
	static const QRegularExpression dtRe(QStringLiteral("<div\\s+class=\"dt[^\"]*\">(.*?)</a>\\s*</div>"), QRegularExpression::DotMatchesEverythingOption);
	static const QRegularExpression linkRe(QStringLiteral("<a\\s+class=\"dt-link\"\\s+href=\"/games/(\\d+)[^\"]*\">"));
	static const QRegularExpression imgRe(QStringLiteral("<img[^>]+src=\"([^\"]+)\""));
	static const QRegularExpression nameRe(QStringLiteral("<span\\s+class=\"dt-name\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
	static const QRegularExpression priceRe(QStringLiteral("<span\\s+class=\"dt-price[^\"]*\">\\s*<b>(.*?)</b>(?:\\s*<s>(.*?)</s>)?"), QRegularExpression::DotMatchesEverythingOption);
	static const QRegularExpression rateRe(QStringLiteral("<span\\s+class=\"dt-rate\">.*?(\\d+\\.\\d+)\\s*</span>"), QRegularExpression::DotMatchesEverythingOption);
	static const QRegularExpression statusRe(QStringLiteral("<span\\s+class=\"dt-status[^\"]*\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
	static const QRegularExpression tagRe(QStringLiteral("<span\\s+class=\"dt-tag\">(.*?)</span>"));
	static const QRegularExpression plusRe(QStringLiteral("<span\\s+class=\"dt-plus-mark\">.*?</i>(.*?)</span>"));

	auto secIt = secRe.globalMatch(html);
	while (secIt.hasNext()) {
		const QString secHtml = secIt.next().captured(1);
		const QString secTitle = decodePsdbHtmlText(h2Re.match(secHtml).captured(1));
		QVariantList games;

		// Check featured rec-lead inside Best deals we recommend
		static const QRegularExpression recLeadRe(QStringLiteral("<a\\s+class=\"rec-lead\"\\s+href=\"/games/(\\d+)[^\"]*\">(.*?)</a>"),
		                                          QRegularExpression::DotMatchesEverythingOption);
		if (const auto rlm = recLeadRe.match(secHtml); rlm.hasMatch()) {
			const QString inner = rlm.captured(2);
			QVariantMap g;
			g["conceptId"] = rlm.captured(1);
			g["coverUrl"] = normalizePsdbUrl(imgRe.match(inner).captured(1));
			static const QRegularExpression recNameRe(QStringLiteral("<span\\s+class=\"rec-name\">(.*?)</span>"));
			static const QRegularExpression recPriceRe(QStringLiteral("<span\\s+class=\"rec-price\">(?:<span\\s+class=\"dc-pct\">(.*?)</span>)?(?:<s>(.*?)</s>)?<b>(.*?)</b>"));
			g["title"] = decodePsdbHtmlText(recNameRe.match(inner).captured(1));
			if (const auto pm = recPriceRe.match(inner); pm.hasMatch()) {
				g["discountText"] = decodePsdbHtmlText(pm.captured(1));
				g["wasPrice"] = decodePsdbHtmlText(pm.captured(2));
				g["nowPrice"] = decodePsdbHtmlText(pm.captured(3));
			}
			g["statusNote"] = QStringLiteral("编辑推荐");
			if (!g["conceptId"].toString().isEmpty() && !g["title"].toString().isEmpty())
				games.append(g);
		}

		auto dtIt = dtRe.globalMatch(secHtml);
		while (dtIt.hasNext() && games.size() < 24) {
			const QString cardHtml = dtIt.next().captured(1);
			const QString cid = linkRe.match(cardHtml).captured(1);
			if (cid.isEmpty())
				continue;
			QVariantMap g;
			g["conceptId"] = cid;
			g["coverUrl"] = normalizePsdbUrl(imgRe.match(cardHtml).captured(1));
			g["title"] = decodePsdbHtmlText(nameRe.match(cardHtml).captured(1));
			if (const auto pm = priceRe.match(cardHtml); pm.hasMatch()) {
				g["nowPrice"] = decodePsdbHtmlText(pm.captured(1));
				g["wasPrice"] = decodePsdbHtmlText(pm.captured(2));
			}
			g["rating"] = rateRe.match(cardHtml).captured(1);
			g["statusNote"] = translateEnglishTextToZh(decodePsdbHtmlText(statusRe.match(cardHtml).captured(1)));
			g["discountText"] = decodePsdbHtmlText(tagRe.match(cardHtml).captured(1));
			g["plusBadge"] = decodePsdbHtmlText(plusRe.match(cardHtml).captured(1));
			if (!g["title"].toString().isEmpty())
				games.append(g);
		}

		if (!games.isEmpty()) {
			QVariantMap sec;
			sec["title"] = translateDealsSectionZh(secTitle.isEmpty() ? QStringLiteral("精选优惠") : secTitle);
			sec["games"] = games;
			sections.append(sec);
		}
	}
	out["sections"] = sections;
	return out;
}

QVariantMap parsePsdbCompareHtml(const QString &html, const QStringList &conceptIds, const QString &compareRegion)
{
	QVariantMap out;
	out["pageKey"] = QStringLiteral("compare");
	out["compareRegion"] = compareRegion;
	out["conceptIds"] = conceptIds;

	QVariantList games;
	const int tblIdx = html.indexOf(QStringLiteral("class=\"cmp-table\""));
	if (tblIdx >= 0) {
		const int theadEnd = html.indexOf(QStringLiteral("</thead>"), tblIdx);
		const QString thead = html.mid(tblIdx, theadEnd > tblIdx ? theadEnd - tblIdx : 4000);
		static const QRegularExpression thRe(QStringLiteral("<th\\s+class=\"cmp-g\"[^>]*><a\\s+href=\"/games/(\\d+)\"[^>]*title=\"([^\"]*)\"[^>]*><img\\s+src=\"([^\"]+)\""),
		                                     QRegularExpression::DotMatchesEverythingOption);
		auto it = thRe.globalMatch(thead);
		while (it.hasNext()) {
			const auto m = it.next();
			QVariantMap g;
			g["conceptId"] = m.captured(1);
			g["title"] = decodePsdbHtmlText(m.captured(2));
			g["coverUrl"] = normalizePsdbUrl(m.captured(3));
			games.append(g);
		}
	}
	out["games"] = games;

	auto parseCmpTableRows = [&](const QString &tableHtml, int mode) -> QVariantList {
		// mode 0 = headRows, 1 = regionRows, 2 = storeRows
		QVariantList rows;
		static const QRegularExpression trRe(QStringLiteral("<tr>\\s*<th[^>]*>(.*?)</th>(.*?)</tr>"), QRegularExpression::DotMatchesEverythingOption);
		static const QRegularExpression tdRe(QStringLiteral("<td\\s+class=\"([^\"]*)\">(.*?)</td>"), QRegularExpression::DotMatchesEverythingOption);
		static const QRegularExpression flagRe(QStringLiteral("#flag-([A-Z0-9]+)"));
		auto rit = trRe.globalMatch(tableHtml);
		while (rit.hasNext()) {
			const auto rm = rit.next();
			const QString thRaw = rm.captured(1);
			QString label = decodePsdbHtmlText(thRaw);
			QString storeCode;
			if (mode == 0) {
				label = translateCompareMeasureZh(label);
			} else if (mode == 1) {
				label = translateRegionNameZh(label);
			} else if (mode == 2) {
				storeCode = flagRe.match(thRaw).captured(1);
				if (!storeCode.isEmpty())
					label = translateStoreCountryZh(storeCode, label);
			}
			QVariantList cells;
			auto cit = tdRe.globalMatch(rm.captured(2));
			while (cit.hasNext()) {
				const auto cm = cit.next();
				QVariantMap c;
				c["isLead"] = cm.captured(1).contains(QStringLiteral("is-lead"));
				c["value"] = (mode == 0) ? translateCompareCellZh(decodePsdbHtmlText(cm.captured(2))) : decodePsdbHtmlText(cm.captured(2));
				cells.append(c);
			}
			if (!cells.isEmpty()) {
				QVariantMap r;
				r["label"] = label;
				if (!storeCode.isEmpty())
					r["storeCode"] = storeCode;
				r["cells"] = cells;
				rows.append(r);
			}
		}
		return rows;
	};

	static const QRegularExpression secRe(QStringLiteral("<section[^>]*>(.*?)</section>"), QRegularExpression::DotMatchesEverythingOption);
	auto sit = secRe.globalMatch(html);
	while (sit.hasNext()) {
		const QString s = sit.next().captured(1);
		if (s.contains(QStringLiteral("Head to head")))
			out["headRows"] = parseCmpTableRows(s, 0);
		else if (s.contains(QStringLiteral("By region")))
			out["regionRows"] = parseCmpTableRows(s, 1);
		else if (s.contains(QStringLiteral("Store by store")))
			out["storeRows"] = parseCmpTableRows(s, 2);
	}
	return out;
}

QVariantMap parsePsdbTopRatedHtml(const QString &html, const QString &period, const QString &sort, const QString &genre, bool gems, const QString &showMode)
{
	QVariantMap out;
	out["pageKey"] = QStringLiteral("top-rated");
	out["period"] = period;
	out["sort"] = sort;
	out["genre"] = genre;
	out["gems"] = gems;
	out["show"] = showMode;

	static const QRegularExpression h2Re(QStringLiteral("id=\"trp-title\"[^>]*>(.*?)</h2>"));
	static const QRegularExpression ruleRe(QStringLiteral("<span\\s+class=\"rl-rule\">(.*?)</span>"));
	QString heading = decodePsdbHtmlText(h2Re.match(html).captured(1));
	if (heading.compare(QLatin1String("Top rated of 2026"), Qt::CaseInsensitive) == 0)
		heading = QStringLiteral("2026 年度高分佳作榜");
	else if (heading.compare(QLatin1String("Top rated of all time"), Qt::CaseInsensitive) == 0)
		heading = QStringLiteral("PlayStation 历史总评高分榜");
	out["heading"] = heading.isEmpty() ? QStringLiteral("PlayStation 高分排行") : heading;
	QString rule = decodePsdbHtmlText(ruleRe.match(html).captured(1));
	rule.replace(QStringLiteral(" ratings"), QStringLiteral(" 条评价以上"));
	out["ruleText"] = rule;

	QVariantList items;
	const int olIdx = html.indexOf(QStringLiteral("trp-list"));
	if (olIdx >= 0) {
		const int olEnd = html.indexOf(QStringLiteral("</ol>"), olIdx);
		const QString sub = html.mid(olIdx, olEnd > olIdx ? olEnd - olIdx : 45000);
		static const QRegularExpression liRe(QStringLiteral("<li[^>]*>\\s*<a\\s+href=\"/games/(\\d+)[^\"]*\">(.*?)</a>\\s*</li>"),
		                                     QRegularExpression::DotMatchesEverythingOption);
		static const QRegularExpression rankRe(QStringLiteral("<span\\s+class=\"tr-rank\">(\\d+)</span>"));
		static const QRegularExpression imgRe(QStringLiteral("<img[^>]+src=\"([^\"]+)\""));
		static const QRegularExpression nameRe(QStringLiteral("<span\\s+class=\"tr-name\">(.*?)</span>"));
		static const QRegularExpression meterRe(QStringLiteral("width:\\s*([0-9.]+)%"));
		static const QRegularExpression scoreRe(QStringLiteral("<b>([0-9.]+)</b>"));
		static const QRegularExpression revRe(QStringLiteral("<small>(.*?)</small>"));
		auto it = liRe.globalMatch(sub);
		while (it.hasNext() && items.size() < 100) {
			const auto m = it.next();
			const QString inner = m.captured(2);
			QVariantMap item;
			item["conceptId"] = m.captured(1);
			item["rank"] = rankRe.match(inner).captured(1).toInt();
			item["coverUrl"] = normalizePsdbUrl(imgRe.match(inner).captured(1));
			item["title"] = decodePsdbHtmlText(nameRe.match(inner).captured(1));
			item["meterPct"] = meterRe.match(inner).captured(1).toDouble();
			item["rating"] = scoreRe.match(inner).captured(1);
			item["reviewsText"] = translateEnglishTextToZh(decodePsdbHtmlText(revRe.match(inner).captured(1)));
			if (!item["title"].toString().isEmpty())
				items.append(item);
		}
	}
	out["hasMore"] = html.contains(QLatin1String("show=100"));
	out["items"] = items;
	return out;
}

QVariantMap parsePsdbBestSellersHtml(const QString &html, const QString &mode, const QString &window)
{
	QVariantMap out;
	out["pageKey"] = QStringLiteral("best-sellers");
	out["mode"] = mode;
	out["window"] = window;

	static const QRegularExpression khRe(QStringLiteral("<div\\s+class=\"k-head\"><h2>(.*?)</h2>"));
	const QString periodRaw = decodePsdbHtmlText(khRe.match(html).captured(1));
	QString periodZh = periodRaw;
	if (periodRaw.contains(QStringLiteral(" to "))) {
		const QStringList p = periodRaw.split(QStringLiteral(" to "));
		if (p.size() == 2)
			periodZh = translatePsdbDateZh(p[0]) + QStringLiteral(" 至 ") + translatePsdbDateZh(p[1]);
	}
	out["periodLabel"] = translateMonthYearZh(periodZh);

	QVariantList items;
	static const QRegularExpression cardRe(QStringLiteral("<a\\s+class=\"k-card\"\\s+href=\"/games/(\\d+)[^\"]*\">(.*?)</a>"),
	                                       QRegularExpression::DotMatchesEverythingOption);
	static const QRegularExpression imgRe(QStringLiteral("<img[^>]+src=\"([^\"]+)\""));
	static const QRegularExpression rankRe(QStringLiteral("<b\\s+class=\"k-card-rank\">(\\d+)</b>"));
	static const QRegularExpression nameRe(QStringLiteral("<span\\s+class=\"k-card-name\">(.*?)</span>"));
	auto it = cardRe.globalMatch(html);
	while (it.hasNext() && items.size() < 40) {
		const auto m = it.next();
		const QString inner = m.captured(2);
		QVariantMap item;
		item["conceptId"] = m.captured(1);
		item["rank"] = rankRe.match(inner).captured(1).toInt();
		item["coverUrl"] = normalizePsdbUrl(imgRe.match(inner).captured(1));
		item["title"] = decodePsdbHtmlText(nameRe.match(inner).captured(1));
		if (!item["title"].toString().isEmpty())
			items.append(item);
	}
	out["items"] = items;
	return out;
}

QVariantMap parsePsdbSonyBizHtml(const QString &html)
{
	QVariantMap out;
	out["pageKey"] = QStringLiteral("sony");

	// Latest quarter summary headline ("July to September 2026 at a glance")
	static const QRegularExpression h2Re(QStringLiteral("class=\"rankings-section bz-g\">\\s*<h2>(.*?)</h2>"));
	QString latestTitle = decodePsdbHtmlText(h2Re.match(html).captured(1));
	latestTitle.replace(QStringLiteral(" at a glance"), QStringLiteral(" 季度核心业绩速览"), Qt::CaseInsensitive);
	static const QRegularExpression spanRangeRe(
		QStringLiteral("\\b(January|February|March|April|May|June|July|August|September|October|November|December)\\s+to\\s+(January|February|March|April|May|June|July|August|September|October|November|December)\\s+(\\d{4})\\b"),
		QRegularExpression::CaseInsensitiveOption);
	if (const auto rm = spanRangeRe.match(latestTitle); rm.hasMatch()) {
		const int m1 = parseEnglishMonthNum(rm.captured(1));
		const int m2 = parseEnglishMonthNum(rm.captured(2));
		if (m1 > 0 && m2 > 0)
			latestTitle.replace(rm.captured(0), QStringLiteral("%1年%2月 - %3月").arg(rm.captured(3)).arg(m1).arg(m2));
	}
	out["latestTitle"] = translateMonthYearZh(latestTitle);

	// Summary table bz-lines (parse only inside <tbody> so <thead> never merges into row 1)
	QVariantList summaryRows;
	const int tblIdx = html.indexOf(QStringLiteral("class=\"bz-lines\""));
	if (tblIdx >= 0) {
		const int tbIdx = html.indexOf(QStringLiteral("<tbody>"), tblIdx);
		const int parseStart = tbIdx > tblIdx ? tbIdx : tblIdx;
		const int tblEnd = html.indexOf(QStringLiteral("</table>"), parseStart);
		const QString sub = html.mid(parseStart, tblEnd > parseStart ? tblEnd - parseStart : 6000);
		static const QRegularExpression trRe(QStringLiteral("<tr[^>]*>\\s*<th[^>]*>(.*?)</th>\\s*<td\\s+class=\"v\">(.*?)</td>\\s*<td\\s+class=\"c\">(.*?)</td>\\s*<td[^>]*>(.*?)</td>\\s*</tr>"),
		                                     QRegularExpression::DotMatchesEverythingOption);
		static const QRegularExpression usdRe(QStringLiteral("<span\\s+class=\"m-usd\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
		static const QRegularExpression yenRe(QStringLiteral("<span\\s+class=\"m-yen\">(.*?)</span>"), QRegularExpression::DotMatchesEverythingOption);
		auto it = trRe.globalMatch(sub);
		while (it.hasNext()) {
			const auto m = it.next();
			const QString label = translateSonyMetricZh(decodePsdbHtmlText(m.captured(1)));
			const QString vCell = m.captured(2);
			const QString yoyCell = m.captured(3);
			const QString qoqCell = m.captured(4);
			QVariantMap row;
			row["label"] = label;
			const bool hasDual = vCell.contains(QLatin1String("m-usd"));
			row["valUsd"] = hasDual ? decodePsdbHtmlText(usdRe.match(vCell).captured(1)) : decodePsdbHtmlText(vCell);
			row["valYen"] = hasDual ? decodePsdbHtmlText(yenRe.match(vCell).captured(1)) : decodePsdbHtmlText(vCell);
			row["yoyUsd"] = yoyCell.contains(QLatin1String("m-usd")) ? decodePsdbHtmlText(usdRe.match(yoyCell).captured(1)) : decodePsdbHtmlText(yoyCell);
			row["yoyYen"] = yoyCell.contains(QLatin1String("m-yen")) ? decodePsdbHtmlText(yenRe.match(yoyCell).captured(1)) : decodePsdbHtmlText(yoyCell);
			row["qoqUsd"] = qoqCell.contains(QLatin1String("m-usd")) ? decodePsdbHtmlText(usdRe.match(qoqCell).captured(1)) : decodePsdbHtmlText(qoqCell);
			row["qoqYen"] = qoqCell.contains(QLatin1String("m-yen")) ? decodePsdbHtmlText(yenRe.match(qoqCell).captured(1)) : decodePsdbHtmlText(qoqCell);
			row["yoyUp"] = yoyCell.contains(QLatin1String("class=\"up\""));
			row["qoqUp"] = qoqCell.contains(QLatin1String("class=\"up\""));
			summaryRows.append(row);
		}
	}
	out["summaryRows"] = summaryRows;

	// Embedded JSON <script id="bz-data">
	static const QRegularExpression jsonRe(QStringLiteral("<script[^>]*id=\"bz-data\"[^>]*>(.*?)</script>"),
	                                       QRegularExpression::DotMatchesEverythingOption);
	const auto jm = jsonRe.match(html);
	if (jm.hasMatch()) {
		const QJsonDocument doc = QJsonDocument::fromJson(jm.captured(1).trimmed().toUtf8());
		if (doc.isObject()) {
			const QVariantMap rawMap = doc.object().toVariantMap();
			out["quarters"] = rawMap.value("quarters").toList();
			out["years"] = rawMap.value("years").toList();
		}
	}
	return out;
}

} // namespace

void PsnApiClient::fetchStoreSubPage(const QString &pageKey, const QVariantMap &params, const QString &storeRegion)
{
	const QString key = pageKey.trimmed();
	const StoreLocaleInfo locInfo = resolveStoreLocale(storeRegion);

	QString url;
	QString cacheKey;
	QString tdRegion = QStringLiteral("us");
	QString tdPlatform;
	QString tdMonth;
	QStringList cmpIds;
	QString cmpRegion = QStringLiteral("US");
	QString trPeriod;
	QString trSort;
	QString trGenre;
	QString trShow;
	bool trGems = false;
	QString bsMode = QStringLiteral("best-sellers");
	QString bsWindow;

	if (key == QLatin1String("top-downloads")) {
		tdRegion = params.value("regionSlug").toString().trimmed();
		if (tdRegion.isEmpty())
			tdRegion = QStringLiteral("us");
		tdPlatform = params.value("platform").toString().trimmed();
		tdMonth = params.value("month").toString().trimmed();
		QUrl u(QStringLiteral("https://ps-store-db.live/top-downloads/%1").arg(tdRegion));
		QUrlQuery q;
		if (!tdPlatform.isEmpty()) q.addQueryItem(QStringLiteral("platform"), tdPlatform);
		if (!tdMonth.isEmpty()) q.addQueryItem(QStringLiteral("month"), tdMonth);
		u.setQuery(q);
		url = u.toString();
		cacheKey = QStringLiteral("td|%1|%2|%3").arg(tdRegion, tdPlatform, tdMonth);
	} else if (key == QLatin1String("deals")) {
		url = QStringLiteral("https://ps-store-db.live/deals?store=%1").arg(locInfo.region);
		cacheKey = QStringLiteral("deals|%1").arg(locInfo.region);
	} else if (key == QLatin1String("compare")) {
		cmpIds = params.value("conceptIds").toStringList();
		if (cmpIds.isEmpty())
			cmpIds = QStringList{ QStringLiteral("201930"), QStringLiteral("10000730") };
		cmpRegion = params.value("compareRegion").toString().trimmed().toUpper();
		if (cmpRegion.isEmpty())
			cmpRegion = QStringLiteral("US");
		url = QStringLiteral("https://ps-store-db.live/compare?games=%1&region=%2")
		          .arg(cmpIds.join(QLatin1Char(',')), cmpRegion);
		cacheKey = QStringLiteral("cmp|%1|%2").arg(cmpIds.join(','), cmpRegion);
	} else if (key == QLatin1String("top-rated")) {
		trPeriod = params.value("period").toString().trimmed();
		trSort = params.value("sort").toString().trimmed();
		trGenre = params.value("genre").toString().trimmed();
		trShow = params.value("show").toString().trimmed();
		trGems = params.value("gems").toBool();
		QUrl u(QStringLiteral("https://ps-store-db.live/top-rated"));
		QUrlQuery q;
		q.addQueryItem(QStringLiteral("store"), locInfo.region);
		if (!trPeriod.isEmpty()) q.addQueryItem(QStringLiteral("period"), trPeriod);
		if (!trSort.isEmpty()) q.addQueryItem(QStringLiteral("sort"), trSort);
		if (!trGenre.isEmpty()) q.addQueryItem(QStringLiteral("genre"), trGenre);
		if (!trShow.isEmpty()) q.addQueryItem(QStringLiteral("show"), trShow);
		if (trGems) q.addQueryItem(QStringLiteral("gems"), QStringLiteral("1"));
		u.setQuery(q);
		url = u.toString();
		cacheKey = QStringLiteral("tr|%1|%2|%3|%4|%5|%6").arg(locInfo.region, trPeriod, trSort, trGenre, trGems ? "1" : "0", trShow);
	} else if (key == QLatin1String("best-sellers")) {
		bsMode = params.value("mode").toString().trimmed();
		if (bsMode != QLatin1String("most-anticipated"))
			bsMode = QStringLiteral("best-sellers");
		bsWindow = params.value("window").toString().trimmed();
		if (bsMode == QLatin1String("best-sellers") && bsWindow == QLatin1String("30-days"))
			url = QStringLiteral("https://ps-store-db.live/best-sellers/30-days?store=%1").arg(locInfo.region);
		else
			url = QStringLiteral("https://ps-store-db.live/%1?store=%2").arg(bsMode, locInfo.region);
		cacheKey = QStringLiteral("bs|%1|%2|%3").arg(locInfo.region, bsMode, bsWindow);
	} else if (key == QLatin1String("sony")) {
		url = QStringLiteral("https://ps-store-db.live/sony");
		cacheKey = QStringLiteral("sony");
	} else {
		emit storeSubPageError(key, QStringLiteral("未知的商店子页面类型"));
		return;
	}

	auto collectConceptIds = [](const QVariantMap &data) -> QStringList {
		QStringList ids;
		for (const QVariant &v : data.value("items").toList()) {
			const QString cid = v.toMap().value("conceptId").toString();
			if (!cid.isEmpty() && !ids.contains(cid)) ids.append(cid);
		}
		for (const QVariant &sv : data.value("sections").toList()) {
			for (const QVariant &gv : sv.toMap().value("games").toList()) {
				const QString cid = gv.toMap().value("conceptId").toString();
				if (!cid.isEmpty() && !ids.contains(cid)) ids.append(cid);
			}
		}
		for (const QVariant &gv : data.value("games").toList()) {
			const QString cid = gv.toMap().value("conceptId").toString();
			if (!cid.isEmpty() && !ids.contains(cid)) ids.append(cid);
		}
		return ids;
	};

	auto applyZhToSub = [this](QVariantMap &data) {
		for (const QString &listKey : { QStringLiteral("items"), QStringLiteral("games") }) {
			QVariantList list = data.value(listKey).toList();
			if (!list.isEmpty()) {
				applyCachedZhTitlesToList(list);
				data[listKey] = list;
			}
		}
		QVariantList secs = data.value("sections").toList();
		for (int i = 0; i < secs.size(); ++i) {
			QVariantMap sm = secs.at(i).toMap();
			QVariantList games = sm.value("games").toList();
			if (!games.isEmpty()) {
				applyCachedZhTitlesToList(games);
				sm["games"] = games;
				secs[i] = sm;
			}
		}
		if (!secs.isEmpty())
			data["sections"] = secs;
	};

	const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
	if (store_sub_cache_.contains(cacheKey)) {
		CachedStoreSubPage &c = store_sub_cache_[cacheKey];
		if ((nowMs - c.fetchedAtMs) < 20LL * 60LL * 1000LL) {
			applyZhToSub(c.data);
			emit storeSubPageReady(key, c.data);
			enqueueZhTitleLookups(collectConceptIds(c.data));
			return;
		}
	}

	const quint64 gen = ++store_sub_gen_;
	sendPublicGet(url, QByteArrayLiteral("text/html,application/xhtml+xml"), QByteArrayLiteral("en-US,en;q=0.9"),
	              [this, gen, key, cacheKey, locInfo, tdRegion, tdPlatform, tdMonth, cmpIds, cmpRegion, trPeriod, trSort, trGenre, trGems, trShow, bsMode, bsWindow, applyZhToSub, collectConceptIds](bool ok, int status, const QByteArray &raw, const QString &err) {
		if (gen != store_sub_gen_)
			return;
		if (!ok || raw.isEmpty()) {
			emit storeSubPageError(key, !err.isEmpty() ? err : QStringLiteral("加载页面失败（HTTP %1）").arg(status));
			return;
		}
		const QString html = QString::fromUtf8(raw);
		QVariantMap parsed;
		if (key == QLatin1String("top-downloads"))
			parsed = parsePsdbTopDownloadsHtml(html, tdRegion, tdPlatform, tdMonth);
		else if (key == QLatin1String("deals"))
			parsed = parsePsdbDealsHtml(html, locInfo);
		else if (key == QLatin1String("compare"))
			parsed = parsePsdbCompareHtml(html, cmpIds, cmpRegion);
		else if (key == QLatin1String("top-rated"))
			parsed = parsePsdbTopRatedHtml(html, trPeriod, trSort, trGenre, trGems, trShow);
		else if (key == QLatin1String("best-sellers"))
			parsed = parsePsdbBestSellersHtml(html, bsMode, bsWindow);
		else if (key == QLatin1String("sony"))
			parsed = parsePsdbSonyBizHtml(html);

		applyZhToSub(parsed);
		insertCappedTimestampCache(store_sub_cache_, cacheKey, { QDateTime::currentMSecsSinceEpoch(), parsed }, 12);
		emit storeSubPageReady(key, parsed);
		const QStringList cids = collectConceptIds(parsed);
		if (!cids.isEmpty())
			enqueueZhTitleLookups(cids);
	});
}

void PsnApiClient::resolveStoreConceptByTitleId(const QString &titleId, const QString &accessToken, const QString &storeRegion)
{
	const QString tid = titleId.trimmed();
	const StoreLocaleInfo locInfo = resolveStoreLocale(storeRegion);
	if (tid.isEmpty() || accessToken.trimmed().isEmpty()) {
		emit storeTitleConceptReady(tid, QString(), QString(), QString());
		return;
	}

	const quint64 gen = ++store_title_resolve_gen_;
	QString country = QStringLiteral("HK");
	QString language = QStringLiteral("zh-Hans");
	if (locInfo.region == QLatin1String("TW")) {
		country = QStringLiteral("TW");
		language = QStringLiteral("zh-Hant");
	} else if (locInfo.region == QLatin1String("JP")) {
		country = QStringLiteral("JP");
		language = QStringLiteral("ja");
	} else if (locInfo.region == QLatin1String("GB")) {
		country = QStringLiteral("GB");
		language = QStringLiteral("en");
	} else if (locInfo.region == QLatin1String("US")) {
		country = QStringLiteral("US");
		language = QStringLiteral("en");
	}

	auto extractMatch = [tid](const QJsonDocument &doc, QString &outCid, QString &outName, QString &outCover) {
		auto inspectObj = [&tid, &outCid, &outName, &outCover](const QJsonObject &cObj, const QString &cidHint) {
			if (!outCid.isEmpty())
				return;
			QString cid = cObj.value("id").toVariant().toString().trimmed();
			if (cid.isEmpty())
				cid = cObj.value("conceptId").toVariant().toString().trimmed();
			if (cid.isEmpty())
				cid = cidHint;
			QString name = cObj.value("name").toString().trimmed();
			if (name.isEmpty())
				name = cObj.value("localizedName").toString().trimmed();
			if (name.isEmpty())
				name = cObj.value("defaultProduct").toObject().value("name").toString().trimmed();
			const QString cover = extractConceptIconUrl(cObj);
			if (!cid.isEmpty()) {
				outCid = cid;
				outName = name;
				outCover = cover;
			} else if (outName.isEmpty() && !name.isEmpty()) {
				outName = name;
				if (outCover.isEmpty())
					outCover = cover;
			}
		};

		if (doc.isArray()) {
			const QJsonArray arr = doc.array();
			for (const QJsonValue &v : arr) {
				if (v.isObject())
					inspectObj(v.toObject(), QString());
			}
			return;
		}
		if (!doc.isObject())
			return;
		const QJsonObject root = doc.object();
		if (root.value("concepts").isArray()) {
			for (const QJsonValue &v : root.value("concepts").toArray()) {
				if (v.isObject())
					inspectObj(v.toObject(), QString());
			}
		}
		if (outCid.isEmpty() && root.value("concepts").isObject()) {
			const QJsonObject conceptsMap = root.value("concepts").toObject();
			const QJsonObject tidMap = root.value("titleIdsMap").toObject();
			const QString mappedCid = tidMap.value(tid).toVariant().toString().trimmed();
			if (!mappedCid.isEmpty() && conceptsMap.value(mappedCid).isObject())
				inspectObj(conceptsMap.value(mappedCid).toObject(), mappedCid);
			if (outCid.isEmpty()) {
				for (auto it = conceptsMap.constBegin(); it != conceptsMap.constEnd(); ++it) {
					if (it.value().isObject())
						inspectObj(it.value().toObject(), it.key());
				}
			}
		}
		if (outCid.isEmpty() && root.value(tid).isObject())
			inspectObj(root.value(tid).toObject(), QString());
		if (outCid.isEmpty() && root.value("titleIdsMap").isObject()) {
			const QString mappedCid = root.value("titleIdsMap").toObject().value(tid).toVariant().toString().trimmed();
			if (!mappedCid.isEmpty())
				outCid = mappedCid;
		}
	};

	const QString encodedTid = QString::fromLatin1(QUrl::toPercentEncoding(tid));
	const QString primaryUrl = QStringLiteral("https://m.np.playstation.com/api/catalog/v2/titles/%1/concepts?age=99&country=%2&language=%3")
	                               .arg(encodedTid, country, language);
	sendGetJson(primaryUrl, accessToken,
	            [this, gen, tid, accessToken, country, encodedTid, extractMatch](bool ok, int, const QJsonDocument &doc, const QString &) {
		if (gen != store_title_resolve_gen_)
			return;
		QString cid, name, cover;
		if (ok)
			extractMatch(doc, cid, name, cover);
		if (!cid.isEmpty() || country == QLatin1String("US")) {
			emit storeTitleConceptReady(tid, cid, name, cover);
			return;
		}
		const QString fallbackUrl = QStringLiteral("https://m.np.playstation.com/api/catalog/v2/titles/%1/concepts?age=99&country=US&language=en")
		                                .arg(encodedTid);
		sendGetJson(fallbackUrl, accessToken,
		            [this, gen, tid, cid, name, cover, extractMatch](bool ok2, int, const QJsonDocument &doc2, const QString &) {
			if (gen != store_title_resolve_gen_)
				return;
			QString cid2 = cid, name2 = name, cover2 = cover;
			if (ok2)
				extractMatch(doc2, cid2, name2, cover2);
			emit storeTitleConceptReady(tid, cid2, name2, cover2);
		});
	});
}
