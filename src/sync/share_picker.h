#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>
#include <optional>

#include "clip_files.h"

class DeviceSync;
class HistoryModel;

// Sends one copy to the friend's device the user picks. It keeps the copy itself, since a
// new one can move the others along while the user still chooses.
class SharePicker : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    // The digit of the copy, and what the history shows of it, by the names of its roles.
    Q_PROPERTY(int number READ number NOTIFY copyChanged)
    Q_PROPERTY(QVariantMap copy READ copy NOTIFY copyChanged)
    // Whether it can go to a device that is away, once that is back.
    Q_PROPERTY(bool canWait READ canWait NOTIFY copyChanged)
    // The lines in DeviceSync::friends the user is on and has sent it to, which is -1 before that.
    Q_PROPERTY(int selected READ selected NOTIFY selectedChanged)
    Q_PROPERTY(int sentTo READ sentTo NOTIFY sentToChanged)

public:
    // How long the answer stays on the screen.
    static constexpr int AnswerMs = 1000;

    SharePicker(const HistoryModel &history, DeviceSync &devices, int answerMs = AnswerMs, QObject *parent = nullptr);

    int number() const { return m_number; }
    QVariantMap copy() const { return m_shown; }
    bool canWait() const { return !m_isPrivate && !m_files; }
    int selected() const { return m_selected; }
    int sentTo() const { return m_sentTo; }
    // False when there is no such copy, or nobody to share it with.
    bool start(int index);
    // Forgets the copy.
    Q_INVOKABLE void stop();
    Q_INVOKABLE void move(int distance);
    // Does nothing for a device that cannot get it now.
    Q_INVOKABLE void sendTo(int line);
    Q_INVOKABLE void sendToSelected() { sendTo(m_selected); }

signals:
    void copyChanged();
    void selectedChanged();
    void sentToChanged();
    // The user has seen where it went.
    void finished();

private:
    void select(int line);
    void setSentTo(int line);

    const HistoryModel &m_history;
    DeviceSync &m_devices;
    int m_number = 0;
    QVariantMap m_shown;
    QString m_text;
    bool m_isPrivate = false;
    QByteArray m_image;
    std::optional<ClipFiles> m_files;
    int m_selected = 0;
    int m_sentTo = -1;
    QTimer m_answer;
};
