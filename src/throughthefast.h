#pragma once

#include "library.h"
#include "liturgical.h"

#include <QStringList>
#include <optional>

// What the Fathers say on each day of Great Lent with Holy Week, and of the
// Nativity Fast: the same words on the same day of the fast every year.
namespace ThroughTheFast {

// Whose they are is in `from`. None on a day outside the two fasts.
std::optional<Passage> reading(const LiturgicalDay &day);

// Which of the fast's forty days it is, from 1. Zero outside them: Lent's end
// before Lazarus Saturday.
int dayOfForty(const LiturgicalDay &day);

// The keys of the books they are from.
QStringList books();

} // namespace ThroughTheFast
