#include "history_model.h"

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
    default:
        return {};
    }
}

QHash<int, QByteArray> HistoryModel::roleNames() const {
    return {{PreviewRole, "preview"}, {CopiedAtRole, "copiedAt"}};
}

void HistoryModel::setProblem(const char *problem) {
    if (m_problem == problem)
        return;
    m_problem = problem;
    emit problemChanged();
}

void HistoryModel::add(const QString &text) {
    const bool saved = m_store.add(text);
    setProblem(saved ? nullptr : QT_TR_NOOP("Your last copy could not be saved."));
    if (!saved)
        return;
    reload();
    emit added();
}

QString HistoryModel::textAt(int row) const {
    return row >= 0 && row < count() ? m_store.text(m_clips.at(row).id) : QString();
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
    // Kept hidden when the delete fails, so cleared copies never reappear on their own.
    if (!m_store.removeUntil(m_clearedUntil)) {
        setProblem(QT_TR_NOOP("The history could not be cleared."));
        return;
    }
    m_clearedUntil = {};
    emit canUndoClearChanged();
}

// ponytail: a full reset per copy; at most 500 short previews, so row-level
// updates only matter once the open list should animate single insertions.
void HistoryModel::reload() {
    const int before = count();
    beginResetModel();
    m_clips = m_store.recent(m_clearedUntil);
    endResetModel();
    if (before != count())
        emit countChanged();
}
