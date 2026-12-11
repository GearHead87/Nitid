#include "ui/player_ui.hpp"

#include "key_bindings.hpp"
#include "player.hpp"
#include "stats_text.hpp"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <format>
#include <unordered_map>

namespace nitid_app {

namespace {

constexpr double kHideAfterS = 2.5;

std::string clock_text(double s)
{
    if (s < 0 || !std::isfinite(s)) s = 0;
    int t = int(s);
    if (t >= 3600) return std::format("{}:{:02}:{:02}", t / 3600, t / 60 % 60, t % 60);
    return std::format("{}:{:02}", t / 60, t % 60);
}

// A combo over a fixed list; returns true when the choice changed.
template <class T, size_t N>
bool choice(const char* label, T& value, const std::pair<T, const char*> (&items)[N], const bool* enabled = nullptr)
{
    const char* preview = "?";
    for (auto& [v, name] : items)
        if (v == value) preview = name;
    bool changed = false;
    if (ImGui::BeginCombo(label, preview)) {
        for (size_t i = 0; i < N; ++i) {
            bool ok = !enabled || enabled[i];
            if (ImGui::Selectable(items[i].second, items[i].first == value, ok ? 0 : ImGuiSelectableFlags_Disabled)) {
                changed = items[i].first != value;
                value = items[i].first;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

// A tooltip that wraps long text (e.g. why an effect is unavailable and where Nitid looked).
void wrapped_tooltip(const std::string& text)
{
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 36);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

void dim_text(const std::string& s)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
    ImGui::TextWrapped("%s", s.c_str());
    ImGui::PopStyleColor();
}

// A percentage slider that changes `v` only when released: every DLSS 5 change reconfigures the pipeline, and model
// settings re-create the layer's effect (~0.1 s). Shows v * 100 %, between lo and hi.
void release_slider(const char* label, float& v, float lo, float hi, const char* tip)
{
    static std::unordered_map<ImGuiID, float> dragging;
    const ImGuiID id = ImGui::GetID(label);
    auto it = dragging.find(id);
    float pct = it != dragging.end() ? it->second : v * 100;
    ImGui::SliderFloat(label, &pct, lo * 100, hi * 100, "%.0f%%");
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        v = std::round(pct) / 100;
        dragging.erase(id);
    } else if (ImGui::IsItemActive()) {
        dragging[id] = pct;
    } else {
        dragging.erase(id);
    }
    if (tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
}

// The record button: "Rec" or, while recording, "REC m:ss" in red. Sets a.toggle_record when clicked.
void record_button(const nitid::Stats& st, UiActions& a)
{
    const int t = int(st.record_s);
    const std::string label = st.recording ? std::format("REC {}:{:02}###rec", t / 60, t % 60) : std::string("Rec###rec");
    if (st.recording) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.12f, 0.12f, 1));
    if (ImGui::Button(label.c_str(), ImVec2(ImGui::CalcTextSize("REC 00:00").x + ImGui::GetStyle().FramePadding.x * 2, 0))) a.toggle_record = true;
    if (st.recording) ImGui::PopStyleColor();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(st.recording ? "Recording to %s\nClick or F9 to stop" : "Record the picture (and the file's sound) to ~/Videos/Nitid (F9)",
                          st.record_path.c_str());
}

// One DLSS 5 layer's controls. Returns false if the user asked to remove the layer.
bool dlss5_layer_editor(nitid::Dlss5Layer& l, int index, int count, bool& copy)
{
    using namespace nitid;
    bool keep = true;
    ImGui::Checkbox("On##layer", &l.enabled);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Off: the layer is skipped but keeps its settings");
    ImGui::SameLine();
    if (count < kMaxDlss5Layers && ImGui::SmallButton("Copy")) copy = true;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Add a layer after the last one with these settings");
    ImGui::SameLine();
    if (ImGui::SmallButton("Reset")) l = Dlss5Layer{};
    if (count > 1) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove")) keep = false;
    }
    static const std::pair<Dlss5Style, const char*> sty[] = {
        {Dlss5Style::Default, "Default"}, {Dlss5Style::Natural, "Natural"}, {Dlss5Style::Cinematic, "Cinematic"}};
    choice("Style##layer", l.style, sty);
    if (index == 0 && ImGui::IsItemHovered()) ImGui::SetTooltip("Key: N (first layer)");
    release_slider("Intensity##layer", l.intensity, 0, 1,
                   index == 0 ? "How strongly the model changes the picture. Keys: [ and ] (first layer)"
                              : "How strongly the model changes the picture");
    if (ImGui::TreeNode("Model details")) {
        release_slider("Local tone##layer", l.local_tone, 0, 1, "How much the model changes local light and shade (100% = its default)");
        release_slider("Local structure##layer", l.local_structure, 0, 1,
                       "How much the model changes local detail and texture (100% = its default)");
        bool skin_follows = l.skin < 0;
        if (ImGui::Checkbox("Skin: same as structure##layer", &skin_follows)) l.skin = skin_follows ? -1.0f : std::max(0.0f, l.local_structure);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("On: skin detail follows Local structure. Off: set it on its own");
        if (!skin_follows) release_slider("Skin detail##layer", l.skin, 0, 2, "Skin structure the model adds (100% = its default)");
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Mix (how much of the change is kept)")) {
        release_slider("Strength##layer", l.strength, 0, 2,
                       "How much of this layer's change is kept: 0% = as before the layer, 100% = as the model made it,\n"
                       "more = stronger than the model");
        release_slider("Brightness change##layer", l.light, 0, 2, "The light / shade part of the change (0% keeps the brightness as it was)");
        release_slider("Colour change##layer", l.colour, 0, 2, "The colour part of the change (0% keeps the colours as they were)");
        ImGui::TreePop();
    }
    return keep;
}

} // namespace

UiActions PlayerUi::draw(nitid::Engine& e, nitid::Settings& s, const nitid::SourceInfo* src, bool ended, bool fullscreen,
                         double now_s, const std::string& error)
{
    UiActions a;
    if (now_s < notice_until_s_) {  // (shown even when the controls are hidden)
        const ImGuiViewport* nvp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(nvp->Pos.x + nvp->Size.x * 0.5f, nvp->Pos.y + ImGui::GetFontSize()), ImGuiCond_Always, ImVec2(0.5f, 0));
        ImGui::SetNextWindowBgAlpha(0.6f);
        ImGui::Begin("##notice", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                                              ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
        ImGui::TextUnformatted(notice_.c_str());
        ImGui::End();
    }
    if (!state_.visible) {
        controls_shown_ = false;
        return a;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const nitid::Stats st = e.stats();

    if (!src) {
        // Nothing open yet: a centred prompt.
        ImGui::SetNextWindowPos(ImVec2(vp->Size.x * 0.5f, vp->Size.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::Begin("##open", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
        ImGui::TextUnformatted("Nitid: AI upscaling and frame generation for video");
        ImGui::Spacing();
        ImGui::TextUnformatted("Drop a video file on this window, or");
        if (ImGui::Button("Open a file...")) a.open_file = true;
        ImGui::SameLine();
        if (ImGui::Button("Capture the screen...")) a.capture_screen = true;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Shows a screen or window (chosen in the desktop's dialog) enhanced in this window.\n"
                              "Put Nitid on another screen than the one it captures.");
        if (!error.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(1, 0.45f, 0.4f, 1), "%s", error.c_str());
        }
        ImGui::End();
    }

    // Auto-hide while playing and the mouse is still (never while paused, at the end, or over a panel).
    const bool idle = now_s - last_activity_s_ > kHideAfterS;
    controls_shown_ = !src || !idle || e.paused() || ended || ImGui::GetIO().WantCaptureMouse || !error.empty();
    if (src && controls_shown_) control_bar(e, *src, ended, fullscreen, a);
    if (src && !error.empty()) {
        ImGui::SetNextWindowPos(ImVec2(vp->Size.x * 0.5f, vp->Size.y * 0.1f), ImGuiCond_Always, ImVec2(0.5f, 0));
        ImGui::Begin("##error", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::TextColored(ImVec4(1, 0.45f, 0.4f, 1), "%s", error.c_str());
        ImGui::End();
    }
    if (src && s.compare) compare_overlay(e, st);
    if (state_.show_settings) settings_panel(e, s, st, a);
    else presets_loaded_ = false;  // read the preset folder again next time the panel opens
    if (state_.show_subtitles && src && !src->live) subtitle_panel(a);
    if (state_.show_stats && src) stats_panel(*src, st, s);
    if (state_.show_help) help_panel();
    if (state_.show_playlist) playlist_panel(e, src, a);
    return a;
}

void PlayerUi::set_media(std::vector<std::string> playlist, int index, std::vector<nitid::AudioTrack> audio, int audio_selected,
                         std::vector<nitid::Chapter> chapters)
{
    if (playlist != playlist_) {
        playlist_ = std::move(playlist);
        playlist_names_.clear();
        for (const auto& f : playlist_) playlist_names_.push_back(std::filesystem::path(f).filename().string());
    }
    if (index != playlist_index_) playlist_scroll_ = true;
    playlist_index_ = index;
    audio_tracks_ = std::move(audio);
    audio_selected_ = audio_selected;
    chapters_ = std::move(chapters);
}

void PlayerUi::playlist_panel(nitid::Engine& e, const nitid::SourceInfo* src, UiActions& a)
{
    const float fs = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImVec2(fs, fs * 3), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Playlist", &state_.show_playlist, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::End();
        return;
    }
    const float row = ImGui::GetTextLineHeightWithSpacing();
    const float pad = ImGui::GetStyle().WindowPadding.y * 2;
    if (playlist_.empty()) {
        dim_text("No playlist: open a file (its folder's videos follow it), or drop several on the window.");
    } else {
        ImGui::SeparatorText(std::format("Files ({} / {})", playlist_index_ + 1, playlist_.size()).c_str());
        ImGui::BeginChild("##files", ImVec2(fs * 30, std::min<float>(float(playlist_.size()), 12) * row + pad), ImGuiChildFlags_Borders);
        for (int i = 0; i < int(playlist_.size()); ++i) {
            const bool cur = i == playlist_index_ && src && !src->live;
            if (ImGui::Selectable(std::format("{:>3}  {}##f{}", i + 1, playlist_names_[size_t(i)], i).c_str(), cur)) a.play_index = i;
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", playlist_[size_t(i)].c_str());
            if (cur && playlist_scroll_) ImGui::SetScrollHereY();
        }
        playlist_scroll_ = false;
        ImGui::EndChild();
        if (ImGui::Button("Previous (F7)")) a.step_file = -1;
        ImGui::SameLine();
        if (ImGui::Button("Next (F8)")) a.step_file = +1;
        dim_text("At the end of a file the next one plays.");
    }
    if (src && !src->live && !chapters_.empty()) {
        ImGui::SeparatorText(std::format("Chapters ({})", chapters_.size()).c_str());
        const int cur = nitid::chapter_at(chapters_, e.position());
        ImGui::BeginChild("##chapters", ImVec2(fs * 30, std::min<float>(float(chapters_.size()), 10) * row + pad), ImGuiChildFlags_Borders);
        for (int i = 0; i < int(chapters_.size()); ++i)
            if (ImGui::Selectable(std::format("{:>8}  {}##c{}", clock_text(chapters_[size_t(i)].start_s), nitid::chapter_label(chapters_, i), i).c_str(),
                                  i == cur))
                a.seek_chapter = i;
        ImGui::EndChild();
        dim_text("Keys: ; previous chapter, ' next chapter.");
    }
    ImGui::End();
}

void PlayerUi::control_bar(nitid::Engine& e, const nitid::SourceInfo& src, bool ended, bool fullscreen, UiActions& a)
{
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImGuiStyle& style = ImGui::GetStyle();
    const float h = ImGui::GetFrameHeight() + style.WindowPadding.y * 2;
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x, vp->Pos.y + vp->Size.y - h));
    ImGui::SetNextWindowSize(ImVec2(vp->Size.x, h));
    ImGui::Begin("##controls", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);

    if (src.live) {
        // Live input: no position or seek bar; what is being captured instead.
        const nitid::Stats st = e.stats();
        if (ImGui::Button(e.paused() ? "Play" : "Pause", ImVec2(ImGui::CalcTextSize("Replay").x + style.FramePadding.x * 2, 0)))
            e.set_paused(!e.paused());
        ImGui::SameLine();
        ImGui::TextColored(st.capture_failed ? ImVec4(1, 0.45f, 0.4f, 1) : ImVec4(1, 0.35f, 0.3f, 1), "LIVE");
        ImGui::SameLine();
        ImGui::TextUnformatted(std::format("{}  |  {:.0f} fps in, {:.0f} ms to screen", st.capture_status, st.capture_fps,
                                           st.live_latency_ms).c_str());
        ImGui::SameLine(ImGui::GetContentRegionMax().x - (ImGui::CalcTextSize("REC 00:00").x + ImGui::CalcTextSize("Change...").x +
                                                          ImGui::CalcTextSize("Settings").x + ImGui::CalcTextSize("Stats").x +
                                                          ImGui::CalcTextSize("?").x + ImGui::CalcTextSize("Fullscreen").x +
                                                          style.FramePadding.x * 12 + style.ItemSpacing.x * 5));
        record_button(st, a);
        ImGui::SameLine();
        if (ImGui::Button("Change...")) a.capture_screen = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Capture another screen or window (W): the desktop's dialog asks again");
        ImGui::SameLine();
        if (ImGui::Button("Settings")) state_.show_settings = !state_.show_settings;
        ImGui::SameLine();
        if (ImGui::Button("Stats")) state_.show_stats = !state_.show_stats;
        ImGui::SameLine();
        if (ImGui::Button("?")) state_.show_help = !state_.show_help;
        ImGui::SameLine();
        if (ImGui::Button(fullscreen ? "Window" : "Fullscreen")) a.toggle_fullscreen = true;
        ImGui::End();
        return;
    }
    const bool playing = !e.paused() && !ended;
    if (ImGui::Button(playing ? "Pause" : (ended ? "Replay" : "Play"), ImVec2(ImGui::CalcTextSize("Replay").x + style.FramePadding.x * 2, 0))) {
        if (ended) {
            e.seek(0);
            e.set_paused(false);
        } else {
            e.set_paused(!e.paused());
        }
    }
    ImGui::SameLine();
    // Previous / next file (0.13), when there is a playlist.
    if (playlist_.size() > 1) {
        auto file_button = [&](const char* label, int dir) {
            const int i = playlist_index_ + dir;
            const bool ok = i >= 0 && i < int(playlist_.size());
            if (!ok) ImGui::BeginDisabled();
            if (ImGui::Button(label)) a.step_file = dir;
            if (!ok) ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", ok ? std::format("{} file ({}): {}", dir < 0 ? "Previous" : "Next", dir < 0 ? "F7" : "F8",
                                                         playlist_names_[size_t(i)]).c_str()
                                           : (dir < 0 ? "This is the first file" : "This is the last file"));
            ImGui::SameLine();
        };
        file_button("|<", -1);
        file_button(">|", +1);
    }
    const double pos = e.position(), dur = src.duration_s;
    ImGui::TextUnformatted(std::format("{} / {}", clock_text(pos), clock_text(dur)).c_str());
    ImGui::SameLine();
    // Playback speed: the button shows it, its menu sets it.
    const double speed = e.speed();
    if (speed != 1) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyle().Colors[ImGuiCol_ButtonActive]);
    if (ImGui::Button((speed_text(speed) + "###speed").c_str(), ImVec2(ImGui::CalcTextSize("0.25x").x + style.FramePadding.x * 2, 0)))
        ImGui::OpenPopup("speed-menu");
    if (speed != 1) ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Playback speed (8 slower, 9 faster, Backspace normal). The sound keeps its pitch.");
    if (ImGui::BeginPopup("speed-menu")) {
        for (double v : Player::speed_steps())
            if (ImGui::Selectable(speed_text(v).c_str(), std::abs(v - speed) < 1e-9)) a.set_speed = v;
        ImGui::EndPopup();
    }
    ImGui::SameLine();

    // Right-hand group: volume, panels, fullscreen. Measured first so the seek bar takes the rest.
    const float vol_w = ImGui::GetFontSize() * 6;
    const float btn = ImGui::GetFrameHeight();
    auto text_btn_w = [&](const char* t) { return ImGui::CalcTextSize(t).x + style.FramePadding.x * 2; };
    const bool audio_menu = audio_tracks_.size() > 1, list_button = playlist_.size() > 1 || !chapters_.empty();
    const float right = text_btn_w("Mute") + vol_w + text_btn_w("REC 00:00") + text_btn_w("Subtitles") + text_btn_w("Settings") +
                        text_btn_w("Stats") + text_btn_w("?") + text_btn_w(fullscreen ? "Window" : "Fullscreen") + style.ItemSpacing.x * 8 +
                        (audio_menu ? text_btn_w("Audio") + style.ItemSpacing.x : 0) +
                        (list_button ? text_btn_w("List") + style.ItemSpacing.x : 0);
    float bar_w = ImGui::GetContentRegionAvail().x - right;
    if (dur > 0 && bar_w > btn * 3) {
        float p = float(pos);
        ImGui::SetNextItemWidth(bar_w);
        if (ImGui::SliderFloat("##seek", &p, 0.0f, float(dur), "")) {
            // Seek while dragging, at most every 0.15 s (4K seeks take ~0.15 s); the release always seeks.
            if (ImGui::GetTime() - last_seek_s_ > 0.15) {
                e.seek(p);
                last_seek_s_ = ImGui::GetTime();
            }
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) e.seek(p);
        // Chapter marks (0.13), where the slider's grab centre would be at each chapter's start.
        const ImVec2 r0 = ImGui::GetItemRectMin(), r1 = ImGui::GetItemRectMax();
        const float grab = style.GrabMinSize, x0 = r0.x + 2 + grab * 0.5f, span = (r1.x - r0.x) - 4 - grab;
        for (const auto& c : chapters_) {
            if (c.start_s <= 0.01 || c.start_s >= dur) continue;
            const float x = x0 + span * float(c.start_s / dur);
            ImGui::GetWindowDrawList()->AddLine(ImVec2(x, r0.y + 3), ImVec2(x, r1.y - 3), IM_COL32(255, 255, 255, 170), 2.0f);
        }
        if (ImGui::IsItemHovered()) {
            const float mx = ImGui::GetIO().MousePos.x;
            const double t = std::clamp(double((mx - x0) / std::max(1.0f, span)), 0.0, 1.0) * dur;
            std::string tip = clock_text(t);
            if (const int c = nitid::chapter_at(chapters_, t); c >= 0) tip += "  " + nitid::chapter_label(chapters_, c);
            ImGui::SetTooltip("%s", tip.c_str());
        }
    } else {
        ImGui::Dummy(ImVec2(std::max(1.0f, bar_w), btn));
    }
    ImGui::SameLine();
    if (audio_menu) {  // the sound tracks (0.13)
        if (ImGui::Button("Audio")) ImGui::OpenPopup("audio-menu");
        if (ImGui::IsItemHovered()) {
            std::string tip = "Sound track (A)";
            for (const auto& t : audio_tracks_)
                if (t.id == audio_selected_) tip += ": " + nitid::audio_track_label(t);
            ImGui::SetTooltip("%s", tip.c_str());
        }
        if (ImGui::BeginPopup("audio-menu")) {
            for (const auto& t : audio_tracks_)
                if (ImGui::Selectable((nitid::audio_track_label(t) + "##a" + std::to_string(t.id)).c_str(), t.id == audio_selected_))
                    a.select_audio = t.id;
            ImGui::EndPopup();
        }
        ImGui::SameLine();
    }
    bool muted = e.muted();
    if (!src.has_audio) ImGui::BeginDisabled();
    if (ImGui::Button(muted ? "Muted" : "Mute", ImVec2(text_btn_w("Muted"), 0))) e.set_muted(!muted);
    ImGui::SameLine();
    float vol = e.volume() * 100;
    ImGui::SetNextItemWidth(vol_w);
    if (ImGui::SliderFloat("##vol", &vol, 0, 200, "%.0f %%")) e.set_volume(vol / 100);
    if (!src.has_audio) ImGui::EndDisabled();
    if (!src.has_audio && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("No sound: %s", src.audio.c_str());
    ImGui::SameLine();
    record_button(e.stats(), a);
    ImGui::SameLine();
    if (list_button) {
        if (ImGui::Button("List")) state_.show_playlist = !state_.show_playlist;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", std::format("The playlist{} (F6)", chapters_.empty() ? "" : " and the chapters").c_str());
        ImGui::SameLine();
    }
    if (ImGui::Button("Subtitles")) state_.show_subtitles = !state_.show_subtitles;
    if (ImGui::IsItemHovered()) {
        std::string tip = "Subtitle tracks, files, timing and look (T)";
        for (const auto& t : sub_tracks_)
            if (t.id == sub_selected_) tip += "\nShowing: " + nitid::subtitle_track_label(t);
        ImGui::SetTooltip("%s", tip.c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("Settings")) state_.show_settings = !state_.show_settings;
    ImGui::SameLine();
    if (ImGui::Button("Stats")) state_.show_stats = !state_.show_stats;
    ImGui::SameLine();
    if (ImGui::Button("?")) state_.show_help = !state_.show_help;
    ImGui::SameLine();
    if (ImGui::Button(fullscreen ? "Window" : "Fullscreen")) a.toggle_fullscreen = true;
    ImGui::End();
}

void PlayerUi::presets_section(nitid::Settings& s)
{
    using namespace nitid;
    ImGui::SeparatorText("Presets");
    if (!presets_loaded_) {
        presets_ = list_presets();
        presets_loaded_ = true;
        if (preset_sel_ >= int(presets_.size())) preset_sel_ = -1;
    }
    const char* preview = preset_sel_ >= 0 ? presets_[size_t(preset_sel_)].c_str() : (presets_.empty() ? "(none saved)" : "(choose)");
    if (ImGui::BeginCombo("Preset", preview)) {
        for (int i = 0; i < int(presets_.size()); ++i)
            if (ImGui::Selectable(presets_[size_t(i)].c_str(), i == preset_sel_)) {
                preset_sel_ = i;
                std::snprintf(preset_name_, sizeof preset_name_, "%s", presets_[size_t(i)].c_str());
            }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Saved in %s", preset_dir().c_str());
    const bool chosen = preset_sel_ >= 0;
    if (!chosen) ImGui::BeginDisabled();
    if (ImGui::Button("Load")) {
        Settings t;
        std::string err;
        if (load_preset(presets_[size_t(preset_sel_)], t, &err)) {
            t.compare = s.compare;  // a view, not part of presets
            s = t;
            preset_msg_ = "loaded \"" + presets_[size_t(preset_sel_)] + "\"";
        } else {
            preset_msg_ = err;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete")) {
        std::string err;
        preset_msg_ = delete_preset(presets_[size_t(preset_sel_)], &err) ? "deleted \"" + presets_[size_t(preset_sel_)] + "\"" : err;
        preset_sel_ = -1;
        presets_loaded_ = false;
    }
    if (!chosen) ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Defaults")) {
        const bool compare = s.compare;
        s = Settings{};
        s.compare = compare;
        preset_msg_ = "default settings";
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Back to Nitid's default settings");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    const bool enter = ImGui::InputTextWithHint("##presetname", "name", preset_name_, sizeof preset_name_,
                                                ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    const std::string name = preset_name_;
    const bool exists = std::find(presets_.begin(), presets_.end(), name) != presets_.end();
    const bool ok_name = valid_preset_name(name);
    if (!ok_name) ImGui::BeginDisabled();
    if ((ImGui::Button(exists ? "Overwrite" : "Save current") || (enter && ok_name))) {
        std::string err;
        if (save_preset(name, s, &err)) {
            preset_msg_ = "saved \"" + name + "\"";
            presets_loaded_ = false;
            presets_ = list_presets();
            presets_loaded_ = true;
            preset_sel_ = int(std::find(presets_.begin(), presets_.end(), name) - presets_.begin());
        } else {
            preset_msg_ = err;
        }
    }
    if (!ok_name) ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Saves every setting below (not the compare view). Start with it: nitid --preset NAME");
    if (!preset_msg_.empty()) dim_text(preset_msg_);
}

void PlayerUi::settings_panel(nitid::Engine& e, nitid::Settings& s, const nitid::Stats& st, UiActions& a)
{
    using namespace nitid;
    const auto& caps = e.capabilities();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Size.x - ImGui::GetFontSize(), ImGui::GetFontSize()), ImGuiCond_FirstUseEver, ImVec2(1, 0));
    ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::GetFontSize() * 24, 0), ImVec2(ImGui::GetFontSize() * 24, FLT_MAX));
    if (!ImGui::Begin("Settings", &state_.show_settings, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }
    const Settings before = s;

    presets_section(s);

    ImGui::SeparatorText("Upscaling");
    static const std::pair<Upscaler, const char*> ups[] = {{Upscaler::VfxSuperRes, "VSR (NVIDIA AI)"},
                                                           {Upscaler::Dlss, "DLSS (NVIDIA AI)"},
                                                           {Upscaler::Fsr1, "FSR 1 (AMD)"},
                                                           {Upscaler::Nis, "NIS (NVIDIA)"},
                                                           {Upscaler::Off, "Off"}};
    const bool ups_ok[] = {caps.super_res, caps.dlss_super_res, true, true, true};
    choice("Upscaler", s.upscaler, ups, ups_ok);
    if ((!caps.super_res || !caps.dlss_super_res) && ImGui::IsItemHovered()) {
        std::string why;
        if (!caps.super_res) why = "VSR: " + (caps.vfx_error.empty() ? std::string("not available on this GPU") : caps.vfx_error);
        if (!caps.dlss_super_res)
            why += (why.empty() ? "" : "\n\n") + std::string("DLSS: ") + (caps.dlss_error.empty() ? "not available" : caps.dlss_error);
        wrapped_tooltip(why);
    }
    if (s.upscaler == Upscaler::Dlss) {
        static const std::pair<DlssPreset, const char*> p[] = {
            {DlssPreset::Auto, "Auto"}, {DlssPreset::J, "J"}, {DlssPreset::K, "K"}, {DlssPreset::L, "L"}, {DlssPreset::M, "M"}};
        choice("Preset##dlss", s.dlss_preset, p);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("DLSS model. Auto: M when upscaling, K at the video's own size (DLAA): the best on video in Nitid's tests.");
    } else if (s.upscaler == Upscaler::VfxSuperRes) {
        static const std::pair<SuperResQuality, const char*> q[] = {
            {SuperResQuality::Low, "Low"}, {SuperResQuality::Medium, "Medium"}, {SuperResQuality::High, "High"}, {SuperResQuality::Ultra, "Ultra"}};
        choice("Quality##vsr", s.super_res_quality, q);
    } else if (s.upscaler == Upscaler::Fsr1 || s.upscaler == Upscaler::Nis) {
        ImGui::SliderFloat("Sharpness", &s.sharpness, 0.0f, 1.0f, "%.2f");
    }
    if (st.upscaler_active)
        dim_text(std::format("{}x{} -> {}x{}{}, {:.2f} ms per frame", st.source_width, st.source_height, st.work_width,
                             st.work_height, st.upscaler_mode.empty() ? "" : " (" + st.upscaler_mode + ")",
                             st.avg.upscale_ms));
    else
        dim_text(std::format("Not running: {}", st.upscaler_note));

    ImGui::SeparatorText("Clean-up (video at its own size)");
    static const std::pair<Cleanup, const char*> cl[] = {{Cleanup::Off, "Off"}, {Cleanup::Denoise, "Denoise (VFX)"}, {Cleanup::Deblur, "Deblur (VFX)"}};
    const bool cl_ok[] = {true, caps.super_res, caps.super_res};
    choice("Clean-up", s.cleanup, cl, cl_ok);
    if (s.cleanup != Cleanup::Off) {
        static const std::pair<SuperResQuality, const char*> q[] = {
            {SuperResQuality::Low, "Low"}, {SuperResQuality::Medium, "Medium"}, {SuperResQuality::High, "High"}, {SuperResQuality::Ultra, "Ultra"}};
        choice("Strength", s.cleanup_strength, q);
        if (st.cleanup_active) dim_text(std::format("{:.2f} ms per frame", st.avg.upscale_ms));
        else dim_text(std::format("Not running: {}", st.cleanup_note));
    }

    ImGui::SeparatorText("Enhance (after upscaling)");
    static const std::pair<Enhance, const char*> en[] = {{Enhance::Off, "Off"}, {Enhance::Dlss5, "DLSS 5 (neural rendering)"}};
    const bool en_ok[] = {true, caps.dlss5};
    choice("Enhance", s.enhance, en, en_ok);
    if (ImGui::IsItemHovered()) {
        if (caps.dlss5)
            ImGui::SetTooltip("DLSS 5 re-renders lighting, skin and materials. Runs NVIDIA's Windows DLL under Proton (%s).\nKey: E",
                              caps.dlss5_proton.c_str());
        else
            wrapped_tooltip("DLSS 5: " + caps.dlss5_error);
    }
    if (s.enhance == Enhance::Dlss5) {
        // Layers: each runs on the previous one's result. Tabs, plus "+" to add one (up to kMaxDlss5Layers).
        int& count = s.dlss5_layer_count;
        count = std::clamp(count, 1, kMaxDlss5Layers);
        if (ImGui::BeginTabBar("##dlss5layers", ImGuiTabBarFlags_FittingPolicyScroll)) {
            int remove = -1, copy_from = -1;
            for (int i = 0; i < count; ++i) {
                Dlss5Layer& l = s.dlss5_layers[size_t(i)];
                const std::string tab = std::format("Layer {}{}###layer{}", i + 1, l.enabled ? "" : " (off)", i);
                if (ImGui::BeginTabItem(tab.c_str())) {
                    ImGui::PushID(i);
                    bool copy = false;
                    if (!dlss5_layer_editor(l, i, count, copy)) remove = i;
                    if (copy) copy_from = i;
                    ImGui::PopID();
                    ImGui::EndTabItem();
                }
            }
            if (count < kMaxDlss5Layers && ImGui::TabItemButton("+", ImGuiTabItemFlags_Trailing | ImGuiTabItemFlags_NoTooltip))
                s.dlss5_layers[size_t(count++)] = Dlss5Layer{};
            if (count < kMaxDlss5Layers && ImGui::IsItemHovered())
                ImGui::SetTooltip("Add a layer: it runs on the result of the layers before it (each costs about as much as the first)");
            if (copy_from >= 0 && count < kMaxDlss5Layers) s.dlss5_layers[size_t(count++)] = s.dlss5_layers[size_t(copy_from)];
            if (remove >= 0) {
                for (int i = remove; i + 1 < kMaxDlss5Layers; ++i) s.dlss5_layers[size_t(i)] = s.dlss5_layers[size_t(i + 1)];
                s.dlss5_layers[kMaxDlss5Layers - 1] = Dlss5Layer{};
                --count;
            }
            ImGui::EndTabBar();
        }
        static const std::pair<Dlss5Placement, const char*> pl[] = {{Dlss5Placement::Auto, "Auto"},
                                                                    {Dlss5Placement::BeforeUpscale, "Before upscaling"},
                                                                    {Dlss5Placement::AfterUpscale, "After upscaling"}};
        choice("Runs##dlss5", s.dlss5_placement, pl);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("After upscaling adds the most detail but costs more (4K: ~15 ms per frame).\n"
                              "Before upscaling is much cheaper (1080p video: ~5 ms) and looks close.\n"
                              "Auto: after up to 1440p, before above (and for screen capture).");
        if (st.enhance_active) {
            std::string layers;
            if (st.enhance_layers > 1)
                for (int i = 0; i < s.dlss5_layer_count && i < kMaxDlss5Layers; ++i)
                    if (s.dlss5_layers[size_t(i)].enabled)
                        layers += std::format("{}layer {} {:.2f} ms", layers.empty() ? "; " : ", ", i + 1,
                                              st.avg.enhance_layer_gpu_ms[size_t(i)]);
            dim_text(std::format("{}x{}{}, {:.2f} ms per frame (DLSS 5 {:.2f} ms on the GPU{})",
                                 st.enhance_before_upscale ? st.source_width : st.work_width,
                                 st.enhance_before_upscale ? st.source_height : st.work_height,
                                 st.enhance_before_upscale ? " (before upscaling)" : "", st.avg.enhance_ms, st.avg.enhance_gpu_ms,
                                 layers));
        }
        else dim_text(st.enhance_note.empty() ? std::string("Not running") : st.enhance_note);
    }

    ImGui::SeparatorText("Picture");
    {
        Adjust& ad = s.adjust;
        static const std::pair<AntiAlias, const char*> aa[] = {{AntiAlias::Off, "Off"}, {AntiAlias::Fxaa, "FXAA"}};
        choice("Anti-aliasing", ad.anti_alias, aa);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Smooths jagged edges (FXAA). Mostly useful for games and animation");
        // These are cheap to change: applied while dragging.
        auto pct = [](const char* label, float& v, float lo, float hi, const char* tip) {
            float p = v * 100;
            if (ImGui::SliderFloat(label, &p, lo * 100, hi * 100, "%.0f%%")) v = std::round(p) / 100;
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\nDouble-click to type; right-click resets", tip);
        };
        auto reset_on_right_click = [](float& v, float def) {
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) v = def;
        };
        pct("Sharpen", ad.sharpen, 0, 1, "Contrast-adaptive sharpening (FSR 1's RCAS)");
        reset_on_right_click(ad.sharpen, 0);
        pct("Brightness", ad.brightness, -0.5f, 0.5f, "Added to every pixel");
        reset_on_right_click(ad.brightness, 0);
        pct("Contrast", ad.contrast, 0, 2, "An S-curve: darks darker and lights lighter (black and white stay)");
        reset_on_right_click(ad.contrast, 1);
        pct("Saturation", ad.saturation, 0, 2, "0% = black and white");
        reset_on_right_click(ad.saturation, 1);
        ImGui::SliderFloat("Gamma", &ad.gamma, 0.5f, 2.0f, "%.2f");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Above 1 brightens the mid-tones, below 1 darkens them\nRight-click resets");
        reset_on_right_click(ad.gamma, 1);
        pct("Temperature", ad.temperature, -1, 1, "Cooler (blue) to warmer (orange)");
        reset_on_right_click(ad.temperature, 0);
        if (ImGui::Button("Load LUT...")) a.open_lut = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("A colour look from a .cube 3D LUT file (Resolve, Premiere, ...)");
        if (!ad.lut.empty()) {
            ImGui::SameLine();
            const size_t slash = ad.lut.find_last_of('/');
            ImGui::TextUnformatted(ad.lut.substr(slash == std::string::npos ? 0 : slash + 1).c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Clear##lut")) ad.lut.clear();
            pct("LUT strength", ad.lut_strength, 0, 1, "How much of the LUT's look is applied");
        }
        if (!(ad == Adjust{}) && ImGui::Button("Reset picture")) ad = Adjust{};
        if (st.adjust_active) dim_text(std::format("{:.2f} ms per frame{}", st.avg.adjust_ms, st.adjust_note.empty() ? "" : "; " + st.adjust_note));
        else if (!st.adjust_note.empty()) dim_text(st.adjust_note);
    }

    ImGui::SeparatorText("Output");
    {
        if (ImGui::Button(st.recording ? "Stop recording" : "Record")) a.toggle_record = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Records the picture (not these controls) and the file's sound. Key: F9");
        ImGui::SameLine();
        if (st.recording) dim_text(std::format("{:.0f} s, {} frames: {}", st.record_s, st.record_frames, st.record_path));
        else ImGui::NewLine();
        ImGui::BeginDisabled(camera_pending_);
        if (ImGui::Button(st.camera_active ? "Camera off" : "Virtual camera")) a.toggle_camera = true;
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("Sends the picture to a v4l2loopback webcam for browsers, OBS, Discord ... Key: F10\n"
                              "If the camera driver isn't loaded yet, your desktop asks for your password to load it.");
        ImGui::SameLine();
        if (st.camera_active) dim_text(std::format("{}: {} frames sent", st.camera_device, st.camera_frames));
        else if (!camera_note_.empty()) dim_text(camera_note_);
        else ImGui::NewLine();
    }

    ImGui::SeparatorText("Frame generation");
    static const std::pair<FrameGen, const char*> kinds[] = {
        {FrameGen::VfxFrameGen, "VFX (NVIDIA video AI)"}, {FrameGen::DlssFrameGen, "DLSS (NVIDIA)"}, {FrameGen::Off, "Off"}};
    const bool kinds_ok[] = {caps.frame_gen, caps.dlss_frame_gen, true};
    choice("Frame gen", s.frame_gen, kinds, kinds_ok);
    if (!caps.dlss_frame_gen && ImGui::IsItemHovered())
        wrapped_tooltip("DLSS frame generation: " + (!caps.dlss_error.empty() ? caps.dlss_error : "needs an RTX 40 / 50 GPU"));
    if (s.frame_gen == FrameGen::VfxFrameGen) {
        static const std::pair<FrameGenQuality, const char*> q[] = {
            {FrameGenQuality::Low, "Low"}, {FrameGenQuality::Medium, "Medium"}, {FrameGenQuality::High, "High"}};
        choice("Quality##fg", s.frame_gen_quality, q);
    } else if (s.frame_gen == FrameGen::DlssFrameGen) {
        static const std::pair<DlssFrameGenMode, const char*> q[] = {{DlssFrameGenMode::Full, "Full"},
                                                                     {DlssFrameGenMode::Lite, "Lite (cheaper, uses optical flow)"}};
        choice("Model##dlssg", s.dlss_frame_gen_mode, q);
    }
    if (s.frame_gen != FrameGen::Off) {
        std::string per_refresh = s.frame_gen == FrameGen::DlssFrameGen
                                      ? std::format("Closest to {:.0f} Hz", st.display_hz)
                                      : std::format("Every refresh ({:.0f} Hz)", st.display_hz);
        const std::pair<int, const char*> m[] = {{0, per_refresh.c_str()}, {2, "2x"}, {3, "3x"}, {4, "4x"}, {5, "5x"}, {6, "6x"}};
        const int maxm = s.frame_gen == FrameGen::DlssFrameGen ? std::max(2, caps.dlss_max_multiplier) : 6;
        const bool m_ok[] = {true, true, maxm >= 3, maxm >= 4, maxm >= 5, maxm >= 6};
        choice("Frames", s.frame_gen_multiplier, m, m_ok);
        ImGui::Checkbox("Scene-cut detection", &s.scene_cut_detection);
    }
    if (st.frame_gen_active)
        dim_text(std::format("{:.2f} ms per generated frame{}, {:.0f} fps on screen", st.avg.frame_gen_ms,
                             st.frame_gen_multiplier > 0 ? std::format(" ({}x)", st.frame_gen_multiplier) : "", st.output_fps));
    else if (s.frame_gen != FrameGen::Off)
        dim_text(std::format("Not running: {}", st.frame_gen_note));

    ImGui::SeparatorText("View");
    ImGui::Checkbox("Compare: original | Nitid", &s.compare);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Left: the video as a normal player shows it. Right: Nitid.\nDrag on the picture to move the line. Key: X");

    ImGui::SeparatorText("Screen capture");
    static const std::pair<LiveMode, const char*> lm[] = {{LiveMode::LowLatency, "Low latency (newest frame)"},
                                                         {LiveMode::Smooth, "Smooth (frame generation)"}};
    choice("Live mode", s.live_mode, lm);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Smooth generates frames between captured ones: smoother motion, about one captured frame later. Key: L");
    if (st.live) dim_text(std::format("{} | {:.0f} ms from capture to screen", st.capture_status, st.live_latency_ms));

    ImGui::SeparatorText("Sound");
    float delay = float(e.audio_delay() * 1000);
    if (ImGui::SliderFloat("A/V offset", &delay, -500, 500, "%+.0f ms")) e.set_audio_delay(delay / 1000);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("+ plays the sound later. Keys: , and .");
    if (st.audio_active)
        dim_text(std::format("In sync within {:+.1f} ms (speaker delay {:.0f} ms)", st.av_sync_ms, st.audio_latency_ms));

    if (!(s == before)) a.settings_changed = true;
    ImGui::End();
}

