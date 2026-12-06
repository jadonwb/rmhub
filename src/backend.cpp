#include "backend.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoopLocker>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHttpMultiPart>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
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
            downloadDocument(docId, url.toLocalFile());
        }
    });
    connect(m_picker, &FilePicker::failed, this, [this](const QString &msg) {
        setError(msg);
    });

    loadConfig();
    loadSession();
}

Backend::~Backend() {
    cancelPreview();
}

QString Backend::normalizedUrl(const QString &raw) const {
    QString s = raw.trimmed();
    while (s.endsWith(QLatin1Char('/')))
        s.chop(1);
    return s;
}

QUrl Backend::apiUrl(const QString &path) const {
    return QUrl(normalizedUrl(m_serverUrl) + path);
}

QString Backend::sessionFilePath() const {
    return QDir(m_configDir).filePath(QStringLiteral("session"));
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

void Backend::loadSession() {
    if (m_serverUrl.isEmpty())
        return;
    QFile file(sessionFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QString token = QString::fromUtf8(file.readAll()).trimmed();
    if (token.isEmpty())
        return;
    m_authToken = token;
    m_authenticated = true;
    emit authChanged();
    QTimer::singleShot(0, this, [this] {
        if (m_authenticated && !m_demoMode)
            refresh();
    });
}

void Backend::saveSession() const {
    if (m_authToken.isEmpty())
        return;
    QDir().mkpath(m_configDir);
    const QString path = sessionFilePath();
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(m_authToken.toUtf8());
    if (file.commit())
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

void Backend::clearSession() const {
    QFile::remove(sessionFilePath());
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
    triggerPreviewForSelection();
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
    const QString cleanStream = normalizedUrl(streamUrl);

    // Allow updating just the stream URL when already authenticated and password is left blank.
    if (m_authenticated && password.isEmpty() && cleanServer == m_serverUrl && cleanUser == m_username) {
        m_streamUrl = cleanStream;
        saveConfig();
        emit configChanged();
        setStatus(tr("Saved connection settings"));
        return;
    }

    if (cleanServer.isEmpty() || cleanUser.isEmpty() || password.isEmpty()) {
        setError(tr("Enter server URL, username, and password."));
        return;
    }

    m_serverUrl = cleanServer;
    m_username = cleanUser;
    m_streamUrl = cleanStream;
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
        saveSession();
        emit authChanged();
        setStatus(tr("Connected to %1").arg(m_serverUrl));
        refresh();
    });
}

void Backend::logout() {
    clearError();
    cancelPreview();
    if (!m_serverUrl.isEmpty() && m_authenticated && !m_demoMode) {
        QNetworkRequest req(apiUrl(QStringLiteral("/ui/api/logout")));
        if (!m_authToken.isEmpty())
            req.setRawHeader("Cookie", QByteArray(".Authrmfakecloud=") + m_authToken.toUtf8());
        QNetworkReply *reply = m_nam->get(req);
        connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    }
    clearSession();
    m_authToken.clear();
    m_authenticated = false;
    m_nodes.clear();
    m_rootIds.clear();
    m_folderStack.clear();
    m_pairingCode.clear();
    m_previewDocId.clear();
    m_previewImageUrl = QUrl();
    m_previewPage = 1;
    m_previewPageCount = 0;
    m_totalDocuments = 0;
    rebuildVisibleList();
    emit authChanged();
    emit pairingCodeChanged();
    emit previewChanged();
    setStatus(tr("Signed out"));
}

void Backend::refresh() {
    if (!m_authenticated || m_serverUrl.isEmpty() || m_demoMode)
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
            clearSession();
            m_authToken.clear();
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
    triggerPreviewForSelection();
}

void Backend::cancelPreview() {
    if (m_previewReply) {
        m_previewReply->disconnect(this);
        m_previewReply->abort();
        m_previewReply->deleteLater();
        m_previewReply = nullptr;
    }
    if (m_previewProc) {
        m_previewProc->disconnect(this);
        m_previewProc->kill();
        m_previewProc->deleteLater();
        m_previewProc = nullptr;
    }
    if (m_previewLoading) {
        m_previewLoading = false;
        emit previewChanged();
    }
}

void Backend::triggerPreviewForSelection() {
    const QVariantMap item = selectedItem();
    if (item.isEmpty() || item.value(QStringLiteral("isFolder")).toBool()) {
        cancelPreview();
        m_previewDocId.clear();
        m_previewImageUrl = QUrl();
        m_previewPage = 1;
        m_previewPageCount = 0;
        emit previewChanged();
        return;
    }

    const QString docId = item.value(QStringLiteral("id")).toString();
    if (docId == m_previewDocId && (!m_previewImageUrl.isEmpty() || m_previewLoading))
        return;

    cancelPreview();
    m_previewDocId = docId;
    m_previewPage = 1;
    m_previewImageUrl = QUrl();
    m_previewPageCount = m_previewPageCounts.value(docId, 0);

    if (m_demoMode) {
        const QString cacheKey = docId + QStringLiteral(":1");
        if (m_previewPngCache.contains(cacheKey)) {
            m_previewImageUrl = QUrl::fromLocalFile(m_previewPngCache.value(cacheKey));
            m_previewPageCount = qMax(1, m_previewPageCount);
        }
        emit previewChanged();
        return;
    }

    if (m_previewPdfCache.contains(docId)) {
        loadPreviewPdf(docId, m_previewPdfCache.value(docId));
        return;
    }

    if (!m_authenticated || m_serverUrl.isEmpty()) {
        emit previewChanged();
        return;
    }

    m_previewLoading = true;
    emit previewChanged();

    QUrl url = apiUrl(QStringLiteral("/ui/api/documents/") + docId);
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("type"), QStringLiteral("pdf"));
    url.setQuery(q);

    QNetworkRequest req(url);
    if (!m_authToken.isEmpty())
        req.setRawHeader("Cookie", QByteArray(".Authrmfakecloud=") + m_authToken.toUtf8());

    QNetworkReply *reply = m_nam->get(req);
    m_previewReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, docId] {
        if (m_previewReply == reply)
            m_previewReply = nullptr;
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray data = reply->readAll();
        const QNetworkReply::NetworkError err = reply->error();
        reply->deleteLater();

        if (m_previewDocId != docId)
            return;

        if (err != QNetworkReply::NoError || code >= 400 || data.isEmpty()) {
            m_previewLoading = false;
            emit previewChanged();
            return;
        }

        const QString pdfPath = m_tempDir.filePath(QStringLiteral("doc-%1.pdf").arg(docId));
        QSaveFile out(pdfPath);
        out.setDirectWriteFallback(false);
        if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) {
            m_previewLoading = false;
            emit previewChanged();
            return;
        }

        m_previewPdfCache.insert(docId, pdfPath);
        loadPreviewPdf(docId, pdfPath);
    });
}

