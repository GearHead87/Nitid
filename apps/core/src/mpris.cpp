#include "mpris.hpp"

#include <dbus/dbus.h>
#include <dlfcn.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <mutex>
#include <thread>
#include <utility>

namespace nitid_app {

namespace {

// libdbus, loaded at run time (Nitid doesn't link it; without it there are no media controls).
#define NITID_DBUS_FUNCS(X)                                                                                            \
    X(dbus_error_init) X(dbus_error_free) X(dbus_error_is_set) X(dbus_threads_init_default) X(dbus_bus_get_private)   \
    X(dbus_bus_request_name) X(dbus_connection_set_exit_on_disconnect) X(dbus_connection_close)                        \
    X(dbus_connection_unref) X(dbus_connection_read_write) X(dbus_connection_pop_message) X(dbus_connection_send)      \
    X(dbus_connection_flush) X(dbus_message_get_type) X(dbus_message_get_interface) X(dbus_message_get_member)        \
    X(dbus_message_get_path) X(dbus_message_get_no_reply) X(dbus_message_new_method_return) X(dbus_message_new_error) \
    X(dbus_message_new_signal) X(dbus_message_unref) X(dbus_message_iter_init) X(dbus_message_iter_init_append)       \
    X(dbus_message_iter_open_container) X(dbus_message_iter_close_container) X(dbus_message_iter_append_basic)        \
    X(dbus_message_iter_get_arg_type) X(dbus_message_iter_get_basic) X(dbus_message_iter_recurse)                     \
    X(dbus_message_iter_next)

struct Lib {
#define NITID_DECLARE(f) decltype(&::f) f = nullptr;
    NITID_DBUS_FUNCS(NITID_DECLARE)
#undef NITID_DECLARE
};

const Lib* load_lib(std::string* error)
{
    static Lib lib;
    static std::string err;
    static const bool ok = [] {
        void* h = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
        if (!h) {
            err = "D-Bus is not installed (libdbus-1.so.3 not found)";
            return false;
        }
#define NITID_LOAD(f)                                                                                                  \
    lib.f = reinterpret_cast<decltype(&::f)>(dlsym(h, #f));                                                           \
    if (!lib.f) {                                                                                                      \
        err = "libdbus has no " #f;                                                                                    \
        return false;                                                                                                  \
    }
        NITID_DBUS_FUNCS(NITID_LOAD)
#undef NITID_LOAD
        return true;
    }();
    if (!ok && error) *error = err;
    return ok ? &lib : nullptr;
}

constexpr const char* kPath = "/org/mpris/MediaPlayer2";
constexpr const char* kRoot = "org.mpris.MediaPlayer2";
constexpr const char* kPlayer = "org.mpris.MediaPlayer2.Player";
constexpr const char* kProps = "org.freedesktop.DBus.Properties";
constexpr double kMinRate = 0.25, kMaxRate = 4.0;  // Player::set_speed's range

const char* kIntrospection = R"(<!DOCTYPE node PUBLIC "-//freedesktop//DTD D-BUS Object Introspection 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd">
<node>
  <interface name="org.freedesktop.DBus.Introspectable">
    <method name="Introspect"><arg name="xml_data" type="s" direction="out"/></method>
  </interface>
  <interface name="org.freedesktop.DBus.Peer">
    <method name="Ping"/>
  </interface>
  <interface name="org.freedesktop.DBus.Properties">
    <method name="Get"><arg name="interface_name" type="s" direction="in"/><arg name="property_name" type="s" direction="in"/><arg name="value" type="v" direction="out"/></method>
    <method name="GetAll"><arg name="interface_name" type="s" direction="in"/><arg name="properties" type="a{sv}" direction="out"/></method>
    <method name="Set"><arg name="interface_name" type="s" direction="in"/><arg name="property_name" type="s" direction="in"/><arg name="value" type="v" direction="in"/></method>
    <signal name="PropertiesChanged"><arg name="interface_name" type="s"/><arg name="changed_properties" type="a{sv}"/><arg name="invalidated_properties" type="as"/></signal>
  </interface>
  <interface name="org.mpris.MediaPlayer2">
    <method name="Raise"/>
    <method name="Quit"/>
    <property name="CanQuit" type="b" access="read"/>
    <property name="CanRaise" type="b" access="read"/>
    <property name="HasTrackList" type="b" access="read"/>
    <property name="Identity" type="s" access="read"/>
    <property name="DesktopEntry" type="s" access="read"/>
    <property name="SupportedUriSchemes" type="as" access="read"/>
    <property name="SupportedMimeTypes" type="as" access="read"/>
  </interface>
  <interface name="org.mpris.MediaPlayer2.Player">
    <method name="Next"/>
    <method name="Previous"/>
    <method name="Pause"/>
    <method name="PlayPause"/>
    <method name="Stop"/>
    <method name="Play"/>
    <method name="Seek"><arg name="Offset" type="x" direction="in"/></method>
    <method name="SetPosition"><arg name="TrackId" type="o" direction="in"/><arg name="Position" type="x" direction="in"/></method>
    <method name="OpenUri"><arg name="Uri" type="s" direction="in"/></method>
    <signal name="Seeked"><arg name="Position" type="x"/></signal>
    <property name="PlaybackStatus" type="s" access="read"/>
    <property name="Rate" type="d" access="readwrite"/>
    <property name="Metadata" type="a{sv}" access="read"/>
    <property name="Volume" type="d" access="readwrite"/>
    <property name="Position" type="x" access="read"/>
    <property name="MinimumRate" type="d" access="read"/>
    <property name="MaximumRate" type="d" access="read"/>
    <property name="CanGoNext" type="b" access="read"/>
    <property name="CanGoPrevious" type="b" access="read"/>
    <property name="CanPlay" type="b" access="read"/>
    <property name="CanPause" type="b" access="read"/>
    <property name="CanSeek" type="b" access="read"/>
    <property name="CanControl" type="b" access="read"/>
  </interface>
</node>
)";

// What packaging/desktop/nitid.desktop lists.
const std::vector<std::string> kMimeTypes = {
    "video/mp4",      "video/x-matroska", "video/webm",   "video/quicktime", "video/x-msvideo", "video/mpeg",
    "video/mp2t",     "video/x-flv",      "video/ogg",    "video/x-ogm+ogg", "video/x-ms-wmv",  "video/x-ms-asf",
    "video/3gpp",     "video/3gpp2",      "video/x-m4v",  "video/vnd.avi"};

std::string status(const MprisState& s)
{
    if (!s.has_source || s.ended) return "Stopped";
    return s.paused ? "Paused" : "Playing";
}

bool can_seek(const MprisState& s) { return s.has_source && !s.live && s.duration > 0; }
double volume(const MprisState& s) { return s.muted ? 0.0 : s.volume; }

std::string track_id(const MprisState& s)
{
    return s.has_source ? std::format("/org/nitid/track/{}", s.track) : "/org/mpris/MediaPlayer2/TrackList/NoTrack";
}

// The position now: the one published, plus the time played since.
double position_now(const MprisState& s)
{
    double p = s.position;
    if (s.has_source && !s.live && !s.paused && !s.ended) {
        p += std::chrono::duration<double>(std::chrono::steady_clock::now() - s.at).count() * s.speed;
        if (s.duration > 0) p = std::min(p, s.duration);
    }
    return std::max(0.0, p);
}

std::int64_t usec(double seconds) { return std::int64_t(std::llround(seconds * 1e6)); }

} // namespace

struct Mpris::Impl {
    std::string identity, desktop_entry, name;
    const Lib* d = nullptr;
    DBusConnection* conn = nullptr;
    std::thread thread;
    std::atomic<bool> stop{false};

