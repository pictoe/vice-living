// parts.cpp: each part of the mod runs on its own (v1.21): a fault in one rests that one, not the game.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <string>
namespace parts {
void run(const char* name, void (*fn)(double), double now);                      // one turn of a part, every frame
void job(const std::string& label, const std::function<void()>& fn);              // one job of the worker fiber
void aside(const char* what, const std::function<void()>& fn);                    // (v1.29) the same guard for a fiber of its own
// The furniture, safes and tools we put into the world, on disk: after a reload of the mods nobody would know them any more,
// and each would be made a second time inside the first. made() notes one, clearMade() takes away those of before the reload.
// hid: somebody of the game's we hid while you're home, shown again instead.
void made(uint64_t a, uint64_t b, uint64_t model, bool hid = false);
void moved(uint64_t a, uint64_t b, uint64_t model, const Vector3& was);  // one of the game's own, put out of the way: WAS is where it goes back to
void clearMade();
std::string lab(const std::string& sub, const std::string& arg);                  // "part", "part fault NAME"
// Done however the job ends, a fault included: `parts::End done{[] { g_working = false; }};` at its top.
template <class F> struct End { F f; ~End() { f(); } };
template <class F> End(F) -> End<F>;
// A busy mark that a job holds: the job captures what this returns, and the mark goes off when the job is done, stopped by a fault,
// skipped, or never got a place in the queue. (Set and cleared by hand, one refused job left it on for the whole session.)
template <class B> std::shared_ptr<void> held(B& b) { b = true; return {static_cast<void*>(&b), [](void* p) { *static_cast<B*>(p) = false; }}; }
inline std::shared_ptr<void> counted(std::atomic<int>& n) { ++n; return {static_cast<void*>(&n), [](void* p) { --*static_cast<std::atomic<int>*>(p); }}; }
// The world has been on the screen for a while (6 s): what's yours is put into it from then on, not into the middle of the game's own loading.
// watchWorld: the main loop, every frame.
void watchWorld(double now);
void gone();  // the file is unloaded (a reload): nothing of ours may be called any more
bool settled();
bool hidden();   // the screen is dark or the player is being swapped, this moment (v1.29)
// What to do when the part of that name has faulted, so that it doesn't rest with the player frozen or a camera of ours on.
void letGo(const char* name, void (*fn)());
}  // namespace parts
