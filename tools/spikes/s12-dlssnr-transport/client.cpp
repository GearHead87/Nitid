// S12: stands in for Nitid. Starts nitid-dlss5-helper.exe under Proton, sends frames that live in CUDA memory
// (as Nitid's do) through DLSS NR and back into CUDA memory, and times each round trip.
//
//   s12-client <proton dir> <helper dir> <nvngx_dlssnr.dll> <frames.rgba> <w> <h> <count> <host|gpu> <out.rgba>
//
// host: frames go through the shared file (registered with CUDA for DMA when possible).
// gpu:  the helper's exported GPU buffers, taken over with pidfd_getfd and mapped in CUDA (no CPU copy).
#include "../../../libnitid/dlss5-helper/protocol.h"

#include <cuda.h>
#include <fcntl.h>
#include <sched.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern char** environ;

namespace {

using clk = std::chrono::steady_clock;
double ms(clk::time_point a, clk::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }

[[noreturn]] void die(const char* fmt, auto... a)
{
    std::printf(fmt, a...);
    std::printf("\nRESULT: FAIL\n");
    std::exit(1);
}
void cu(CUresult r, const char* what)
{
    if (r != CUDA_SUCCESS) {
        const char* s = nullptr;
        cuGetErrorString(r, &s);
        die("%s: %s", what, s ? s : "?");
    }
}
std::string winpath(const std::string& p)
{
    std::string w = "Z:" + p;
    std::replace(w.begin(), w.end(), '/', '\\');
    return w;
}
int take_fd(int pid, int fd)
{
    int pidfd = int(syscall(SYS_pidfd_open, pid, 0));
    if (pidfd < 0) return -1;
    int r = int(syscall(SYS_pidfd_getfd, pidfd, fd, 0));
    close(pidfd);
    return r;
}
CUdeviceptr import(int fd, uint64_t size)
{
    CUDA_EXTERNAL_MEMORY_HANDLE_DESC d{};
    d.type = CU_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD;
    d.handle.fd = fd;
    d.size = size;
    d.flags = CUDA_EXTERNAL_MEMORY_DEDICATED;
    CUexternalMemory ext;
    cu(cuImportExternalMemory(&ext, &d), "cuImportExternalMemory");
    CUDA_EXTERNAL_MEMORY_BUFFER_DESC b{};
    b.size = size;
    CUdeviceptr p;
    cu(cuExternalMemoryGetMappedBuffer(&p, ext, &b), "cuExternalMemoryGetMappedBuffer");
    return p;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 10) {
        std::printf("usage: %s proton helper_dir dll frames.rgba w h count host|gpu out.rgba\n", argv[0]);
        return 2;
    }
    const std::string proton = argv[1], helper_dir = argv[2], dll = argv[3];
    const uint32_t w = std::atoi(argv[5]), h = std::atoi(argv[6]);
    const int count = std::atoi(argv[7]);
    const bool want_gpu = !std::strcmp(argv[8], "gpu");
    const size_t bytes = size_t(w) * h * 4;

