// doors.cpp: the game's own doors (v1.16, issue #9), read from its door registry with safe memory reads.
#pragma once
#include "kerosene.h"
#include <string>
#include <vector>

namespace doors {
struct Door {
    uint64_t id = 0, rec = 0, obj = 0;
    uint32_t flags = 0, handle = 0x1FFFF;
    float ratio = 0;
    Vector3 at{};
    bool placed = false;  // at is known (the door's object is streamed in)
};
std::vector<Door> all(bool loadedOnly);
std::vector<Door> around(const Vector3& p, float r);  // loaded doors within r m, nearest first
bool lockable(const Door& d);                         // a map door with a lock, not one that never opens
void request(uint64_t id, bool locked);               // _REQUEST_DOOR_FLAGS: lock bit
void setOpen(uint64_t id, float ratio);               // _SET_DOOR_OPEN_RATIO: 1 open, 0 shut
void tick(double now);                                // the keys to your homes and businesses
std::string lab(const std::string& sub, const std::string& arg);
// Every vehicle in the game's vehicle pool (tests, issue #10): the script's own lists miss some
struct PoolVeh { uint32_t slot = 0; uint64_t model = 0; Vector3 at{}; };
std::vector<PoolVeh> poolVehicles();
}  // namespace doors
