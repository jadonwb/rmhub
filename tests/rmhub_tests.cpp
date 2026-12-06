#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "filepicker.h"
#include "theme.h"
#include "translator.h"

namespace {

class FakeFilePicker : public FilePicker {
    Q_OBJECT
public:
    using FilePicker::FilePicker;
    int uploadCalls = 0;
    int downloadCalls = 0;
    void pickUploadFile() override { ++uploadCalls; }
    void pickDownloadTarget(const QUrl &) override { ++downloadCalls; }
};

class FakeCloudServer : public QObject {
    Q_OBJECT
public:
    QTcpServer server;
    int uploads = 0;
    int foldersCreated = 0;

    bool start() {
        connect(&server, &QTcpServer::newConnection, this, [this] {
            while (auto *sock = server.nextPendingConnection()) {
                connect(sock, &QTcpSocket::readyRead, this, [this, sock] {
                    const QByteArray req = sock->readAll();
                    const QByteArray firstLine = req.left(req.indexOf('\n')).trimmed();
                    QByteArray status = "200 OK";
                    QByteArray ctype = "application/json";
                    QByteArray body = "{}";

                    if (firstLine.startsWith("POST /ui/api/login")) {
                        ctype = "text/plain";
                        body = "fake-jwt-token";
                    } else if (firstLine.startsWith("GET /ui/api/documents?")) {
                        ctype = "application/pdf";
                        body = "%PDF-1.4\n%%EOF\n";
                    } else if (firstLine.startsWith("GET /ui/api/documents/")) {
                        ctype = "application/pdf";
                        body = "%PDF-1.4\n%%EOF\n";
                    } else if (firstLine.startsWith("GET /ui/api/documents")) {
                        body = R"({"Entries":[
                            {"id":"f1","name":"Notes","isFolder":true,"lastModified":"2026-04-01T10:00:00Z",
                             "children":[{"id":"d1","name":"Design","type":"notebook","size":4096,"lastModified":"2026-04-01T11:00:00Z"}]},
                            {"id":"d2","name":"Manual","type":"pdf","size":20480,"lastModified":"2026-04-02T12:00:00Z"}
                        ]})";
                    } else if (firstLine.startsWith("GET /ui/api/newcode")) {
                        body = "\"abc12345\"";
                    } else if (firstLine.startsWith("POST /ui/api/folders")) {
                        ++foldersCreated;
                        body = R"({"id":"f2","name":"New"})";
                    } else if (firstLine.startsWith("POST /ui/api/documents/upload")) {
                        ++uploads;
                        body = "[]";
                    }

                    const QByteArray resp = "HTTP/1.1 " + status + "\r\nContent-Type: " + ctype
                                            + "\r\nContent-Length: " + QByteArray::number(body.size())
                                            + "\r\nConnection: close\r\n\r\n" + body;
                    sock->write(resp);
                    sock->flush();
                    sock->disconnectFromHost();
                });
                connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
            }
        });
        return server.listen(QHostAddress::LocalHost, 0);
    }

    QString url() const { return QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()); }
};

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class RmHubTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void authenticatesBrowsesFiltersAndDownloadsFromFakeServer() {
        FakeCloudServer cloud;
        QVERIFY(cloud.start());

        QTemporaryDir dir;
        FakeFilePicker picker;
        Backend backend(dir.path(), &picker);

        backend.login(cloud.url(), QStringLiteral("alice"), QStringLiteral("pw"), QString());
        QTRY_VERIFY(backend.authenticated());
        QTRY_COMPARE(backend.visibleItems().size(), 2);
        QCOMPARE(backend.totalDocuments(), 2);

        // First item is the Notes folder; open it and see Design inside.
        QVERIFY(backend.visibleItems().at(0).toMap().value("isFolder").toBool());
        backend.openItem(0);
        QVERIFY(backend.canGoUp());
        QCOMPARE(backend.visibleItems().size(), 1);
        QCOMPARE(backend.visibleItems().at(0).toMap().value("name").toString(), QString("Design"));

        // Go back up and filter across the tree.
        backend.goUp();
        QVERIFY(!backend.canGoUp());
        backend.setSearchQuery(QStringLiteral("des"));
        QCOMPARE(backend.visibleItems().size(), 1);
        QCOMPARE(backend.visibleItems().at(0).toMap().value("name").toString(), QString("Design"));

        // Pairing code endpoint
        backend.requestPairingCode();
        QTRY_COMPARE(backend.pairingCode(), QString("abc12345"));

        // Atomic PDF download
        const QString pdfOut = dir.filePath("design.pdf");
        backend.downloadDocument(QStringLiteral("d1"), pdfOut);
        QTRY_VERIFY(QFileInfo::exists(pdfOut));
        QFile f(pdfOut);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(f.readAll().startsWith("%PDF-1.4"));

        // Drag-and-drop upload via uploadUrls
        backend.uploadUrls({QUrl::fromLocalFile(pdfOut)});
        QTRY_COMPARE(cloud.uploads, 1);

        // Session is cached on disk (0600) so a fresh Backend auto-connects without re-login.
        QVERIFY(QFileInfo::exists(dir.filePath("session")));
        FakeFilePicker picker2;
        Backend restored(dir.path(), &picker2);
        QVERIFY(restored.authenticated());
        QTRY_COMPARE(restored.visibleItems().size(), 2);
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        hyprland->write("configreloaded>>\n");
        hyprland->flush();
        QTRY_COMPARE(theme.radius(), 10);
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
    }

    void englishCatalogListsEveryString() {
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        FakeFilePicker picker;
        Backend backend(dir.path(), &picker);
        backend.loadDemoData();

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // Down arrow changes selection
        QCOMPARE(backend.selectedIndex(), 0);
        QTest::keyClick(window, Qt::Key_Down);
        QCOMPARE(backend.selectedIndex(), 1);

        // Help overlay opens on '?' and closes on Escape
        auto *help = item(window->contentItem(), "help");
        QVERIFY(help);
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        // Mode toggle 2 / 1 switches between Library and full-window Live Mirror
        QTest::keyClick(window, Qt::Key_2);
        QCOMPARE(window->property("mode").toInt(), 1);
        QTest::keyClick(window, Qt::Key_1);
        QCOMPARE(window->property("mode").toInt(), 0);

        // Connection modal opens on G and closes on Escape
        auto *loginModal = item(window->contentItem(), "loginDialog");
        QVERIFY(loginModal);
        QTest::keyClick(window, Qt::Key_G);
        QTRY_VERIFY(loginModal->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!loginModal->property("opened").toBool());

        // Upload shortcut U invokes injected FilePicker
        QTest::keyClick(window, Qt::Key_U);
        QCOMPARE(picker.uploadCalls, 1);

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(RmHubTests)
#include "rmhub_tests.moc"
