#pragma once

#include <QImage>
#include <QQuickItem>

#include <cstdint>
#include <mutex>
#include <vector>

struct PreviewLayer {
    int trackIndex = 0;
    QImage image;
    uint64_t frameId = 0;
    double scale = 1.0;
    double offsetX = 0.0;
    double offsetY = 0.0;
    double opacity = 1.0;
    int layerId = 0;
    double scaleY = 1.0;
    double rotationDeg = 0.0;
    double pivotX = 0.0;
    double pivotY = 0.0;
    double offsetZ = 0.0;
    double skewX = 0.0;
    double skewY = 0.0;
    bool flipH = false;
    bool flipV = false;
    bool useNativeSize = false;
    double centerShiftX = 0.0;
    double centerShiftY = 0.0;
    double expandX = 1.0;
    double expandY = 1.0;
    double contentAspect = 0.0;
};

class VideoPreviewItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool hasFrame READ hasFrame NOTIFY hasFrameChanged)

public:
    explicit VideoPreviewItem(QQuickItem* parent = nullptr);

    bool hasFrame() const { return hasFrame_; }

    void setSequenceSize(int width, int height);
    void setLayers(std::vector<PreviewLayer> layers);
    void clearFrame();

signals:
    void hasFrameChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;

private:
    std::mutex mutex_;
    std::vector<PreviewLayer> layers_;
    int seqW_ = 1920;
    int seqH_ = 1080;
    bool hasFrame_ = false;
};
