#pragma once

#include "filepicker.h"

#include <QString>
#include <QVariantMap>

class QDBusError;
class QDBusPendingCallWatcher;

// The desktop's own file dialog, which xdg-desktop-portal opens.
//
// From Omacut (https://github.com/omacom/omacut), Copyright (c) 2026 David
// Heinemeier Hansson, under the MIT license in licenses/omacut.txt. Changed to save
// a PDF, and to never wait for the portal.
class PortalFilePicker : public FilePicker {
    Q_OBJECT

public:
    explicit PortalFilePicker(const QString &service = QStringLiteral("org.freedesktop.portal.Desktop"), QObject *parent = nullptr);
    ~PortalFilePicker() override;

    void savePdf(const QUrl &suggested) override;

private slots:
    void handleResponse(uint response, const QVariantMap &results);

private:
    bool listenAt(const QString &path);
    void stopListening();
    void clearPending();
    void giveUp(const QDBusError &why);
    void closePendingRequest();

    const QString m_service;
    // The request the user is answering, or empty.
    QString m_pendingPath;
    QDBusPendingCallWatcher *m_pendingWatcher = nullptr;
};
