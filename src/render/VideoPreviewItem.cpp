#include "render/VideoPreviewItem.h"

#include <QMatrix4x4>
#include <QQuickWindow>
#include <QSGOpacityNode>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
#include <QSGTransformNode>

#include <algorithm>
#include <unordered_map>

namespace {

struct LayerNodeSlot {
    int trackIndex = -1;
    uint64_t lastFrameId = 0;
    QSize lastSize;
    QSGTransformNode* xform = nullptr;
    QSGOpacityNode* opacity = nullptr;
    QSGSimpleTextureNode* texNode = nullptr;
};

class PreviewRootNode final : public QSGNode {
public:
    std::unordered_map<int, LayerNodeSlot> slotsByTrack;
};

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

    if (snapshot.empty() || width() <= 0.0 || height() <= 0.0) {
        delete oldNode;
        return nullptr;
    }

    auto* root = static_cast<PreviewRootNode*>(oldNode);
    if (!root) {
        root = new PreviewRootNode();
    }

    // Remove unused track nodes before updating active stack in bottom-to-top order.
    std::unordered_map<int, bool> activeTracks;
    for (const auto& l : snapshot) {
        if (!l.image.isNull() && l.frameId != 0) {
            activeTracks[l.trackIndex] = true;
        }
    }

    for (auto it = root->slotsByTrack.begin(); it != root->slotsByTrack.end();) {
        if (!activeTracks.contains(it->first)) {
            if (it->second.xform) {
                root->removeChildNode(it->second.xform);
                delete it->second.xform;
            }
            it = root->slotsByTrack.erase(it);
        } else {
            ++it;
        }
    }

    root->removeAllChildNodes();

    const float itemW = static_cast<float>(width());
    const float itemH = static_cast<float>(height());
    const float cx = itemW * 0.5f;
    const float cy = itemH * 0.5f;
    const float mapX = seqW > 0 ? itemW / static_cast<float>(seqW) : 1.0f;
    const float mapY = seqH > 0 ? itemH / static_cast<float>(seqH) : 1.0f;

    for (const auto& layer : snapshot) {
        if (layer.image.isNull() || layer.frameId == 0) {
            continue;
        }

        auto& slot = root->slotsByTrack[layer.trackIndex];
        if (!slot.xform) {
            slot.trackIndex = layer.trackIndex;
            slot.xform = new QSGTransformNode();
            slot.opacity = new QSGOpacityNode();
            slot.texNode = new QSGSimpleTextureNode();
            slot.texNode->setOwnsTexture(true);
            slot.texNode->setFiltering(QSGTexture::Linear);
            slot.opacity->appendChildNode(slot.texNode);
            slot.xform->appendChildNode(slot.opacity);
        }

        if (slot.lastFrameId != layer.frameId && window()) {
            QSGTexture* tex = window()->createTextureFromImage(layer.image, QQuickWindow::TextureHasAlphaChannel);
            if (tex) {
                slot.texNode->setTexture(tex);
                slot.lastFrameId = layer.frameId;
                slot.lastSize = layer.image.size();
            }
        }

        if (!slot.texNode->texture() || slot.lastSize.isEmpty()) {
            continue;
        }

        const double aspect = static_cast<double>(slot.lastSize.width()) / static_cast<double>(slot.lastSize.height());
        const double targetW = std::min(width(), height() * aspect);
        const double targetH = std::min(height(), width() / aspect);
        const double x = (width() - targetW) * 0.5;
        const double y = (height() - targetH) * 0.5;
        slot.texNode->setRect(QRectF(x, y, targetW, targetH));

        QMatrix4x4 mat;
        mat.translate(cx + static_cast<float>(layer.offsetX) * mapX, cy + static_cast<float>(layer.offsetY) * mapY);
        const float s = static_cast<float>(std::clamp(layer.scale, 0.05, 8.0));
        mat.scale(s, s, 1.0f);
        mat.translate(-cx, -cy);
        slot.xform->setMatrix(mat);
        slot.opacity->setOpacity(std::clamp(layer.opacity, 0.0, 1.0));

        root->appendChildNode(slot.xform);
    }

    if (root->childCount() == 0) {
        delete root;
        return nullptr;
    }
    return root;
}
