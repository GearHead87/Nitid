// nitid: the GUI player (Dear ImGui on-screen controls).
//
//   nitid [options] <video file>
//
// Plays the file with AI upscaling and frame generation, with on-screen controls (F1 lists the keys). The options
// and the player logic are shared with nitid-qt (apps/core).
#include "app.hpp"
#include "app_options.hpp"
#include "fatal_error.hpp"

int main(int argc, char** argv)
{
    nitid_app::AppOptions o;
    if (int rc = nitid_app::parse_app_options(argc, argv, "nitid", o); rc >= 0) return rc;
    try {
        nitid_app::App app(std::move(o));
        return app.run();
    } catch (const std::exception& e) {
        nitid_app::report_fatal("nitid", e.what());
        return 1;
    }
}
