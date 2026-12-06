#include "backend.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoopLocker>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHttpMultiPart>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSaveFile>
#include <QSslError>
#include <QStandardPaths>
#include <QTimer>
#include <QUrlQuery>

#include "filepicker.h"
#include "portalfilepicker.h"

namespace {
QString defaultConfigDirectory() {
    const QString base = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    return QDir(base).filePath(QStringLiteral("rmhub"));
}

QVariantMap nodeToVariant(const CloudNode &node) {
    QVariantMap m;
    m.insert(QStringLiteral("id"), node.id);
    m.insert(QStringLiteral("name"), node.name);
    m.insert(QStringLiteral("isFolder"), node.isFolder);
    m.insert(QStringLiteral("docType"), node.docType);
    m.insert(QStringLiteral("sizeBytes"), node.sizeBytes);
    m.insert(QStringLiteral("lastModified"), node.lastModified);
    m.insert(QStringLiteral("childCount"), node.children.size());
    return m;
}
} // namespace

Backend::Backend(const QString &configDir, FilePicker *picker, QObject *parent)
    : QObject(parent),
      m_configDir(configDir.isEmpty() ? defaultConfigDirectory() : configDir),
      m_picker(picker ? picker : new PortalFilePicker(this)),
      m_nam(new QNetworkAccessManager(this)),
      m_streamTimer(new QTimer(this)),
      m_statusTimer(new QTimer(this)) {
    m_statusTimer->setSingleShot(true);
    m_statusTimer->setInterval(3000);
    connect(m_statusTimer, &QTimer::timeout, this, [this] {
        if (!m_statusText.isEmpty()) {
            m_statusText.clear();
            emit statusChanged();
        }
    });

    m_streamTimer->setInterval(1500);
    connect(m_streamTimer, &QTimer::timeout, this, &Backend::refreshStream);

    connect(m_picker, &FilePicker::uploadSelected, this, [this](const QUrl &url) {
        if (url.isLocalFile())
            uploadFile(url.toLocalFile());
    });
    connect(m_picker, &FilePicker::downloadSelected, this, [this](const QUrl &url) {
        if (url.isLocalFile() && !m_pendingDownloadDocId.isEmpty()) {
            const QString docId = m_pendingDownloadDocId;
            m_pendingDownloadDocId.clear();
            downloadDocument(docId, url.toLocalFile(), false);
        }
    });
    connect(m_picker, &FilePicker::failed, this, [this](const QString &msg) {
        setError(msg);
    });

    loadConfig();
}

Backend::~Backend() = default;

QString Backend::normalizedUrl(const QString &raw) const {
    QString s = raw.trimmed();
    while (s.endsWith(QLatin1Char('/')))
        s.chop(1);
    return s;
}

QUrl Backend::apiUrl(const QString &path) const {
    return QUrl(normalizedUrl(m_serverUrl) + path);
}

void Backend::loadConfig() {
    const QString path = QDir(m_configDir).filePath(QStringLiteral("config.json"));
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
        const QJsonObject obj = QJsonDocument::fromJson(file.readAll()).object();
        m_serverUrl = normalizedUrl(obj.value(QStringLiteral("serverUrl")).toString());
        m_streamUrl = normalizedUrl(obj.value(QStringLiteral("streamUrl")).toString());
        m_username = obj.value(QStringLiteral("username")).toString().trimmed();
    }
    if (m_serverUrl.isEmpty())
        m_serverUrl = normalizedUrl(qEnvironmentVariable("RMFAKECLOUD_URL"));
    if (m_streamUrl.isEmpty())
        m_streamUrl = normalizedUrl(qEnvironmentVariable("RM_STREAM_URL"));
    emit configChanged();
}

void Backend::saveConfig() const {
    QDir().mkpath(m_configDir);
    QSaveFile file(QDir(m_configDir).filePath(QStringLiteral("config.json")));
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return;
    QJsonObject obj;
    obj.insert(QStringLiteral("serverUrl"), m_serverUrl);
    obj.insert(QStringLiteral("streamUrl"), m_streamUrl);
    obj.insert(QStringLiteral("username"), m_username);
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    file.commit();
}

void Backend::setServerUrl(const QString &url) {
    const QString clean = normalizedUrl(url);
    if (m_serverUrl == clean)
        return;
    m_serverUrl = clean;
    saveConfig();
    emit configChanged();
}

