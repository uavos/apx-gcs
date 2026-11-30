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
#pragma once

#include <QtCore>

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

/*
 * Public package of the GitHub Container registry: ghcr.io/<owner>/<name>.
 * The package visibility does not depend on the repository, so a private repository
 * can publish a public package. Public packages are read anonymously.
 * A package version (tag) is an OCI artifact: every file is a layer of the manifest,
 * named by the layer annotation org.opencontainers.image.title and addressed by its
 * sha256 digest (as pushed by `oras push ghcr.io/<owner>/<name>:<tag> <files>`).
 */
class GithubPackages : public QObject
{
    Q_OBJECT

public:
    // package: <owner>/<name>
    GithubPackages(QString package, QObject *parent = nullptr);

    auto packageName() const { return _package; }
    // ghcr.io/<owner>/<name>
    QString packageRef() const;

    // file name of a manifest layer (org.opencontainers.image.title)
    static QString layerTitle(const QJsonObject &layer);

private:
    enum Op { None, Tags, Manifest, Download };

    QString _package;

    Op _op{None};
    QString _arg;    // tag or digest of the current request
    bool _retried{}; // the request is repeated once with a new token

    QByteArray _token; // anonymous pull token

    QStringList _tags; // pages collected by requestTags
    int _tagsPages{};
    QUrl _tagsNext;

    int _redirects{};

    QNetworkAccessManager _net;
    QNetworkReply *_reply{};
    QNetworkReply *request(const QUrl &url, bool auth);
    QNetworkReply *takeReply(QObject *sender);

    QTemporaryFile *_file{};

    void start(Op op, const QString &arg = {});
    void send();
    void requestToken();
    void requestBlob(const QUrl &url, bool auth);
    bool retryWithNewToken(QNetworkReply *reply);
    void fail(const QString &msg);
    QString errorText(QNetworkReply *reply, const QByteArray &body) const;

private slots:
    void responseToken();
    void responseTags();
    void responseManifest();
    void responseDownload();

public slots:
    // all tags (versions) of the package
    void requestTags();
    // manifest of the package version: layers[] with the files
    void requestManifest(QString tag);
    // download the file by the digest of its layer (sha256:<hex>), the checksum is verified
    void requestDownload(QString digest);

    void abort();

signals:
    void finished();
    void error(QString msg);

    void tagsInfo(QStringList tags);
    void manifestInfo(QString tag, QJsonObject manifest);
    void downloadProgress(qint64 bytesReceived, qint64 bytesTotal);
    void downloadFinished(QString digest, QFile *data);
};
