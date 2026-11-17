#include "psnaccountid.h"
#include "jsonrequester.h"

#include <QJsonArray>
#include <qjsonobject.h>
#include <QJsonDocument>
#include <QObject>
#include <QDebug>
#include <QUrl>

namespace {
QString extractBestAvatarUrl(const QJsonObject &prof) {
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
    const QJsonArray arr = prof.contains("avatarUrls") ? prof.value("avatarUrls").toArray() : prof.value("avatars").toArray();
    for (const QJsonValue &v : arr) {
        if (!v.isObject())
            continue;
        const QJsonObject o = v.toObject();
        QString url = o.value("avatarUrl").toString();
        if (url.isEmpty())
            url = o.value("url").toString();
        if (url.isEmpty())
            continue;
        const int r = rankOf(o.value("size").toString());
        if (r >= bestRank) {
            bestRank = r;
            bestUrl = url;
        }
    }
    return bestUrl;
}
}

PSNAccountID::PSNAccountID(Settings *settings, QObject *parent)
    : QObject(parent)
    , settings(settings)
{
    basicAuthHeader = JsonRequester::generateBasicAuthHeader(PSNAuth::CLIENT_ID, PSNAuth::CLIENT_SECRET);
}

static void extractJwtFields(const QString& accessToken, QString& outUserId, QString& outRegion) {
    const QStringList parts = accessToken.split('.');
    if (parts.size() < 2)
        return;
    const QByteArray payload = QByteArray::fromBase64(parts[1].toUtf8(), QByteArray::Base64UrlEncoding);
    const QJsonDocument doc = QJsonDocument::fromJson(payload);
    if (!doc.isObject())
        return;
    const QJsonObject obj = doc.object();
    outUserId = obj.value("sub").toString();
    if (outUserId.isEmpty())
        outUserId = obj.value("account_id").toString();
    outRegion = obj.value("legal_country").toString();
    if (outRegion.isEmpty())
        outRegion = obj.value("country_code").toString();
}

void PSNAccountID::GetPsnAccountId(QString redirectCode, QString npsso) {
    pendingCode = redirectCode;
    pendingNpsso = std::move(npsso);
    triedProfileFallback = false;
    finalizingProfile = false;
    pendingAccountIdDecimal.clear();
    pendingAccountIdB64.clear();
    pendingRegion.clear();
    pendingAvatarUrl.clear();
    pendingIsPlus = false;
    lastAccessToken.clear();
    lastRefreshToken.clear();
    lastTokenExpiry.clear();
    const bool useV3 = redirectCode.startsWith("v3.");
    triedV3Token = useV3;

    const QString encodedCode = QString::fromUtf8(QUrl::toPercentEncoding(redirectCode));
    const QString encodedRedirect = QString::fromUtf8(QUrl::toPercentEncoding("https://remoteplay.dl.playstation.net/remoteplay/redirect"));
    const QString encodedScope = QString::fromUtf8(QUrl::toPercentEncoding("psn:clientapp referenceDataService:countryConfig.read pushNotification:webSocket.desktop.connect sessionManager:remotePlaySession.system.update"));

    QString body;
    QString targetUrl;
    if (useV3) {
        targetUrl = PSNAuth::V3_TOKEN_URL;
        body = QString("code=%1&redirect_uri=%2&grant_type=authorization_code&scope=%3&token_format=jwt")
                   .arg(encodedCode, encodedRedirect, encodedScope);
    } else {
        targetUrl = PSNAuth::TOKEN_URL;
        body = QString("grant_type=authorization_code&code=%1&scope=psn:clientapp referenceDataService:countryConfig.read pushNotification:webSocket.desktop.connect sessionManager:remotePlaySession.system.update&redirect_uri=https://remoteplay.dl.playstation.net/remoteplay/redirect&")
                   .arg(encodedCode);
    }
    JsonRequester* requester = new JsonRequester(this);
    connect(requester, &JsonRequester::requestFinished, this, &PSNAccountID::handleAccessTokenResponse);
    connect(requester, &JsonRequester::requestError, this, &PSNAccountID::handleErrorResponse);
    requester->makePostRequest(targetUrl, basicAuthHeader, "application/x-www-form-urlencoded", std::move(body));
}

