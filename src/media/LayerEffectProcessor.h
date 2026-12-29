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
    double param3 = 0.0;
    double param4 = 0.0;
    QString colorParam = QStringLiteral("#ffffff");
    bool operator==(const LayerEffect&) const = default;
};

struct EffectCategoryMeta {
    QString id;
    QString name;
    QString description;
    QString illustrationPath;
};

struct EffectParamMeta {
    QString label;
    double minVal = 0.0;
    double maxVal = 1.0;
    double defaultVal = 0.0;
    double stepSize = 0.0;
    double displayMultiplier = 1.0;
    int decimals = 0;
    QString suffix;
    bool centeredZero = false;
    bool isToggle = false;
};

struct EffectMeta {
    QString type;
    QString name;
    QString categoryId;
    QString description;
    EffectParamMeta param1;
    bool hasParam2 = true;
    EffectParamMeta param2;
    bool hasParam3 = false;
    EffectParamMeta param3;
    bool hasParam4 = false;
    EffectParamMeta param4;
    bool hasColorParam = false;
    QString colorLabel;
    QString defaultColor = QStringLiteral("#ffffff");
    bool timeDriven = false;
};

const std::vector<EffectCategoryMeta>& allEffectCategories();
const std::vector<EffectMeta>& allEffectCatalog();
const EffectMeta* findEffectMeta(const QString& type);

struct LayerStyleSpec {
    QString fillMode = QStringLiteral("default");
    QString fillColor = QStringLiteral("#ffffff");
    QString fillColor2 = QStringLiteral("#71717a");
    QString fillGradientType = QStringLiteral("linear");
    double fillGradientAngle = 90.0;
    bool strokeEnabled = false;
    QString strokeColor = QStringLiteral("#000000");
    int strokeWidth = 4;
    QString strokeStyle = QStringLiteral("square");
    bool borderEnabled = false;
    QString borderColor = QStringLiteral("#ffffff");
    int borderWidth = 4;
    QString borderAlign = QStringLiteral("inside");
    bool shadowEnabled = false;
    QString shadowColor = QStringLiteral("#000000");
    double shadowAlpha = 0.6;
    int shadowBlur = 12;
    double shadowOffsetX = 6.0;
    double shadowOffsetY = 6.0;
    bool operator==(const LayerStyleSpec&) const = default;
};

struct StyledImageResult {
    QImage image;
    double scaleFactor = 1.0;
};

struct MotionBlurVelocity {
    double dx = 0.0;
    double dy = 0.0;
    double dRotDeg = 0.0;
    double dScale = 0.0;
};

LayerEffect makeDefaultLayerEffect(int id, const QString& type);
bool hasEnabledEffects(const std::vector<LayerEffect>& effects);
bool hasTimeDrivenEffects(const std::vector<LayerEffect>& effects);
QImage applyLayerEffects(const QImage& input, const std::vector<LayerEffect>& effects, bool previewDownscale = false, double timeSec = 0.0);
QImage applyLayerEffectsScaled(const QImage& input, const std::vector<LayerEffect>& effects, double previewScale, double timeSec = 0.0);
QImage applyMotionBlurVelocity(const QImage& input, double tune, int samples, const MotionBlurVelocity& velocity);
bool hasActiveRasterStyle(const LayerStyleSpec& style);
StyledImageResult applyRasterLayerStyle(const QImage& input, const LayerStyleSpec& style);

}