    std::mutex mutex;  // guards state, commands
    MprisState state;
    std::vector<MprisCommand> commands;

    // D-Bus thread only
    MprisState sent;  // the state the last signals described
    bool sent_valid = false;

    // ---- writing values
    void basic(DBusMessageIter* it, int type, const void* v) { d->dbus_message_iter_append_basic(it, type, v); }
    void str(DBusMessageIter* it, const std::string& s)
    {
        const char* c = s.c_str();
        basic(it, DBUS_TYPE_STRING, &c);
    }
    void objpath(DBusMessageIter* it, const std::string& s)
    {
        const char* c = s.c_str();
        basic(it, DBUS_TYPE_OBJECT_PATH, &c);
    }
    template <class F> void container(DBusMessageIter* it, int type, const char* sig, F&& f)
    {
        DBusMessageIter sub;
        d->dbus_message_iter_open_container(it, type, sig, &sub);
        f(&sub);
        d->dbus_message_iter_close_container(it, &sub);
    }
    template <class F> void variant(DBusMessageIter* it, const char* sig, F&& f) { container(it, DBUS_TYPE_VARIANT, sig, f); }
    void v_str(DBusMessageIter* it, const std::string& s) { variant(it, "s", [&](DBusMessageIter* v) { str(v, s); }); }
    void v_bool(DBusMessageIter* it, bool b)
    {
        variant(it, "b", [&](DBusMessageIter* v) {
            dbus_bool_t x = b;
            basic(v, DBUS_TYPE_BOOLEAN, &x);
        });
    }
    void v_double(DBusMessageIter* it, double x)
    {
        variant(it, "d", [&](DBusMessageIter* v) { basic(v, DBUS_TYPE_DOUBLE, &x); });
    }
    void v_int64(DBusMessageIter* it, std::int64_t x)
    {
        variant(it, "x", [&](DBusMessageIter* v) {
            dbus_int64_t y = x;
            basic(v, DBUS_TYPE_INT64, &y);
        });
    }
    void v_strings(DBusMessageIter* it, const std::vector<std::string>& list)
    {
        variant(it, "as", [&](DBusMessageIter* v) {
            container(v, DBUS_TYPE_ARRAY, "s", [&](DBusMessageIter* a) {
                for (const auto& s : list) str(a, s);
            });
        });
    }
    template <class F> void dict_entry(DBusMessageIter* dict, const std::string& key, F&& value)
    {
        container(dict, DBUS_TYPE_DICT_ENTRY, nullptr, [&](DBusMessageIter* e) {
            str(e, key);
            value(e);
        });
    }
    void metadata(DBusMessageIter* it, const MprisState& s)
    {
        container(it, DBUS_TYPE_ARRAY, "{sv}", [&](DBusMessageIter* dict) {
            dict_entry(dict, "mpris:trackid", [&](DBusMessageIter* e) {
                variant(e, "o", [&](DBusMessageIter* v) { objpath(v, track_id(s)); });
            });
            if (!s.has_source) return;
            if (s.duration > 0) dict_entry(dict, "mpris:length", [&](DBusMessageIter* e) { v_int64(e, usec(s.duration)); });
            dict_entry(dict, "xesam:title", [&](DBusMessageIter* e) { v_str(e, s.title); });
            if (!s.url.empty()) dict_entry(dict, "xesam:url", [&](DBusMessageIter* e) { v_str(e, s.url); });
        });
    }