void PSNAccountID::handleAccessTokenResponse(const QString& url, const QJsonDocument& jsonDocument) {
    QJsonObject object = jsonDocument.object();
    QString access_token = object.value("access_token").toString();
    QString refresh_token = object.value("refresh_token").toString();
    QDateTime currentTime = QDateTime::currentDateTime();
    auto secondsLeft = object.value("expires_in").toInt();
    QDateTime expiry = currentTime.addSecs(secondsLeft);
    QString access_token_expiry = expiry.toString(settings->GetTimeFormat());
    lastAccessToken = access_token;
    lastRefreshToken = refresh_token;
    lastTokenExpiry = access_token_expiry;

    QString jwtUserId;
    extractJwtFields(access_token, jwtUserId, pendingRegion);
    bool ok = false;
    long long numericId = jwtUserId.toLongLong(&ok);
    if (ok && numericId > 0) {
        pendingAccountIdDecimal = jwtUserId;
        pendingAccountIdB64 = to_bytes_little_endian(numericId, 8).toBase64();
        fetchProfileOrFinish();
        return;
    }

    QString accountInfoUrl = QString("%1/%2").arg(PSNAuth::TOKEN_URL).arg(access_token);
    JsonRequester* requester = new JsonRequester(this);
    connect(requester, &JsonRequester::requestFinished, this, &PSNAccountID::handUserIDResponse);
    connect(requester, &JsonRequester::requestError, this, &PSNAccountID::handleErrorResponse);
    requester->makeGetRequest(accountInfoUrl, basicAuthHeader, "application/json");
}

void PSNAccountID::handUserIDResponse(const QString& url, const QJsonDocument& jsonDocument) {
    QJsonObject object = jsonDocument.object();
    QString user_id = object.value("user_id").toString();
    QString online_id;
    QString region = object.value("region").toString();
    if (object.contains("profile") && object.value("profile").isObject()) {
        const QJsonObject prof = object.value("profile").toObject();
        if (user_id.isEmpty())
            user_id = prof.value("accountId").toString();
        online_id = prof.value("onlineId").toString();
        if (region.isEmpty())
            region = prof.value("region").toString();
        const QString av = extractBestAvatarUrl(prof);
        if (!av.isEmpty())
            pendingAvatarUrl = av;
        if (prof.contains("plus"))
            pendingIsPlus = (prof.value("plus").toInt(0) > 0 || prof.value("plus").toBool(false));
        else if (prof.contains("isPlus"))
            pendingIsPlus = prof.value("isPlus").toBool(false);
    }
    if (pendingAvatarUrl.isEmpty())
        pendingAvatarUrl = extractBestAvatarUrl(object);
    if (!pendingIsPlus && object.contains("plus"))
        pendingIsPlus = (object.value("plus").toInt(0) > 0 || object.value("plus").toBool(false));
    if (user_id.isEmpty()) {
        user_id = object.value("accountId").toString();
    }
    if (online_id.isEmpty()) {
        online_id = object.value("onlineId").toString();
    }
    bool ok = false;
    long long numericId = user_id.toLongLong(&ok);
    if (!ok || numericId <= 0) {
        emit AccountIDError(url, QStringLiteral("Invalid or empty accountId in PSN response"));
        emit Finished();
        return;
    }
    pendingAccountIdDecimal = user_id;
    pendingAccountIdB64 = to_bytes_little_endian(numericId, 8).toBase64();
    if (!region.isEmpty())
        pendingRegion = region;

    if (!online_id.isEmpty()) {
        completeWithAccount(online_id, pendingRegion);
    } else {
        fetchProfileOrFinish();
    }
}

void PSNAccountID::fetchProfileOrFinish() {
    if (lastAccessToken.isEmpty() || finalizingProfile) {
        completeWithAccount(QString(), pendingRegion, pendingAvatarUrl);
        return;
    }
    finalizingProfile = true;
    const QString profileUrl = QStringLiteral("https://us-prof.np.community.playstation.net/userProfile/v1/users/me/profile2?fields=accountId,onlineId,npId,avatarUrls,plus");
    JsonRequester* requester = new JsonRequester(this);
    connect(requester, &JsonRequester::requestFinished, this, &PSNAccountID::handleProfileEnrichResponse);
    connect(requester, &JsonRequester::requestError, this, &PSNAccountID::handleErrorResponse);
    requester->makeGetRequest(profileUrl, JsonRequester::generateBearerAuthHeader(lastAccessToken), "application/json");
}

