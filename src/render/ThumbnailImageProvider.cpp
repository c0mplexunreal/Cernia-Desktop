#include "render/ThumbnailImageProvider.h"

ThumbnailImageProvider::ThumbnailImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage ThumbnailImageProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    QString key = id;
    const int qIdx = key.indexOf(QLatin1Char('?'));
    if (qIdx >= 0) {
        key = key.left(qIdx);
    }

    QImage img;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        img = cache_.value(key);
    }

    if (img.isNull()) {
        if (size) *size = QSize(0, 0);
        return {};
    }
    if (size) {
        *size = img.size();
    }
    if (requestedSize.isValid() && requestedSize.width() > 0 && requestedSize.height() > 0) {
        return img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return img;
}

void ThumbnailImageProvider::setThumbnail(const QString& key, const QImage& image) {
    if (key.isEmpty() || image.isNull()) {
        return;
    }
    QImage owned = image.copy();
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.insert(key, std::move(owned));
}

void ThumbnailImageProvider::removeThumbnail(const QString& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.remove(key);
}

void ThumbnailImageProvider::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.clear();
}
