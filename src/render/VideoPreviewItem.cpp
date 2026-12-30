#include "render/VideoPreviewItem.h"

#include <QMatrix4x4>
#include <QQuickWindow>
#include <QSGOpacityNode>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
#include <QSGTextureMaterial>
#include <QSGTransformNode>

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace {

constexpr double kDegToRad = 3.14159265358979323846 / 180.0;

struct LayerNodeSlot {
    int trackIndex = -1;
    uint64_t lastFrameId = 0;
    QSize lastSize;
    QRectF lastRect;
    QMatrix4x4 lastMatrix;
    double lastOpacity = -1.0;
    QSGTransformNode* xform = nullptr;
    QSGOpacityNode* opacity = nullptr;
    QSGSimpleTextureNode* texNode = nullptr;
};

class PreviewRootNode final : public QSGNode {
public:
    std::unordered_map<int, LayerNodeSlot> slotsByTrack;
    std::vector<int> attachedOrder;
};

int layerKeyOf(const PreviewLayer& layer) {
    return layer.layerId != 0 ? layer.layerId : layer.trackIndex;
}

}

VideoPreviewItem::VideoPreviewItem(QQuickItem* parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
}

void VideoPreviewItem::setSequenceSize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (seqW_ == width && seqH_ == height) return;
        seqW_ = width;
        seqH_ = height;
    }
    update();
}

void VideoPreviewItem::setLayers(std::vector<PreviewLayer> layers) {
    bool anyValid = false;
    for (const auto& l : layers) {
        if (!l.image.isNull() && l.frameId != 0) {
            anyValid = true;
            break;
        }
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        layers_ = std::move(layers);
    }

    if (hasFrame_ != anyValid) {
        hasFrame_ = anyValid;
        emit hasFrameChanged();
    }
    update();
}

void VideoPreviewItem::clearFrame() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        layers_.clear();
    }

    if (hasFrame_) {
        hasFrame_ = false;
        emit hasFrameChanged();
    }
    update();
}

