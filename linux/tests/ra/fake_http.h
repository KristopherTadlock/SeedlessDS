// A server of RetroAchievements inside the test, in the place of libcurl. It
// answers rcheevos' real client; the person, the game and the words are made up.
#pragma once

#include <string>

namespace fake_server {

extern const char *const USER, *const PASSWORD, *const TOKEN;

enum Mode {
    ANSWERS,
    GONE,       // no answer, at once
    SILENT,     // no answer until the client gives up
};

void reset();                       // as a new one: nobody has unlocked anything new
void set_mode(Mode mode);
void set_game(bool known, bool achievements = true);
// Requests with this text wait as in SILENT; "" for none.
void hold(const std::string &text);
// for what is waiting in SILENT: nothing, or the answer after all
void time_out();
void answer_late();
// How many requests had this text in the address or in what was posted.
int asked(const std::string &text);
int waiting();                      // requests without an answer
bool unlocked(int achievement);     // the server knows of it
int cancels();                      // calls of cancel_all()

}
