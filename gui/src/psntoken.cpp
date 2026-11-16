#include "psntoken.h"
#include "psnaccountid.h"
#include <qjsonobject.h>
#include "jsonrequester.h"

#include <QObject>
#include <QDateTime>
#include <QDebug>
#include <QUrl>

PSNToken::PSNToken(Settings *settings, QObject *parent)
    : QObject(parent)
    , settings(settings)
{
    basicAuthHeader = JsonRequester::generateBasicAuthHeader(PSNAuth::CLIENT_ID, PSNAuth::CLIENT_SECRET);
}

void PSNToken::InitPsnToken(QString redirectCode) {
    QString body = QString("grant_type=authorization_code&code=%1&scope=psn:clientapp referenceDataService:countryConfig.read pushNotification:webSocket.desktop.connect sessionManager:remotePlaySession.system.update&redirect_uri=https://remoteplay.dl.playstation.net/remoteplay/redirect&").arg(redirectCode);
    JsonRequester* requester = new JsonRequester(this);
    connect(requester, &JsonRequester::requestFinished, this, &PSNToken::handleAccessTokenResponse);
    connect(requester, &JsonRequester::requestError, this, &PSNToken::handleErrorResponse);
    requester->makePostRequest(PSNAuth::TOKEN_URL, basicAuthHeader, "application/x-www-form-urlencoded", std::move(body));
}

void PSNToken::RefreshPsnToken(QString refreshToken) {
    pendingRefreshToken = refreshToken;
    const bool useV3 = refreshToken.startsWith("v3.");
    triedV3Refresh = useV3;

    const QString encodedRt = QString::fromUtf8(QUrl::toPercentEncoding(refreshToken));
    const QString encodedRedirect = QString::fromUtf8(QUrl::toPercentEncoding("https://remoteplay.dl.playstation.net/remoteplay/redirect"));
    const QString encodedScope = QString::fromUtf8(QUrl::toPercentEncoding("psn:clientapp referenceDataService:countryConfig.read pushNotification:webSocket.desktop.connect sessionManager:remotePlaySession.system.update"));

    QString body;
    QString targetUrl;
    if (useV3) {
        targetUrl = PSNAuth::V3_TOKEN_URL;
        body = QString("refresh_token=%1&grant_type=refresh_token&scope=%2&redirect_uri=%3&token_format=jwt")
                   .arg(encodedRt, encodedScope, encodedRedirect);
    } else {
        targetUrl = PSNAuth::TOKEN_URL;
        body = QString("grant_type=refresh_token&refresh_token=%1&scope=psn:clientapp referenceDataService:countryConfig.read pushNotification:webSocket.desktop.connect sessionManager:remotePlaySession.system.update&redirect_uri=https://remoteplay.dl.playstation.net/remoteplay/redirect&").arg(encodedRt);
    }
    JsonRequester* requester = new JsonRequester(this);
    connect(requester, &JsonRequester::requestFinished, this, &PSNToken::handleAccessTokenResponse);
    connect(requester, &JsonRequester::requestError, this, &PSNToken::handleErrorResponse);
    requester->makePostRequest(targetUrl, basicAuthHeader, "application/x-www-form-urlencoded", std::move(body));
}

void PSNToken::handleAccessTokenResponse(const QString& url, const QJsonDocument& jsonDocument) {
    QJsonObject object = jsonDocument.object();
    QString access_token = object.value("access_token").toString();
    QString refresh_token = object.value("refresh_token").toString();
    QDateTime currentTime = QDateTime::currentDateTime();
    auto secondsLeft = object.value("expires_in").toInt();
    QDateTime expiry = currentTime.addSecs(secondsLeft);
    QString access_token_expiry = expiry.toString(settings->GetTimeFormat());
    settings->UpdateActivePsnTokens(access_token, refresh_token, access_token_expiry);
    emit PSNTokenSuccess();
    emit Finished();
}

void PSNToken::handleErrorResponse(const QString& url, const QString& error, const QNetworkReply::NetworkError& err) {
    if (!triedV3Refresh && url == PSNAuth::TOKEN_URL && !pendingRefreshToken.isEmpty()) {
        triedV3Refresh = true;
        const QString encodedRt = QString::fromUtf8(QUrl::toPercentEncoding(pendingRefreshToken));
        const QString encodedRedirect = QString::fromUtf8(QUrl::toPercentEncoding("https://remoteplay.dl.playstation.net/remoteplay/redirect"));
        const QString encodedScope = QString::fromUtf8(QUrl::toPercentEncoding("psn:clientapp referenceDataService:countryConfig.read pushNotification:webSocket.desktop.connect sessionManager:remotePlaySession.system.update"));
        QString body = QString("refresh_token=%1&grant_type=refresh_token&scope=%2&redirect_uri=%3&token_format=jwt")
                           .arg(encodedRt, encodedScope, encodedRedirect);
        JsonRequester* requester = new JsonRequester(this);
        connect(requester, &JsonRequester::requestFinished, this, &PSNToken::handleAccessTokenResponse);
        connect(requester, &JsonRequester::requestError, this, &PSNToken::handleErrorResponse);
        requester->makePostRequest(PSNAuth::V3_TOKEN_URL, basicAuthHeader, "application/x-www-form-urlencoded", std::move(body));
        return;
    }
    emit PSNTokenError(QString("[E] : Url (%1) returned error (%2) with error code (%3)").arg(url).arg(error).arg(err));
    if(err == QNetworkReply::ProtocolInvalidOperationError)
        emit UnauthorizedError();
    emit Finished();
}