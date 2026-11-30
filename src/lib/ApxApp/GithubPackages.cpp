/*
 * APX Autopilot project <http://docs.uavos.com>
 *
 * Copyright (c) 2003-2020, Aliaksei Stratsilatau <sa@uavos.com>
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
#include "GithubPackages.h"

static const QString registry = QStringLiteral("ghcr.io");

GithubPackages::GithubPackages(QString package, QObject *parent)
    : QObject(parent)
    , _package(package.toLower()) // the registry accepts lower case names only
{
    // redirects are followed here: the blob storage must not get the registry token
    _net.setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
}

QString GithubPackages::packageRef() const
{
    return QString("%1/%2").arg(registry, _package);
}

QString GithubPackages::layerTitle(const QJsonObject &layer)
{
    return layer.value("annotations").toObject().value("org.opencontainers.image.title").toString();
}

void GithubPackages::abort()
{
    if (_reply) {
        _reply->disconnect(this);
        _reply->abort();
        _reply->deleteLater();
        _reply = nullptr;
    }
    if (_file) {
        _file->deleteLater();
        _file = nullptr;
    }
    _op = None;
}

QNetworkReply *GithubPackages::request(const QUrl &url, bool auth)
{
    QNetworkRequest request(url);

    request.setRawHeader("User-Agent",
                         QString("%1 (v%2)")
                             .arg(QCoreApplication::applicationName())
                             .arg(QCoreApplication::applicationVersion())
                             .toUtf8());
    if (_op == Manifest) {
        // an image index is accepted too (no files for the caller) to get it instead of an error
        request.setRawHeader("Accept",
                             "application/vnd.oci.image.manifest.v1+json, "
                             "application/vnd.docker.distribution.manifest.v2+json, "
                             "application/vnd.oci.image.index.v1+json, "
                             "application/vnd.docker.distribution.manifest.list.v2+json");
    } else {
        request.setRawHeader("Accept", "*/*");
    }
    if (auth)
        request.setRawHeader("Authorization", QByteArray("Bearer ") + _token);

    // qDebug() << url;

    return _net.get(request);
}

QNetworkReply *GithubPackages::takeReply(QObject *sender)
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender);
    if (!reply || reply != _reply)
        return nullptr; // aborted
    reply->deleteLater();
    _reply = nullptr;
    return reply;
}

void GithubPackages::fail(const QString &msg)
{
    qWarning() << QString("%1: %2").arg(packageRef(), msg);

    abort();

    emit finished();
    emit error(msg);
}

QString GithubPackages::errorText(QNetworkReply *reply, const QByteArray &body) const
{
    // {"errors":[{"code":"..","message":".."}]}
    const auto errors = QJsonDocument::fromJson(body).object().value("errors").toArray();
    const auto err = errors.isEmpty() ? QJsonObject() : errors.first().toObject();
    const QString code = err.value("code").toString();
    const QString msg = err.value("message").toString();

    // the registry does not tell a missing package from a private one
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (code == "DENIED" || code == "UNAUTHORIZED" || code == "NAME_UNKNOWN"
        || (msg.isEmpty() && (status == 401 || status == 403 || status == 404)))
        return tr("Package not found or not public (%1)").arg(packageRef());

    if (!msg.isEmpty())
        return msg;
    if (reply->error())
        return reply->errorString();
    return tr("Unknown response");
}

// requests

void GithubPackages::start(Op op, const QString &arg)
{
    abort();

    _op = op;
    _arg = arg;
    _retried = false;
    _tags.clear();
    _tagsPages = 0;
    _tagsNext.clear();
    _redirects = 0;

    if (_token.isEmpty())
        requestToken();
    else
        send();
}

void GithubPackages::requestTags()
{
    start(Tags);
}

void GithubPackages::requestManifest(QString tag)
{
    start(Manifest, tag);
}

void GithubPackages::requestDownload(QString digest)
{
    static const QRegularExpression re_digest("^sha256:[0-9a-f]{64}$");
    if (!re_digest.match(digest).hasMatch()) {
        fail(tr("Invalid digest").append(": ") + digest);
        return;
    }
    start(Download, digest);
}

// anonymous token to read a public package
void GithubPackages::requestToken()
{
    QUrl url(QString("https://%1/token").arg(registry));
    QUrlQuery q;
    q.addQueryItem("service", registry);
    q.addQueryItem("scope", QString("repository:%1:pull").arg(_package));
    url.setQuery(q);

    _reply = request(url, false);
    connect(_reply, &QNetworkReply::finished, this, &GithubPackages::responseToken);
}

void GithubPackages::responseToken()
{
    QNetworkReply *reply = takeReply(sender());
    if (!reply)
        return;

    const QByteArray body = reply->readAll();
    const auto json = QJsonDocument::fromJson(body).object();
    QString token = json.value("token").toString();
    if (token.isEmpty())
        token = json.value("access_token").toString();
    if (token.isEmpty()) {
        fail(errorText(reply, body));
        return;
    }
    _token = token.toUtf8();
    send();
}

