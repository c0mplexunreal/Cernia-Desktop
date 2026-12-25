#pragma once

#include <QImage>
#include <QQuickImageProvider>
#include <QString>

#include <cstddef>
#include <list>
#include <mutex>
#include <string>
#include <unordered_map>

class FilmstripImageProvider final : public QQuickImageProvider {
public:
    static constexpr size_t kMaxTiles = 360;

    explicit FilmstripImageProvider(size_t maxTiles = kMaxTiles);

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

    bool hasTile(const QString& key);
    void putTile(const QString& key, const QImage& image);
    void removeSourcePrefix(const QString& prefix);
    void clear();
    size_t tileCount();

private:
    struct Entry {
        QImage image;
        std::list<QString>::iterator lruIt;
    };

    size_t maxTiles_;
    std::mutex mutex_;
    std::list<QString> lruOrder_;
    std::unordered_map<QString, Entry> cache_;
};

