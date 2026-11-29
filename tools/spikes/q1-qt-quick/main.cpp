// Spike Q1: does Qt Quick work as Nitid's interface?
//
//   q1-qt-quick [nitid's options] <video file>       (QSG_RENDER_LOOP=basic or threaded picks Qt's render loop)
//
// Qt Quick runs on Nitid's own Vulkan instance and device (the engine creates them with the extensions CUDA
// interop, DLSS and screen capture need; Qt adopts them). The engine's texture output draws the window picture
// into an image recorded into Qt's command buffer; a Qt Quick item shows it and a QML control bar is drawn on
// top. The shared player logic (apps/core) does the rest, so the options, test hooks and the final report are
// nitid's. All engine calls after start-up happen on Qt's render thread (the sync phase and beforeRendering).
//
// Spike extras: Q1_GRAB=<file>:<seconds> saves the whole window (Qt's grabWindow) at that time of the run;
// Q1_RESIZE=<seconds>:<W>x<H>[,...] resizes the window; Q1_FORMATS=1 prints the window surface's formats.
#include "app_options.hpp"
#include "player.hpp"
#include "video_item.hpp"

#include <QGuiApplication>
#include <QQmlContext>
#include <QQuickGraphicsDevice>
#include <QQuickView>
#include <QScreen>
#include <QTimer>
#include <QVulkanInstance>

#include <atomic>
#include <chrono>
#include <memory>
#include <print>

using namespace nitid_app;

// What the QML control bar shows.
class Hud : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(bool showUi READ show_ui NOTIFY changed)
public:
    QString text() const { return text_; }
    bool show_ui() const { return show_ui_; }
    void set(QString t, bool ui)
    {
        text_ = std::move(t);
        show_ui_ = ui;
        emit changed();
    }
signals:
    void changed();

private:
    QString text_;
    bool show_ui_ = true;
};

