// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// O Qt já lê PNG e XPM, os formatos dos ícones que não são SVG, mas só depois de perguntar a todos os codecs instalados (HEIF, AVIF, EXR, RAW...), que ficam na
// memória dali em diante. Este plugin responde primeiro e passa o trabalho para o leitor do próprio Qt.
#include <QImageIOPlugin>
#include <QImageReader>

#include <memory>

class PngHandler : public QImageIOHandler
{
public:
    static QByteArray formatOf(QIODevice *device)
    {
        const QByteArray start = device ? device->peek(9) : QByteArray();
        return start.startsWith("\x89PNG\r\n\x1a\n") ? "png" : start.startsWith("/* XPM */") ? "xpm" : "";
    }

    bool canRead() const override { return m_reader || !formatOf(device()).isEmpty(); }
    bool read(QImage *image) override { return reader()->read(image); }
    bool supportsOption(ImageOption option) const override { return option == Size; }
    QVariant option(ImageOption option) const override { return option == Size ? QVariant(reader()->size()) : QVariant(); }

private:
    QImageReader *reader() const
    {
        if (!m_reader) {
            m_reader = std::make_unique<QImageReader>(device(), formatOf(device()));
            m_reader->setAutoDetectImageFormat(false);
        }
        return m_reader.get();
    }
    mutable std::unique_ptr<QImageReader> m_reader;
};

class PngPlugin : public QImageIOPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QImageIOHandlerFactoryInterface_iid FILE "png.json")
public:
    // O leitor criado em PngHandler não procura codecs: por isso não volta para cá
    Capabilities capabilities(QIODevice *device, const QByteArray &) const override
    {
        return PngHandler::formatOf(device).isEmpty() ? Capabilities() : Capabilities(CanRead);
    }
    QImageIOHandler *create(QIODevice *device, const QByteArray &format) const override
    {
        auto *handler = new PngHandler;
        handler->setDevice(device);
        handler->setFormat(format);
        return handler;
    }
};

#include "pngplugin.moc"