    // A property's value as a variant. false: no such property.
    bool property(DBusMessageIter* it, const std::string& iface, const std::string& prop, const MprisState& s)
    {
        if (iface == kRoot) {
            if (prop == "CanQuit") v_bool(it, true);
            else if (prop == "CanRaise") v_bool(it, false);
            else if (prop == "HasTrackList") v_bool(it, false);
            else if (prop == "Identity") v_str(it, identity);
            else if (prop == "DesktopEntry") v_str(it, desktop_entry);
            else if (prop == "SupportedUriSchemes") v_strings(it, {"file"});
            else if (prop == "SupportedMimeTypes") v_strings(it, kMimeTypes);
            else return false;
            return true;
        }
        if (iface == kPlayer) {
            if (prop == "PlaybackStatus") v_str(it, status(s));
            else if (prop == "Rate") v_double(it, s.speed);
            else if (prop == "Metadata") variant(it, "a{sv}", [&](DBusMessageIter* v) { metadata(v, s); });
            else if (prop == "Volume") v_double(it, volume(s));
            else if (prop == "Position") v_int64(it, usec(position_now(s)));
            else if (prop == "MinimumRate") v_double(it, kMinRate);
            else if (prop == "MaximumRate") v_double(it, kMaxRate);
            else if (prop == "CanGoNext") v_bool(it, s.can_next);
            else if (prop == "CanGoPrevious") v_bool(it, s.can_previous);
            else if (prop == "CanPlay" || prop == "CanPause") v_bool(it, s.has_source);
            else if (prop == "CanSeek") v_bool(it, can_seek(s));
            else if (prop == "CanControl") v_bool(it, true);
            else return false;
            return true;
        }
        return false;
    }

