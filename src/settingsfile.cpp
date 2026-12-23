#include "settingsfile.h"

#include <QJsonDocument>

QJsonObject SettingsFile::load() {
    m_onDisk = TextFile::read(m_path);
    m_problem = m_onDisk.problem;
    // An empty file holds nothing to lose.
    if (m_onDisk.state != TextFile::Readable || m_onDisk.bytes.trimmed().isEmpty())
        return {};
    const QJsonDocument document = QJsonDocument::fromJson(m_onDisk.bytes);
    if (!document.isObject())
        m_problem = tr("It isn't valid JSON");
    return document.object();
}

bool SettingsFile::save(const std::function<void(QJsonObject &)> &change, QString *problem) {
    const QJsonObject before = load();
    *problem = m_problem;
    if (!m_problem.isEmpty())
        return false;
    QJsonObject settings = before;
    change(settings);
    if (settings == before)
        return true;
    if (!TextFile::write(m_path, QJsonDocument(settings).toJson(QJsonDocument::Indented), problem))
        return false;
    m_onDisk = TextFile::read(m_path);
    return true;
}
