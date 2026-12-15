#include "fatal_error.hpp"

#include <SDL3/SDL_messagebox.h>

#include <print>
#include <string>
#include <unistd.h>

namespace nitid_app {

void report_fatal(std::string_view app_name, std::string_view message)
{
    std::println(stderr, "{}: {}", app_name, message);
    if (isatty(STDIN_FILENO) || isatty(STDERR_FILENO)) return;  // started from a terminal (also when piped: nitid | tee)
    std::string text(message);  // lines of about 70 characters (message boxes don't wrap)
    for (size_t i = 0, line = 0; i < text.size(); ++i)
        if (text[i] == ' ' && i - line > 70) text[i] = '\n', line = i;
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Nitid", text.c_str(), nullptr);  // works before SDL_Init too
}

} // namespace nitid_app
