#pragma once

// VideoView (QML): shows Nitid's picture, the engine's texture output image, wrapped once as a scene graph texture
// (the same image until the item's size changes) and drawn 1:1 over the item.
#include <QQuickItem>
#include <QtQml/qqmlregistration.h>

namespace nitid {
class Engine;
}

class VideoItem : public QQuickItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(VideoView)
public:
    VideoItem();
    static inline nitid::Engine* engine = nullptr;  // set before the QML loads

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;

private:
    void* wrapped_ = nullptr;  // the VkImage wrapped now, and its size
    QSize wrapped_size_;
};
