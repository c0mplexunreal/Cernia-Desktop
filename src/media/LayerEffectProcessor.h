#pragma once

#include <QImage>
#include <QString>

#include <vector>

namespace cernia::media {

struct LayerEffect {
    int id = 0;
    QString type;
    bool enabled = true;
    double param1 = 0.0;
    double param2 = 0.0;
    bool operator==(const LayerEffect&) const = default;
};

LayerEffect makeDefaultLayerEffect(int id, const QString& type);
bool hasEnabledEffects(const std::vector<LayerEffect>& effects);
QImage applyLayerEffects(const QImage& input, const std::vector<LayerEffect>& effects, bool previewDownscale = false);

}
