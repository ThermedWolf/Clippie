#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QMap>
#include <QObject>
#include <QStringList>
#include <QTcpServer>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>
#include <optional>

#include "device_finder.h"
#include "device_identity.h"
#include "device_list.h"
#include "large_copy_sender.h"
#include "received_files.h"

class LargeCopyReceiver;
class PeerConnection;
struct ClipImage;

// Shares copies between the user's own devices, directly and encrypted. A device
// becomes the user's own once it is accepted there and confirmed here: each side
// has to see that the codes match, or a stranger could pose as the other. After
// that they find each other by themselves.
//
// A friend's device is added the same way, but gets only the copies the user sends to it,
// one by one, and gives only those.
class DeviceSync : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created in main.cpp")
    Q_PROPERTY(DeviceList *yours READ yours CONSTANT)
    Q_PROPERTY(DeviceList *friends READ friends CONSTANT)
    Q_PROPERTY(DeviceList *nearby READ nearby CONSTANT)
    Q_PROPERTY(bool searching READ searching NOTIFY searchingChanged)
    // Another device that wants to become the user's; empty when there is none.
    Q_PROPERTY(QString requestName READ requestName NOTIFY pairingChanged)
    // Whether that one, or the device this one asked, is to be a friend's.
    Q_PROPERTY(bool pairingFriend READ pairingFriend NOTIFY pairingChanged)
    // The nearby device this one asked, and is waiting for.
    Q_PROPERTY(QString askedId READ askedId NOTIFY pairingChanged)
    // The asked device accepted; the user still has to compare the codes here.
    Q_PROPERTY(bool confirming READ confirming NOTIFY pairingChanged)
    // Shown on both devices; empty until it is known.
    Q_PROPERTY(QString pairingCode READ pairingCode NOTIFY pairingChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)

public:
    // Copies made while a device is away that it still gets later.
    static constexpr int MostWaitingCopies = 9;

    struct Options {
        QString folder; // Holds the identity and the user's devices.
        QString name;   // How this device is called on the others.
        quint16 port = DeviceFinder::DefaultPort;
        bool findDevices = true; // Tests connect devices themselves.
        DeviceKind::Kind kind = DeviceKind::Unknown;
    };
    explicit DeviceSync(const Options &options, QObject *parent = nullptr);
    ~DeviceSync() override;

    DeviceList *yours() { return &m_yours; }
    DeviceList *friends() { return &m_friends; }
    DeviceList *nearby() { return &m_nearbyList; }
    bool searching() const { return m_searching.isActive(); }
    QString requestName() const;
    bool pairingFriend() const { return m_pairing.isFriend; }
    QString askedId() const;
    bool confirming() const { return m_pairing.asking && m_pairing.agreedThere; }
    QString pairingCode() const { return m_pairing.code; }
    QString problem() const;

    // Whether devices that are not the user's can see this one. Without that and
    // without own devices, nothing touches the network.
    void setDiscoverable(bool discoverable);
    // Where this device has its bar, for its picture on the others.
    void setBarSide(Qt::Edge side);
    // The color of its lit bar, as "#RRGGBB", for the same picture.
    void setAccent(const QString &color);
    // Sends a copy to every device that syncs, now or once it is back.
    void share(const QString &text);
    // The same for an image, to the devices that know those.
    void shareImage(const QByteArray &png);
    // Files only go to devices that are there now.
    void shareFiles(const ClipFiles &files);
    // After the user turned that off.
    void forgetFiles();
    // The user copied something here, so nothing older may replace it, here or elsewhere:
    // what is still arriving, and what still waits to be sent.
    void copiedHere();
    // While it takes none, images and files are not even sent.
    void setTakesCopies(bool takes) { m_takesCopies = takes; }
    // After clearing the history: files from other devices that arrived until then.
    void removeReceivedFiles(const QDateTime &until) { m_receivedFiles.removeUntil(until); }
    // Offers a password to the devices that may have it. It is only sent to those
    // that answer at once: to a device that fell asleep, it would arrive much later.
    void sharePrivate(const QString &text);
    // After the user turned that off.
    void forgetPrivateCopy();
    // After clearing the history: those copies must not turn up elsewhere.
    void forgetWaitingCopies();

    // One copy for one friend's device. A text or an image waits for one that is away.
    void sendTo(const QString &id, const QString &text);
    void sendImageTo(const QString &id, const QByteArray &png);
    // Only while it is connected.
    void sendFilesTo(const QString &id, const ClipFiles &files);
    void sendPrivateTo(const QString &id, const QString &text);

    Q_INVOKABLE void search();
    Q_INVOKABLE void add(const QString &id) { ask(id, false); }
    Q_INVOKABLE void addFriend(const QString &id) { ask(id, true); }
    Q_INVOKABLE void confirmAdding();
    Q_INVOKABLE void cancelAdding();
    Q_INVOKABLE void acceptRequest();
    Q_INVOKABLE void declineRequest();
    Q_INVOKABLE void setSync(const QString &id, bool sync);
    Q_INVOKABLE void setSharesPrivate(const QString &id, bool shares);
    Q_INVOKABLE void remove(const QString &id);

    QString id() const { return m_identity.id(); }
    quint16 port() const { return m_server.serverPort(); }
    void deviceFound(const FoundDevice &device);