void Backend::setStreamUrl(const QString &url) {
    const QString clean = normalizedUrl(url);
    if (m_streamUrl == clean)
        return;
    m_streamUrl = clean;
    saveConfig();
    emit configChanged();
}

void Backend::setUsername(const QString &user) {
    const QString clean = user.trimmed();
    if (m_username == clean)
        return;
    m_username = clean;
    saveConfig();
    emit configChanged();
}

void Backend::setSelectedIndex(int index) {
    const int clamped = m_visibleItems.isEmpty() ? -1 : qBound(0, index, m_visibleItems.size() - 1);
    if (m_selectedIndex == clamped)
        return;
    m_selectedIndex = clamped;
    emit selectionChanged();
}

QVariantMap Backend::selectedItem() const {
    if (m_selectedIndex < 0 || m_selectedIndex >= m_visibleItems.size())
        return {};
    return m_visibleItems.at(m_selectedIndex).toMap();
}

QString Backend::breadcrumb() const {
    QStringList parts = {tr("Library")};
    for (const QString &id : m_folderStack) {
        if (m_nodes.contains(id))
            parts << m_nodes.value(id).name;
    }
    return parts.join(QStringLiteral(" / "));
}

void Backend::setSearchQuery(const QString &query) {
    if (m_searchQuery == query)
        return;
    m_searchQuery = query;
    rebuildVisibleList();
}

void Backend::setLiveMirror(bool enabled) {
    if (m_liveMirror == enabled)
        return;
    m_liveMirror = enabled;
    updateLiveTimer();
    emit streamChanged();
    if (m_liveMirror && m_windowActive)
        refreshStream();
}

void Backend::setWindowActive(bool active) {
    if (m_windowActive == active)
        return;
    m_windowActive = active;
    updateLiveTimer();
    emit streamChanged();
}

void Backend::updateLiveTimer() {
    if (m_liveMirror && m_windowActive && !m_streamUrl.isEmpty())
        m_streamTimer->start();
    else
        m_streamTimer->stop();
}

void Backend::beginBusy() {
    ++m_busyCount;
    if (m_busyCount == 1)
        emit busyChanged();
}

void Backend::endBusy() {
    if (m_busyCount > 0)
        --m_busyCount;
    if (m_busyCount == 0)
        emit busyChanged();
}

void Backend::setStatus(const QString &text) {
    m_statusText = text;
    emit statusChanged();
    m_statusTimer->start();
}

void Backend::setError(const QString &text) {
    m_errorText = text;
    emit errorChanged();
}

void Backend::clearError() {
    if (m_errorText.isEmpty())
        return;
    m_errorText.clear();
    emit errorChanged();
}

void Backend::login(const QString &serverUrl, const QString &username,
                    const QString &password, const QString &streamUrl) {
    clearError();
    const QString cleanServer = normalizedUrl(serverUrl);
    const QString cleanUser = username.trimmed();
    if (cleanServer.isEmpty() || cleanUser.isEmpty() || password.isEmpty()) {
        setError(tr("Enter server URL, username, and password."));
        return;
    }

    m_serverUrl = cleanServer;
    m_username = cleanUser;
    m_streamUrl = normalizedUrl(streamUrl);
    saveConfig();
    emit configChanged();

    QNetworkRequest req(apiUrl(QStringLiteral("/ui/api/login")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));

    QJsonObject body;
    body.insert(QStringLiteral("email"), m_username);
    body.insert(QStringLiteral("password"), password);

    beginBusy();
    QNetworkReply *reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        endBusy();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray payload = reply->readAll();
        const QNetworkReply::NetworkError err = reply->error();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (err != QNetworkReply::NoError || code >= 400) {
            setError(code == 401 ? tr("Invalid username or password.")
                                 : tr("Login failed: %1").arg(errStr));
            return;
        }

        m_authToken = QString::fromUtf8(payload).trimmed();
        m_authenticated = true;
        emit authChanged();
        setStatus(tr("Connected to %1").arg(m_serverUrl));
        refresh();
    });
}

