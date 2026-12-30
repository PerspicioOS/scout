// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// Leitura de documentos para o trecho de "@conteudo". Textos são lidos aos pedaços; DOCX, ODT e parecidos são um ZIP com
// XML, descompactado aos pedaços; PDF passa pelo pdftotext do Poppler, se instalado, com limites de tempo e de memória.
#include "content/linefinder.h"

#include <KArchiveDirectory>
#include <KArchiveFile>
#include <KZip>

#include <QElapsedTimer>
#include <QFile>
#include <QMimeDatabase>
#include <QObject>
#include <QProcess>
#include <QStandardPaths>

#include <algorithm>
#include <memory>

#include <fcntl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

constexpr qint64 Piece = 32 * 1024;

struct Budget {
    qint64 bytes;
    QElapsedTimer clock;
    int milliseconds;
    const std::atomic_bool &cancelled;
    bool spent() const { return cancelled || bytes <= 0 || clock.hasExpired(milliseconds); }
};

// Tira as marcas do XML à medida que ele chega. Só o texto e os fins de parágrafo passam; entidades externas não existem
// aqui, porque nada é interpretado.
class XmlText
{
public:
    explicit XmlText(LineFinder &finder) : m_finder(finder) {}

    bool feed(const char *data, qsizetype size)
    {
        m_out.clear();
        for (const char *c = data; c < data + size; ++c) {
            if (m_state == Tag) {
                // Um ">" entre aspas é parte de um atributo
                if (m_quote)
                    m_quote = *c == m_quote ? '\0' : m_quote;
                else if (*c == '"' || *c == '\'')
                    m_quote = *c;
                else if (*c == '>')
                    endTag();
                else if (m_name.size() < 32)
                    m_name += *c;
            } else if (m_state == Entity) {
                if (*c == ';' || m_name.size() > 10)
                    endEntity();
                else
                    m_name += *c;
            } else if (*c == '<' || *c == '&') {
                m_state = *c == '<' ? Tag : Entity;
                m_name.clear();
            } else {
                m_out += *c == '\n' ? ' ' : *c;
            }
        }
        return m_finder.feed(m_out.constData(), m_out.size());
    }

private:
    void endTag()
    {
        m_state = Text;
        const bool closes = m_name.startsWith('/');
        QByteArray name = closes ? m_name.sliced(1) : m_name;
        const auto end = std::find_if(name.cbegin(), name.cend(), [](char c) { return c == ' ' || c == '/' || c == '\t' || c == '\n'; });
        name.truncate(end - name.cbegin());
        const QByteArray local = name.sliced(name.indexOf(':') + 1);
        // Parágrafos (w:p, a:p, text:p, text:h), quebras e células de planilha
        if ((closes && (local == "p" || local == "h" || local == "si" || local == "is")) || local == "br" || local == "line-break")
            m_out += '\n';
        else if (local == "tab" || local == "s")
            m_out += ' ';
    }
    void endEntity()
    {
        m_state = Text;
        if (m_name == "amp") m_out += '&';
        else if (m_name == "lt") m_out += '<';
        else if (m_name == "gt") m_out += '>';
        else if (m_name == "quot") m_out += '"';
        else if (m_name == "apos") m_out += '\'';
        else if (m_name.startsWith('#')) {
            bool ok = false;
            const bool hex = m_name.startsWith("#x");
            const char32_t code = m_name.sliced(hex ? 2 : 1).toUInt(&ok, hex ? 16 : 10);
            if (ok && code > 31 && code <= 0x10ffff)
                m_out += QString::fromUcs4(&code, 1).toUtf8();
        }
    }

    enum { Text, Tag, Entity } m_state = Text;
    char m_quote = 0;
    LineFinder &m_finder;
    QByteArray m_name;
    QByteArray m_out;
};

template<typename Sink> bool pump(QIODevice &device, Sink &sink, Budget &budget)
{
    char piece[Piece];
    while (!budget.spent()) {
        const qint64 length = device.read(piece, qMin(Piece, budget.bytes));
        if (length <= 0)
            return true;
        budget.bytes -= length;
        if (!sink.feed(piece, length))
            return false;
    }
    return false;
}

// Um arquivo comum: um cano ou dispositivo no lugar dele prenderia a leitura
bool openRegular(const QString &path, QFile &file, qint64 *size)
{
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    struct stat info {};
    if (fd < 0)
        return false;
    if (::fstat(fd, &info) != 0 || !S_ISREG(info.st_mode)) {
        ::close(fd);
        return false;
    }
    *size = info.st_size;
    return file.open(fd, QIODevice::ReadOnly | QIODevice::Unbuffered, QFileDevice::AutoCloseHandle);
}

