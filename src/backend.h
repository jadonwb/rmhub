#pragma once

#include <QHash>
#include <QObject>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

class FilePicker;
class QNetworkAccessManager;
class QNetworkReply;
class QProcess;
class QTimer;

struct CloudNode {
    QString id;
    QString parentId;
    QString name;
    bool isFolder = false;
    QString docType; // "folder", "notebook", "pdf", "epub"
    qint64 sizeBytes = 0;
    QString lastModified;
    QVector<QString> children;
};

class Backend : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString serverUrl READ serverUrl WRITE setServerUrl NOTIFY configChanged)
    Q_PROPERTY(QString streamUrl READ streamUrl WRITE setStreamUrl NOTIFY configChanged)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY configChanged)
    Q_PROPERTY(bool authenticated READ authenticated NOTIFY authChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

    Q_PROPERTY(QVariantList visibleItems READ visibleItems NOTIFY listChanged)
    Q_PROPERTY(int selectedIndex READ selectedIndex WRITE setSelectedIndex NOTIFY selectionChanged)
    Q_PROPERTY(QVariantMap selectedItem READ selectedItem NOTIFY selectionChanged)
    Q_PROPERTY(QString breadcrumb READ breadcrumb NOTIFY listChanged)
    Q_PROPERTY(bool canGoUp READ canGoUp NOTIFY listChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY listChanged)
    Q_PROPERTY(int totalDocuments READ totalDocuments NOTIFY listChanged)

    // In-app PDF / EPUB / Notebook page preview
    Q_PROPERTY(QUrl previewImageUrl READ previewImageUrl NOTIFY previewChanged)
    Q_PROPERTY(int previewPage READ previewPage NOTIFY previewChanged)
    Q_PROPERTY(int previewPageCount READ previewPageCount NOTIFY previewChanged)
    Q_PROPERTY(bool previewLoading READ previewLoading NOTIFY previewChanged)

    Q_PROPERTY(QString pairingCode READ pairingCode NOTIFY pairingCodeChanged)
    Q_PROPERTY(QUrl streamImageUrl READ streamImageUrl NOTIFY streamChanged)
    Q_PROPERTY(bool liveMirror READ liveMirror WRITE setLiveMirror NOTIFY streamChanged)
    Q_PROPERTY(bool windowActive READ windowActive WRITE setWindowActive NOTIFY streamChanged)
    Q_PROPERTY(bool streamLoading READ streamLoading NOTIFY streamChanged)

    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY errorChanged)

public:
    explicit Backend(const QString &configDir = QString(), FilePicker *picker = nullptr, QObject *parent = nullptr);
    ~Backend() override;

    QString serverUrl() const { return m_serverUrl; }
    void setServerUrl(const QString &url);

    QString streamUrl() const { return m_streamUrl; }
    void setStreamUrl(const QString &url);

    QString username() const { return m_username; }
    void setUsername(const QString &user);

    bool authenticated() const { return m_authenticated; }
    bool busy() const { return m_busyCount > 0; }

    QVariantList visibleItems() const { return m_visibleItems; }
    int selectedIndex() const { return m_selectedIndex; }
    void setSelectedIndex(int index);
    QVariantMap selectedItem() const;
    QString breadcrumb() const;
    bool canGoUp() const { return !m_folderStack.isEmpty(); }
    QString searchQuery() const { return m_searchQuery; }
    void setSearchQuery(const QString &query);
    int totalDocuments() const { return m_totalDocuments; }

    QUrl previewImageUrl() const { return m_previewImageUrl; }
    int previewPage() const { return m_previewPage; }
    int previewPageCount() const { return m_previewPageCount; }
    bool previewLoading() const { return m_previewLoading; }

    QString pairingCode() const { return m_pairingCode; }
    QUrl streamImageUrl() const { return m_streamImageUrl; }
    bool liveMirror() const { return m_liveMirror; }
    void setLiveMirror(bool enabled);
    bool windowActive() const { return m_windowActive; }
    void setWindowActive(bool active);
    bool streamLoading() const { return m_streamLoading; }

    QString statusText() const { return m_statusText; }
    QString errorText() const { return m_errorText; }

    Q_INVOKABLE void login(const QString &serverUrl, const QString &username,
                           const QString &password, const QString &streamUrl);
    Q_INVOKABLE void logout();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void openItem(int index);
    Q_INVOKABLE void goUp();
    Q_INVOKABLE void createFolder(const QString &name);
    Q_INVOKABLE void uploadFileDialog();
    Q_INVOKABLE void uploadFile(const QString &path);
    Q_INVOKABLE void uploadUrls(const QList<QUrl> &urls);
    Q_INVOKABLE void downloadSelectedDialog();
    Q_INVOKABLE void downloadDocument(const QString &docId, const QString &destPath);
    Q_INVOKABLE void deleteSelected();
    Q_INVOKABLE void previewNextPage();
    Q_INVOKABLE void previewPrevPage();
    Q_INVOKABLE void requestPairingCode();
    Q_INVOKABLE void copyPairingCode();
    Q_INVOKABLE void refreshStream();
    Q_INVOKABLE void copyStreamImage();
    Q_INVOKABLE void clearError();

    // Populates sample non-personal items + preview for demo screenshots when RMHUB_DEMO=1.
    void loadDemoData();

