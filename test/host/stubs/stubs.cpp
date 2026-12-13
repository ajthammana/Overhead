// Definitions behind the stub headers.
#include <Arduino.h>
#include <Preferences.h>
#include <vector>
unsigned long g_millis = 0;
std::map<std::string, std::string> &prefsStore() { static std::map<std::string, std::string> m; return m; }
std::vector<uint16_t> g_frame;  // last frame "flipped" to the panel
int g_w = 0, g_h = 0;