    const std::vector<std::string>& property_names(const std::string& iface)
    {
        static const std::vector<std::string> root = {"CanQuit",      "CanRaise",           "HasTrackList",     "Identity",
                                                      "DesktopEntry", "SupportedUriSchemes", "SupportedMimeTypes"};
        static const std::vector<std::string> player = {"PlaybackStatus", "Rate",        "Metadata",    "Volume",
                                                        "Position",       "MinimumRate", "MaximumRate", "CanGoNext",
                                                        "CanGoPrevious",  "CanPlay",     "CanPause",    "CanSeek",
                                                        "CanControl"};
        static const std::vector<std::string> none;
        return iface == kRoot ? root : iface == kPlayer ? player : none;
    }

    // ---- reading arguments
    bool read_string(DBusMessageIter* it, std::string& out)
    {
        const int t = d->dbus_message_iter_get_arg_type(it);
        if (t != DBUS_TYPE_STRING && t != DBUS_TYPE_OBJECT_PATH) return false;
        const char* c = nullptr;
        d->dbus_message_iter_get_basic(it, &c);
        out = c ? c : "";
        return true;
    }
    bool read_int64(DBusMessageIter* it, std::int64_t& out)
    {
        if (d->dbus_message_iter_get_arg_type(it) != DBUS_TYPE_INT64) return false;
        dbus_int64_t v = 0;
        d->dbus_message_iter_get_basic(it, &v);
        out = v;
        return true;
    }
    bool read_double(DBusMessageIter* it, double& out)
    {
        if (d->dbus_message_iter_get_arg_type(it) != DBUS_TYPE_DOUBLE) return false;
        d->dbus_message_iter_get_basic(it, &out);
        return true;
    }

    // ---- replies
    void send(DBusMessage* m)
    {
        if (!m) return;
        d->dbus_connection_send(conn, m, nullptr);
        d->dbus_message_unref(m);
    }
    void reply_error(DBusMessage* call, const char* name, const std::string& text)
    {
        if (!d->dbus_message_get_no_reply(call)) send(d->dbus_message_new_error(call, name, text.c_str()));
    }
    template <class F> void reply(DBusMessage* call, F&& write)
    {
        if (d->dbus_message_get_no_reply(call)) return;
        DBusMessage* r = d->dbus_message_new_method_return(call);
        if (!r) return;
        DBusMessageIter it;
        d->dbus_message_iter_init_append(r, &it);
        write(&it);
        send(r);
    }
    void reply_empty(DBusMessage* call)
    {
        reply(call, [](DBusMessageIter*) {});
    }

    void queue(MprisCommand c)
    {
        std::lock_guard lock(mutex);
        commands.push_back(std::move(c));
    }
    MprisState snapshot()
    {
        std::lock_guard lock(mutex);
        return state;
    }

