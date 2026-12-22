/* for a test of parts that need no screens */
#include "ui.h"

void ui_open(void) { }
void ui_key(int code, int pressed) { (void)code; (void)pressed; }
void ui_stick(float x, float y) { (void)x; (void)y; }
