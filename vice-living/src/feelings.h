// feelings.h: how the one who lives with you feels about the two of you, and the evenings you plan together (v1.29).
#pragma once
#include <string>
namespace feelings {
enum class Moment { Talk, Hug, Sofa, Cook, Party, Out, Night, Police, Hurt, Snack, Kiss };  // what the two of you go through, as it happens
enum Level { Distant, Cool, Fine, Close, Inseparable };
void tick(double now);
void did(Moment m);
bool on();                 // "Feelings" in Settings, and somebody lives with you
std::string flip();        // the switch in Settings
int level();               // Level; Fine while it's off: everything as it was before there were feelings
int funOf(int by);         // what a moment together is worth to you now
void sitting();                       // you sit together, now and then while you do
std::string evening();     // where they expect you tonight ("Dinner at home, 19:00 to 23:00"), "" when nothing is planned
std::string request(const std::string& act, const std::string& arg);  // from the phone: feelings | gift|N | date|in, date|out | yes | no | calloff
std::string json();
std::string lab(const std::string& sub, const std::string& arg);
}  // namespace feelings
