#include "folding.h"

#include <QVarLengthArray>
#include <array>
#include <vector>

namespace {

// The marks that a word can be written without: accents, and the points of Hebrew
// and Arabic. In Hindi, Thai and their neighbours the marks are vowels.
bool isAccent(QChar c) {
    const QChar::Script script = c.script();
    return c.category() == QChar::Mark_NonSpacing && (script == QChar::Script_Inherited || script == QChar::Script_Hebrew);
}

// What a character is compared as: without case or accents, so that an accent
// written by itself is nothing, and with a straight apostrophe for a curled one.
// Worked out once for each, since a search goes through every letter written.
const QString &comparedAs(QChar c) {
    static std::array<std::vector<QString>, 256> rows;
    std::vector<QString> &row = rows[c.unicode() >> 8];
    if (row.empty()) {
        row.reserve(256);
        for (int i = 0; i < 256; ++i) {
            QString as = QString(QChar(char16_t((c.unicode() & 0xff00) | i))).normalized(QString::NormalizationForm_KD);
            as.removeIf(isAccent);
            row.push_back(as.replace(QChar(0x2019), QChar('\'')).toCaseFolded());
        }
    }
    return row[c.unicode() & 0xff];
}

} // namespace

namespace Folding {

QString plain(const QString &text, QList<qsizetype> *from) {
    QVarLengthArray<QChar, 1024> plain;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (c.isSpace()) {
            if (!plain.isEmpty() && plain.back() != ' ')
                plain.append(' ');
        } else if (c.unicode() < 0x80) {
            plain.append(c >= 'A' && c <= 'Z' ? QChar(char16_t(c.unicode() + 32)) : c);
        } else {
            const QString &as = comparedAs(c);
            plain.append(as.constData(), as.size());
        }
        if (from)
            from->resize(plain.size(), i);
    }
    if (from)
        *from << text.size();
    return QString(plain.constData(), plain.size());
}

} // namespace Folding
