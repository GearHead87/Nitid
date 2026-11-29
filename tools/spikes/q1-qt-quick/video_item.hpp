#pragma once

// A Qt Quick item that shows Nitid's picture: the engine's texture output image, wrapped once as a scene graph
// texture (it stays the same image until the item's size changes) and drawn 1:1 over the item.
#include <QQuickItem>

#include <nitid/nitid.hpp>

class VideoItem : public QQuickItem {
    Q_OBJECT
public:
    VideoItem();
    static inline nitid::Engine* engine = nullptr;  // set before the QML loads

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;

private:
    VkImage wrapped_ = VK_NULL_HANDLE;
};
