#include "render/WaveformItem.h"

#include <QSGFlatColorMaterial>
#include <QSGGeometry>
#include <QSGGeometryNode>

#include <algorithm>
#include <cmath>

WaveformItem::WaveformItem(QQuickItem* parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
}

void WaveformItem::setBars(const QVariantList& bars) {
    barsVariant_ = bars;
    bars_.clear();
    bars_.reserve(static_cast<size_t>(bars.size()));
    for (const QVariant& value : bars) {
        const double v = value.toDouble();
        bars_.push_back(static_cast<float>(std::clamp(v, 0.0, 1.0)));
    }
    update();
    emit barsChanged();
}

void WaveformItem::setVolume(double v) {
    if (volume_ == v) return;
    volume_ = v;
    update();
    emit appearanceChanged();
}

void WaveformItem::setMuted(bool m) {
    if (muted_ == m) return;
    muted_ = m;
    update();
    emit appearanceChanged();
}

void WaveformItem::setBarColor(const QColor& c) {
    if (barColor_ == c) return;
    barColor_ = c;
    update();
    emit appearanceChanged();
}

void WaveformItem::setMutedBarColor(const QColor& c) {
    if (mutedBarColor_ == c) return;
    mutedBarColor_ = c;
    update();
    emit appearanceChanged();
}

void WaveformItem::setCenterLineColor(const QColor& c) {
    if (centerLineColor_ == c) return;
    centerLineColor_ = c;
    update();
    emit appearanceChanged();
}

void WaveformItem::setVolumeEnvelope(const QVariantList& env) {
    envelopeVariant_ = env;
    envelope_.clear();
    envelope_.reserve(static_cast<size_t>(env.size()));
    for (const QVariant& v : env) {
        envelope_.push_back(static_cast<float>(std::clamp(v.toDouble(), 0.0, 2.0)));
    }
    update();
    emit appearanceChanged();
}