void Backend::logout() {
    clearError();
    if (!m_serverUrl.isEmpty() && m_authenticated) {
        QNetworkRequest req(apiUrl(QStringLiteral("/ui/api/logout")));
        if (!m_authToken.isEmpty())
            req.setRawHeader("Cookie", QByteArray(".Authrmfakecloud=") + m_authToken.toUtf8());
        QNetworkReply *reply = m_nam->get(req);
        connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    }
    m_authToken.clear();
    m_authenticated = false;
    m_nodes.clear();
    m_rootIds.clear();
    m_folderStack.clear();
    m_pairingCode.clear();
    m_totalDocuments = 0;
    rebuildVisibleList();
    emit authChanged();
    emit pairingCodeChanged();
    setStatus(tr("Signed out"));
}

void Backend::refresh() {
    if (!m_authenticated || m_serverUrl.isEmpty())
        return;
    clearError();

    QNetworkRequest req(apiUrl(QStringLiteral("/ui/api/documents")));
    if (!m_authToken.isEmpty())
        req.setRawHeader("Cookie", QByteArray(".Authrmfakecloud=") + m_authToken.toUtf8());

    beginBusy();
    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        endBusy();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray payload = reply->readAll();
        const QNetworkReply::NetworkError err = reply->error();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (code == 401) {
            m_authenticated = false;
            emit authChanged();
            setError(tr("Session expired. Sign in again."));
            return;
        }
        if (err != QNetworkReply::NoError || code >= 400) {
            setError(tr("Could not load documents: %1").arg(errStr));
            return;
        }

        parseDocumentTree(payload);
        setStatus(tr("Synced %Ln documents", "", m_totalDocuments));
    });
}

void Backend::parseDocumentTree(const QByteArray &json) {
    m_nodes.clear();
    m_rootIds.clear();
    m_totalDocuments = 0;

    const QJsonObject root = QJsonDocument::fromJson(json).object();
    const QJsonArray entries = root.contains(QStringLiteral("Entries"))
                                   ? root.value(QStringLiteral("Entries")).toArray()
                                   : root.value(QStringLiteral("entries")).toArray();

    std::function<void(const QJsonArray &, const QString &, QVector<QString> &)> walk =
        [&](const QJsonArray &arr, const QString &parentId, QVector<QString> &outIds) {
            for (const QJsonValue &val : arr) {
                const QJsonObject o = val.toObject();
                CloudNode node;
                node.id = o.value(QStringLiteral("id")).toString();
                if (node.id.isEmpty())
                    continue;
                node.parentId = parentId;
                node.name = o.value(QStringLiteral("name")).toString();
                node.isFolder = o.value(QStringLiteral("isFolder")).toBool() || o.contains(QStringLiteral("children"));
                node.docType = node.isFolder ? QStringLiteral("folder")
                                             : o.value(QStringLiteral("type")).toString(QStringLiteral("notebook"));
                node.sizeBytes = static_cast<qint64>(o.value(QStringLiteral("size")).toDouble());
                node.lastModified = o.value(QStringLiteral("lastModified")).toString().left(10);

                if (node.isFolder) {
                    walk(o.value(QStringLiteral("children")).toArray(), node.id, node.children);
                } else {
                    ++m_totalDocuments;
                }
                m_nodes.insert(node.id, node);
                outIds.append(node.id);
            }
        };

    walk(entries, QString(), m_rootIds);

    // Drop stale folders from breadcrumb if deleted remotely.
    while (!m_folderStack.isEmpty() && !m_nodes.contains(m_folderStack.last()))
        m_folderStack.removeLast();

    rebuildVisibleList();
}

void Backend::rebuildVisibleList() {
    m_visibleItems.clear();
    const QString needle = m_searchQuery.trimmed().toLower();

    QVector<CloudNode> items;
    if (!needle.isEmpty()) {
        for (const CloudNode &node : m_nodes) {
            if (node.name.toLower().contains(needle))
                items.append(node);
        }
    } else {
        const QVector<QString> &ids = m_folderStack.isEmpty()
                                          ? m_rootIds
                                          : m_nodes.value(m_folderStack.last()).children;
        for (const QString &id : ids) {
            if (m_nodes.contains(id))
                items.append(m_nodes.value(id));
        }
    }

    std::sort(items.begin(), items.end(), [](const CloudNode &a, const CloudNode &b) {
        if (a.isFolder != b.isFolder)
            return a.isFolder;
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });

    for (const CloudNode &node : items)
        m_visibleItems.append(nodeToVariant(node));

    if (m_visibleItems.isEmpty())
        m_selectedIndex = -1;
    else if (m_selectedIndex < 0 || m_selectedIndex >= m_visibleItems.size())
        m_selectedIndex = 0;

    emit listChanged();
    emit selectionChanged();
}