    void handle(DBusMessage* m)
    {
        if (d->dbus_message_get_type(m) != DBUS_MESSAGE_TYPE_METHOD_CALL) return;
        const char* p = d->dbus_message_get_path(m);
        const char* i = d->dbus_message_get_interface(m);
        const char* mm = d->dbus_message_get_member(m);
        const std::string path = p ? p : "", iface = i ? i : "", member = mm ? mm : "";

        if (member == "Ping" && (iface.empty() || iface == "org.freedesktop.DBus.Peer")) return reply_empty(m);
        if (member == "Introspect" && (iface.empty() || iface == "org.freedesktop.DBus.Introspectable")) {
            // The object, and the folders above it (for tools that walk the tree from "/").
            std::string xml;
            const std::string full = kPath;
            if (path == full) xml = kIntrospection;
            else if (full.starts_with(path == "/" ? "/" : path + "/")) {
                const size_t from = path == "/" ? 1 : path.size() + 1;
                const std::string child = full.substr(from, full.find('/', from) - from);
                xml = "<node>\n  <node name=\"" + child + "\"/>\n</node>\n";
            } else {
                return reply_error(m, DBUS_ERROR_UNKNOWN_OBJECT, "No such object: " + path);
            }
            return reply(m, [&](DBusMessageIter* it) { str(it, xml); });
        }
        if (path != kPath) return reply_error(m, DBUS_ERROR_UNKNOWN_OBJECT, "No such object: " + path);

        DBusMessageIter args;
        const bool has_args = d->dbus_message_iter_init(m, &args);
        if (iface == kProps) {
            std::string want_iface, prop;
            if (!has_args || !read_string(&args, want_iface))
                return reply_error(m, DBUS_ERROR_INVALID_ARGS, "Expected an interface name");
            if (member == "GetAll") {
                const MprisState s = snapshot();
                return reply(m, [&](DBusMessageIter* it) {
                    container(it, DBUS_TYPE_ARRAY, "{sv}", [&](DBusMessageIter* dict) {
                        for (const auto& name : property_names(want_iface))
                            dict_entry(dict, name, [&](DBusMessageIter* e) { property(e, want_iface, name, s); });
                    });
                });
            }
            if (!d->dbus_message_iter_next(&args) || !read_string(&args, prop))
                return reply_error(m, DBUS_ERROR_INVALID_ARGS, "Expected a property name");
            if (member == "Get") {
                const MprisState s = snapshot();
                if (property_names(want_iface).empty() ||
                    std::ranges::find(property_names(want_iface), prop) == property_names(want_iface).end())
                    return reply_error(m, DBUS_ERROR_UNKNOWN_PROPERTY, "No such property: " + prop);
                return reply(m, [&](DBusMessageIter* it) { property(it, want_iface, prop, s); });
            }
            if (member == "Set") {
                if (want_iface != kPlayer || (prop != "Volume" && prop != "Rate"))
                    return reply_error(m, DBUS_ERROR_PROPERTY_READ_ONLY, "Read-only or unknown property: " + prop);
                DBusMessageIter v;
                double x = 0;
                if (!d->dbus_message_iter_next(&args) || d->dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_VARIANT)
                    return reply_error(m, DBUS_ERROR_INVALID_ARGS, "Expected a value");
                d->dbus_message_iter_recurse(&args, &v);
                if (!read_double(&v, x) || !std::isfinite(x)) return reply_error(m, DBUS_ERROR_INVALID_ARGS, "Expected a number (d)");
                queue({prop == "Volume" ? MprisCommand::SetVolume : MprisCommand::SetRate, x});
                return reply_empty(m);
            }
            return reply_error(m, DBUS_ERROR_UNKNOWN_METHOD, "No such method: " + member);
        }
        if (iface == kRoot || (iface.empty() && (member == "Raise" || member == "Quit"))) {
            if (member == "Raise") return reply_empty(m);  // CanRaise is false: nothing to do
            if (member == "Quit") {
                queue({MprisCommand::Quit});
                return reply_empty(m);
            }
            return reply_error(m, DBUS_ERROR_UNKNOWN_METHOD, "No such method: " + member);
        }
        if (iface == kPlayer || iface.empty()) {
            static const std::pair<const char*, MprisCommand::Kind> simple[] = {
                {"Play", MprisCommand::Play}, {"Pause", MprisCommand::Pause}, {"PlayPause", MprisCommand::PlayPause},
                {"Stop", MprisCommand::Stop}, {"Next", MprisCommand::Next},   {"Previous", MprisCommand::Previous}};
            for (const auto& [name, kind] : simple)
                if (member == name) {
                    queue({kind});
                    return reply_empty(m);
                }
            if (member == "Seek") {
                std::int64_t off = 0;
                if (!has_args || !read_int64(&args, off)) return reply_error(m, DBUS_ERROR_INVALID_ARGS, "Expected an offset (x)");
                queue({MprisCommand::SeekBy, double(off) / 1e6});
                return reply_empty(m);
            }
            if (member == "SetPosition") {
                std::string track;
                std::int64_t pos = 0;
                if (!has_args || !read_string(&args, track) || !d->dbus_message_iter_next(&args) || !read_int64(&args, pos))
                    return reply_error(m, DBUS_ERROR_INVALID_ARGS, "Expected a track id (o) and a position (x)");
                // The track id names the file open when the desktop read it; an old one is ignored (MPRIS says so).
                const std::string prefix = "/org/nitid/track/";
                if (track.starts_with(prefix)) {
                    MprisCommand c{MprisCommand::SetPosition, double(pos) / 1e6};
                    c.track = std::strtoull(track.c_str() + prefix.size(), nullptr, 10);
                    queue(std::move(c));
                }
                return reply_empty(m);
            }
            if (member == "OpenUri") {
                std::string uri;
                if (!has_args || !read_string(&args, uri)) return reply_error(m, DBUS_ERROR_INVALID_ARGS, "Expected a URI (s)");
                const std::string path = path_from_uri(uri);
                if (path.empty()) return reply_error(m, DBUS_ERROR_NOT_SUPPORTED, "Only local files (file://) can be opened");
                MprisCommand c{MprisCommand::OpenUri};
                c.text = path;
                queue(std::move(c));
                return reply_empty(m);
            }
        }
        reply_error(m, DBUS_ERROR_UNKNOWN_METHOD, "No such method: " + member);
    }

