// Adapted from Omacut's FilePicker (https://github.com/omacom/omacut).
#pragma once

#include <QObject>
#include <QUrl>

class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    ~FilePicker() override = default;

    virtual void pickUploadFile() = 0;
    virtual void pickDownloadTarget(const QUrl &suggestedUrl) = 0;

signals:
    void uploadSelected(const QUrl &url);
    void downloadSelected(const QUrl &url);
    void failed(const QString &message);
};
