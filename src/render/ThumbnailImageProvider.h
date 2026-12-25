#pragma once

#include <QHash>
#include <QImage>
#include <QQuickImageProvider>
#include <QString>

#include <mutex>

class ThumbnailImageProvider final : public QQuickImageProvider {
public:
    ThumbnailImageProvider();

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

    void setThumbnail(const QString& key, const QImage& image);
    void removeThumbnail(const QString& key);
    void clear();

private:
    std::mutex mutex_;
    QHash<QString, QImage> cache_;
};

