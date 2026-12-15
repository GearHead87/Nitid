#pragma once

// Why a player has to stop: it can't start (no NVIDIA driver, Vulkan / CUDA not working) or the GPU failed while
// playing. Printed as always; when not started from a terminal (the app menu, a file manager), also shown in a
// message box.
#include <string_view>

namespace nitid_app {

void report_fatal(std::string_view app_name, std::string_view message);

} // namespace nitid_app
