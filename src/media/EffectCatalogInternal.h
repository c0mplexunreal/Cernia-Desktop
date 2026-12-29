#pragma once

#include "media/LayerEffectProcessor.h"

#include <QImage>

namespace cernia::media::detail {

void fastBoxBlur(QImage& image, int radius);
double smoothNoise2D(double x, double y);
void sampleBilinearRgba(const uchar* bits, int w, int h, int bpl, double fx, double fy, uchar out[4]);
void rgbToHsv(double r, double g, double b, double& h, double& s, double& v);
void hsvToRgb(double h, double s, double v, double& r, double& g, double& b);

bool runExtendedEffectA(QImage& image, const LayerEffect& effect, double scale, double timeSec);
bool runExtendedEffectB(QImage& image, const LayerEffect& effect, double scale, double timeSec);

}