void PSNAccountID::handleProfileEnrichResponse(const QString&, const QJsonDocument& jsonDocument) {
    const QJsonObject object = jsonDocument.object();
    QJsonObject prof = object;
    if (object.contains("profile") && object.value("profile").isObject())
        prof = object.value("profile").toObject();

    const QString onlineId = prof.value("onlineId").toString();
    QString region = prof.value("region").toString();
    if (region.isEmpty())
        region = pendingRegion;
    QString avatarUrl = extractBestAvatarUrl(prof);
    if (avatarUrl.isEmpty())
        avatarUrl = pendingAvatarUrl;
    if (prof.contains("plus"))
        pendingIsPlus = (prof.value("plus").toInt(0) > 0 || prof.value("plus").toBool(false));
    else if (prof.contains("isPlus"))
        pendingIsPlus = prof.value("isPlus").toBool(false);
    completeWithAccount(onlineId, region, avatarUrl);
}

void PSNAccountID::completeWithAccount(const QString& onlineId, const QString& region, const QString& avatarUrl) {
    PsnAccountEntry entry;
    entry.account_id = pendingAccountIdDecimal;
    entry.psn_account_id_b64 = pendingAccountIdB64;
    entry.online_id = onlineId;
    entry.region = !region.isEmpty() ? region : pendingRegion;
    entry.avatar_url = !avatarUrl.isEmpty() ? avatarUrl : pendingAvatarUrl;
    entry.npsso = pendingNpsso;
    entry.access_token = lastAccessToken;
    entry.refresh_token = lastRefreshToken;
    entry.expiry = lastTokenExpiry;
    entry.is_plus = pendingIsPlus;
    settings->UpsertPsnAccount(entry, true);

    emit AccountIDResponse(pendingAccountIdB64);
    emit Finished();
}

void PSNAccountID::handleErrorResponse(const QString& url, const QString& error, const QNetworkReply::NetworkError& err) {
    if (finalizingProfile && !pendingAccountIdB64.isEmpty()) {
        // Profile enrichment failed (e.g. network hiccup), still complete login with the valid account & tokens
        completeWithAccount(QString(), pendingRegion, pendingAvatarUrl);
        return;
    }
    if (!triedV3Token && url == PSNAuth::TOKEN_URL && !pendingCode.isEmpty()) {
        triedV3Token = true;
        const QString encodedCode = QString::fromUtf8(QUrl::toPercentEncoding(pendingCode));
        const QString encodedRedirect = QString::fromUtf8(QUrl::toPercentEncoding("https://remoteplay.dl.playstation.net/remoteplay/redirect"));
        const QString encodedScope = QString::fromUtf8(QUrl::toPercentEncoding("psn:clientapp referenceDataService:countryConfig.read pushNotification:webSocket.desktop.connect sessionManager:remotePlaySession.system.update"));
        QString body = QString("code=%1&redirect_uri=%2&grant_type=authorization_code&scope=%3&token_format=jwt")
                           .arg(encodedCode, encodedRedirect, encodedScope);
        JsonRequester* requester = new JsonRequester(this);
        connect(requester, &JsonRequester::requestFinished, this, &PSNAccountID::handleAccessTokenResponse);
        connect(requester, &JsonRequester::requestError, this, &PSNAccountID::handleErrorResponse);
        requester->makePostRequest(PSNAuth::V3_TOKEN_URL, basicAuthHeader, "application/x-www-form-urlencoded", std::move(body));
        return;
    }
    if (!triedProfileFallback && !lastAccessToken.isEmpty() && url.startsWith(PSNAuth::TOKEN_URL + "/")) {
        triedProfileFallback = true;
        const QString profileUrl = QStringLiteral("https://us-prof.np.community.playstation.net/userProfile/v1/users/me/profile2?fields=accountId,onlineId,npId,avatarUrls,plus");
        JsonRequester* requester = new JsonRequester(this);
        connect(requester, &JsonRequester::requestFinished, this, &PSNAccountID::handUserIDResponse);
        connect(requester, &JsonRequester::requestError, this, &PSNAccountID::handleErrorResponse);
        requester->makeGetRequest(profileUrl, JsonRequester::generateBearerAuthHeader(lastAccessToken), "application/json");
        return;
    }
    emit AccountIDError(url, error);
    emit Finished();
}
