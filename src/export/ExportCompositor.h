#pragma once

#include "export/ExportTypes.h"

#include <QImage>

#include <vector>

namespace cernia::exporter {

struct CompositeLayer {
    int trackIndex = 0;
    QImage image;
    double scale = 1.0;
    double offsetX = 0.0;
    double offsetY = 0.0;
    double opacity = 1.0;
    int layerOrder = 0;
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
    QString blendMode = QStringLiteral("normal");
    QString maskMode = QStringLiteral("none");
    int groupId = 0;
    bool groupMask = false;
};

class ExportCompositor {
public:
    ExportCompositor(
        int outWidth,
        int outHeight,
        int sequenceWidth,
        int sequenceHeight,
        const QString& background,
        bool preserveAlpha = false);

    // Draws background then layers sorted ascending by (layerOrder, trackIndex).
    // Returns a reusable Format_RGBA8888 canvas owned by this compositor.
    const QImage& composeFrame(const std::vector<CompositeLayer>& layers);

    int width() const { return outWidth_; }
    int height() const { return outHeight_; }
    QColor resolvedBackgroundColor() const { return bgColor_; }

private:
    int outWidth_ = 1920;
    int outHeight_ = 1080;
    int seqWidth_ = 1920;
    int seqHeight_ = 1080;
    QColor bgColor_{0, 0, 0, 255};
    QImage canvas_;
};

}
