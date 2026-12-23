#pragma once

#include <QList>
#include <QString>

// Words are compared without their case and accents, so that "Theotókos" is found
// by typing "theotokos". For the GUI thread only: it remembers what it worked out.
namespace Folding {

// A text as it is compared, with one space for any number of them, and where in
// it each of its characters came from.
QString plain(const QString &text, QList<qsizetype> *from = nullptr);

} // namespace Folding
