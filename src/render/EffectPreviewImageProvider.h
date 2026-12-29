#pragma once

#include <QImage>
#include <QQuickImageProvider>
#include <QString>

#include <mutex>
#include <unordered_map>

class EffectPreviewImageProvider final : public QQuickImageProvider {
public:
    EffectPreviewImageProvider();

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
    QImage renderPreviewForEffect(const QString& effectType);
    QImage renderPreviewForBlendMode(const QString& blendMode);

private:
    std::mutex mutex_;
    std::unordered_map<QString, QImage> cache_;
};
