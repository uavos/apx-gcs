/*
 * APX Autopilot project <http://docs.uavos.com>
 *
 * Copyright (c) 2003-2026, Aliaksei Stratsilatau <sa@uavos.com>
 * All rights reserved
 *
 * This file is part of APX Ground Control.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */
#include "NativeNetwork.h"

#include <QCoreApplication>
#include <QPointer>
#include <QThread>

#import <Foundation/Foundation.h>

namespace {

// what the system answered, taken out of its objects in its thread
struct Answer
{
    QNetworkReply::NetworkError error{QNetworkReply::NoError};
    QString errorString;
    int status{};
    QString reason;
    QUrl url;
    QList<QPair<QByteArray, QByteArray>> headers;
    QByteArray data;
};

// as Qt names the answers of a server that are not a success
QNetworkReply::NetworkError statusError(int status)
{
    if (status < 400)
        return QNetworkReply::NoError;
    switch (status) {
    case 400:
        return QNetworkReply::ProtocolInvalidOperationError;
    case 401:
        return QNetworkReply::AuthenticationRequiredError;
    case 403:
        return QNetworkReply::ContentAccessDenied;
    case 404:
        return QNetworkReply::ContentNotFoundError;
    case 405:
        return QNetworkReply::ContentOperationNotPermittedError;
    case 407:
        return QNetworkReply::ProxyAuthenticationRequiredError;
    case 409:
        return QNetworkReply::ContentConflictError;
    case 410:
        return QNetworkReply::ContentGoneError;
    case 500:
        return QNetworkReply::InternalServerError;
    case 501:
        return QNetworkReply::OperationNotImplementedError;
    case 503:
        return QNetworkReply::ServiceUnavailableError;
    default:
        return status >= 500 ? QNetworkReply::UnknownServerError : QNetworkReply::UnknownContentError;
    }
}

// and the failures to get an answer at all
QNetworkReply::NetworkError systemError(NSError *error)
{
    if (![error.domain isEqualToString:NSURLErrorDomain])
        return QNetworkReply::UnknownNetworkError;
    switch (error.code) {
    case NSURLErrorCancelled:
        return QNetworkReply::OperationCanceledError;
    case NSURLErrorTimedOut:
        return QNetworkReply::TimeoutError;
    case NSURLErrorCannotFindHost:
    case NSURLErrorDNSLookupFailed:
        return QNetworkReply::HostNotFoundError;
    case NSURLErrorCannotConnectToHost:
        return QNetworkReply::ConnectionRefusedError;
    case NSURLErrorNetworkConnectionLost:
        return QNetworkReply::RemoteHostClosedError;
    case NSURLErrorNotConnectedToInternet:
    case NSURLErrorInternationalRoamingOff:
    case NSURLErrorDataNotAllowed:
        return QNetworkReply::TemporaryNetworkFailureError;
    case NSURLErrorSecureConnectionFailed:
    case NSURLErrorServerCertificateHasBadDate:
    case NSURLErrorServerCertificateUntrusted:
    case NSURLErrorServerCertificateHasUnknownRoot:
    case NSURLErrorServerCertificateNotYetValid:
    case NSURLErrorClientCertificateRejected:
    case NSURLErrorClientCertificateRequired:
    case NSURLErrorAppTransportSecurityRequiresSecureConnection:
        return QNetworkReply::SslHandshakeFailedError;
    case NSURLErrorUserAuthenticationRequired:
        return QNetworkReply::AuthenticationRequiredError;
    case NSURLErrorBadURL:
    case NSURLErrorUnsupportedURL:
        return QNetworkReply::ProtocolUnknownError;
    case NSURLErrorHTTPTooManyRedirects:
    case NSURLErrorRedirectToNonExistentLocation:
        return QNetworkReply::TooManyRedirectsError;
    case NSURLErrorBadServerResponse:
    case NSURLErrorCannotDecodeRawData:
    case NSURLErrorCannotDecodeContentData:
    case NSURLErrorCannotParseResponse:
        return QNetworkReply::ProtocolFailure;
    default:
        return QNetworkReply::UnknownNetworkError;
    }
}

Answer answerOf(NSData *data, NSURLResponse *response, NSError *error)
{
    Answer a;
    if (data)
        a.data = QByteArray::fromNSData(data);
    if (response.URL)
        a.url = QUrl::fromNSURL(response.URL);
    if ([response isKindOfClass:[NSHTTPURLResponse class]]) {
        NSHTTPURLResponse *http = (NSHTTPURLResponse *) response;
        a.status = (int) http.statusCode;
        a.reason = QString::fromNSString([NSHTTPURLResponse localizedStringForStatusCode:http.statusCode]);
        NSDictionary *fields = http.allHeaderFields;
        for (id name in fields) {
            id value = fields[name];
            if (![name isKindOfClass:[NSString class]] || ![value isKindOfClass:[NSString class]])
                continue;
            a.headers.append({QString::fromNSString(name).toLatin1(), QString::fromNSString(value).toLatin1()});
        }
    }
    if (error) {
        a.error = systemError(error);
        a.errorString = QString::fromNSString(error.localizedDescription);
    } else if (auto e = statusError(a.status); e != QNetworkReply::NoError) {
        a.error = e;
        a.errorString = QStringLiteral("Error transferring %1 - server replied: %2")
                            .arg(a.url.toString(QUrl::RemoveUserInfo), a.reason);
    }
    return a;
}

NSString *methodOf(QNetworkAccessManager::Operation op)
{
    switch (op) {
    case QNetworkAccessManager::GetOperation:
        return @"GET";
    case QNetworkAccessManager::PostOperation:
        return @"POST";
    case QNetworkAccessManager::PutOperation:
        return @"PUT";
    case QNetworkAccessManager::HeadOperation:
        return @"HEAD";
    case QNetworkAccessManager::DeleteOperation:
        return @"DELETE";
    default:
        return nil;
    }
}

// A request made by the system, answered as a reply of Qt: all of it at once, when it is done
class NativeReply final : public QNetworkReply
{
public:
    NativeReply(NSURLSession *session,
                QNetworkAccessManager::Operation op,
                const QNetworkRequest &request,
                const QByteArray &body,
                QObject *parent)
        : QNetworkReply(parent)
    {
        setRequest(request);
        setOperation(op);
        setUrl(request.url());
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);