int main(int argc, char** argv)
{
    AppOptions o;
    if (int rc = parse_app_options(argc, argv, "q1-qt-quick", o); rc >= 0) return rc;
    int qargc = 1;
    QGuiApplication app(qargc, argv);
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);

    // The instance extensions Qt needs: its window surface (asked from a throwaway instance) and the ones its
    // Vulkan backend expects (VK_EXT_swapchain_colorspace: on Wayland Qt picks the pass-through colour space and
    // does the colour management itself).
    std::vector<std::string> exts;
    {
        QVulkanInstance probe;
        if (!probe.create()) {
            std::println(stderr, "q1: Qt can't create a Vulkan instance");
            return 1;
        }
        QByteArrayList want = probe.extensions();
        // = QRhiVulkanInitParams::preferredInstanceExtensions() (Qt 6.12), without Qt's private headers
        const QByteArrayList preferred = {"VK_KHR_get_physical_device_properties2", "VK_EXT_swapchain_colorspace"};
        for (const auto& e : preferred)
            if (probe.supportedExtensions().contains(e) && !want.contains(e)) want.append(e);
        for (const auto& e : want) exts.emplace_back(e.constData());
    }

    std::unique_ptr<QQuickView> view;
    Hud hud;
    std::atomic<bool> quitting{false};
    Player::Hooks hooks;
    auto post = [&](auto fn) { QMetaObject::invokeMethod(&app, std::move(fn), Qt::QueuedConnection); };
    hooks.app_action = [&](Action a) {
        if (a == Action::Quit && !quitting.exchange(true)) post([] { QGuiApplication::quit(); });
    };
    std::unique_ptr<Player> player;
    hooks.title_changed = [&] {
        if (!view) return;
        post([&, t = QString::fromStdString(player->title())] { view->setTitle(t); });
    };
    player = std::make_unique<Player>(o, std::move(hooks));
    player->load_keys();

    const int w = o.width > 0 ? o.width : 1280, h = o.height > 0 ? o.height : 720;
    const double hz = app.primaryScreen() ? app.primaryScreen()->refreshRate() : 60;
    nitid::Engine& engine = player->create_engine(exts);
    nitid::TextureTarget target;
    target.width = uint32_t(w);
    target.height = uint32_t(h);
    target.refresh_hz = hz > 1 ? hz : 60;
    engine.attach_texture_output(target);
    player->configure_engine();

    // Qt adopts the engine's instance and device (queue: the render thread's).
    const nitid::VulkanDevice vd = engine.vulkan_device();
    QVulkanInstance inst;
    inst.setVkInstance(vd.instance);
    if (!inst.create()) {
        std::println(stderr, "q1: Qt can't use the engine's Vulkan instance");
        return 1;
    }
    VideoItem::engine = &engine;
    qmlRegisterType<VideoItem>("Nitid", 1, 0, "VideoView");
    view = std::make_unique<QQuickView>();
    view->setVulkanInstance(&inst);
    view->setGraphicsDevice(QQuickGraphicsDevice::fromDeviceObjects(vd.physical_device, vd.device, int(vd.queue_family),
                                                                    int(vd.queue_index)));
    view->rootContext()->setContextProperty("hud", &hud);
    view->setResizeMode(QQuickView::SizeRootObjectToView);
    view->resize(w, h);
    view->setTitle("Nitid (Qt Quick spike)");
    view->setSource(QUrl::fromLocalFile(Q1_QML));
    if (view->status() != QQuickView::Ready) {
        std::println(stderr, "q1: QML failed to load");
        return 1;
    }
    const bool ui = o.ui == 1 || (o.ui == -1 && o.capture_at.empty());
    hud.set("", ui);

    player->start();

    // Each frame, on the render thread: Nitid renders into its image, recorded into Qt's command buffer.
    std::atomic<int> frames{0};
    QObject::connect(view.get(), &QQuickWindow::beforeRendering, view.get(), [&] {
        if (quitting) return;
        auto* rif = view->rendererInterface();
        auto* cb = static_cast<VkCommandBuffer*>(rif->getResource(view.get(), QSGRendererInterface::CommandListResource));
        if (!cb || !*cb) return;
        player->before_render();
        const bool playing = engine.render_texture_frame(*cb);
        ++frames;
        if (!player->after_render(playing) && !quitting.exchange(true)) post([] { QGuiApplication::quit(); });
    }, Qt::DirectConnection);
    // Render continuously (every display refresh), like a video player.
    QObject::connect(view.get(), &QQuickWindow::frameSwapped, view.get(), [&] {
        if (!quitting) view->update();
    }, Qt::QueuedConnection);
    QObject::connect(view.get(), &QQuickWindow::afterAnimating, view.get(), [&] {
        if (auto* root = view->rootObject())
            for (auto* it : root->findChildren<VideoItem*>()) it->update();  // sync every frame (size changes)
    });
    QTimer hud_timer;
    auto t0 = std::chrono::steady_clock::now();
    int last_frames = 0;
    QObject::connect(&hud_timer, &QTimer::timeout, [&] {
        const int f = frames.load();
        const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        t0 = std::chrono::steady_clock::now();
        hud.set(QString("Qt Quick on Nitid's device: %1 fps").arg((f - last_frames) / dt, 0, 'f', 1), ui);
        last_frames = f;
    });
    hud_timer.start(1000);
    if (const char* g = std::getenv("Q1_GRAB")) {
        const QString spec(g);
        const auto colon = spec.lastIndexOf(':');
        const QString path = spec.left(colon);
        QTimer::singleShot(int(spec.mid(colon + 1).toDouble() * 1000), [&, path] {
            view->grabWindow().save(path);
            std::println("q1: saved the window to {}", path.toStdString());
        });
    }

    if (const char* r = std::getenv("Q1_RESIZE")) {  // <seconds>:<W>x<H>, repeatable with ','
        for (const auto& part : QString(r).split(',')) {
            const auto bits = part.split(':');
            const auto wh = bits.value(1).split('x');
            const int rw = wh.value(0).toInt(), rh = wh.value(1).toInt();
            QTimer::singleShot(int(bits.value(0).toDouble() * 1000), [&, rw, rh] {
                view->resize(rw, rh);
                std::println("q1: window resized to {}x{}", rw, rh);
            });
        }
    }

    view->show();
    if (std::getenv("Q1_FORMATS")) {  // the formats the window's surface offers, in the driver's order
        VkSurfaceKHR surf = QVulkanInstance::surfaceForWindow(view.get());
        uint32_t n = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(vd.physical_device, surf, &n, nullptr);
        std::vector<VkSurfaceFormatKHR> f(n);
        vkGetPhysicalDeviceSurfaceFormatsKHR(vd.physical_device, surf, &n, f.data());
        for (uint32_t i = 0; i < n; ++i) std::println("q1: surface format {}: format {} colour space {}", i, int(f[i].format), int(f[i].colorSpace));
        std::println("q1: instance extensions: {}", [&] { std::string t; for (auto& e : exts) t += e + " "; return t; }());
    }
    const int rc = app.exec();
    quitting = true;
    view->hide();
    player->finish();
    view.reset();    // Qt's swapchain and resources before the engine's device
    player.reset();  // the engine
    return rc;
}

#include "main.moc"