void Backend::loadPreviewPdf(const QString &docId, const QString &pdfPath) {
    if (QStandardPaths::findExecutable(QStringLiteral("pdftoppm")).isEmpty()) {
        m_previewLoading = false;
        emit previewChanged();
        return;
    }

    int pages = m_previewPageCounts.value(docId, 0);
    if (pages <= 0) {
        pages = 1;
        if (!QStandardPaths::findExecutable(QStringLiteral("pdfinfo")).isEmpty()) {
            QProcess infoProc;
            infoProc.start(QStringLiteral("pdfinfo"), {pdfPath});
            if (infoProc.waitForFinished(3000) && infoProc.exitCode() == 0) {
                const QString out = QString::fromUtf8(infoProc.readAllStandardOutput());
                const QRegularExpression re(QStringLiteral("Pages:\\s+(\\d+)"));
                const auto match = re.match(out);
                if (match.hasMatch())
                    pages = qMax(1, match.captured(1).toInt());
            }
        }
        m_previewPageCounts.insert(docId, pages);
    }

    m_previewPageCount = pages;
    renderPreviewPage(docId, pdfPath, m_previewPage);
}

void Backend::renderPreviewPage(const QString &docId, const QString &pdfPath, int page) {
    const int clamped = qBound(1, page, qMax(1, m_previewPageCount));
    m_previewPage = clamped;

    const QString cacheKey = docId + QStringLiteral(":") + QString::number(clamped);
    if (m_previewPngCache.contains(cacheKey)) {
        m_previewImageUrl = QUrl::fromLocalFile(m_previewPngCache.value(cacheKey));
        m_previewLoading = false;
        emit previewChanged();
        return;
    }

    if (m_previewProc) {
        m_previewProc->disconnect(this);
        m_previewProc->kill();
        m_previewProc->deleteLater();
        m_previewProc = nullptr;
    }

    m_previewLoading = true;
    emit previewChanged();

    auto *proc = new QProcess(this);
    m_previewProc = proc;
    const QString prefix = m_tempDir.filePath(QStringLiteral("preview-%1-p%2").arg(docId).arg(clamped));
    const QStringList args = {
        QStringLiteral("-png"),
        QStringLiteral("-r"), QStringLiteral("140"),
        QStringLiteral("-f"), QString::number(clamped),
        QStringLiteral("-l"), QString::number(clamped),
        QStringLiteral("-singlefile"),
        pdfPath,
        prefix,
    };

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc, docId, clamped, cacheKey, prefix](int exitCode, QProcess::ExitStatus status) {
                if (m_previewProc == proc)
                    m_previewProc = nullptr;
                proc->deleteLater();
                if (m_previewDocId != docId)
                    return;

                m_previewLoading = false;
                const QString pngPath = prefix + QStringLiteral(".png");
                if (status == QProcess::NormalExit && exitCode == 0 && QFileInfo::exists(pngPath)) {
                    m_previewPngCache.insert(cacheKey, pngPath);
                    if (m_previewPage == clamped)
                        m_previewImageUrl = QUrl::fromLocalFile(pngPath);
                }
                emit previewChanged();
            });

    proc->start(QStringLiteral("pdftoppm"), args);
}