    // ---- shared file ----------------------------------------------------------------------------------------
    const std::string path = "/dev/shm/nitid-s12-" + std::to_string(getpid());
    const size_t file_size = NITID_DLSS5_FRAME_OFFSET + 2 * bytes;
    int fd = open(path.c_str(), O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd < 0 || ftruncate(fd, off_t(file_size))) die("cannot create %s", path.c_str());
    auto* base = static_cast<uint8_t*>(mmap(nullptr, file_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
    close(fd);
    auto& sh = *reinterpret_cast<NitidDlss5Shared*>(base);
    sh.magic = NITID_DLSS5_MAGIC;
    sh.version = NITID_DLSS5_VERSION;
    sh.nitid_pid = getpid();
    sh.want_transport = want_gpu ? NITID_DLSS5_GPU : NITID_DLSS5_HOST;
    sh.max_width = w;
    sh.max_height = h;
    sh.file_size = file_size;
    sh.style = 0;
    sh.intensity = 1.0f;
    sh.local_tone = sh.local_structure = 1.0f;
    sh.skin_structure = -1.0f;

    // ---- helper -------------------------------------------------------------------------------------------------
    const char* home = std::getenv("HOME");
    const std::string prefix = std::string(home) + "/.cache/nitid/s11-compat/" + proton.substr(proton.find_last_of('/') + 1);
    const std::string data = std::string(home) + "/.cache/nitid/dlss5";
    setenv("STEAM_COMPAT_DATA_PATH", prefix.c_str(), 1);
    setenv("STEAM_COMPAT_CLIENT_INSTALL_PATH", (std::string(home) + "/.local/share/Steam").c_str(), 1);
    const std::string exe = proton + "/proton", helper = helper_dir + "/nitid-dlss5-helper.exe";
    const std::string a_path = winpath(path), a_dll = winpath(dll), a_data = winpath(data);
    const char* args[] = {exe.c_str(), "run", helper.c_str(), a_path.c_str(), a_dll.c_str(), a_data.c_str(), nullptr};
    pid_t child;
    const auto t_spawn = clk::now();
    if (posix_spawn(&child, exe.c_str(), nullptr, nullptr, const_cast<char**>(args), environ)) die("cannot start proton");
    while (sh.state == NITID_DLSS5_STARTING) {
        if (ms(t_spawn, clk::now()) > 60000) die("helper did not start in 60 s");
        int st;
        if (waitpid(child, &st, WNOHANG) == child) die("helper exited early: %s", sh.message);
        usleep(2000);
    }
    __sync_synchronize();
    if (sh.state != NITID_DLSS5_READY) die("helper failed: %s", sh.message);
    std::printf("helper ready after %.0f ms: %s (pid %d)\n", ms(t_spawn, clk::now()), sh.message, sh.helper_pid);

    // ---- CUDA ------------------------------------------------------------------------------------------------------
    cu(cuInit(0), "cuInit");
    CUdevice dev;
    cu(cuDeviceGet(&dev, 0), "cuDeviceGet");
    CUcontext ctx;
    cu(cuDevicePrimaryCtxRetain(&ctx, dev), "cuDevicePrimaryCtxRetain");
    cu(cuCtxSetCurrent(ctx), "cuCtxSetCurrent");
    CUstream stream;
    cu(cuStreamCreate(&stream, CU_STREAM_NON_BLOCKING), "cuStreamCreate");
    std::vector<uint8_t> frames(bytes * count);
    FILE* in = std::fopen(argv[4], "rb");
    if (!in || std::fread(frames.data(), 1, frames.size(), in) != frames.size()) die("cannot read %s", argv[4]);
    std::fclose(in);
    CUdeviceptr d_in, d_out;
    cu(cuMemAlloc(&d_in, frames.size()), "cuMemAlloc");
    cu(cuMemAlloc(&d_out, frames.size()), "cuMemAlloc");
    cu(cuMemcpyHtoD(d_in, frames.data(), frames.size()), "upload");

    CUdeviceptr g_in = 0, g_out = 0;
    uint8_t* h_in = base + NITID_DLSS5_FRAME_OFFSET;
    uint8_t* h_out = h_in + bytes;
    bool registered = false;
    const char* how;
    if (sh.transport == NITID_DLSS5_GPU) {
        int fi = take_fd(sh.helper_pid, sh.in_fd), fo = take_fd(sh.helper_pid, sh.out_fd);
        if (fi < 0 || fo < 0) die("pidfd_getfd failed: %s", std::strerror(errno));
        g_in = import(fi, sh.buffer_size);
        g_out = import(fo, sh.buffer_size);
        how = "gpu (shared GPU memory)";
    } else {
        registered = cuMemHostRegister(h_in, 2 * bytes, CU_MEMHOSTREGISTER_PORTABLE) == CUDA_SUCCESS;
        how = registered ? "host (shared file, registered with CUDA)" : "host (shared file, not registered)";
    }
    std::printf("transport: %s%s\n", how, want_gpu && sh.transport != NITID_DLSS5_GPU ? " [gpu was asked for]" : "");

    // ---- frames ----------------------------------------------------------------------------------------------------
    std::vector<double> rt, gpu, helper_ms;
    for (int i = 0; i < count; ++i) {
        const auto t0 = clk::now();
        if (g_in) cu(cuMemcpyDtoDAsync(g_in, d_in + bytes * i, bytes, stream), "copy in");
        else cu(cuMemcpyDtoHAsync(h_in, d_in + bytes * i, bytes, stream), "copy in");
        cu(cuStreamSynchronize(stream), "sync");
        sh.width = w;
        sh.height = h;
        sh.reset = i == 0;
        __sync_synchronize();
        const uint32_t seq = sh.seq_req + 1;
        sh.seq_req = seq;
        while (sh.seq_resp != seq) {
            if (ms(t0, clk::now()) > 5000) die("no answer for frame %d: %s", i, sh.message);
            sched_yield();
        }
        __sync_synchronize();
        if (sh.result != 1) die("frame %d: NGX 0x%08X: %s", i, sh.result, sh.message);
        if (g_out) cu(cuMemcpyDtoDAsync(d_out + bytes * i, g_out, bytes, stream), "copy out");
        else cu(cuMemcpyHtoDAsync(d_out + bytes * i, h_out, bytes, stream), "copy out");
        cu(cuStreamSynchronize(stream), "sync");
        const double t = ms(t0, clk::now());
        rt.push_back(t);
        gpu.push_back(sh.gpu_ms);
        helper_ms.push_back(sh.helper_ms);
        std::printf("frame %2d: round trip %6.2f ms, helper %6.2f ms, DLSS NR %5.2f ms%s\n", i, t, sh.helper_ms,
                    sh.gpu_ms, sh.created ? " (created)" : "");
    }
    auto median = [](std::vector<double> v) {
        v.erase(v.begin());  // the first frame creates the effect
        std::sort(v.begin(), v.end());
        return v[v.size() / 2];
    };
    std::printf("median (frames 1..%d): round trip %.2f ms, helper %.2f ms, DLSS NR %.2f ms, transport %.2f ms\n",
                count - 1, median(rt), median(helper_ms), median(gpu), median(rt) - median(gpu));

    cu(cuMemcpyDtoH(frames.data(), d_out, frames.size()), "download");
    FILE* out = std::fopen(argv[9], "wb");
    std::fwrite(frames.data(), 1, frames.size(), out);
    std::fclose(out);

    // ---- stop ----------------------------------------------------------------------------------------------------------
    const auto t_quit = clk::now();
    sh.quit = 1;
    int st = 0;
    while (waitpid(child, &st, WNOHANG) == 0) {
        if (ms(t_quit, clk::now()) > 10000) {
            kill(child, SIGTERM);
            waitpid(child, &st, 0);
            break;
        }
        usleep(5000);
    }
    std::printf("helper stopped after %.0f ms (state %u)\n", ms(t_quit, clk::now()), sh.state);
    if (registered) cuMemHostUnregister(h_in);
    munmap(base, file_size);
    unlink(path.c_str());
    std::printf("RESULT: PASS\n");
    return 0;
}