// Onde está o texto dentro do ZIP, na ordem de leitura
QStringList parts(const KArchiveDirectory *root, const QString &type)
{
    if (type.contains("opendocument"_L1))
        return {u"content.xml"_s};
    if (type.contains("wordprocessingml"_L1))
        return {u"word/document.xml"_s, u"word/footnotes.xml"_s};
    if (type.contains("spreadsheetml"_L1))
        return {u"xl/sharedStrings.xml"_s};
    QStringList slides;
    if (type.contains("presentationml"_L1)) {
        const KArchiveEntry *entry = root->entry(u"ppt/slides"_s);
        if (entry && entry->isDirectory()) {
            const QStringList names = static_cast<const KArchiveDirectory *>(entry)->entries();
            for (const QString &name : names) {
                if (name.startsWith("slide"_L1) && name.endsWith(".xml"_L1))
                    slides.append(name);
            }
            const auto number = [](const QString &name) { return name.sliced(5, name.size() - 9).toInt(); };
            std::sort(slides.begin(), slides.end(), [&number](const QString &a, const QString &b) { return number(a) < number(b); });
            for (QString &name : slides)
                name.prepend("ppt/slides/"_L1);
        }
    }
    return slides;
}

} // namespace

class ContentReader : public QObject, public ExcerptReader
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID ScoutExcerptReader_iid)
    Q_INTERFACES(ExcerptReader)

public:
    Excerpt find(const QString &path, const QStringList &words, const Limits &limits, const std::atomic_bool &cancelled) override
    {
        const QMimeType mime = QMimeDatabase().mimeTypeForFile(path.sliced(path.lastIndexOf(u'/') + 1), QMimeDatabase::MatchExtension);
        Budget budget{limits.bytes, {}, limits.milliseconds, cancelled};
        budget.clock.start();
        if (mime.name() == "application/pdf"_L1)
            return pdf(path, words, budget);
        if (mime.name().startsWith("application/vnd.oasis.opendocument."_L1) || mime.name().startsWith("application/vnd.openxmlformats-officedocument."_L1))
            return office(path, mime.name(), words, budget, limits.archive);
        if (mime.inherits(u"text/plain"_s))
            return plain(path, words, budget);
        return {};
    }

private:
    static Excerpt plain(const QString &path, const QStringList &words, Budget &budget)
    {
        QFile file;
        qint64 size = 0;
        if (!openRegular(path, file, &size))
            return {};
        // Um zero no começo é de um arquivo binário com nome de texto
        char start[1024];
        const qint64 length = file.read(start, sizeof start);
        if (length < 0 || std::find(start, start + length, '\0') != start + length)
            return {};
        LineFinder finder(words);
        budget.bytes -= length;
        if (finder.feed(start, length) && pump(file, finder, budget))
            finder.finish();
        return finder.result(false);
    }

    static Excerpt office(const QString &path, const QString &type, const QStringList &words, Budget &budget, qint64 largest)
    {
        QFile file;
        qint64 size = 0;
        if (!openRegular(path, file, &size) || size > largest)
            return {};
        KZip zip(&file);
        if (!zip.open(QIODevice::ReadOnly) || !zip.directory())
            return {};
        LineFinder finder(words);
        bool any = false;
        const QStringList names = parts(zip.directory(), type);
        for (const QString &name : names) {
            const KArchiveEntry *entry = zip.directory()->entry(name);
            if (!entry || !entry->isFile() || budget.spent())
                continue;
            const std::unique_ptr<QIODevice> device(static_cast<const KArchiveFile *>(entry)->createDevice());
            if (!device || (!device->isOpen() && !device->open(QIODevice::ReadOnly)))
                continue;
            any = true;
            XmlText text(finder);
            if (!pump(*device, text, budget))
                break;
            finder.finish();
        }
        Excerpt excerpt = any ? finder.result(false) : Excerpt();
        excerpt.line = 0;    // parágrafos não são linhas que se possa abrir
        return excerpt;
    }

    static Excerpt pdf(const QString &path, const QStringList &words, Budget &budget)
    {
        const QString program = QStandardPaths::findExecutable(u"pdftotext"_s);
        if (program.isEmpty())
            return {};
        QProcess process;
        process.setStandardInputFile(QProcess::nullDevice());
        process.setStandardErrorFile(QProcess::nullDevice());
        // Um PDF defeituoso ou feito para gastar recursos não passa daqui, nem escreve em disco
        process.setChildProcessModifier([] {
            const rlimit memory{512u << 20, 512u << 20}, processor{4, 4}, writing{0, 0};
            ::setrlimit(RLIMIT_AS, &memory);
            ::setrlimit(RLIMIT_CPU, &processor);
            ::setrlimit(RLIMIT_CORE, &writing);
            ::setrlimit(RLIMIT_FSIZE, &writing);
        });
        process.start(program, {u"-q"_s, u"-enc"_s, u"UTF-8"_s, path, u"-"_s}, QIODevice::ReadOnly);
        LineFinder finder(words);
        bool searching = process.waitForStarted(500);
        bool any = false;
        while (searching && !budget.spent()) {
            if (process.bytesAvailable() == 0 && !process.waitForReadyRead(50)) {
                if (process.state() == QProcess::NotRunning)
                    break;
                continue;
            }
            const QByteArray data = process.read(Piece);
            budget.bytes -= data.size();
            any = any || !data.isEmpty();
            // O pdftotext separa as páginas com \f
            qsizetype from = 0;
            while (searching && from <= data.size()) {
                const qsizetype end = data.indexOf('\f', from);
                searching = finder.feed(data.constData() + from, (end < 0 ? data.size() : end) - from);
                if (end < 0)
                    break;
                finder.finish();
                ++finder.page;
                from = end + 1;
            }
        }
        if (process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(500);
        }
        return any ? finder.result(true) : Excerpt();
    }
};

#include "contentreader.moc"