void PlayerUi::stats_panel(const nitid::SourceInfo& src, const nitid::Stats& st, const nitid::Settings& s)
{
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetFontSize(), ImGui::GetFontSize()), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Stats", &state_.show_stats, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::End();
        return;
    }
    ImGui::Text("%s", src.name.c_str());
    ImGui::Text("%s %ux%u @ %.3f fps, %s", src.codec.c_str(), src.width, src.height, src.fps, src.decoder.c_str());
    ImGui::Separator();
    ImGui::Text("Work size   %ux%u   window %ux%u", st.work_width, st.work_height, st.output_width, st.output_height);
    ImGui::Text("Upscaler    %s", st.upscaler_active ? nitid::upscaling_name(s).c_str() : "off");
    ImGui::Text("Frame gen   %s", st.frame_gen_active ? "on" : "off");
    ImGui::Text("Display     %.1f fps of %.0f Hz, %llu missed refreshes", st.output_fps, st.display_hz,
                (unsigned long long)st.missed_refreshes);
    ImGui::Text("Frames      %llu shown, %llu generated, %llu skipped, %llu scene cuts", (unsigned long long)st.output_frames,
                (unsigned long long)st.generated_frames, (unsigned long long)st.skipped_frames, (unsigned long long)st.scene_cuts);
    ImGui::Separator();
    if (ImGui::BeginTable("times", 2, ImGuiTableFlags_SizingFixedFit)) {
        auto row = [](const char* what, double ms) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(what);
            ImGui::TableNextColumn();
            ImGui::Text("%6.2f ms", ms);
        };
        row("Decode + colour (per video frame)", st.avg.decode_ms);
        row("Upload", st.avg.upload_ms);
        row("Upscale", st.avg.upscale_ms);
        row("Frame generation (per generated frame)", st.avg.frame_gen_ms);
        row("Copy to window", st.avg.output_ms);
        row("Present to screen", st.display_latency_ms);
        ImGui::EndTable();
    }
    ImGui::Separator();
    if (st.audio_active)
        ImGui::Text("Sound       A/V %+.1f ms (max %.1f), speed %.4f, %llu resyncs, speaker delay %.0f ms", st.av_sync_ms,
                    st.av_sync_max_ms, st.audio_speed, (unsigned long long)st.audio_resyncs, st.audio_latency_ms);
    else
        ImGui::Text("Sound       %s", src.audio.c_str());
    ImGui::End();
}