    // Signals for what changed since the last ones: PropertiesChanged, Seeked.
    void signal_changes()
    {
        const MprisState s = snapshot();
        if (!sent_valid) {
            sent = s;
            sent_valid = true;
            return;
        }
        std::vector<std::string> changed;
        if (status(s) != status(sent)) changed.push_back("PlaybackStatus");
        if (s.has_source != sent.has_source || s.track != sent.track || s.title != sent.title || s.url != sent.url ||
            s.duration != sent.duration)
            changed.push_back("Metadata");
        if (volume(s) != volume(sent)) changed.push_back("Volume");
        if (s.speed != sent.speed) changed.push_back("Rate");
        if (s.can_next != sent.can_next) changed.push_back("CanGoNext");
        if (s.can_previous != sent.can_previous) changed.push_back("CanGoPrevious");
        if (s.has_source != sent.has_source) changed.insert(changed.end(), {"CanPlay", "CanPause"});
        if (can_seek(s) != can_seek(sent)) changed.push_back("CanSeek");
        if (!changed.empty()) {
            if (DBusMessage* sig = d->dbus_message_new_signal(kPath, kProps, "PropertiesChanged")) {
                DBusMessageIter it;
                d->dbus_message_iter_init_append(sig, &it);
                str(&it, kPlayer);
                container(&it, DBUS_TYPE_ARRAY, "{sv}", [&](DBusMessageIter* dict) {
                    for (const auto& name : changed) dict_entry(dict, name, [&](DBusMessageIter* e) { property(e, kPlayer, name, s); });
                });
                container(&it, DBUS_TYPE_ARRAY, "s", [](DBusMessageIter*) {});
                send(sig);
            }
        }
        if (s.has_source && sent.has_source && s.track == sent.track && s.seeks != sent.seeks) {
            if (DBusMessage* sig = d->dbus_message_new_signal(kPath, kPlayer, "Seeked")) {
                DBusMessageIter it;
                d->dbus_message_iter_init_append(sig, &it);
                dbus_int64_t pos = usec(position_now(s));
                basic(&it, DBUS_TYPE_INT64, &pos);
                send(sig);
            }
        }
        sent = s;
    }

