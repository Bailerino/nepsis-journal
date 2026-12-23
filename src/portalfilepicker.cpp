#include "portalfilepicker.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>
#include <QRandomGenerator>

namespace {

const QString Portal = QStringLiteral("/org/freedesktop/portal/desktop");
const QString Request = QStringLiteral("org.freedesktop.portal.Request");

struct PortalFilterRule {
    uint type;
    QString pattern;
};
struct PortalFileFilter {
    QString name;
    QList<PortalFilterRule> rules;
};

QDBusArgument &operator<<(QDBusArgument &argument, const PortalFilterRule &rule) {
    argument.beginStructure();
    argument << rule.type << rule.pattern;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PortalFilterRule &rule) {
    argument.beginStructure();
    argument >> rule.type >> rule.pattern;
    argument.endStructure();
    return argument;
}

QDBusArgument &operator<<(QDBusArgument &argument, const PortalFileFilter &filter) {
    argument.beginStructure();
    argument << filter.name << filter.rules;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PortalFileFilter &filter) {
    argument.beginStructure();
    argument >> filter.name >> filter.rules;
    argument.endStructure();
    return argument;
}

} // namespace

PortalFilePicker::PortalFilePicker(const QString &service, QObject *parent)
    : FilePicker(parent)
    , m_service(service) {
    qDBusRegisterMetaType<PortalFilterRule>();
    qDBusRegisterMetaType<QList<PortalFilterRule>>();
    qDBusRegisterMetaType<PortalFileFilter>();
    qDBusRegisterMetaType<QList<PortalFileFilter>>();
}

PortalFilePicker::~PortalFilePicker() {
    closePendingRequest();
}

void PortalFilePicker::savePdf(const QUrl &suggested) {
    // A request that is never answered, because the portal crashed with the dialog
    // up, must not keep every later dialog from opening.
    closePendingRequest();
    clearPending();

    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString token = QStringLiteral("nepsis_%1").arg(QRandomGenerator::global()->generate());
    const QFileInfo target(suggested.toLocalFile());
    const PortalFileFilter pdf{tr("PDF documents"), {{0, QStringLiteral("*.pdf")}}};
    const QVariantMap options = {
        {QStringLiteral("handle_token"), token},
        {QStringLiteral("accept_label"), tr("Save")},
        {QStringLiteral("modal"), true},
        // A path in bytes, which the portal wants closed with a zero.
        {QStringLiteral("current_folder"), target.absolutePath().toUtf8() + '\0'},
        {QStringLiteral("current_name"), target.fileName()},
        {QStringLiteral("filters"), QVariant::fromValue(QList<PortalFileFilter>{pdf})},
        {QStringLiteral("current_filter"), QVariant::fromValue(pdf)},
    };

    // Listen where the portal will answer before asking it, so that an answer can't
    // slip past.
    QString sender = bus.baseService().mid(1);
    sender.replace('.', '_');
    if (!listenAt(QStringLiteral("%1/request/%2/%3").arg(Portal, sender, token))) {
        giveUp(bus.lastError());
        return;
    }

    QDBusMessage call = QDBusMessage::createMethodCall(m_service, Portal, QStringLiteral("org.freedesktop.portal.FileChooser"),
                                                       QStringLiteral("SaveFile"));
    call << QString() << tr("Save the Book") << options;
    m_pendingWatcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(m_pendingWatcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
        const QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        watcher->deleteLater();
        m_pendingWatcher = nullptr;
        if (reply.isError()) {
            giveUp(reply.error());
        } else if (reply.value().path() != m_pendingPath) {
            // An older portal names the request itself.
            stopListening();
            if (!listenAt(reply.value().path()))
                giveUp(QDBusConnection::sessionBus().lastError());
        }
    });
}

void PortalFilePicker::giveUp(const QDBusError &why) {
    clearPending();
    emit failed(tr("The desktop's file dialog can't be opened: %1").arg(why.message()));
}

void PortalFilePicker::handleResponse(uint response, const QVariantMap &results) {
    clearPending();
    const QStringList files = results.value(QStringLiteral("uris")).toStringList();
    if (response == 0 && !files.isEmpty())
        emit chosen(QUrl(files.first()));
}

bool PortalFilePicker::listenAt(const QString &path) {
    m_pendingPath = path;
    return QDBusConnection::sessionBus().connect(m_service, path, Request, QStringLiteral("Response"), this,
                                                 SLOT(handleResponse(uint,QVariantMap)));
}

void PortalFilePicker::stopListening() {
    if (!m_pendingPath.isEmpty())
        QDBusConnection::sessionBus().disconnect(m_service, m_pendingPath, Request, QStringLiteral("Response"), this,
                                                 SLOT(handleResponse(uint,QVariantMap)));
    m_pendingPath.clear();
}

void PortalFilePicker::clearPending() {
    // The answer may be here before the reply that announces it, which is then
    // about nothing.
    delete m_pendingWatcher;
    m_pendingWatcher = nullptr;
    stopListening();
}

void PortalFilePicker::closePendingRequest() {
    if (!m_pendingPath.isEmpty())
        QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall(m_service, m_pendingPath, Request, QStringLiteral("Close")));
}
