#pragma once

#include <QObject>
#include <QUrl>

// Asks the user for a file. Abstract, so that a test can answer in their place.
class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}

    // Where to save a PDF, beginning with this suggestion.
    virtual void savePdf(const QUrl &suggested) = 0;

signals:
    // Nothing is said when the user thinks better of it.
    void chosen(const QUrl &file);
    void failed(const QString &why);
};