    void run()
    {
        while (!stop.load()) {
            if (!d->dbus_connection_read_write(conn, 50)) break;  // disconnected
            while (DBusMessage* m = d->dbus_connection_pop_message(conn)) {
                handle(m);
                d->dbus_message_unref(m);
            }
            signal_changes();
            d->dbus_connection_flush(conn);
        }
    }
};

Mpris::Mpris(std::string identity, std::string desktop_entry) : impl_(std::make_unique<Impl>())
{
    impl_->identity = std::move(identity);
    impl_->desktop_entry = std::move(desktop_entry);
}

Mpris::~Mpris()
{
    if (impl_->thread.joinable()) {
        impl_->stop = true;
        impl_->thread.join();
    }
    if (impl_->conn) {
        impl_->d->dbus_connection_close(impl_->conn);
        impl_->d->dbus_connection_unref(impl_->conn);
    }
}

bool Mpris::start(std::string* error)
{
    auto fail = [&](std::string why) {
        if (error) *error = std::move(why);
        return false;
    };
    // Only an existing session bus: never start one (libdbus could otherwise try dbus-launch).
    const char* addr = std::getenv("DBUS_SESSION_BUS_ADDRESS");
    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    std::error_code ec;
    if ((!addr || !*addr) && !(runtime && std::filesystem::exists(std::filesystem::path(runtime) / "bus", ec)))
        return fail("no desktop session bus");
    std::string why;
    impl_->d = load_lib(&why);
    if (!impl_->d) return fail(why);
    const Lib& d = *impl_->d;
    d.dbus_threads_init_default();
    DBusError err;
    d.dbus_error_init(&err);
    impl_->conn = d.dbus_bus_get_private(DBUS_BUS_SESSION, &err);
    if (!impl_->conn) {
        why = d.dbus_error_is_set(&err) ? err.message : "can't connect to the session bus";
        d.dbus_error_free(&err);
        return fail(why);
    }
    d.dbus_connection_set_exit_on_disconnect(impl_->conn, false);
    impl_->name = std::format("org.mpris.MediaPlayer2.nitid.instance{}", getpid());
    const int r = d.dbus_bus_request_name(impl_->conn, impl_->name.c_str(), DBUS_NAME_FLAG_DO_NOT_QUEUE, &err);
    if (r != DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER) {
        why = d.dbus_error_is_set(&err) ? err.message : "the name " + impl_->name + " is taken";
        d.dbus_error_free(&err);
        d.dbus_connection_close(impl_->conn);
        d.dbus_connection_unref(impl_->conn);
        impl_->conn = nullptr;
        return fail(why);
    }
    impl_->thread = std::thread([this] { impl_->run(); });
    return true;
}

const std::string& Mpris::bus_name() const { return impl_->name; }

void Mpris::publish(const MprisState& state)
{
    std::lock_guard lock(impl_->mutex);
    impl_->state = state;
}

std::vector<MprisCommand> Mpris::take_commands()
{
    std::lock_guard lock(impl_->mutex);
    return std::exchange(impl_->commands, {});
}

std::string path_from_uri(const std::string& uri)
{
    if (uri.starts_with("/")) return uri;
    if (!uri.starts_with("file://")) return {};
    std::string rest = uri.substr(7);
    const size_t slash = rest.find('/');  // "file://host/path": the host must be empty or localhost
    if (slash == std::string::npos) return {};
    const std::string host = rest.substr(0, slash);
    if (!host.empty() && host != "localhost") return {};
    rest = rest.substr(slash);
    std::string out;
    for (size_t i = 0; i < rest.size(); ++i) {
        if (rest[i] == '%' && i + 2 < rest.size() && std::isxdigit((unsigned char)rest[i + 1]) &&
            std::isxdigit((unsigned char)rest[i + 2])) {
            out += char(std::stoi(rest.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            out += rest[i];
        }
    }
    return out;
}

std::string uri_from_path(const std::string& path)
{
    std::error_code ec;
    std::string abs = std::filesystem::absolute(path, ec).string();
    if (ec) abs = path;
    std::string out = "file://";
    for (unsigned char c : abs) {
        if (std::isalnum(c) || c == '/' || c == '-' || c == '_' || c == '.' || c == '~') out += char(c);
        else out += std::format("%{:02X}", c);
    }
    return out;
}

} // namespace nitid_app
