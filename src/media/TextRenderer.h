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
    QString textColor = QStringLiteral("#ffffff");
    QString outlineColor = QStringLiteral("#000000");
    int outlineWidth = 4;
    QString bgColor = QStringLiteral("transparent");
    int textAlign = 1;
    int canvasWidth = 1920;
    int canvasHeight = 1080;
    bool operator==(const TextRenderSpec&) const = default;
};

QImage renderTextLayer(const TextRenderSpec& spec);
TextRenderSpec textSpecFromClip(const TimelineClip& clip, int canvasWidth, int canvasHeight);

}
