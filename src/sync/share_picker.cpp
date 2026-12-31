#include "share_picker.h"

#include <algorithm>

#include "device_sync.h"
#include "history_model.h"

SharePicker::SharePicker(const HistoryModel &history, DeviceSync &devices, int answerMs, QObject *parent)
    : QObject(parent), m_history(history), m_devices(devices) {
    m_answer.setSingleShot(true);
    m_answer.setInterval(answerMs);
    connect(&m_answer, &QTimer::timeout, this, &SharePicker::finished);
    connect(m_devices.friends(), &DeviceList::dataChanged, this, &SharePicker::updateLines);
    connect(m_devices.friends(), &DeviceList::modelReset, this, &SharePicker::updateLines);
}

bool SharePicker::start(int index) {
    if (index < 0 || index >= m_history.count() || m_devices.friends()->count() == 0)
        return false;
    stop();
    m_lines.setDevices(m_devices.friends()->devices());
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

// One that was removed stays where it was, and one that was added comes last.
void SharePicker::updateLines() {
    if (m_number == 0)
        return;
    QList<DeviceEntry> friends = m_devices.friends()->devices();
    QList<DeviceEntry> lines = m_lines.devices();
    for (DeviceEntry &line : lines) {
        const auto now = std::find_if(friends.begin(), friends.end(), [&](const DeviceEntry &device) { return device.id == line.id; });
        if (now == friends.end()) {
            line.status = DeviceList::Gone;
        } else {
            line = *now;
            friends.erase(now);
        }
    }
    m_lines.setDevices(lines + friends);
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
    if (m_number == 0 || m_sentTo >= 0 || line < 0 || line >= m_lines.count())
        return;
    select(line);
    const DeviceEntry &device = m_lines.devices().at(line);
    if (device.status == DeviceList::Gone || (!canWait() && device.status != DeviceList::Connected))
        return;
    const QString id = device.id;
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
    const int bounded = std::clamp(line, 0, std::max(0, m_lines.count() - 1));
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
