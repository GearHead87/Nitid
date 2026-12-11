#include "qt_keys.hpp"

#include <Qt>

namespace nitid_qt {

SDL_Keycode sdl_key(int k)
{
    // Printable keys: SDL uses the (lowercase) character itself.
    if (k >= Qt::Key_A && k <= Qt::Key_Z) return SDL_Keycode('a' + (k - Qt::Key_A));
    if (k >= Qt::Key_Space && k <= Qt::Key_AsciiTilde) return SDL_Keycode(k);
    if (k >= Qt::Key_F1 && k <= Qt::Key_F24) return SDL_Keycode(SDLK_F1 + (k - Qt::Key_F1));  // F1..F12 are consecutive
    switch (k) {
        case Qt::Key_Escape: return SDLK_ESCAPE;
        case Qt::Key_Tab: return SDLK_TAB;
        case Qt::Key_Backspace: return SDLK_BACKSPACE;
        case Qt::Key_Return: return SDLK_RETURN;
        case Qt::Key_Enter: return SDLK_KP_ENTER;
        case Qt::Key_Insert: return SDLK_INSERT;
        case Qt::Key_Delete: return SDLK_DELETE;
        case Qt::Key_Home: return SDLK_HOME;
        case Qt::Key_End: return SDLK_END;
        case Qt::Key_Left: return SDLK_LEFT;
        case Qt::Key_Right: return SDLK_RIGHT;
        case Qt::Key_Up: return SDLK_UP;
        case Qt::Key_Down: return SDLK_DOWN;
        case Qt::Key_PageUp: return SDLK_PAGEUP;
        case Qt::Key_PageDown: return SDLK_PAGEDOWN;
        case Qt::Key_MediaPlay:
        case Qt::Key_MediaPause:
        case Qt::Key_MediaTogglePlayPause: return SDLK_MEDIA_PLAY_PAUSE;
        case Qt::Key_MediaNext: return SDLK_MEDIA_NEXT_TRACK;
        case Qt::Key_MediaPrevious: return SDLK_MEDIA_PREVIOUS_TRACK;
        default: return SDLK_UNKNOWN;
    }
}

} // namespace nitid_qt
