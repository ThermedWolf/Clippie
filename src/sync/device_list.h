#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QtQmlIntegration/qqmlintegration.h>

#include "device_kind.h"

// One line in the settings: one of the user's devices, or one nearby.
struct DeviceEntry {
    QString id;
    QString name;
    int status = 0; // A DeviceList::Status.
    bool sync = false;
    bool sharesPrivate = false;
    DeviceKind::Kind kind = DeviceKind::Unknown;
    Qt::Edge barSide = Qt::TopEdge;
    QString accent; // "#RRGGBB", or empty when it did not tell.
};

// Updates lines in place, so a switch in the settings keeps its focus.
class DeviceList : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by DeviceSync")
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role { DeviceIdRole = Qt::UserRole + 1, NameRole, StatusRole, SyncRole, SharesPrivateRole, KindRole, BarSideRole, AccentRole };
    // A device that is gone only shows where a list keeps its lines: in SharePicker.
    enum Status { NotConnected, Connected, TurnedOffThere, Gone };
    Q_ENUM(Status)

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return int(m_devices.size()); }
    const QList<DeviceEntry> &devices() const { return m_devices; }
    void setDevices(const QList<DeviceEntry> &devices);

signals:
    void countChanged();

private:
    QList<DeviceEntry> m_devices;
};
