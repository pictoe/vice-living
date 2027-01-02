// Vice Living - the people who work at your businesses (v1.23): hired by name, each with a job, a skill and a wage.
// Kept in businesses.ini: staff.<place id>=role:skill:paydays:unpaid:name:mood:raise:pay:found:talk:trained;...  The sums are businesses.cpp's.
// (v1.30) They have a character: a trait that follows from the name, a mood, and now and then something to say about their pay.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace util { struct Ini; }

namespace staff {
enum Role { Counter = 0, Stock = 1, Guard = 2, kRoles = 3 };
struct Worker {
    std::string name;
    int role = Counter, skill = 1;  // 1 to 5
    int days = 0;    // paydays worked since the last step up
    int unpaid = 0;  // paydays in a row without their wage
    int mood = 60;   // 0 to 100 (v1.30)
    int raise = 0;   // asked for more money: so many paydays left to answer
    int pay = 100;   // percent of the usual wage
    int found = 0;   // a hand in the till: 0 nobody knows, 1 forgiven and honest since, 2 caught, and you haven't said anything yet
    int talk = -1, trained = -1;  // the day you last had a word with them, or paid for a course
};
enum Trait { Plain, Charming, Quick, Loyal, Sticky, Short, Tidy };
constexpr int kTopPay = 130;
Trait trait(const std::string& name);        // the same person is the same everywhere
const char* says(const Worker& w);           // what people say about them; about a thief no more than a hint
const char* feels(const Worker& w);          // their mood in a word
int learnDays(const Worker& w);              // paydays till they're a step better
int quitsAfter(const Worker& w);             // unpaid paydays they put up with
int stolenPercent(const std::vector<Worker>& w);  // of the takings, that nobody tells you about
constexpr int kTopSkill = 5, kLearn = 6;  // a step up every kLearn paydays

bool woman(const std::string& name);         // by the first name: who stands there when you come by (crew.cpp)
const char* roleName(int role);              // "Counter", "Stockroom", "Security"
std::string what(const Worker& w);           // what they do for the place, in a few words
int places(int level);                       // how many a place of that level has work for
std::vector<Worker> at(const util::Ini& ini, const std::string& id);
void set(util::Ini& ini, const std::string& id, const std::vector<Worker>& w);
int64_t wage(const Worker& w, int64_t base);  // a day; base: the place's own daily income
int64_t wages(const std::vector<Worker>& w, int64_t base);
int takingsPercent(const std::vector<Worker>& w);  // what the counter adds
int savedPercent(const std::vector<Worker>& w);    // running costs the stockroom saves
int extraDays(const std::vector<Worker>& w);       // paydays longer that a restock lasts
int guardPercent(const std::vector<Worker>& w);    // chance that trouble is stopped
// Who is looking for work there today: the same people all day, others tomorrow. Nobody who works there already.
std::vector<Worker> applicants(const std::string& id, int date, const std::vector<Worker>& hired, int better = 0);  // better: points on their skill roll
}  // namespace staff
