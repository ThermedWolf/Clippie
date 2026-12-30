#include "copy_reader.h"

#include <QMimeData>
#include <algorithm>

namespace {

constexpr auto PlainText = "text/plain";
constexpr auto FileList = "text/uri-list";
// The marks and the start of a list of files are short.
constexpr qsizetype MaxMarkBytes = 64;
constexpr qsizetype MaxListBytes = 64 * 1024;
// A UTF-16 unit takes at most three bytes in UTF-8.
constexpr qsizetype MaxTextBytes = 3 * CopyReader::MaxTextLength;

bool isPrivate(CopySource &source) {
    const QStringList formats = source.formats();
    if (formats.contains(QLatin1StringView(CopyReader::ExcludedFormat)))
        return true;
    if (formats.contains(QLatin1StringView(CopyReader::PasswordHintFormat))
        && source.read(QLatin1StringView(CopyReader::PasswordHintFormat), MaxMarkBytes).data == "secret")
        return true;
    if (!formats.contains(QLatin1StringView(CopyReader::HistoryAllowedFormat)))
        return false;
    // A mark that cannot be read, because another program has the clipboard open,
    // counts as private too.
    const QByteArray allowed = source.read(QLatin1StringView(CopyReader::HistoryAllowedFormat), MaxMarkBytes).data;
    return allowed.count('\0') == allowed.size();
}

QString textFormat(const QStringList &formats) {
    for (const char *format : {"text/plain;charset=utf-8", "UTF8_STRING", PlainText})
        if (formats.contains(QLatin1StringView(format), Qt::CaseInsensitive))
            return formats.at(formats.indexOf(QLatin1StringView(format), 0, Qt::CaseInsensitive));
    return {};
}

std::optional<QString> textIn(CopySource &source) {
    const QString format = textFormat(source.formats());
    if (format.isEmpty())
        return std::nullopt;
    const CopySource::Piece piece = source.read(format, MaxTextBytes);
    if (piece.end != CopySource::Piece::Complete)
        return std::nullopt;
    const QString text = QString::fromUtf8(piece.data);
    return text.size() > CopyReader::MaxTextLength || text.trimmed().isEmpty() ? std::nullopt : std::optional(text);
}

// A file manager may add a picture of the file.
bool holdsFiles(CopySource &source) {
    return source.formats().contains(QLatin1StringView(FileList))
        && source.read(QLatin1StringView(FileList), MaxListBytes).data.contains("file:");
}

void findImage(CopySource &source, FoundCopy &copy) {
    if (!source.formats().contains(QLatin1StringView(CopyReader::ImageFormat)) || holdsFiles(source))
        return;
    const CopySource::Piece piece = source.read(QLatin1StringView(CopyReader::ImageFormat), ClipImage::MaxBytes);
    if (piece.end == CopySource::Piece::Failed)
        return;
    if (piece.end == CopySource::Piece::Complete)
        copy.image = ClipImage::check(piece.data);
    copy.refusedImage = !copy.image;
}

} // namespace

QStringList MimeDataSource::formats() {
    return m_data ? m_data->formats() : QStringList();
}

CopySource::Piece MimeDataSource::read(const QString &format, qsizetype limit) {
    if (!m_data)
        return {};
    const QByteArray data = m_data->data(format);
    return data.size() > limit ? Piece{{}, Piece::TooLarge} : Piece{data, Piece::Complete};
}

FoundCopy CopyReader::read(CopySource &source, const Wants &wants) {
    FoundCopy copy;
    const QStringList formats = source.formats();
    copy.isEmpty = formats.isEmpty();
    copy.isOurs = formats.contains(QLatin1StringView(OursFormat));
    if (copy.isEmpty || copy.isOurs)
        return copy;
    copy.isPrivate = isPrivate(source);
    if (copy.isPrivate && !wants.privateText)
        return copy;
    copy.text = textIn(source);
    // Again: a clipboard that was busy may hide the mark at first.
    copy.isPrivate = copy.isPrivate || isPrivate(source);
    if (copy.isPrivate && !wants.privateText)
        copy.text.reset();
    if (!copy.text && !copy.isPrivate && wants.image)
        findImage(source, copy);
    return copy;
}
