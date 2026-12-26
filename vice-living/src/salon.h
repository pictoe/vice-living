// salon.cpp: haircuts, colours, nails and tattoos from the salon stay on (v1.22).
#pragma once
#include <cstdint>
#include <string>
namespace salon {
void tick(double now);
void chose(uint32_t id, char who = 0);     // (who: the lead it's for, 0 the one you play) sold, or asked for again: this one is on from now
void undo(uint32_t id, char who = 0);      // it didn't go on: the one before it counts again
void theirs(uint32_t cat);   // the Character Creator keeps that part now
bool wears(uint32_t id);     // kept on the lead you play
bool canTakeOff(uint32_t id);  // a tattoo, nails, brow gel, chest hair (a haircut is changed for another one)
void takeOff(uint32_t id);   // posts the job, says how it went
std::string lab();
}  // namespace salon
