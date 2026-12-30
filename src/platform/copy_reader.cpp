#include "copy_reader.h"

#include <QMimeData>
#include <algorithm>

#include "local_files.h"

namespace {

constexpr auto PlainText = "text/plain";
constexpr auto FileList = "text/uri-list";
// The marks are short.
constexpr qsizetype MaxMarkBytes = 64;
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
        && source.read(QLatin1StringView(FileList), ClipFiles::MaxListBytes).data.contains("file:");
}

bool isCut(CopySource &source) {
    const QStringList formats = source.formats();
    if (formats.contains(QLatin1StringView(CopyReader::KdeCutFormat))
        && source.read(QLatin1StringView(CopyReader::KdeCutFormat), MaxMarkBytes).data.startsWith('1'))
        return true;
    return formats.contains(QLatin1StringView(CopyReader::GnomeFilesFormat))
        && source.read(QLatin1StringView(CopyReader::GnomeFilesFormat), ClipFiles::MaxListBytes + MaxMarkBytes).data.startsWith("cut");
}

std::optional<ClipFiles> filesIn(CopySource &source) {
    if (!source.formats().contains(QLatin1StringView(FileList)))
        return std::nullopt;
    const CopySource::Piece piece = source.read(QLatin1StringView(FileList), ClipFiles::MaxListBytes);
    return piece.end == CopySource::Piece::Complete ? ClipFiles::fromUriList(piece.data) : std::nullopt;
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

void FoundCopy::measure() {
    if (files)
        files->size = LocalFiles::look(files->paths).size;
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
    if (wants.files && !copy.isPrivate)
        copy.files = filesIn(source);
    if (copy.files && isCut(source))
        return {};
    if (!copy.files)
        copy.text = textIn(source);
    // Again: a clipboard that was busy may hide the mark at first.
    copy.isPrivate = copy.isPrivate || isPrivate(source);
    if (copy.isPrivate)
        copy.files.reset();
    if (copy.isPrivate && !wants.privateText)
        copy.text.reset();
    if (!copy.files && !copy.text && !copy.isPrivate && wants.image)
        findImage(source, copy);
    return copy;
}