signals:
    void searchingChanged();
    void pairingChanged();
    void problemChanged();
    // `late` copies were made while this device was away. `kind`,
    // `barSide` and `accent` are those of the sender. `friendName` is empty when that is
    // one of the user's own devices.
    void copyReceived(const QString &text, bool late, DeviceKind::Kind kind, Qt::Edge barSide, const QString &accent,
                      const QString &friendName);
    // Checked, and safe to show.
    void imageReceived(const ClipImage &image, bool late, bool fromFriend);
    void filesReceived(const ClipFiles &files, bool late, bool fromFriend);
    // One of those two that is not late, or comes from a friend.
    void largeCopyArrived(DeviceKind::Kind kind, Qt::Edge barSide, const QString &accent, const QString &friendName);
    void filesNotSent(LargeCopySender::Problem problem);
    // Something the user sent to a friend's device, and that will not go again.
    void friendMissedCopy(LargeCopySender::Problem problem);
    // Never to be saved.
    void privateCopyReceived(const QString &text, DeviceKind::Kind kind, Qt::Edge barSide, const QString &accent,
                             const QString &friendName);

private:
    struct Device {
        QString name;
        DeviceKind::Kind kind = DeviceKind::Unknown;
        Qt::Edge barSide = Qt::TopEdge;
        QString accent;
        bool isFriend = false;
        bool sync = true;
        bool syncThere = true;
        // The password it was told to send, and when.
        std::optional<qint64> wantedSequence;
        qint64 wantedAt = 0;
        bool sharesPrivate = true; // Only counts when the user shares private copies at all.
        QHostAddress address;
        quint16 port = 0;
        PeerConnection *connection = nullptr;
        PeerConnection *attempt = nullptr;
        QStringList waiting;
        QMap<qint64, QString> unconfirmed;
        // Which large copies it knows: "image" and "files".
        QStringList takes;
        // Over this connection.
        bool toldWhatItTakes = false;
        bool toldSync = false; // The last thing it tells before it counts as connected.
        LargeCopySender *sender = nullptr;
        LargeCopyReceiver *receiver = nullptr;
        QTimer *confirmLimit = nullptr;
        QTimer *retry = nullptr;
        int retries = 0;

        bool syncs() const { return !isFriend && sync && syncThere; }
        QString friendName() const { return isFriend ? name : QString(); }
    };
    struct PrivateOffer {
        QString text;
        qint64 sequence = 0;
        qint64 offeredAt = 0;
    };
    struct Pairing {
        PeerConnection *connection = nullptr;
        QString id;
        QString name;
        QByteArray number;
        QByteArray commitment; // Of the asking device's number.
        bool isFriend = false;
        QString code;
        bool asking = false;
        bool committed = false;
        bool agreedHere = false;
        bool agreedThere = false;
    };
    class Server : public QTcpServer {
    public:
        explicit Server(DeviceSync &owner) : m_owner(owner) {}

    protected:
        void incomingConnection(qintptr descriptor) override { m_owner.takeConnection(descriptor); }

    private:
        DeviceSync &m_owner;
    };

    void updateNetwork();
    void takeConnection(qintptr descriptor);
    PeerConnection *newConnection();
    void greet(PeerConnection *connection);
    bool mayKnowOurName(const PeerConnection *connection) const;
    void handle(PeerConnection *connection, const QCborMap &message);
    void handleHello(PeerConnection *connection, const QCborMap &message);
    void handlePairing(PeerConnection *connection, const QCborMap &message);
    void handleFromDevice(const QString &id, const QCborMap &message);
    void connectionClosed(PeerConnection *connection);

    void connectDevice(const QString &id);
    static void dropStuckAttempt(Device &device, const FoundDevice &found);
    void adopt(const QString &id, PeerConnection *connection);
    bool keepsNew(const PeerConnection &current, const PeerConnection &other) const;
    void sendWaiting(Device &device);
    static void forgetCopies(Device &device);
    static bool mayHavePrivate(const Device &device);
    static QString offerFor(const QString &id, const Device &device) { return device.isFriend ? id : QString(); }
    void offerPrivate(const QString &text, const QString &friendId);
    void sendOrKeep(const QString &id, Device &device, const QString &text);
    Device *friendsDevice(const QString &id);
    void sendCopy(Device &device, const QString &text, bool late);
    static void watchAnswers(const Device &device);
    void addLargeCopies(const QString &id, Device &device);
    void addPairedDevice();
    void forgetDevice(const QString &id);
    Device &createDevice(const QString &id, const QString &name);

    void ask(const QString &id, bool isFriend);
    void finishPairing();
    void endPairing(const char *problem = nullptr);
    void setProblem(const char *problem, const QString &name = {});
    void loadDevices();
    void sendToConnected(const QCborMap &message);
    void saveDevices() const;
    void updateLists();

    Options m_options;
    DeviceIdentity m_identity;
    DeviceFinder m_finder;
    ReceivedFiles m_receivedFiles;
    bool m_takesCopies = true;
    Server m_server{*this};
    bool m_discoverable = false;
    Qt::Edge m_barSide = Qt::TopEdge;
    QString m_accent;
    QMap<QString, Device> m_devices;
    QMap<QString, FoundDevice> m_nearby;
    QList<PeerConnection *> m_strangers;
    Pairing m_pairing;
    QTimer m_pairingLimit;
    QElapsedTimer m_lastRefusal;
    QTimer m_searching;
    qint64 m_lastCopy = 0;
    // The passwords on offer, by the friend's device it is for. The one for the user's own
    // devices has an empty id.
    QHash<QString, PrivateOffer> m_privateOffers;
    DeviceList m_yours;
    DeviceList m_friends;
    DeviceList m_nearbyList;
    // Kept in English and translated when shown, so it follows a language switch.
    const char *m_problem = nullptr;
    QString m_problemName;
};