signals:
    void configChanged();
    void authChanged();
    void busyChanged();
    void listChanged();
    void selectionChanged();
    void previewChanged();
    void pairingCodeChanged();
    void streamChanged();
    void statusChanged();
    void errorChanged();

private:
    QString normalizedUrl(const QString &raw) const;
    QUrl apiUrl(const QString &path) const;
    QString sessionFilePath() const;
    void loadConfig();
    void saveConfig() const;
    void loadSession();
    void saveSession() const;
    void clearSession() const;
    void beginBusy();
    void endBusy();
    void setStatus(const QString &text);
    void setError(const QString &text);
    void rebuildVisibleList();
    void parseDocumentTree(const QByteArray &json);
    void updateLiveTimer();

    // Document preview pipeline
    void triggerPreviewForSelection();
    void cancelPreview();
    void loadPreviewPdf(const QString &docId, const QString &pdfPath);
    void renderPreviewPage(const QString &docId, const QString &pdfPath, int page);

    QString m_configDir;
    FilePicker *m_picker = nullptr;
    QNetworkAccessManager *m_nam = nullptr;

    QString m_serverUrl;
    QString m_streamUrl;
    QString m_username;
    QString m_authToken;
    bool m_authenticated = false;
    bool m_demoMode = false;
    int m_busyCount = 0;

    QHash<QString, CloudNode> m_nodes;
    QVector<QString> m_rootIds;
    QVector<QString> m_folderStack;
    QString m_searchQuery;
    QVariantList m_visibleItems;
    int m_selectedIndex = -1;
    int m_totalDocuments = 0;

    QString m_pendingDownloadDocId;
    QString m_pairingCode;

    // Cached preview state
    QTemporaryDir m_tempDir;
    QString m_previewDocId;
    QUrl m_previewImageUrl;
    int m_previewPage = 1;
    int m_previewPageCount = 0;
    bool m_previewLoading = false;
    QHash<QString, QString> m_previewPdfCache; // docId -> local PDF path
    QHash<QString, int> m_previewPageCounts;   // docId -> page count
    QHash<QString, QString> m_previewPngCache; // "docId:page" -> local PNG path
    QNetworkReply *m_previewReply = nullptr;
    QProcess *m_previewProc = nullptr;

    // Live mirror state
    QUrl m_streamImageUrl;
    QString m_streamLocalPath;
    int m_streamFrameSeq = 0;
    bool m_liveMirror = false;
    bool m_windowActive = true;
    bool m_streamLoading = false;
    QTimer *m_streamTimer = nullptr;

    QString m_statusText;
    QString m_errorText;
    QTimer *m_statusTimer = nullptr;
};
