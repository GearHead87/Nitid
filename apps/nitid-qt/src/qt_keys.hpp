#pragma once

// Qt key codes -> SDL key codes, so nitid-qt uses the same keys.conf (SDL key names) and actions as nitid.
#include <SDL3/SDL_keycode.h>

namespace nitid_qt {

// SDLK_UNKNOWN for keys Nitid doesn't use.
SDL_Keycode sdl_key(int qt_key);

} // namespace nitid_qt
