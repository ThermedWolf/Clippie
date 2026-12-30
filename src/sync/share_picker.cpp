#include "share_picker.h"

#include <algorithm>

#include "device_sync.h"
#include "history_model.h"

SharePicker::SharePicker(const HistoryModel &history, DeviceSync &devices, int answerMs, QObject *parent)
    : QObject(parent), m_history(history), m_devices(devices) {
    m_answer.setSingleShot(true);
    m_answer.setInterval(answerMs);
    connect(&m_answer, &QTimer::timeout, this, &SharePicker::finished);
    connect(m_devices.friends(), &DeviceList::countChanged, this, [this] { select(m_selected); });
}

bool SharePicker::start(int index) {
    if (index < 0 || index >= m_history.count() || m_devices.friends()->count() == 0)
        return false;
    stop();
    const auto roles = m_history.roleNames();
    for (auto role = roles.cbegin(); role != roles.cend(); ++role)
        m_shown.insert(QString::fromLatin1(role.value()), m_history.data(m_history.index(index), role.key()));
    m_number = index + 1;
    m_text = m_history.textAt(index);
    m_isPrivate = m_history.isPrivateAt(index);
    m_image = m_history.imageAt(index);
    m_files = m_history.filesAt(index);
    emit copyChanged();
    select(0);
    return true;
}

void SharePicker::stop() {
    m_answer.stop();
    setSentTo(-1);
    m_shown.clear();
    m_text.clear();
    m_image.clear();
    m_files.reset();
    m_isPrivate = false;
    m_number = 0;
    emit copyChanged();
}

void SharePicker::move(int distance) {
    if (m_sentTo < 0)
        select(m_selected + distance);
}

void SharePicker::sendTo(int line) {
    const DeviceList &friends = *m_devices.friends();
    if (m_number == 0 || m_sentTo >= 0 || line < 0 || line >= friends.count())
        return;
    select(line);
    const QModelIndex device = friends.index(line);
    if (!canWait() && friends.data(device, DeviceList::StatusRole).toInt() != DeviceList::Connected)
        return;
    const QString id = friends.data(device, DeviceList::DeviceIdRole).toString();
    if (m_files)
        m_devices.sendFilesTo(id, *m_files);
    else if (!m_image.isEmpty())
        m_devices.sendImageTo(id, m_image);
    else if (m_isPrivate)
        m_devices.sendPrivateTo(id, m_text);
    else
        m_devices.sendTo(id, m_text);
    setSentTo(line);
    m_answer.start();
}

void SharePicker::select(int line) {
    const int bounded = std::clamp(line, 0, std::max(0, m_devices.friends()->count() - 1));
    if (m_selected == bounded)
        return;
    m_selected = bounded;
    emit selectedChanged();
}

void SharePicker::setSentTo(int line) {
    if (m_sentTo == line)
        return;
    m_sentTo = line;
    emit sentToChanged();
}
