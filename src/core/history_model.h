#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

#include "history_store.h"

// The copies the bar shows. Clearing hides them at once but only deletes them
// after a short wait, so it can be undone.
class HistoryModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool canUndoClear READ canUndoClear NOTIFY canUndoClearChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)

public:
    enum Role { PreviewRole = Qt::UserRole + 1, CopiedAtRole };
    Q_ENUM(Role)

    explicit HistoryModel(HistoryStore &store, int undoWindowMs = 6000, QObject *parent = nullptr);
    ~HistoryModel() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_clips.size()); }
    bool canUndoClear() const { return m_clearedUntil.isValid(); }
    QString problem() const { return m_problem ? tr(m_problem) : QString(); }
    // `problem` is English text marked with QT_TRANSLATE_NOOP, or null for none.
    void setProblem(const char *problem);

    void add(const QString &text);
    QString textAt(int row) const;
    Q_INVOKABLE void clear();
    Q_INVOKABLE void undoClear();

signals:
    void countChanged();
    void canUndoClearChanged();
    void problemChanged();
    void added();

private:
    void reload();
    void finishClear();

    HistoryStore &m_store;
    QList<ClipSummary> m_clips;
    QDateTime m_clearedUntil;
    QTimer m_undoWindow;
    const char *m_problem = nullptr;
};
