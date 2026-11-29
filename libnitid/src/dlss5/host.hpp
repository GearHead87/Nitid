#pragma once

// The engine's DLSS 5 service: knows whether DLSS 5 can run (setup located) and keeps one helper (Client) running
// for whichever pipeline plays, so opening another file doesn't restart Proton. Used from the pipeline thread.
#include "dlss5/client.hpp"

#include <memory>
#include <mutex>

namespace nitid::dlss5 {

class Host {
public:
    // proton: a name from find_protons() or a folder; empty = $NITID_PROTON, then the best one found.
    Host(gpu::CudaContext& cuda, const std::string& proton);

    bool available() const { return available_; }
    const std::string& note() const { return note_; }  // why it isn't available
    const Setup& setup() const { return setup_; }

    // A helper for frames up to w x h: the running one, or a new one (started in the background) if there is none or
    // it is too small. nullptr if DLSS 5 isn't available. Check client->state() before running frames.
    Client* client(uint32_t w, uint32_t h);
    void release();  // stop the helper (DLSS 5 turned off: frees its GPU memory)

private:
    gpu::CudaContext& cuda_;
    Setup setup_;
    bool available_ = false;
    std::string note_;
    std::mutex mu_;
    std::unique_ptr<Client> client_;
};

} // namespace nitid::dlss5