void PlayerUi::compare_overlay(nitid::Engine& e, const nitid::Stats& st)
{
    if (!st.video_w || !st.video_h) return;
    const ImGuiIO& io = ImGui::GetIO();
    // The engine reports the picture in framebuffer pixels; ImGui works in window units.
    const float sx = io.DisplayFramebufferScale.x > 0 ? io.DisplayFramebufferScale.x : 1.0f;
    const float sy = io.DisplayFramebufferScale.y > 0 ? io.DisplayFramebufferScale.y : 1.0f;
    const float x0 = st.video_x / sx, y0 = st.video_y / sy, w = st.video_w / sx, h = st.video_h / sy;
    // Drag anywhere on the picture (not on a panel) to move the line.
    if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && !io.WantCaptureMouse && io.MousePos.x >= x0 && io.MousePos.x <= x0 + w &&
        io.MousePos.y >= y0 && io.MousePos.y <= y0 + h)
        e.set_compare_split((io.MousePos.x - x0) / w);
    const float x = x0 + e.compare_split() * w;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    dl->AddLine(ImVec2(x, y0), ImVec2(x, y0 + h), IM_COL32(255, 255, 255, 200), 2.0f);
    const float pad = ImGui::GetFontSize() * 0.5f;
    auto label = [&](const char* t, float lx) {
        ImVec2 ts = ImGui::CalcTextSize(t);
        dl->AddRectFilled(ImVec2(lx - pad * 0.5f, y0 + pad * 0.5f), ImVec2(lx + ts.x + pad * 0.5f, y0 + pad * 1.5f + ts.y),
                          IM_COL32(0, 0, 0, 150), 4.0f);
        dl->AddText(ImVec2(lx, y0 + pad), IM_COL32(255, 255, 255, 230), t);
    };
    label("Original", x - ImGui::CalcTextSize("Original").x - pad * 1.5f);
    label("Nitid", x + pad * 1.5f);
}

