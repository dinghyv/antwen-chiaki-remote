#include "psnapiclient.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSharedPointer>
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
}

void PsnApiClient::invalidateHistoryRequests()
{
	++history_gen_;
}

void PsnApiClient::invalidateTrophyDetailRequests()
{
	++detail_gen_;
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

void PsnApiClient::fetchTitleTrophies(const QString &accountId,
                                      const QString &accessToken,
                                      const QString &npCommunicationId,
                                      const QString &npServiceName,
                                      const QString &titleId,
                                      const QString &targetUserId)
{
	if (accessToken.isEmpty()) {
		emit titleTrophiesError(accountId, QStringLiteral("缺少游玩历史访问凭证"), true);
		return;
	}

	const quint64 gen = ++detail_gen_;
	const QString userSegment = targetUserId.isEmpty()
	                                ? QStringLiteral("me")
	                                : QString::fromUtf8(QUrl::toPercentEncoding(targetUserId));

	if (npCommunicationId.isEmpty() && !titleId.isEmpty()) {
		const QString mapUrl = QStringLiteral("https://m.np.playstation.com/api/trophy/v1/users/%1/titles/trophyTitles?npTitleIds=%2")
		                           .arg(userSegment, QString::fromUtf8(QUrl::toPercentEncoding(titleId)));
		sendGetJson(mapUrl, accessToken, [this, gen, accountId, accessToken, npServiceName, targetUserId](bool ok, int status, const QJsonDocument &doc, const QString &err) {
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
				if (!titles.isEmpty() && titles.first().isObject()) {
					const QJsonArray tlist = titles.first().toObject().value("trophyTitles").toArray();
					if (!tlist.isEmpty() && tlist.first().isObject()) {
						const QJsonObject firstTt = tlist.first().toObject();
						const QString resolvedCommId = firstTt.value("npCommunicationId").toString();
						const QString resolvedSvc = firstTt.value("npServiceName").toString();
						if (!resolvedCommId.isEmpty()) {
							fetchTitleTrophies(accountId, accessToken, resolvedCommId, !resolvedSvc.isEmpty() ? resolvedSvc : npServiceName, QString(), targetUserId);
							return;
						}
					}
				}
			}
			emit titleTrophiesError(accountId,
			                        !err.isEmpty() ? err : QStringLiteral("该游戏暂无关联的 PSN 奖杯组"),
			                        false);
		});
		return;
	}

	if (npCommunicationId.isEmpty()) {
		emit titleTrophiesError(accountId, QStringLiteral("该游戏暂无奖杯数据"), false);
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
		else if (!err.isEmpty() && dst->error.isEmpty())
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
	const QString friendsUrl = QStringLiteral("https://m.np.playstation.com/api/userProfile/v1/internal/users/me/friends?limit=500");

	sendGetJson(friendsUrl, accessToken, [this, gen, accountId, accessToken](bool ok, int status, const QJsonDocument &doc, const QString &err) {
		if (gen != friends_gen_)
			return;
		if (status == 401 || status == 403) {
			emit friendsError(accountId, QStringLiteral("好友读取凭证已过期或权限不足"), true);
			return;
		}
		if (!ok || !doc.isObject()) {
			emit friendsError(accountId, !err.isEmpty() ? err : QStringLiteral("获取好友列表失败"), false);
			return;
		}

		QStringList friendIds;
		const QJsonArray arr = doc.object().value("friends").toArray();
		for (const QJsonValue &v : arr) {
			QString fid;
			if (v.isString())
				fid = v.toString().trimmed();
			else if (v.isObject())
				fid = v.toObject().value("accountId").toString().trimmed();
			if (!fid.isEmpty() && !friendIds.contains(fid))
				friendIds.append(fid);
		}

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
	});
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
		else if (ok && doc.isObject())
			st->presenceObj = doc.object();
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
