#pragma once
#include <time.h>

namespace NtpClock {
void begin();
void maintainConnection();
bool getTime(struct tm &localTime);
}