void Backend::previewNextPage() {
    if (m_previewDocId.isEmpty() || m_previewPage >= m_previewPageCount)
        return;
    if (m_demoMode) {
        ++m_previewPage;
        emit previewChanged();
        return;
    }
    if (m_previewPdfCache.contains(m_previewDocId))
        renderPreviewPage(m_previewDocId, m_previewPdfCache.value(m_previewDocId), m_previewPage + 1);
}

void Backend::previewPrevPage() {
    if (m_previewDocId.isEmpty() || m_previewPage <= 1)
        return;
    if (m_demoMode) {
        --m_previewPage;
        emit previewChanged();
        return;
    }
    if (m_previewPdfCache.contains(m_previewDocId))
        renderPreviewPage(m_previewDocId, m_previewPdfCache.value(m_previewDocId), m_previewPage - 1);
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

void Backend::uploadUrls(const QList<QUrl> &urls) {
    clearError();
    if (!m_authenticated) {
        setError(tr("Sign in first."));
        return;
    }
    int accepted = 0;
    for (const QUrl &url : urls) {
        const QString local = url.isLocalFile() ? url.toLocalFile() : url.toString();
        const QFileInfo info(local);
        const QString ext = info.suffix().toLower();
        if (info.isFile() && (ext == QStringLiteral("pdf") || ext == QStringLiteral("epub"))) {
            uploadFile(info.absoluteFilePath());
            ++accepted;
        }
    }
    if (accepted == 0)
        setError(tr("Drop PDF or EPUB files to upload."));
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

void Backend::downloadDocument(const QString &docId, const QString &destPath) {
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
    connect(reply, &QNetworkReply::finished, this, [this, reply, locker, destPath] {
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
        setStatus(tr("Saved %1").arg(QFileInfo(destPath).fileName()));
    });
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
    connect(reply, &QNetworkReply::finished, this, [this, reply, name, docId] {
        endBusy();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError err = reply->error();
        const QString errStr = reply->errorString();
        reply->deleteLater();

        if (err != QNetworkReply::NoError || code >= 400) {
            setError(tr("Delete failed: %1").arg(errStr));
            return;
        }
        m_previewPdfCache.remove(docId);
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

void Backend::loadDemoData() {
    m_demoMode = true;
    m_serverUrl = QStringLiteral("https://rmfakecloud.example.ts.net:8443");
    m_username = QStringLiteral("alex");
    m_authenticated = true;

    // Synthesize a crisp demo document preview page for non-personal README screenshots.
    QImage page(620, 820, QImage::Format_ARGB32);
    page.fill(QColor(QStringLiteral("#fbfaf6")));
    {
        QPainter p(&page);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(QColor(QStringLiteral("#1f2937")), 2));
        p.drawLine(48, 92, 572, 92);
        p.setFont(QFont(QStringLiteral("sans-serif"), 22, QFont::Bold));
        p.drawText(48, 72, QStringLiteral("Systems Design Notes"));
        p.setPen(QColor(QStringLiteral("#4b5563")));
        p.setFont(QFont(QStringLiteral("sans-serif"), 12));
        p.drawText(48, 126, QStringLiteral("Page 1 of 4  ·  Synced notebook preview"));
        p.setPen(QPen(QColor(QStringLiteral("#2563eb")), 2.5));
        p.drawRoundedRect(64, 180, 180, 84, 8, 8);
        p.drawRoundedRect(376, 180, 180, 84, 8, 8);
        p.drawLine(244, 222, 376, 222);
        p.setPen(QColor(QStringLiteral("#111827")));
        p.setFont(QFont(QStringLiteral("sans-serif"), 13, QFont::DemiBold));
        p.drawText(QRect(64, 180, 180, 84), Qt::AlignCenter, QStringLiteral("Tablet Client"));
        p.drawText(QRect(376, 180, 180, 84), Qt::AlignCenter, QStringLiteral("rmfakecloud"));
        p.setPen(QColor(QStringLiteral("#cbd5e1")));
        for (int y = 330; y <= 720; y += 36)
            p.drawLine(48, y, 572, y);
    }
    const QString demoPng = m_tempDir.filePath(QStringLiteral("demo-preview.png"));
    if (page.save(demoPng, "PNG")) {
        m_previewPngCache.insert(QStringLiteral("d-4:1"), demoPng);
        m_previewPageCounts.insert(QStringLiteral("d-4"), 4);
        m_previewPngCache.insert(QStringLiteral("d-3:1"), demoPng);
        m_previewPageCounts.insert(QStringLiteral("d-3"), 2);
    }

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
        {"id": "d-4", "name": "Systems Design Notes", "type": "pdf", "size": 1279048, "lastModified": "2026-04-11T07:30:00Z"}
      ]
    })";
    parseDocumentTree(demoJson);
    emit configChanged();
    emit authChanged();
}
