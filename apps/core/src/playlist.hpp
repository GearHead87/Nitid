#pragma once

// The playlist (0.13): the files given on the command line (folders become the videos in them), or the video's
// folder when one file is opened, in episode order ("Episode 2" before "Episode 10").
#include <string>
#include <vector>

namespace nitid_app {

// A video file, by its extension (the same list as the open dialog).
bool is_video_file(const std::string& path);
// "Ep 2" < "Ep 10": digit runs compare as numbers, the rest without case.
bool natural_less(const std::string& a, const std::string& b);
// The video files in a folder (not its subfolders), in natural order of their names.
std::vector<std::string> folder_videos(const std::string& dir);
// The command line's files and folders as a playlist: a folder adds its videos, a file itself.
std::vector<std::string> expand_paths(const std::vector<std::string>& paths);
// Whether two paths are the same file.
bool same_file(const std::string& a, const std::string& b);

} // namespace nitid_app
