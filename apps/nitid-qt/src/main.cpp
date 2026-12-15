// nitid-qt: the player with a Qt Quick interface.
//
//   nitid-qt [options] <video file>        (the same options as nitid; nitid-qt --help)
//
// Qt Quick runs on Nitid's own Vulkan instance and device; the engine draws each frame into an image (texture
// output) that a QML item shows, under the QML controls. The player logic is shared with nitid (apps/core).
#include "app_options.hpp"
#include "bridge.hpp"
#include "fatal_error.hpp"
#include "video_item.hpp"

#include <QGuiApplication>
#include <QQmlContext>
#include <QQuickGraphicsDevice>
#include <QQuickStyle>
#include <QQuickView>
#include <QScreen>
#include <QVulkanInstance>

#include <memory>
#include <print>

int main(int argc, char** argv)
{
    nitid_app::AppOptions o;
    if (int rc = nitid_app::parse_app_options(argc, argv, "nitid-qt", o); rc >= 0) return rc;
    int qargc = 1;  // the options are Nitid's; Qt gets none
    QGuiApplication app(qargc, argv);
    QGuiApplication::setApplicationName("nitid-qt");
    QGuiApplication::setApplicationDisplayName("Nitid");
    QGuiApplication::setDesktopFileName("nitid-qt");  // Wayland app id: matches nitid-qt.desktop (its icon)
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);
    QQuickStyle::setStyle("Basic");

    try {
        // Qt's window surface extensions (asked from a throwaway instance) + the ones Qt's Vulkan backend expects
        // (= QRhiVulkanInitParams::preferredInstanceExtensions(); VK_EXT_swapchain_colorspace: on Wayland Qt uses
        // the pass-through colour space and does the colour management itself). Spike Q1.
        std::vector<std::string> exts;
        {
            QVulkanInstance probe;
            if (!probe.create())
                throw nitid::Error("Vulkan isn't working: Nitid needs NVIDIA's driver with its Vulkan part (nvidia-utils on "
                                   "Arch). If you just updated the driver, restart the PC.");
            QByteArrayList want = probe.extensions();
            for (const QByteArray& e : {QByteArray("VK_KHR_get_physical_device_properties2"), QByteArray("VK_EXT_swapchain_colorspace")})
                if (probe.supportedExtensions().contains(e) && !want.contains(e)) want.append(e);
            for (const auto& e : want) exts.emplace_back(e.constData());
        }

        nitid_qt::Bridge bridge(o);
        QScreen* screen = app.primaryScreen();
        const QRect usable = screen ? screen->availableGeometry() : QRect(0, 0, 1600, 900);
        const int w = o.width > 0 ? o.width : int(usable.width() * 0.8), h = o.height > 0 ? o.height : int(usable.height() * 0.8);
        const double hz = screen ? screen->refreshRate() : 60;
        nitid::Engine& engine = bridge.create_engine(exts, uint32_t(w), uint32_t(h), hz);

        // Qt adopts the engine's instance and device (queue: the render thread's).
        const nitid::VulkanDevice vd = engine.vulkan_device();
        QVulkanInstance inst;
        inst.setVkInstance(vd.instance);
        if (!inst.create()) throw nitid::Error("Qt can't use the engine's Vulkan instance");
        VideoItem::engine = &engine;
        auto view = std::make_unique<QQuickView>();
        view->setVulkanInstance(&inst);
        view->setGraphicsDevice(QQuickGraphicsDevice::fromDeviceObjects(vd.physical_device, vd.device, int(vd.queue_family),
                                                                        int(vd.queue_index)));
        view->setColor(Qt::black);
        view->rootContext()->setContextProperty("nitid", &bridge);
        view->setResizeMode(QQuickView::SizeRootObjectToView);
        view->resize(w, h);
        view->setTitle("Nitid");
        view->loadFromModule("NitidQt", "Main");
        if (view->status() != QQuickView::Ready) {
            for (const auto& e : view->errors()) std::println(stderr, "nitid-qt: {}", e.toString().toStdString());
            return 1;
        }
        bridge.set_view(view.get());
        bridge.start();

        // Each frame, on the render thread: queued commands, then Nitid's frame into Qt's command buffer.
        QObject::connect(view.get(), &QQuickWindow::beforeRendering, view.get(), [&] {
            auto* rif = view->rendererInterface();
            auto* cb = static_cast<VkCommandBuffer*>(rif->getResource(view.get(), QSGRendererInterface::CommandListResource));
            if (cb && *cb) bridge.render(*cb);
        }, Qt::DirectConnection);
        // Render every display refresh, like a video player; sync the video item every frame (size changes).
        QObject::connect(view.get(), &QQuickWindow::frameSwapped, view.get(), [&] { view->update(); }, Qt::QueuedConnection);
        QObject::connect(view.get(), &QQuickWindow::afterAnimating, view.get(), [&] {
            if (auto* root = view->rootObject())
                for (auto* it : root->findChildren<VideoItem*>()) it->update();
        });

        bridge.start_hidden_renderer(&inst, vd, hz);

        view->show();
        const int rc = app.exec();
        bridge.stop_hidden_renderer();
        view->hide();
        bridge.finish();
        view.reset();  // Qt's swapchain and resources before the engine's device
        if (!bridge.fatal_error().empty()) throw nitid::Error(bridge.fatal_error());
        return rc;
    } catch (const std::exception& e) {
        nitid_app::report_fatal("nitid-qt", e.what());
        return 1;
    }
}
