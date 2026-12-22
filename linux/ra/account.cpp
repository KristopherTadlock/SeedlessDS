#include "account.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "model/prefs_file.h"

namespace ra {

static std::string settings_path(const std::string &folder) { return folder + "/ra_settings.xml"; }

Settings load_settings(const std::string &folder)
{
    Settings s;
    PrefsFile file;
    file.load(settings_path(folder));
    s.enabled = file.get_boolean("enabled", s.enabled);
    s.notifications = file.get_boolean("notifications", s.notifications);
    s.sound = file.get_boolean("sound", s.sound);
    s.rich_presence = file.get_boolean("richPresence", s.rich_presence);
    s.encore = file.get_boolean("encore", s.encore);
    s.unofficial = file.get_boolean("unofficial", s.unofficial);
    s.spectator = file.get_boolean("spectator", s.spectator);
    s.show_rich_presence = file.get_boolean("showRichPresence", s.show_rich_presence);
    return s;
}

bool save_settings(const std::string &folder, const Settings &s)
{
    PrefsFile file;
    file.load(settings_path(folder));
    file.put_boolean("enabled", s.enabled);
    file.put_boolean("notifications", s.notifications);
    file.put_boolean("sound", s.sound);
    file.put_boolean("richPresence", s.rich_presence);
    file.put_boolean("encore", s.encore);
    file.put_boolean("unofficial", s.unofficial);
    file.put_boolean("spectator", s.spectator);
    file.put_boolean("showRichPresence", s.show_rich_presence);
    return file.save(settings_path(folder));
}

static std::string token_path(const std::string &home) { return home + "/ra_token"; }

Login load_login(const std::string &home)
{
    Login login;
    int file = open(token_path(home).c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (file < 0)
        return login;
    struct stat info;
    if (fstat(file, &info) == 0 && (info.st_mode & 077) != 0)
        fchmod(file, 0600); // copied by hand, perhaps
    char text[1024];
    ssize_t size = read(file, text, sizeof text);
    close(file);
    if (size <= 0)
        return login;
    const std::string all(text, static_cast<size_t>(size));
    explicit_bzero(text, sizeof text);
    const size_t first = all.find('\n'), second = first == std::string::npos ? first : all.find('\n', first + 1);
    if (second == std::string::npos)
        return login;
    login.user = all.substr(0, first);
    login.token = all.substr(first + 1, second - first - 1);
    return login;
}

bool save_login(const std::string &home, const Login &login)
{
    std::string text = login.user + "\n" + login.token + "\n";
    const bool good = write_file(token_path(home), text, 0600);
    wipe(text);
    return good;
}

void delete_login(const std::string &home) { unlink(token_path(home).c_str()); }

std::string valid_host(const std::string &text)
{
    static const char scheme[] = "http://";
    const size_t from = text.find_first_not_of(" \t\r\n"), to = text.find_last_not_of(" \t\r\n");
    if (from == std::string::npos || text.compare(from, sizeof scheme - 1, scheme) != 0)
        return "";
    const std::string rest = text.substr(from + sizeof scheme - 1, to + 1 - from - (sizeof scheme - 1));
    const size_t colon = rest.find(':');
    if (colon == std::string::npos)
        return "";
    std::string host = rest.substr(0, colon);
    std::transform(host.begin(), host.end(), host.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
    const size_t digits = strspn(rest.c_str() + colon + 1, "0123456789");
    const std::string port = rest.substr(colon + 1, digits), path = rest.substr(colon + 1 + digits);
    if ((host != "127.0.0.1" && host != "localhost") || port.empty() || port.size() > 5
        || (!path.empty() && path != "/" && path != "/dorequest.php"))
        return "";
    const int number = atoi(port.c_str());
    if (number < 1 || number > 65535)
        return "";
    return "http://" + host + ":" + std::to_string(number);
}

std::string load_host(const std::string &folder)
{
    PrefsFile file;
    file.load(folder + "/ra_host_override.xml");
    return valid_host(file.get_string("client_host", ""));
}

void wipe(std::string &text)
{
    if (!text.empty())
        explicit_bzero(text.data(), text.size());
    text.clear();
}

}
