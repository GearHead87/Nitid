#pragma once

// Where the pieces DLSS 5 needs are (spikes S11, S12):
//   - the helper: nitid-dlss5-helper.exe + its nvngx.dll (built with Nitid, installed in <libdir>/nitid/dlss5),
//   - NVIDIA's nvngx_dlssnr.dll, which Nitid can't ship: the user imports it with nitid-setup-dlss5
//     ($XDG_DATA_HOME/nitid/dlss5/nvngx_dlssnr.dll),
//   - a Proton from the user's Steam installation (steamapps/common/Proton*, compatibilitytools.d/*, including other
//     Steam library folders).
#include <string>
#include <vector>

namespace nitid::dlss5 {

struct Proton {
    std::string name;  // folder name, e.g. "GE-Proton11-12", "Proton 11.0"
    std::string dir;   // contains the `proton` script
    std::string version;  // from its `version` file, e.g. "GE-Proton11-12", "proton-11.0-2e"
};

struct Setup {
    std::string helper_dir;  // nitid-dlss5-helper.exe + nvngx.dll
    std::string dll;         // nvngx_dlssnr.dll
    std::string steam_dir;
    Proton proton;           // the one to use
    std::string cache_dir;   // Proton prefix, NGX data, helper log
};

// All Protons found, best first: GE-Proton (newest), Proton x.y (newest), Proton Experimental, others.
std::vector<Proton> find_protons(std::string* steam_dir = nullptr);

// Everything needed to run DLSS 5, with `proton` (a name from find_protons(), or a folder; empty: $NITID_PROTON, then
// the best found). Returns false with the reason in `why` if something is missing.
bool locate(const std::string& proton, Setup& out, std::string* why);

// Where nitid-setup-dlss5 puts the DLL.
std::string dll_install_path();

} // namespace nitid::dlss5
