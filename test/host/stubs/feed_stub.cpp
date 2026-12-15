// feed.cpp needs FreeRTOS; providers under test only need feedError().
#include "feed.h"
#include <cstdarg>
#include <cstdio>
char g_lastFeedError[128];
void feedError(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(g_lastFeedError, sizeof(g_lastFeedError), fmt, ap);
  va_end(ap);
}
