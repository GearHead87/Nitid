#include "dlss5/host.hpp"

#include "core/log.hpp"

namespace nitid::dlss5 {

namespace {

// The helper's frame room comes in a few sizes, so small size changes (window resizes) don't restart it.
std::pair<uint32_t, uint32_t> room_for(uint32_t w, uint32_t h)
{
    for (auto [tw, th] : {std::pair{1920u, 1080u}, std::pair{2560u, 1440u}, std::pair{3840u, 2160u}})
        if (w <= tw && h <= th) return {tw, th};
    return {w, h};
}

} // namespace

Host::Host(gpu::CudaContext& cuda, const std::string& proton) : cuda_(cuda)
{
    available_ = locate(proton, setup_, &note_);
    if (available_) log::info("DLSS 5: available (Proton {}, helper in {})", setup_.proton.name, setup_.helper_dir);
    else log::info("DLSS 5: {}", note_);
}

Client* Host::client(uint32_t w, uint32_t h)
{
    if (!available_) return nullptr;
    std::lock_guard lk(mu_);
    if (client_ && client_->fits(w, h)) return client_.get();
    if (client_) log::info("DLSS 5: frames are larger now ({}x{}): restarting the helper", w, h);
    client_.reset();
    auto [rw, rh] = room_for(w, h);
    client_ = std::make_unique<Client>(cuda_, setup_);
    client_->start(rw, rh);
    return client_.get();
}

void Host::release()
{
    std::lock_guard lk(mu_);
    if (client_) log::info("DLSS 5: off, stopping the helper");
    client_.reset();
}

} // namespace nitid::dlss5