void Backend::openItem(int index) {
    if (index < 0 || index >= m_visibleItems.size())
        return;
    const QVariantMap item = m_visibleItems.at(index).toMap();
    if (item.value(QStringLiteral("isFolder")).toBool()) {
        m_searchQuery.clear();
        m_folderStack.append(item.value(QStringLiteral("id")).toString());
        m_selectedIndex = 0;
        rebuildVisibleList();
    } else {
        setSelectedIndex(index);
        downloadSelectedDialog();
    }
}

void Backend::goUp() {
    if (m_folderStack.isEmpty())
        return;
    m_folderStack.removeLast();
    m_selectedIndex = 0;
    rebuildVisibleList();
}

void Backend::createFolder(const QString &name) {
    clearError();
    const QString trimmed = name.trimmed();
    if (!m_authenticated || trimmed.isEmpty())
        return;

    QNetworkRequest req(apiUrl(QStringLiteral("/ui/api/folders")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (!m_authToken.isEmpty())
        req.setRawHeader("Cookie", QByteArray(".Authrmfakecloud=") + m_authToken.toUtf8());

    QJsonObject body;
    body.insert(QStringLiteral("name"), trimmed);
    body.insert(QStringLiteral("parentId"), m_folderStack.isEmpty() ? QString() : m_folderStack.last());

    beginBusy();
    QNetworkReply *reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, trimmed] {
        endBusy();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError err = reply->error();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (err != QNetworkReply::NoError || code >= 400) {
            setError(tr("Could not create folder: %1").arg(errStr));
            return;
        }
        setStatus(tr("Created folder %1").arg(trimmed));
        refresh();
    });
}

void Backend::uploadFileDialog() {
    clearError();
    if (!m_authenticated) {
        setError(tr("Sign in first."));
        return;
    }
    m_picker->pickUploadFile();
}

void Backend::uploadFile(const QString &path) {
    clearError();
    if (!m_authenticated) {
        setError(tr("Sign in first."));
        return;
    }
    const QFileInfo info(path);
    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        setError(tr("Could not read file: %1").arg(file.errorString()));
        return;
    }
    const QByteArray bytes = file.readAll();

    auto *multiPart = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    QHttpPart parentPart;
    parentPart.setHeader(QNetworkRequest::ContentDispositionHeader,
                         QVariant(QStringLiteral("form-data; name=\"parent\"")));
    parentPart.setBody(m_folderStack.isEmpty() ? QByteArray("root") : m_folderStack.last().toUtf8());
    multiPart->append(parentPart);

    QHttpPart filePart;
    filePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                       QVariant(QStringLiteral("form-data; name=\"file\"; filename=\"%1\"").arg(info.fileName())));
    filePart.setHeader(QNetworkRequest::ContentTypeHeader,
                       QVariant(info.suffix().compare(QStringLiteral("epub"), Qt::CaseInsensitive) == 0
                                    ? QStringLiteral("application/epub+zip")
                                    : QStringLiteral("application/pdf")));
    filePart.setBody(bytes);
    multiPart->append(filePart);

    QNetworkRequest req(apiUrl(QStringLiteral("/ui/api/documents/upload")));
    if (!m_authToken.isEmpty())
        req.setRawHeader("Cookie", QByteArray(".Authrmfakecloud=") + m_authToken.toUtf8());

    auto *locker = new QEventLoopLocker();
    beginBusy();
    QNetworkReply *reply = m_nam->post(req, multiPart);
    multiPart->setParent(reply);

    connect(reply, &QNetworkReply::finished, this, [this, reply, locker, name = info.fileName()] {
        delete locker;
        endBusy();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError err = reply->error();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (err != QNetworkReply::NoError || code >= 400) {
            setError(tr("Upload failed: %1").arg(errStr));
            return;
        }
        setStatus(tr("Uploaded %1").arg(name));
        refresh();
    });
}