void PlayerUi::set_subtitles(std::vector<nitid::SubtitleTrack> tracks, int selected, const nitid::SubtitleStyle& style,
                             const std::vector<std::string>& languages)
{
    sub_tracks_ = std::move(tracks);
    sub_selected_ = selected;
    sub_style_ = style;
    if (!sub_langs_editing_) {
        std::string l;
        for (const auto& x : languages) l += (l.empty() ? "" : ", ") + x;
        std::snprintf(sub_langs_, sizeof sub_langs_, "%s", l.c_str());
    }
}

std::vector<std::string> PlayerUi::subtitle_languages() const
{
    std::vector<std::string> out;
    std::string cur;
    for (const char* p = sub_langs_;; ++p) {
        if (*p == ',' || *p == ' ' || *p == '\0') {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
            if (*p == '\0') break;
        } else {
            cur += *p;
        }
    }
    return out;
}

// RRGGBBAA <-> ImGui colour.
static bool colour_edit(const char* label, uint32_t& c)
{
    float f[4] = {float(c >> 24) / 255, float((c >> 16) & 255) / 255, float((c >> 8) & 255) / 255, float(c & 255) / 255};
    if (!ImGui::ColorEdit4(label, f, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoInputs)) return false;
    auto b = [](float v) { return uint32_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255)); };
    c = b(f[0]) << 24 | b(f[1]) << 16 | b(f[2]) << 8 | b(f[3]);
    return true;
}

