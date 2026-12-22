// The files of RetroAchievements: its settings, who is signed in, and the
// server of the tests.
#pragma once

#include <string>

namespace ra {

// ra_settings.xml of the app. `rich_presence` has no row there either.
struct Settings {
    bool enabled = false, notifications = true, sound = true, rich_presence = true;
    bool encore = false, unofficial = false, spectator = false, show_rich_presence = false;
};

Settings load_settings(const std::string &folder);
// Other values of the file stay.
bool save_settings(const std::string &folder, const Settings &settings);

// The token that the server gives for a password, which is not kept. The file
// is ~/.config/seedlessds/ra_token, two lines, readable by its owner only. The
// app keeps both in the encrypted preferences of Android.
struct Login {
    std::string user, token;
    explicit operator bool() const { return !user.empty() && !token.empty(); }
};

Login load_login(const std::string &home);
bool save_login(const std::string &home, const Login &login);
void delete_login(const std::string &home);

// ra_host_override.xml of the app: a server on this device, for tests. Empty
// for the real one, and for everything that is not plain HTTP to a port of
// 127.0.0.1 or localhost.
std::string load_host(const std::string &folder);
std::string valid_host(const std::string &text);

// Overwrites the text before it is given back.
void wipe(std::string &text);

}
