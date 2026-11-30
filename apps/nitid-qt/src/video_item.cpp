#include "video_item.hpp"

#include <nitid/nitid.hpp>

#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QtQuick/qsgtexture_platform.h>

#include <cmath>

VideoItem::VideoItem() { setFlag(ItemHasContents, true); }

// Sync phase: render thread, while the GUI thread waits. The engine is only used on the render thread.
QSGNode* VideoItem::updatePaintNode(QSGNode* old, UpdatePaintNodeData*)
{
    auto* node = static_cast<QSGSimpleTextureNode*>(old);
    if (!engine || width() <= 0 || height() <= 0) return node;
    const qreal dpr = window()->effectiveDevicePixelRatio();
    const auto w = uint32_t(std::lround(width() * dpr)), h = uint32_t(std::lround(height() * dpr));
    engine->resize_window(w, h);  // texture output: a new image if the size changed
    const nitid::TextureImage ti = engine->texture_image();
    if (!node) {
        node = new QSGSimpleTextureNode;
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Nearest);  // the picture is already at the item's pixel size
    }
    // A new image after a resize can get the old one's handle back (the driver reuses the freed memory): compare the
    // size too. Kept wrapping the old one, Qt sampled the destroyed image: a GPU fault and a lost device (the
    // picture froze after a fullscreen switch).
    const QSize size(int(ti.width), int(ti.height));
    if (ti.image != static_cast<VkImage>(wrapped_) || size != wrapped_size_) {
        node->setTexture(QNativeInterface::QSGVulkanTexture::fromNative(ti.image, ti.layout, window(), size));
        wrapped_ = ti.image;
        wrapped_size_ = size;
    }
    node->setRect(boundingRect());
    return node;
}
