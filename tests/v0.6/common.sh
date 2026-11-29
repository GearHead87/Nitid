# Shared helpers for the Nitid 0.6 tests (source this file): the 0.1 helpers (play, field, psnr, frame, paths).
source "$(dirname "${BASH_SOURCE[0]}")/../v0.1/common.sh"
# nvngx_dlssnr.dll for the tests (never committed): the copy nitid-setup-dlss5 installed, or $NITID_DLSS5_DLL.
dlss5_dll="${NITID_DLSS5_DLL:-${XDG_DATA_HOME:-$HOME/.local/share}/nitid/dlss5/nvngx_dlssnr.dll}"
export NITID_DLSS5_DLL="$dlss5_dll"
# Leftovers of the helper: Windows processes of nitid-dlss5-helper, and its shared files.
helper_procs() { pgrep -fc 'nitid-dlss5-helper' || true; }
shm_files() { ls /dev/shm 2>/dev/null | grep -c '^nitid-dlss5-' || true; }
