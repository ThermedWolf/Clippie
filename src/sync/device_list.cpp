#include "device_list.h"

#include <algorithm>

int DeviceList::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : count();
}

QVariant DeviceList::data(const QModelIndex &index, int role) const {
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const DeviceEntry &device = m_devices.at(index.row());
    switch (role) {
    case DeviceIdRole:
        return device.id;
    case Qt::DisplayRole:
    case NameRole:
        return device.name;
    case StatusRole:
        return device.status;
    case SyncRole:
        return device.sync;
    case SharesPrivateRole:
        return device.sharesPrivate;
    case KindRole:
        return device.kind;
    case BarSideRole:
        return device.barSide;
    case AccentRole:
        return device.accent;
    default:
        return {};
    }
}

QHash<int, QByteArray> DeviceList::roleNames() const {
    return {{DeviceIdRole, "deviceId"}, {NameRole, "name"}, {StatusRole, "status"}, {SyncRole, "sync"},
            {SharesPrivateRole, "sharesPrivate"}, {KindRole, "kind"}, {BarSideRole, "barSide"}, {AccentRole, "accent"}};
}

void DeviceList::setDevices(const QList<DeviceEntry> &devices) {
    const bool sameLines = std::equal(devices.begin(), devices.end(), m_devices.begin(), m_devices.end(),
                                      [](const DeviceEntry &a, const DeviceEntry &b) { return a.id == b.id; });
    if (sameLines) {
        m_devices = devices;
        if (!m_devices.isEmpty())
            emit dataChanged(index(0), index(count() - 1));
        return;
    }
    beginResetModel();
    m_devices = devices;
    endResetModel();
    emit countChanged();
}
