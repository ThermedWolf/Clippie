#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <memory>

// A file on its way to another device, by its name alone.
struct AnnouncedFile {
    QString name;
    qint64 size = 0;
};

// Reads copied files one part at a time, to send them. A disk may not answer for minutes,
// so that happens on threads that nobody waits for.
class FilesReader : public QObject {
    Q_OBJECT

public:
    // Of one copy.
    static constexpr qint64 MaxBytes = 100 * 1024 * 1024;
    static constexpr int MostFiles = 500;

    enum Problem { NotAllowed, Unreadable };
    Q_ENUM(Problem)

    explicit FilesReader(const QStringList &paths, QObject *parent = nullptr);
    ~FilesReader() override;

    // Looks at the files; opened() or failed() follows.
    void open();
    // The next bytes of all files in a row; read() or failed() follows. One at a time.
    void readNext(qsizetype most);

signals:
    void opened(const QList<AnnouncedFile> &files);
    void read(const QByteArray &data);
    void failed(FilesReader::Problem problem);

private:
    struct State;
    template <typename Work> void start(Work work);

    std::shared_ptr<State> m_state;
    QTimer m_limit;
};