void PlayerUi::subtitle_panel(UiActions& a)
{
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float fs = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImVec2(vp->Size.x - fs * 26, fs), ImGuiCond_FirstUseEver, ImVec2(1, 0));
    ImGui::SetNextWindowSizeConstraints(ImVec2(fs * 24, 0), ImVec2(fs * 24, FLT_MAX));
    if (!ImGui::Begin("Subtitles", &state_.show_subtitles, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }
    nitid::SubtitleStyle& s = sub_style_;
    const nitid::SubtitleStyle before = s;

    ImGui::SeparatorText("Track");
    std::string current = "Off";
    for (const auto& t : sub_tracks_)
        if (t.id == sub_selected_) current = nitid::subtitle_track_label(t);
    if (ImGui::BeginCombo("Track", current.c_str())) {
        if (ImGui::Selectable("Off", sub_selected_ < 0)) a.select_subtitle = -1;
        for (const auto& t : sub_tracks_) {
            const std::string label = nitid::subtitle_track_label(t) + "##" + std::to_string(t.id);
            if (ImGui::Selectable(label.c_str(), t.id == sub_selected_)) a.select_subtitle = t.id;
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button("Load file...")) a.open_subtitle = true;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("SRT, ASS / SSA, WebVTT, MicroDVD, PGS (.sup), VobSub (.idx). Or drop one on the window.");
    ImGui::SameLine();
    ImGui::Checkbox("Show (Y)", &s.visible);
    if (sub_tracks_.empty()) dim_text("This video has no subtitles: load a file, or drop one on the window.");

    ImGui::SeparatorText("Timing");
    float delay = float(s.delay_s * 1000);
    if (ImGui::SliderFloat("Delay", &delay, -10000, 10000, "%+.0f ms")) s.delay_s = std::round(delay) / 1000;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("+ = the subtitles come later. Keys: - / = move them by 100 ms. Ctrl+click to type.");
    if (ImGui::Button("-100 ms")) s.delay_s = std::round(s.delay_s * 1000 - 100) / 1000;
    ImGui::SameLine();
    if (ImGui::Button("+100 ms")) s.delay_s = std::round(s.delay_s * 1000 + 100) / 1000;
    ImGui::SameLine();
    if (ImGui::Button("Reset##delay")) s.delay_s = 0;

    ImGui::SeparatorText("Text");
    if (ImGui::BeginCombo("Font", s.font.c_str())) {
        if (fonts_.empty()) fonts_ = nitid::font_families();
        for (const auto& f : fonts_)
            if (ImGui::Selectable(f.c_str(), f == s.font)) s.font = f;
        ImGui::EndCombo();
    }
    float size = float(s.size);
    if (ImGui::SliderFloat("Size", &size, 20, 120, "%.0f")) s.size = std::round(size);
    ImGui::Checkbox("Bold", &s.bold);
    ImGui::SameLine();
    colour_edit("Colour", s.colour);

    ImGui::SeparatorText("Readability");
    ImGui::Checkbox("Background box", &s.background);
    if (s.background) {
        ImGui::SameLine();
        colour_edit("Box colour", s.background_colour);
    } else {
        float o = float(s.outline);
        if (ImGui::SliderFloat("Outline", &o, 0, 10, "%.1f")) s.outline = std::round(o * 2) / 2;
        ImGui::SameLine();
        colour_edit("##outline_colour", s.outline_colour);
        float sh = float(s.shadow);
        if (ImGui::SliderFloat("Shadow", &sh, 0, 10, "%.1f")) s.shadow = std::round(sh * 2) / 2;
        ImGui::SameLine();
        colour_edit("##shadow_colour", s.shadow_colour);
    }

    ImGui::SeparatorText("Position");
    float pos = float(s.position);
    if (ImGui::SliderFloat("Height", &pos, 0, 50, "%.0f%%")) s.position = std::round(pos);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Distance of the lowest line from the bottom of the picture");
    ImGui::Checkbox("Allow in the black bars", &s.use_black_bars);

    ImGui::SeparatorText("Styled subtitles (ASS / SSA)");
    ImGui::Checkbox("Use my style instead of the file's", &s.own_style_for_ass);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Off: the file's own fonts and colours (size and height still apply). Signs placed by the file keep their look.");

    ImGui::SeparatorText("Files and languages");
    const auto& encs = nitid::subtitle_encodings();
    if (ImGui::BeginCombo("Encoding", s.encoding == "auto" ? "Auto (UTF-8 / UTF-16, else Windows-1252)" : s.encoding.c_str())) {
        for (const auto& e : encs)
            if (ImGui::Selectable(e == "auto" ? "Auto (UTF-8 / UTF-16, else Windows-1252)" : e.c_str(), e == s.encoding)) s.encoding = e;
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("For subtitle files with wrong letters: the file shown is read again in this encoding");
    ImGui::InputTextWithHint("Languages", "e.g. en, bn", sub_langs_, sizeof sub_langs_);
    sub_langs_editing_ = ImGui::IsItemActive();
    if (ImGui::IsItemDeactivatedAfterEdit()) a.subtitle_languages_changed = true;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Preferred subtitle languages, in order: picked when a video opens");
    ImGui::Checkbox("In recordings and the camera", &s.burn_in);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Also draw the subtitles into recordings (F9) and the virtual camera (F10)");

    if (ImGui::Button("Reset the look")) {
        nitid::SubtitleStyle d;
        d.visible = s.visible, d.delay_s = s.delay_s, d.encoding = s.encoding, d.burn_in = s.burn_in;
        s = d;
    }
    if (!(s == before)) a.subtitle_style_changed = true;
    ImGui::End();
}

void PlayerUi::help_panel()
{
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    if (!ImGui::Begin("Keys", &state_.show_help, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::End();
        return;
    }
    if (ImGui::BeginTable("keys", 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg)) {
        const KeyMap defaults;
        for (const auto& act : actions()) {
            const std::string k = (keys_ ? *keys_ : defaults).keys_text(act.action);
            if (k.empty()) continue;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(k.c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(act.help.data(), act.help.data() + act.help.size());
        }
        ImGui::EndTable();
    }
    dim_text("Change keys in " + KeyMap::default_path() + " (nitid --keys prints the current ones).");
    dim_text("Mouse: move to show the controls, double-click for fullscreen, drop a file to open it.");
    ImGui::End();
}

} // namespace nitid_app