QSGNode* VideoPreviewItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) {
    std::vector<PreviewLayer> snapshot;
    int seqW = 1920;
    int seqH = 1080;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        snapshot = layers_;
        seqW = seqW_;
        seqH = seqH_;
    }

    if (snapshot.empty()) {
        delete oldNode;
        return nullptr;
    }
    if (width() <= 0.0 || height() <= 0.0) {
        return oldNode;
    }

    auto* root = static_cast<PreviewRootNode*>(oldNode);
    if (!root) {
        root = new PreviewRootNode();
    }

    std::vector<int> nextOrder;
    for (const auto& l : snapshot) {
        if (!l.image.isNull() && l.frameId != 0) {
            nextOrder.push_back(layerKeyOf(l));
        }
    }

    bool orderChanged = false;
    for (auto it = root->slotsByTrack.begin(); it != root->slotsByTrack.end();) {
        if (std::find(nextOrder.begin(), nextOrder.end(), it->first) == nextOrder.end()) {
            if (it->second.xform) {
                root->removeChildNode(it->second.xform);
                delete it->second.xform;
            }
            it = root->slotsByTrack.erase(it);
            orderChanged = true;
        } else {
            ++it;
        }
    }

    const float itemW = static_cast<float>(width());
    const float itemH = static_cast<float>(height());
    const float cx = itemW * 0.5f;
    const float cy = itemH * 0.5f;
    const float mapX = seqW > 0 ? itemW / static_cast<float>(seqW) : 1.0f;
    const float mapY = seqH > 0 ? itemH / static_cast<float>(seqH) : 1.0f;

    nextOrder.clear();
    for (const auto& layer : snapshot) {
        if (layer.image.isNull() || layer.frameId == 0) {
            continue;
        }

        const int key = layerKeyOf(layer);
        auto& slot = root->slotsByTrack[key];
        if (!slot.xform) {
            slot.trackIndex = layer.trackIndex;
            slot.xform = new QSGTransformNode();
            slot.opacity = new QSGOpacityNode();
            slot.texNode = new QSGSimpleTextureNode();
            slot.texNode->setOwnsTexture(true);
            slot.texNode->setFiltering(QSGTexture::Linear);
            if (auto* mat = static_cast<QSGTextureMaterial*>(slot.texNode->material())) {
                mat->setMipmapFiltering(QSGTexture::Linear);
                mat->setAnisotropyLevel(QSGTexture::Anisotropy4x);
            }
            slot.opacity->appendChildNode(slot.texNode);
            slot.xform->appendChildNode(slot.opacity);
            orderChanged = true;
        }

        if (slot.lastFrameId != layer.frameId && window()) {
            const QQuickWindow::CreateTextureOptions opts =
                QQuickWindow::CreateTextureOptions(QQuickWindow::TextureHasAlphaChannel) |
                QQuickWindow::TextureHasMipmaps;
            QSGTexture* tex = window()->createTextureFromImage(layer.image, opts);
            if (tex) {
                tex->setFiltering(QSGTexture::Linear);
                tex->setMipmapFiltering(QSGTexture::Linear);
                tex->setAnisotropyLevel(QSGTexture::Anisotropy4x);
                slot.texNode->setTexture(tex);
                slot.lastFrameId = layer.frameId;
                slot.lastSize = layer.image.size();
            }
        }

        if (!slot.texNode->texture() || slot.lastSize.isEmpty()) {
            continue;
        }

        nextOrder.push_back(key);

        QRectF rect;
        if (layer.useNativeSize) {
            rect = QRectF(
                cx + static_cast<float>(layer.centerShiftX - slot.lastSize.width() * 0.5) * mapX,
                cy + static_cast<float>(layer.centerShiftY - slot.lastSize.height() * 0.5) * mapY,
                slot.lastSize.width() * mapX,
                slot.lastSize.height() * mapY);
        } else {
            const double aspect = layer.contentAspect > 0.01
                ? layer.contentAspect
                : (static_cast<double>(slot.lastSize.width()) / static_cast<double>(slot.lastSize.height()));
            const double targetW = std::min(width(), height() * aspect) * std::max(0.01, layer.expandX);
            const double targetH = std::min(height(), width() / aspect) * std::max(0.01, layer.expandY);
            const double x = (width() - targetW) * 0.5;
            const double y = (height() - targetH) * 0.5;
            rect = QRectF(x, y, targetW, targetH);
        }
        if (slot.lastRect != rect) {
            slot.texNode->setRect(rect);
            slot.lastRect = rect;
        }

        QMatrix4x4 mat;
        mat.translate(
            cx + static_cast<float>(layer.offsetX + layer.pivotX) * mapX,
            cy + static_cast<float>(layer.offsetY + layer.pivotY) * mapY);
        if (std::abs(layer.rotationDeg) > 1e-4) {
            mat.rotate(static_cast<float>(layer.rotationDeg), 0.0f, 0.0f, 1.0f);
        }
        const double zScale = 1000.0 / std::clamp(1000.0 - layer.offsetZ, 1.0, 1001000.0);
        const float sx = static_cast<float>(std::clamp(layer.scale, 0.0001, 1000.0) * zScale);
        const float sy = static_cast<float>(std::clamp(layer.scaleY, 0.0001, 1000.0) * zScale);
        mat.scale((layer.flipH ? -1.0f : 1.0f) * sx, (layer.flipV ? -1.0f : 1.0f) * sy, 1.0f);
        if (std::abs(layer.skewX) > 1e-4 || std::abs(layer.skewY) > 1e-4) {
            QMatrix4x4 sh;
            sh(0, 1) = static_cast<float>(std::tan(layer.skewX * kDegToRad));
            sh(1, 0) = static_cast<float>(std::tan(layer.skewY * kDegToRad));
            mat *= sh;
        }
        mat.translate(
            -(cx + static_cast<float>(layer.pivotX) * mapX),
            -(cy + static_cast<float>(layer.pivotY) * mapY));
        if (slot.lastMatrix != mat) {
            slot.xform->setMatrix(mat);
            slot.lastMatrix = mat;
        }
        const double clampedOpacity = std::clamp(layer.opacity, 0.0, 1.0);
        if (slot.lastOpacity != clampedOpacity) {
            slot.opacity->setOpacity(clampedOpacity);
            slot.lastOpacity = clampedOpacity;
        }
    }

    if (nextOrder.empty()) {
        delete root;
        return nullptr;
    }

    if (orderChanged || root->attachedOrder != nextOrder) {
        root->removeAllChildNodes();
        for (int key : nextOrder) {
            auto it = root->slotsByTrack.find(key);
            if (it != root->slotsByTrack.end() && it->second.xform) {
                root->appendChildNode(it->second.xform);
            }
        }
        root->attachedOrder = std::move(nextOrder);
    }
    return root;
}
