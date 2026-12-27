// What the application needs from the device. Implemented by src/main.cpp and test/sim.cpp.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

void *bigAlloc(size_t n);  // PSRAM
void *bigRealloc(void *p, size_t n);
void bigFree(void *p);

uint32_t nowMs();
struct Clock { int year, month, day, hour, minute; bool valid; };
Clock platClock();
int platBattery();        // 0-100, -1 unknown
bool platCharging();
bool platIdleOk();        // false when a touch event is waiting
std::string sdRoot();     // "" when there is no card
std::string intRoot();    // "" when there is no internal partition
bool platRemountSd();
bool platSdRecover();     // true when the card had failed and works again: worth another try
void platQuiet();         // waits until the panel stops: storage and refresh do not mix well
bool platDiskInfo(const std::string &root, uint64_t &total, uint64_t &used);
void platRestart();       // through the bootloader, which is where M5Launcher comes in
void platPowerOff();      // the panel keeps its image
void logf_(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
