.pragma library

// What the bar says of a day, from what `nepsis today --json` prints.

const mostOfAFeast = 34 // characters, on a bar others share
const widestLine = 72

// The day, or null when it isn't one. What is missing, or of another kind than
// it should be, is left empty.
function read(printed) {
    let told = null
    try {
        told = JSON.parse(printed)
    } catch (error) {
        return null
    }
    if (!told || typeof told.date !== "string")
        return null
    const line = value => typeof value === "string" ? value : ""
    const lines = value => Array.isArray(value) ? value.map(line) : []
    return {
        date: told.date,
        churchDate: line(told.churchDate),
        season: line(told.season),
        feasts: lines(told.feasts),
        title: line(told.title),
        fast: line(told.fast),
        allowance: line(told.allowance),
        reason: line(told.reason),
        readings: lines(told.readings),
        settings: line(told.settings)
    }
}

// Beside the cross: the feast that is kept and what may be eaten. An ordinary
// day has neither, and the cross stands alone.
function words(day) {
    return [shortened(day.feasts[0] || "", mostOfAFeast), day.fast].filter(text => text).join("  ·  ")
}

// The rest of the day, on hovering.
function details(day) {
    const parts = [[day.churchDate, day.season], [day.title], [day.allowance, day.reason], day.readings]
    return parts.map(lines => lines.filter(text => text).map(text => broken(text, widestLine)).join("\n"))
        .filter(part => part).join("\n\n")
}

function isFor(day, date) {
    const digits = (number, length) => String(number).padStart(length, "0")
    return day.date === [digits(date.getFullYear(), 4), digits(date.getMonth() + 1, 2), digits(date.getDate(), 2)].join("-")
}

// In milliseconds, and never so few that a clock that jumps back keeps the
// widget looking: some zones have a day without a midnight.
function untilMidnight(date) {
    return Math.max(60000, new Date(date.getFullYear(), date.getMonth(), date.getDate() + 1) - date)
}

// Cut between two words, and before the small ones that lead to the next:
// "Sunday of the Fathers…".
function shortened(text, most) {
    if (text.length <= most)
        return text
    return text.slice(0, text.lastIndexOf(" ", most - 1)).replace(/( \S{1,3})+$/, "") + "…"
}

// The bar's tooltip is as wide as its longest line. A list of passages, as on
// Great Thursday, is broken between two of them.
function broken(text, most) {
    const gap = text.includes("; ") ? "; " : " "
    const lines = []
    let rest = text
    while (rest.length > most) {
        const at = rest.lastIndexOf(gap, most - 1)
        if (at <= 0)
            break
        lines.push(rest.slice(0, at + gap.length).trim())
        rest = rest.slice(at + gap.length).trim()
    }
    return lines.concat([rest]).join("\n")
}
