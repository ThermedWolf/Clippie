#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

#include "history_store.h"
#include "private_copies.h"

// The copies the bar shows: the saved ones and the private ones, which are never
// written to disk. Clearing hides them at once but only deletes them
// after a short wait, so it can be undone.
class HistoryModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool canUndoClear READ canUndoClear NOTIFY canUndoClearChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)

public:
    enum Role { PreviewRole = Qt::UserRole + 1, CopiedAtRole, IsPrivateRole, PrivateLengthRole, ImageRole, ImageSizeRole, FileCountRole, FileSizeRole };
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

    void add(const QString &text, CopyOrigin origin = CopyOrigin::Own);
    void addImage(const ClipImage &image, CopyOrigin origin = CopyOrigin::Own);
    void addFiles(const ClipFiles &files, CopyOrigin origin = CopyOrigin::Own);
    // Does nothing while private copies are not kept.
    void addPrivate(const QString &text);
    // Turning it off forgets the ones there are.
    void setKeepsPrivate(bool keeps);
    // Empty for an image and for files.
    QString textAt(int row) const;
    bool isPrivateAt(int row) const;
    // The PNG of an image, and empty for any other copy.
    QByteArray imageAt(int row) const;
    // Nothing for any other copy.
    std::optional<ClipFiles> filesAt(int row) const;
    void moveToFront(int row);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void undoClear();
    // Before Clippie ends: there is no time left to undo it.
    void finishClearNow();

signals:
    void countChanged();
    void canUndoClearChanged();
    void problemChanged();
    void added();
    // Everything copied until then is gone for good.
    void cleared(const QDateTime &until);

private:
    void reload();
    void finishAdding(bool saved);
    void finishClear();
    QDateTime newestPrivateOrCleared() const;

    HistoryStore &m_store;
    PrivateCopies m_private;
    bool m_keepsPrivate = true;
    QList<ClipSummary> m_clips;
    QDateTime m_clearedUntil;
    QTimer m_undoWindow;
    const char *m_problem = nullptr;
};