void Backend::downloadSelectedDialog() {
    clearError();
    const QVariantMap item = selectedItem();
    if (item.isEmpty() || item.value(QStringLiteral("isFolder")).toBool())
        return;

    m_pendingDownloadDocId = item.value(QStringLiteral("id")).toString();
    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString dir = QDir(docs).exists() ? docs : QDir::homePath();
    QString name = item.value(QStringLiteral("name")).toString();
    if (!name.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
        name += QStringLiteral(".pdf");
    m_picker->pickDownloadTarget(QUrl::fromLocalFile(QDir(dir).filePath(name)));
}

void Backend::downloadDocument(const QString &docId, const QString &destPath, bool launchSketch) {
    clearError();
    if (!m_authenticated || docId.isEmpty())
        return;

    QUrl url = apiUrl(QStringLiteral("/ui/api/documents/") + docId);
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("type"), QStringLiteral("pdf"));
    url.setQuery(q);

    QNetworkRequest req(url);
    if (!m_authToken.isEmpty())
        req.setRawHeader("Cookie", QByteArray(".Authrmfakecloud=") + m_authToken.toUtf8());

    auto *locker = new QEventLoopLocker();
    beginBusy();
    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, locker, destPath, launchSketch] {
        delete locker;
        endBusy();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray data = reply->readAll();
        const QNetworkReply::NetworkError err = reply->error();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (err != QNetworkReply::NoError || code >= 400) {
            setError(tr("Download failed: %1").arg(errStr));
            return;
        }

        QSaveFile out(destPath);
        out.setDirectWriteFallback(false);
        if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) {
            setError(tr("Could not save PDF: %1").arg(out.errorString()));
            return;
        }

        if (launchSketch) {
            launchSketchWithFile(destPath);
        } else {
            setStatus(tr("Saved %1").arg(QFileInfo(destPath).fileName()));
        }
    });
}

void Backend::annotateSelectedInSketch() {
    const QVariantMap item = selectedItem();
    if (item.isEmpty() || item.value(QStringLiteral("isFolder")).toBool())
        return;
    const QString docId = item.value(QStringLiteral("id")).toString();
    const QString tempPdf = m_tempDir.filePath(docId + QStringLiteral(".pdf"));
    downloadDocument(docId, tempPdf, true);
}

void Backend::deleteSelected() {
    clearError();
    const QVariantMap item = selectedItem();
    if (!m_authenticated || item.isEmpty())
        return;

    const QString docId = item.value(QStringLiteral("id")).toString();
    const QString name = item.value(QStringLiteral("name")).toString();
    QNetworkRequest req(apiUrl(QStringLiteral("/ui/api/documents/") + docId));
    if (!m_authToken.isEmpty())
        req.setRawHeader("Cookie", QByteArray(".Authrmfakecloud=") + m_authToken.toUtf8());

    beginBusy();
    QNetworkReply *reply = m_nam->deleteResource(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, name] {
        endBusy();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError err = reply->error();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (err != QNetworkReply::NoError || code >= 400) {
            setError(tr("Delete failed: %1").arg(errStr));
            return;
        }
        setStatus(tr("Deleted %1").arg(name));
        refresh();
    });
}

void Backend::requestPairingCode() {
    clearError();
    if (!m_authenticated)
        return;

    QNetworkRequest req(apiUrl(QStringLiteral("/ui/api/newcode")));
    if (!m_authToken.isEmpty())
        req.setRawHeader("Cookie", QByteArray(".Authrmfakecloud=") + m_authToken.toUtf8());

    beginBusy();
    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        endBusy();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray payload = reply->readAll();
        const QNetworkReply::NetworkError err = reply->error();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (err != QNetworkReply::NoError || code >= 400) {
            setError(tr("Could not generate pairing code: %1").arg(errStr));
            return;
        }

        // rmfakecloud returns a JSON-quoted string (e.g. "abcd1234").
        const QJsonDocument doc = QJsonDocument::fromJson(payload);
        QString parsed = doc.isObject() ? doc.object().value(QStringLiteral("code")).toString()
                                        : QString::fromUtf8(payload).trimmed();
        if (parsed.startsWith(QLatin1Char('"')) && parsed.endsWith(QLatin1Char('"')) && parsed.size() >= 2)
            parsed = parsed.mid(1, parsed.size() - 2);
        m_pairingCode = parsed;
        emit pairingCodeChanged();
        setStatus(tr("Generated pairing code"));
    });
}

