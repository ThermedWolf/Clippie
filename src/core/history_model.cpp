#include "history_model.h"

#include <algorithm>

HistoryModel::HistoryModel(HistoryStore &store, int undoWindowMs, QObject *parent)
    : QAbstractListModel(parent), m_store(store) {
    m_undoWindow.setSingleShot(true);
    m_undoWindow.setInterval(undoWindowMs);
    connect(&m_undoWindow, &QTimer::timeout, this, &HistoryModel::finishClear);
    reload();
}

HistoryModel::~HistoryModel() {
    // Quitting inside the undo window still honours the clear.
    if (canUndoClear())
        m_store.removeUntil(m_clearedUntil);
}

int HistoryModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : count();
}

QVariant HistoryModel::data(const QModelIndex &index, int role) const {
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const ClipSummary &clip = m_clips.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case PreviewRole:
        return clip.preview;
    case CopiedAtRole:
        return clip.copiedAt;
    case IsPrivateRole:
        return clip.isPrivate;
    case PrivateLengthRole:
        return clip.privateLength;
    default:
        return {};
    }
}

QHash<int, QByteArray> HistoryModel::roleNames() const {
    return {{PreviewRole, "preview"},
            {CopiedAtRole, "copiedAt"},
            {IsPrivateRole, "isPrivate"},
            {PrivateLengthRole, "privateLength"}};
}

void HistoryModel::setProblem(const char *problem) {
    if (m_problem == problem)
        return;
    m_problem = problem;
    emit problemChanged();
}

void HistoryModel::add(const QString &text) {
    const bool saved = m_store.add(text, newestPrivateOrCleared());
    setProblem(saved ? nullptr : QT_TR_NOOP("Your last copy could not be saved."));
    if (!saved)
        return;
    reload();
    emit added();
}

void HistoryModel::addPrivate(const QString &text) {
    if (!m_keepsPrivate)
        return;
    m_private.add(text, HistoryStore::momentAfter(std::max(m_store.newestCopy(), newestPrivateOrCleared())));
    reload();
    emit added();
}

void HistoryModel::setKeepsPrivate(bool keeps) {
    if (m_keepsPrivate == keeps)
        return;
    m_keepsPrivate = keeps;
    if (keeps)
        return;
    m_private.clear();
    reload();
}

QString HistoryModel::textAt(int row) const {
    if (row < 0 || row >= count())
        return {};
    const ClipSummary &clip = m_clips.at(row);
    return clip.isPrivate ? m_private.text(clip.id) : m_store.text(clip.id);
}

bool HistoryModel::isPrivateAt(int row) const {
    return row >= 0 && row < count() && m_clips.at(row).isPrivate;
}

void HistoryModel::clear() {
    if (m_clips.isEmpty())
        return;
    m_clearedUntil = m_clips.constFirst().copiedAt;
    m_undoWindow.start();
    emit canUndoClearChanged();
    reload();
}

void HistoryModel::undoClear() {
    if (!canUndoClear())
        return;
    m_undoWindow.stop();
    m_clearedUntil = {};
    emit canUndoClearChanged();
    reload();
}

void HistoryModel::finishClear() {
    m_private.removeUntil(m_clearedUntil);
    // Kept hidden when the delete fails, so cleared copies never reappear on their own.
    if (!m_store.removeUntil(m_clearedUntil)) {
        setProblem(QT_TR_NOOP("The history could not be cleared."));
        return;
    }
    m_clearedUntil = {};
    emit canUndoClearChanged();
}

// A new copy has to come after these, or it would be out of order or hidden.
QDateTime HistoryModel::newestPrivateOrCleared() const {
    return std::max(m_private.newestCopy(), m_clearedUntil);
}

// ponytail: a full reset per copy; at most 500 short previews, so row-level
// updates only matter once the open list should animate single insertions.
void HistoryModel::reload() {
    const int before = count();
    beginResetModel();
    m_clips = m_store.recent(m_clearedUntil) + m_private.recent(m_clearedUntil);
    std::sort(m_clips.begin(), m_clips.end(),
              [](const ClipSummary &a, const ClipSummary &b) { return a.copiedAt > b.copiedAt; });
    endResetModel();
    if (before != count())
        emit countChanged();
}
