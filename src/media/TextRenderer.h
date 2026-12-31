#pragma once

#include "timeline/TimelineModel.h"

#include <QImage>
#include <QString>

namespace cernia::media {

struct TextRenderSpec {
    QString textContent;
    QString fontFamily = QStringLiteral("Segoe UI");
    int fontSize = 64;
    bool fontBold = true;
    bool fontItalic = false;
    double letterSpacing = 0.0;
    double lineHeight = 1.18;
    QString textColor = QStringLiteral("#ffffff");
    QString outlineColor = QStringLiteral("#000000");
    int outlineWidth = 4;
    QString bgColor = QStringLiteral("transparent");
    int textAlign = 1;
    int canvasWidth = 1920;
    int canvasHeight = 1080;
    bool isShape = false;
    QString shapeType = QStringLiteral("roundedRect");
    double shapeWidth = 360.0;
    double shapeHeight = 360.0;
    double cornerRadius = 32.0;
    int polygonSides = 6;
    QString vectorPathData;
    bool vectorClosed = true;
    double trimStart = 0.0;
    double trimEnd = 1.0;
    double trimOffset = 0.0;
    bool fillEnabled = true;
    bool strokeEnabled = true;
    bool shadowEnabled = false;
    QString shadowColor = QStringLiteral("#99000000");
    int shadowBlur = 12;
    double shadowOffsetX = 6.0;
    double shadowOffsetY = 6.0;
    QString fillMode = QStringLiteral("default");
    QString fillColor2 = QStringLiteral("#71717a");
    QString fillGradientType = QStringLiteral("linear");
    double fillGradientAngle = 90.0;
    QString strokeStyle = QStringLiteral("square");
    QString strokeCap = QStringLiteral("square");
    QString strokeJoin = QStringLiteral("miter");
    QString strokeStartMarker = QStringLiteral("none");
    QString strokeEndMarker = QStringLiteral("none");
    bool borderEnabled = false;
    QString borderColor = QStringLiteral("#ffffff");
    int borderWidth = 4;
    QString borderAlign = QStringLiteral("inside");
    double shadowAlpha = 0.6;
    bool operator==(const TextRenderSpec&) const = default;
};

struct TightLayerRender {
    QImage image;
    double logicalW = 0.0;
    double logicalH = 0.0;
    double centerShiftX = 0.0;
    double centerShiftY = 0.0;
};

QImage renderTextLayer(const TextRenderSpec& spec);
TightLayerRender renderVectorLayerTight(const TextRenderSpec& spec);
TextRenderSpec textSpecFromClip(const TimelineClip& clip, int canvasWidth, int canvasHeight);

}