QSGNode* WaveformItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) {
    Q_UNUSED(data);
    if (bars_.empty() || width() <= 1.0 || height() <= 1.0) {
        delete oldNode;
        return nullptr;
    }

    QSGNode* root = oldNode;
    if (!root) root = new QSGNode;

    QSGGeometryNode* node = static_cast<QSGGeometryNode*>(root->firstChild());
    QSGGeometryNode* centerNode = node
        ? static_cast<QSGGeometryNode*>(node->nextSibling())
        : nullptr;
    QSGGeometryNode* envelopeNode = centerNode
        ? static_cast<QSGGeometryNode*>(centerNode->nextSibling())
        : nullptr;
    if (!node) {
        node = new QSGGeometryNode;
        QSGGeometry* geometry = new QSGGeometry(
            QSGGeometry::defaultAttributes_Point2D(),
            static_cast<int>(bars_.size()) * 6);
        geometry->setDrawingMode(QSGGeometry::DrawTriangles);
        node->setGeometry(geometry);
        node->setFlag(QSGNode::OwnsGeometry);
        QSGFlatColorMaterial* material = new QSGFlatColorMaterial;
        node->setMaterial(material);
        node->setFlag(QSGNode::OwnsMaterial);
        root->appendChildNode(node);
    }

    if (!centerNode) {
        centerNode = new QSGGeometryNode;
        QSGGeometry* centerGeometry = new QSGGeometry(
            QSGGeometry::defaultAttributes_Point2D(), 6);
        centerGeometry->setDrawingMode(QSGGeometry::DrawTriangles);
        centerNode->setGeometry(centerGeometry);
        centerNode->setFlag(QSGNode::OwnsGeometry);
        QSGFlatColorMaterial* centerMaterial = new QSGFlatColorMaterial;
        centerNode->setMaterial(centerMaterial);
        centerNode->setFlag(QSGNode::OwnsMaterial);
        root->appendChildNode(centerNode);
    }

    if (!envelopeNode) {
        envelopeNode = new QSGGeometryNode;
        QSGGeometry* envGeometry = new QSGGeometry(
            QSGGeometry::defaultAttributes_Point2D(), 0);
        envGeometry->setDrawingMode(QSGGeometry::DrawLineStrip);
        envGeometry->setLineWidth(1.5f);
        envelopeNode->setGeometry(envGeometry);
        envelopeNode->setFlag(QSGNode::OwnsGeometry);
        QSGFlatColorMaterial* envMaterial = new QSGFlatColorMaterial;
        envelopeNode->setMaterial(envMaterial);
        envelopeNode->setFlag(QSGNode::OwnsMaterial);
        root->appendChildNode(envelopeNode);
    }

    QSGGeometry* geometry = node->geometry();
    geometry->allocate(static_cast<int>(bars_.size()) * 6);
    QSGGeometry::Point2D* vertices = geometry->vertexDataAsPoint2D();

    const float w = static_cast<float>(width());
    const float h = static_cast<float>(height());
    const float midY = h * 0.5f;
    const float maxHalfH = std::max(1.0f, (h - 6.0f) * 0.5f);
    const float step = w / static_cast<float>(bars_.size());
    const float gap = step >= 3.0f ? 1.0f : (step >= 1.8f ? 0.6f : 0.0f);
    const float barW = std::max(1.0f, std::min(2.2f, step - gap));
    const float xOffset = (step - barW) * 0.5f;
    auto sampleEnvelopeVol = [&](size_t idx, size_t count) -> float {
        if (muted_) return 0.25f;
        if (envelope_.size() >= 2 && count > 1) {
            const float u = static_cast<float>(idx) / static_cast<float>(count - 1);
            const float fpos = u * static_cast<float>(envelope_.size() - 1);
            const size_t i0 = std::min(envelope_.size() - 1, static_cast<size_t>(std::floor(fpos)));
            const size_t i1 = std::min(envelope_.size() - 1, i0 + 1);
            const float frac = fpos - static_cast<float>(i0);
            return envelope_[i0] * (1.0f - frac) + envelope_[i1] * frac;
        }
        return static_cast<float>(std::clamp(volume_, 0.0, 2.0));
    };

    for (size_t i = 0; i < bars_.size(); ++i) {
        const float localVol = sampleEnvelopeVol(i, bars_.size());
        const float scaled = std::clamp(bars_[i] * localVol, 0.0f, 1.0f);
        const float curved = scaled > 0.002f ? std::pow(scaled, 0.85f) : 0.0f;
        const float halfH = std::max(1.0f, curved * maxHalfH);
        const float x0 = static_cast<float>(i) * step + xOffset;
        const float x1 = std::min(w, x0 + barW);
        const float y0 = midY - halfH;
        const float y1 = midY + halfH;
        QSGGeometry::Point2D* v = vertices + i * 6;
        v[0].set(x0, y0);
        v[1].set(x1, y0);
        v[2].set(x1, y1);
        v[3].set(x0, y0);
        v[4].set(x1, y1);
        v[5].set(x0, y1);
    }
    geometry->markVertexDataDirty();

    static_cast<QSGFlatColorMaterial*>(node->material())->setColor(muted_ ? mutedBarColor_ : barColor_);
    node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);

    QSGGeometry* centerGeometry = centerNode->geometry();
    centerGeometry->allocate(6);
    QSGGeometry::Point2D* centerVertices = centerGeometry->vertexDataAsPoint2D();
    const float centerY0 = midY - 0.5f;
    const float centerY1 = midY + 0.5f;
    centerVertices[0].set(0.0f, centerY0);
    centerVertices[1].set(w, centerY0);
    centerVertices[2].set(w, centerY1);
    centerVertices[3].set(0.0f, centerY0);
    centerVertices[4].set(w, centerY1);
    centerVertices[5].set(0.0f, centerY1);
    centerGeometry->markVertexDataDirty();
    static_cast<QSGFlatColorMaterial*>(centerNode->material())->setColor(centerLineColor_);
    centerNode->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);

    QSGGeometry* envGeom = envelopeNode->geometry();
    if (envelope_.size() >= 2) {
        envGeom->allocate(static_cast<int>(envelope_.size()));
        QSGGeometry::Point2D* ev = envGeom->vertexDataAsPoint2D();
        const float usableH = std::max(2.0f, h - 6.0f);
        for (size_t i = 0; i < envelope_.size(); ++i) {
            const float x = (static_cast<float>(i) / static_cast<float>(envelope_.size() - 1)) * w;
            const float normV = std::clamp(envelope_[i] / 2.0f, 0.0f, 1.0f);
            const float y = (h - 3.0f) - normV * usableH;
            ev[i].set(x, y);
        }
        static_cast<QSGFlatColorMaterial*>(envelopeNode->material())->setColor(
            muted_ ? QColor(QStringLiteral("#71717a")) : QColor(QStringLiteral("#fbbf24")));
    } else {
        envGeom->allocate(0);
    }
    envGeom->markVertexDataDirty();
    envelopeNode->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
    return root;
}
