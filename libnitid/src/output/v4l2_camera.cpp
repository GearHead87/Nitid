#include "output/v4l2_camera.hpp"

#include "core/check.hpp"
#include "core/log.hpp"

#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <vector>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>

namespace nitid::output {

namespace {

const char* kLoad = "load v4l2loopback first, e.g.: sudo modprobe v4l2loopback devices=1 video_nr=42 card_label=\"Nitid Camera\" exclusive_caps=1";

// The card label (e.g. "Nitid Camera") of a v4l2loopback device, or nothing if fd isn't one.
std::optional<std::string> loopback_name(int fd)
{
    v4l2_capability cap{};
    if (ioctl(fd, VIDIOC_QUERYCAP, &cap) != 0) return {};
    if (std::string(reinterpret_cast<const char*>(cap.driver)).find("loopback") == std::string::npos) return {};
    return std::string(reinterpret_cast<const char*>(cap.card));
}

bool is_loopback(int fd) { return loopback_name(fd).has_value(); }

} // namespace

// The device labelled "Nitid Camera" if there is one (not another program's, e.g. OBS's), else the first.
std::string V4l2Camera::find_loopback()
{
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<std::string> devs;
    for (const auto& e : fs::directory_iterator("/sys/class/video4linux", ec)) devs.push_back("/dev/" + e.path().filename().string());
    std::sort(devs.begin(), devs.end(), [](const std::string& a, const std::string& b) {
        return a.size() != b.size() ? a.size() < b.size() : a < b;  // video2 before video10
    });
    std::string first;
    for (const auto& d : devs) {
        const int fd = open(d.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        const auto name = loopback_name(fd);
        close(fd);
        if (name && *name == "Nitid Camera") return d;
        if (name && first.empty()) first = d;
    }
    return first;
}

V4l2Camera::V4l2Camera(gpu::CudaContext& cuda, gpu::Kernels& kernels, const std::string& device, uint32_t width,
                       uint32_t height, double max_fps)
    : cuda_(cuda), kernels_(kernels), device_(device)
{
    if (!kernels_.has_yuyv()) fail("virtual camera: the colour conversion kernel is not in this build");
    if (device_.empty()) device_ = find_loopback();
    if (device_.empty()) failf("virtual camera: no v4l2loopback device: {}", kLoad);
    fd_ = open(device_.c_str(), O_RDWR | O_CLOEXEC);
    if (fd_ < 0) failf("virtual camera: can't open {}: {}{}", device_, std::strerror(errno), errno == ENOENT ? std::string(" (") + kLoad + ")" : "");
    if (!is_loopback(fd_)) {
        close(fd_);
        failf("virtual camera: {} is not a v4l2loopback device ({})", device_, kLoad);
    }
    w_ = std::max(64u, width & ~1u), h_ = std::max(64u, height);
    v4l2_format f{};
    f.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
    f.fmt.pix.width = w_;
    f.fmt.pix.height = h_;
    f.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
    f.fmt.pix.field = V4L2_FIELD_NONE;
    f.fmt.pix.bytesperline = w_ * 2;
    f.fmt.pix.sizeimage = w_ * h_ * 2;
    f.fmt.pix.colorspace = V4L2_COLORSPACE_SMPTE170M;
    if (ioctl(fd_, VIDIOC_S_FMT, &f) != 0) {
        const int e = errno;
        close(fd_);
        failf("virtual camera: {} won't take {}x{} YUYV: {}{}", device_, w_, h_, std::strerror(e),
              e == EBUSY ? " (another program is sending to it, or an app is reading it in another size)" : "");
    }
    if (f.fmt.pix.width != w_ || f.fmt.pix.height != h_) {
        close(fd_);
        failf("virtual camera: {} offers {}x{} instead of {}x{}", device_, f.fmt.pix.width, f.fmt.pix.height, w_, h_);
    }
    v4l2_streamparm p{};
    p.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
    p.parm.output.timeperframe = {1000, uint32_t(std::lround(std::max(1.0, max_fps) * 1000))};
    ioctl(fd_, VIDIOC_S_PARM, &p);  // (the rate apps see; not every version supports it)
    period_ = max_fps > 0 ? 1.0 / max_fps : 0;
    NITID_CU(cuStreamCreate(&stream_, CU_STREAM_NON_BLOCKING));
    yuyv_ = gpu::CudaBuffer(size_t(w_) * h_ * 2);
    NITID_CU(cuMemAllocHost(&host_, size_t(w_) * h_ * 2));
    log::info("virtual camera: {} {}x{} YUYV, up to {:.0f} fps", device_, w_, h_, max_fps);
}

V4l2Camera::~V4l2Camera()
{
    if (stream_) cuStreamSynchronize(stream_);
    if (host_) cuMemFreeHost(host_);
    yuyv_ = {};
    if (stream_) cuStreamDestroy(stream_);
    if (fd_ >= 0) close(fd_);
    log::info("virtual camera: stopped ({} frames sent)", frames_);
}

void V4l2Camera::send(CUdeviceptr rgba, uint32_t src_w, uint32_t src_h, double t_s)
{
    // A fixed max_fps schedule: each slot goes to the first frame at or after it (165 Hz display -> 60 fps, not
    // "every third refresh"). After a gap the schedule restarts from now.
    if (t_s < next_due_ - 0.0005) return;
    next_due_ = std::max(next_due_ + period_, t_s + period_ * 0.5);
    kernels_.rgba_to_yuyv(rgba, int(src_w), int(src_h), yuyv_.ptr(), int(w_), int(h_), stream_);
    NITID_CU(cuMemcpyDtoHAsync(host_, yuyv_.ptr(), size_t(w_) * h_ * 2, stream_));
    NITID_CU(cuStreamSynchronize(stream_));
    const ssize_t n = write(fd_, host_, size_t(w_) * h_ * 2);
    if (n < 0) failf("virtual camera: writing to {}: {}", device_, std::strerror(errno));
    ++frames_;
}

} // namespace nitid::output
