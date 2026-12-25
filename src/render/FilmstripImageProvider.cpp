#include "render/FilmstripImageProvider.h"

#include <algorithm>

FilmstripImageProvider::FilmstripImageProvider(size_t maxTiles)
    : QQuickImageProvider(QQuickImageProvider::Image)
    , maxTiles_(std::max<size_t>(1, maxTiles)) {}

QImage FilmstripImageProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    QString key = id;
    const int qIdx = key.indexOf(QLatin1Char('?'));
    if (qIdx >= 0) {
        key = key.left(qIdx);
    }

    QImage img;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = cache_.find(key);
        if (it != cache_.end()) {
            lruOrder_.splice(lruOrder_.begin(), lruOrder_, it->second.lruIt);
            img = it->second.image;
        }
    }

    if (img.isNull()) {
        if (size) *size = QSize(0, 0);
        return {};
    }
    if (size) {
        *size = img.size();
    }
    if (requestedSize.isValid() && requestedSize.width() > 0 && requestedSize.height() > 0) {
        return img.scaled(requestedSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    }
    return img;
}

bool FilmstripImageProvider::hasTile(const QString& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    return cache_.find(key) != cache_.end();
}

void FilmstripImageProvider::putTile(const QString& key, const QImage& image) {
    if (key.isEmpty() || image.isNull()) return;
    QImage owned = image.copy();

    std::lock_guard<std::mutex> lock(mutex_);
    auto it = cache_.find(key);
    if (it != cache_.end()) {
        it->second.image = std::move(owned);
        lruOrder_.splice(lruOrder_.begin(), lruOrder_, it->second.lruIt);
        return;
    }

    while (cache_.size() >= maxTiles_ && !lruOrder_.empty()) {
        const QString oldestKey = lruOrder_.back();
        lruOrder_.pop_back();
        cache_.erase(oldestKey);
    }

    lruOrder_.push_front(key);
    cache_.emplace(key, Entry{std::move(owned), lruOrder_.begin()});
}

void FilmstripImageProvider::removeSourcePrefix(const QString& prefix) {
    if (prefix.isEmpty()) return;
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = lruOrder_.begin(); it != lruOrder_.end();) {
        if (it->startsWith(prefix)) {
            cache_.erase(*it);
            it = lruOrder_.erase(it);
        } else {
            ++it;
        }
    }
}

void FilmstripImageProvider::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.clear();
    lruOrder_.clear();
}

size_t FilmstripImageProvider::tileCount() {
    std::lock_guard<std::mutex> lock(mutex_);
    return cache_.size();
}