void GithubPackages::send()
{
    const QString base = QString("https://%1/v2/%2").arg(registry, _package);

    switch (_op) {
    case Tags: {
        QUrl url = _tagsNext;
        if (url.isEmpty())
            url = QUrl(base + "/tags/list?n=100");
        _tagsPages++;
        _reply = request(url, true);
        connect(_reply, &QNetworkReply::finished, this, &GithubPackages::responseTags);
    } break;
    case Manifest: {
        QUrl url(base + "/manifests/" + QString::fromUtf8(QUrl::toPercentEncoding(_arg)));
        _reply = request(url, true);
        connect(_reply, &QNetworkReply::finished, this, &GithubPackages::responseManifest);
    } break;
    case Download: {
        if (_file)
            _file->deleteLater();
        _file = new QTemporaryFile(this);
        if (!_file->open()) {
            fail("cannot open temp file");
            return;
        }
        requestBlob(QUrl(base + "/blobs/" + _arg), true);
    } break;
    default:
        break;
    }
}

void GithubPackages::requestBlob(const QUrl &url, bool auth)
{
    _reply = request(url, auth);
    connect(_reply, &QNetworkReply::finished, this, &GithubPackages::responseDownload);
    connect(_reply, &QNetworkReply::readyRead, this, [this]() {
        if (_file && _reply)
            _file->write(_reply->readAll());
    });
    connect(_reply, &QNetworkReply::downloadProgress, this, [this](qint64 rcv, qint64 total) {
        if (total > 0)
            emit downloadProgress(rcv, total);
    });
}

// responses

// the token is not accepted any more: get a new one and repeat the request once
bool GithubPackages::retryWithNewToken(QNetworkReply *reply)
{
    if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 401 || _retried)
        return false;
    _retried = true;
    _token.clear();
    if (_op == Tags)
        _tagsPages--;
    requestToken();
    return true;
}

void GithubPackages::responseTags()
{
    QNetworkReply *reply = takeReply(sender());
    if (!reply)
        return;

    if (retryWithNewToken(reply))
        return;

    const QByteArray body = reply->readAll();
    QJsonParseError jserr;
    const auto json = QJsonDocument::fromJson(body, &jserr).object();
    if (reply->error() || jserr.error != QJsonParseError::NoError || json.contains("errors")) {
        fail(errorText(reply, body));
        return;
    }

    // {"name":"<owner>/<name>","tags":[..]}
    for (const auto &v : json.value("tags").toArray())
        _tags.append(v.toString());

    // next page: Link: </v2/<owner>/<name>/tags/list?last=..&n=100>; rel="next"
    static const QRegularExpression re_next(R"(<([^>]+)>;\s*rel="next")");
    const auto m = re_next.match(QString::fromUtf8(reply->rawHeader("Link")));
    if (m.hasMatch() && _tagsPages < 10) {
        const QUrl next = reply->url().resolved(QUrl(m.captured(1)));
        // the token is sent to the registry only
        if (next.scheme() == "https" && next.host() == registry) {
            _tagsNext = next;
            send();
            return;
        }
    }

    qDebug() << packageRef() << "tags:" << _tags.size() << "pages:" << _tagsPages;

    const auto tags = _tags;
    _op = None;
    emit finished();
    emit tagsInfo(tags);
}

void GithubPackages::responseManifest()
{
    QNetworkReply *reply = takeReply(sender());
    if (!reply)
        return;

    if (retryWithNewToken(reply))
        return;

    const QByteArray body = reply->readAll();
    QJsonParseError jserr;
    const auto json = QJsonDocument::fromJson(body, &jserr).object();
    if (reply->error() || jserr.error != QJsonParseError::NoError || json.contains("errors")) {
        fail(errorText(reply, body));
        return;
    }

    const auto tag = _arg;
    _op = None;
    emit finished();
    emit manifestInfo(tag, json);
}

void GithubPackages::responseDownload()
{
    QNetworkReply *reply = takeReply(sender());
    if (!reply)
        return;

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    // the registry redirects to the blob storage: the signed URL is requested without the token
    if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
        const QUrl location = reply->header(QNetworkRequest::LocationHeader).toUrl();
        const QUrl url = reply->url().resolved(location);
        if (location.isEmpty() || url.scheme() != "https" || ++_redirects > 5) {
            fail(tr("Invalid redirect"));
            return;
        }
        if (_file) {
            _file->seek(0);
            _file->resize(0);
        }
        requestBlob(url, false);
        return;
    }

    if (retryWithNewToken(reply))
        return;

    if (!_file)
        return;

    _file->write(reply->readAll());
    if (reply->error() || status != 200) {
        // the response body with the error text is in the file
        _file->seek(0);
        fail(errorText(reply, _file->read(4096)));
        return;
    }
    if (!_file->flush() || _file->size() <= 0) {
        fail("no data");
        return;
    }

    // the digest is the checksum of the file
    _file->seek(0);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(_file) || ("sha256:" + hash.result().toHex()) != _arg.toLatin1()) {
        fail(tr("Checksum mismatch"));
        return;
    }

    // call slot with downloaded data
    auto file = _file; // can be re-assigned in slots
    _file = nullptr;
    const auto digest = _arg;
    _op = None;

    emit finished();

    file->seek(0);
    emit downloadFinished(digest, file);
    file->deleteLater();
}