        NSMutableURLRequest *r = [NSMutableURLRequest requestWithURL:request.url().toNSURL()];
        r.HTTPMethod = methodOf(op);
        // what is kept is kept by those who ask
        r.cachePolicy = NSURLRequestReloadIgnoringLocalCacheData;
        r.HTTPShouldHandleCookies = NO;
        const auto names = request.rawHeaderList();
        for (const auto &name : names) {
            [r setValue:QString::fromLatin1(request.rawHeader(name)).toNSString()
                forHTTPHeaderField:QString::fromLatin1(name).toNSString()];
        }
        // of Qt it is the time with nothing coming, as this one is
        if (const int timeout = request.transferTimeout(); timeout > 0)
            r.timeoutInterval = timeout / 1000.0;
        if (!body.isEmpty())
            r.HTTPBody = body.toNSData();

        // The answer comes in a thread of the system: what it says is taken there, and
        // given in the thread of the application, to the reply if it is still there
        QPointer<NativeReply> self(this);
        m_task = [session dataTaskWithRequest:r
                            completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
                                const Answer answer = answerOf(data, response, error);
                                QMetaObject::invokeMethod(
                                    qApp,
                                    [self, answer]() {
                                        if (self)
                                            self->done(answer);
                                    },
                                    Qt::QueuedConnection);
                            }];
        [m_task resume];
    }

    ~NativeReply() override
    {
        if (!m_done)
            [m_task cancel];
    }

    void abort() override
    {
        if (m_done)
            return;
        [m_task cancel];
        Answer a;
        a.error = OperationCanceledError;
        a.errorString = QStringLiteral("Operation canceled");
        done(a);
    }

    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override
    {
        return QNetworkReply::bytesAvailable() + m_data.size() - m_pos;
    }

protected:
    qint64 readData(char *data, qint64 maxlen) override
    {
        const qint64 n = qMin(maxlen, m_data.size() - m_pos);
        if (n <= 0)
            return m_done ? -1 : 0;
        memcpy(data, m_data.constData() + m_pos, size_t(n));
        m_pos += n;
        return n;
    }

private:
    NSURLSessionDataTask *m_task{nil};
    QByteArray m_data;
    qint64 m_pos{};
    bool m_done{};

    void done(const Answer &a)
    {
        // aborted before: the task tells of that too
        if (m_done)
            return;
        m_done = true;
        m_data = a.data;
        if (a.url.isValid())
            setUrl(a.url);
        if (a.status > 0) {
            setAttribute(QNetworkRequest::HttpStatusCodeAttribute, a.status);
            setAttribute(QNetworkRequest::HttpReasonPhraseAttribute, a.reason);
        }
        for (const auto &h : a.headers)
            setRawHeader(h.first, h.second);
        if (a.error != NoError)
            setError(a.error, a.errorString);
        setFinished(true);

        if (a.error != NoError)
            emit errorOccurred(a.error);
        if (!m_data.isEmpty())
            emit readyRead();
        emit finished();
    }
};

class NativeNetwork final : public QNetworkAccessManager
{
public:
    explicit NativeNetwork(QObject *parent)
        : QNetworkAccessManager(parent)
    {
        // nothing is kept by the system: no pictures, no cookies
        NSURLSessionConfiguration *config = [NSURLSessionConfiguration ephemeralSessionConfiguration];
        config.URLCache = nil;
        config.HTTPCookieStorage = nil;
        config.requestCachePolicy = NSURLRequestReloadIgnoringLocalCacheData;
        config.HTTPMaximumConnectionsPerHost = 6; // as Qt asks a server
        m_session = [NSURLSession sessionWithConfiguration:config];
    }

    ~NativeNetwork() override { [m_session invalidateAndCancel]; }

protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &request, QIODevice *outgoingData) override
    {
        // The system asks over https only (App Transport Security refuses the rest), and
        // its answers are given in the thread of the application. What does not fit is
        // asked by Qt, as before
        const bool https = request.url().scheme().compare(QLatin1String("https"), Qt::CaseInsensitive) == 0;
        const bool here = qApp && QThread::currentThread() == qApp->thread() && thread() == qApp->thread();
        if (!https || !here || !m_session || !methodOf(op))
            return QNetworkAccessManager::createRequest(op, request, outgoingData);

        QByteArray body;
        if (outgoingData) {
            if (!outgoingData->isOpen())
                outgoingData->open(QIODevice::ReadOnly);
            body = outgoingData->readAll();
        }
        return new NativeReply(m_session, op, request, body, this);
    }

private:
    NSURLSession *m_session{nil};
};

} // namespace

QNetworkAccessManager *createNativeNetwork(QObject *parent)
{
    return new NativeNetwork(parent);
}