void Backend::copyPairingCode() {
    if (m_pairingCode.isEmpty())
        return;
    if (QClipboard *clip = QGuiApplication::clipboard()) {
        clip->setText(m_pairingCode);
        setStatus(tr("Copied pairing code"));
    }
}

void Backend::refreshStream() {
    if (m_streamUrl.isEmpty()) {
        setError(tr("Set a goMarkableStream URL in Connection settings first."));
        return;
    }
    if (m_streamLoading)
        return;

    clearError();
    m_streamLoading = true;
    emit streamChanged();

    QNetworkRequest req(QUrl(m_streamUrl + QStringLiteral("/screenshot")));
    QNetworkReply *reply = m_nam->get(req);

    // goMarkableStream commonly uses a self-signed certificate on private/Tailscale networks.
    connect(reply, &QNetworkReply::sslErrors, reply, [reply](const QList<QSslError> &errors) {
        reply->ignoreSslErrors(errors);
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        m_streamLoading = false;
        const QByteArray bytes = reply->readAll();
        const QNetworkReply::NetworkError err = reply->error();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (err != QNetworkReply::NoError || bytes.isEmpty()) {
            emit streamChanged();
            if (!m_liveMirror)
                setError(tr("Could not fetch live screen: %1").arg(errStr));
            return;
        }

        const QString framePath = m_tempDir.filePath(QStringLiteral("stream-%1.png").arg(++m_streamFrameSeq));
        QSaveFile out(framePath);
        out.setDirectWriteFallback(false);
        if (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit()) {
            m_streamLocalPath = framePath;
            m_streamImageUrl = QUrl::fromLocalFile(framePath);
        }
        emit streamChanged();
    });
}

void Backend::copyStreamImage() {
    if (m_streamLocalPath.isEmpty())
        return;
    const QImage img(m_streamLocalPath);
    if (img.isNull())
        return;
    if (QClipboard *clip = QGuiApplication::clipboard()) {
        clip->setImage(img);
        setStatus(tr("Copied live frame to clipboard"));
    }
}

void Backend::annotateStreamInSketch() {
    if (m_streamLocalPath.isEmpty())
        return;
    launchSketchWithFile(m_streamLocalPath);
}

void Backend::launchSketchWithFile(const QString &filePath) {
    const QString sketchBin = QStandardPaths::findExecutable(QStringLiteral("sketch"));
    if (sketchBin.isEmpty()) {
        setError(tr("Install sketch to annotate documents."));
        return;
    }
    if (!QProcess::startDetached(sketchBin, {filePath})) {
        setError(tr("Could not launch sketch."));
        return;
    }
    setStatus(tr("Opened in Sketch"));
}

void Backend::loadDemoData() {
    m_serverUrl = QStringLiteral("https://rmfakecloud.example.ts.net:8443");
    m_username = QStringLiteral("alex");
    m_authenticated = true;
    const QByteArray demoJson = R"({
      "Entries": [
        {
          "id": "f-notes",
          "name": "Architecture",
          "isFolder": true,
          "lastModified": "2026-04-10T09:00:00Z",
          "children": [
            {"id": "d-1", "name": "Sync Pipeline Diagram", "type": "notebook", "size": 248120, "lastModified": "2026-04-10T09:15:00Z"}
          ]
        },
        {
          "id": "f-read",
          "name": "Reading",
          "isFolder": true,
          "lastModified": "2026-04-09T14:30:00Z",
          "children": [
            {"id": "d-2", "name": "Systems Design Handbook", "type": "pdf", "size": 4120500, "lastModified": "2026-04-08T18:20:00Z"}
          ]
        },
        {"id": "d-3", "name": "Weekly Scratchpad", "type": "notebook", "size": 112400, "lastModified": "2026-04-11T08:05:00Z"},
        {"id": "d-4", "name": "Sunday Crossword Pack", "type": "pdf", "size": 1279048, "lastModified": "2026-04-11T07:30:00Z"}
      ]
    })";
    parseDocumentTree(demoJson);
    emit configChanged();
    emit authChanged();
}
