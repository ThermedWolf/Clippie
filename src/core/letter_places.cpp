#include "letter_places.h"

#include <QTextBoundaryFinder>
#include <algorithm>

namespace {

// Of a longer text the rest is left out: nobody can follow that many letters.
constexpr qsizetype LongestText = 4000;
// The usual height of a row of text. A drag along one row is never quite level, and
// counts as two rows from half of this.
constexpr double UsualRowHeight = 24;
constexpr double NarrowestLetter = 5;
constexpr double WidestLetter = 40;
// How large a font is, compared with the average width of its letters.
constexpr double FontSizePerWidth = 2;
constexpr int SmallestFont = 12;
constexpr int LargestFont = 48;
constexpr int UsualFont = 16;

// Where a letter is in the text, counted in rows and columns.
struct Cell {
    QString text;
    int row = 0;
    int column = 0;
};

// Each line as the letters people see: an emoji can take several characters.
QList<QStringList> linesOf(const QString &text) {
    QList<QStringList> lines;
    const auto parts = text.trimmed().left(LongestText).split(u'\n');
    for (const QString &part : parts) {
        QStringList letters;
        QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, part);
        for (qsizetype from = 0, to = finder.toNextBoundary(); to > from; from = to, to = finder.toNextBoundary())
            letters << part.sliced(from, to - from);
        lines << letters;
    }
    return lines;
}

int rowsNeeded(const QList<QStringList> &lines, int columns) {
    int rows = 0;
    for (const QStringList &line : lines)
        rows += std::max(1, (int(line.size()) + columns - 1) / columns);
    return rows;
}

// The narrowest layout in which the lines, wrapped, fit in `rows`.
int columnsFor(const QList<QStringList> &lines, int rows) {
    int fewest = 1;
    int most = 1;
    for (const QStringList &line : lines)
        most = std::max(most, int(line.size()));
    while (fewest < most) {
        const int middle = (fewest + most) / 2;
        if (rowsNeeded(lines, middle) <= rows)
            most = middle;
        else
            fewest = middle + 1;
    }
    return fewest;
}

QList<Cell> visibleCells(const QList<QStringList> &lines, int columns) {
    QList<Cell> cells;
    int firstRow = 0;
    for (const QStringList &line : lines) {
        for (int i = 0; i < line.size(); ++i)
            if (!line.at(i).trimmed().isEmpty())
                cells << Cell{line.at(i), firstRow + i / columns, i % columns};
        firstRow += rowsNeeded({line}, columns);
    }
    return cells;
}

QList<Cell> evenly(const QList<Cell> &cells, int most) {
    if (cells.size() <= most)
        return cells;
    QList<Cell> taken;
    for (qsizetype i = 0; i < most; ++i)
        taken << cells.at(i * cells.size() / most);
    return taken;
}

} // namespace

QList<FlyingLetter> LetterPlaces::over(const QString &text, const QRectF &area, int most) {
    const QList<QStringList> lines = linesOf(text);
    const int rows = std::max(int(lines.size()), 1 + qRound(area.height() / UsualRowHeight));
    const int columns = columnsFor(lines, rows);
    const double letterWidth = std::clamp(area.width() / columns, NarrowestLetter, WidestLetter);
    // The drag went from the middle of the first row to that of the last one.
    const double rowHeight = rows > 1 ? area.height() / (rows - 1) : 0;
    const double top = rows > 1 ? area.top() : area.center().y();
    const double left = area.center().x() - columns * letterWidth / 2;
    const int fontSize = std::clamp(qRound(letterWidth * FontSizePerWidth), SmallestFont, LargestFont);

    QList<FlyingLetter> letters;
    for (const Cell &cell : evenly(visibleCells(lines, columns), most))
        letters << FlyingLetter{cell.text, QPointF(left + (cell.column + 0.5) * letterWidth, top + cell.row * rowHeight), fontSize};
    return letters;
}

QList<FlyingLetter> LetterPlaces::at(const QString &text, const QPointF &place, int most) {
    QList<FlyingLetter> letters = over(text, {}, most);
    for (FlyingLetter &letter : letters) {
        letter.place = place;
        letter.fontSize = UsualFont;
    }
    return letters;
}
