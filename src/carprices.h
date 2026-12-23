// What each vehicle costs, by model. The game has no prices for them. The numbers are our own, set by what sort of car each
// one is (what a real one like it goes for, roughly), so a luxury convertible isn't cheaper than an old hatchback.
// Not in here: boats go by their length, anything else by its category (garage.cpp).
#pragma once
#include <cstdint>

struct ModelPrice { const char* name; int64_t price; };
const ModelPrice kModelPrices[] = {
    // Super
    {"emerus", 1150000}, {"furia", 780000}, {"tempesta", 420000}, {"thrax", 1850000}, {"vitello", 640000},
    {"zorrusso", 1600000}, {"coquette4", 145000},
    // Sports
    {"banshee", 135000}, {"carbonizzare", 260000}, {"comet7", 185000}, {"cometretro", 240000}, {"coquette", 88000},
    {"elegy", 98000}, {"growler", 125000}, {"italirsx", 540000}, {"jugular", 128000}, {"neon", 165000},
    // Sports Classics
    {"cheetah2", 390000}, {"coquette2", 145000}, {"devanity", 64000}, {"impaler6", 42000}, {"infernus2", 460000},
    {"lasso", 38000}, {"mambagt", 420000}, {"manana", 24000}, {"parkland", 29000}, {"sentinelclassic2", 46000},
    {"stanier55", 52000}, {"sungrazer", 58000}, {"woodland", 27000}, {"wymankitcar", 34000},
    // Off-Road
    {"bandito", 9500}, {"bfinjection4", 21000}, {"bison4", 46000}, {"blast", 32000}, {"blazer4", 11500},
    {"dominatorbuggy", 68000}, {"marshall", 390000}, {"mesa", 34000}, {"outlaw", 28500}, {"swamp", 46000},
    {"verus", 13500}, {"wastelander", 95000},
    // Coupes and sedans
    {"akane", 27500}, {"animus", 41000}, {"arcturus", 38000}, {"asterope2", 24500}, {"blista2", 21500},
    {"bogan", 26000}, {"buffalo", 34000}, {"buffalo6", 62000}, {"chavosxs", 29500}, {"cypher", 74000},
    {"dominator7", 38500}, {"drafter", 86000}, {"emperor", 7500}, {"feroci", 14500}, {"fr36", 31500},
    {"futo", 13500}, {"greta", 36000}, {"grouse", 19500}, {"hermes", 68000}, {"hustler", 72000}, {"impaler5", 27000},
    {"intruder", 11500}, {"jubilee", 215000}, {"lowline", 48000}, {"meritlx", 33500}, {"paragon", 235000},
    {"penumbra", 17500}, {"penumbraff", 29500}, {"pmp700", 31500}, {"primo", 9500}, {"raiden", 118000},
    {"schafter3", 72000}, {"schafters", 58000}, {"schutzen", 64000}, {"slamvan", 34000}, {"stanier", 11500},
    {"stanierg2", 27500}, {"sugoi", 39500}, {"sultan", 28500}, {"tailgater2", 66000}, {"vectre", 71000},
    {"vigero3", 78000}, {"vstr", 92000}, {"willard", 6500}, {"windsor2", 365000}, {"zion2", 52000},
    // SUVs and pickups
    {"aleutian", 68000}, {"allander", 46000}, {"astron", 96000}, {"baller2", 54000}, {"baller8", 142000},
    {"bison", 28500}, {"bison1800", 39500}, {"bison3800", 64000}, {"bison900", 24500}, {"bobcatxl", 26500},
    {"caracara4x4", 78000}, {"cavalcade3", 92000}, {"contender", 88000}, {"crawler", 58000}, {"declasse500", 21500},
    {"dorado", 44500}, {"dubsta", 128000}, {"ganado", 36500}, {"granger", 42000}, {"granger3600lx", 79000},
    {"gresleyxt", 47500}, {"hellion", 39500}, {"kamacho", 72000}, {"landstalker2", 61000}, {"montagne", 38500},
    {"montagnepu", 41500}, {"montagnexl", 56500}, {"picador", 16500}, {"rancher", 14500}, {"rebel", 17500},
    {"reblagts", 86000}, {"reclaimer", 63000}, {"reclaimerclassic", 26500}, {"riata", 48500},
    {"riataclassic", 44000}, {"sandking_4dr", 74000}, {"sandkingxt", 78000}, {"toros", 225000}, {"walton", 12500},
    {"xls", 82000}, {"yosemite", 32500}, {"yosemite1500", 54500},
    // Motorcycles and bicycles
    {"alvinov1", 28500}, {"aphid", 4200}, {"avarus", 21500}, {"bmx", 350}, {"carbonrs", 23500},
    {"cliffhanger", 16500}, {"cruiser", 420}, {"crusher", 12500}, {"double", 17500}, {"eboost", 1100},
    {"enduro", 8500}, {"erode", 14500}, {"esskey", 11500}, {"fcr", 13500}, {"lectro", 24500}, {"lombike", 900},
    {"manchez", 9800}, {"mobilityscooter", 2600}, {"nightblade2", 26500}, {"nimbe", 3900}, {"pulsebike", 1600},
    {"ragno", 19500}, {"sanchez", 6800}, {"scorcher", 1250}, {"sfb1000", 18500}, {"sovereign107", 24500},
    {"tribike", 4800}, {"wheelchair", 600}, {"zombieb", 19500},
    // Muscle
    {"buccaneer", 26500}, {"chino", 34500}, {"deviant", 98000}, {"dominator", 36500}, {"dominator9", 82000},
    {"dominatorclassic", 74000}, {"gauntlet4", 67000}, {"gauntlet5", 88000}, {"phoenix", 38500}, {"ruiner", 24500},
    {"stallion", 46500}, {"transgressor", 58500}, {"tulip", 39500}, {"tulip2", 42500}, {"vamos", 48500},
    // Vans and buses
    {"bus2_dmg", 60000}, {"bus2_frag", 60000}, {"airbus", 165000}, {"boxville", 48500}, {"burrito", 27500},
    {"bus2", 240000}, {"coach", 285000}, {"journey", 34500}, {"minivan", 23500}, {"moocher", 19500},
    {"rentalbus", 72000}, {"rumpo", 26500}, {"shifter", 64000}, {"shuttle", 58500}, {"speedo", 28500},
    {"spritz", 31500}, {"taco", 62000}, {"trotter", 44500}, {"vivanite", 48500}, {"voyager", 33500},
    {"youga2", 18500}, {"yougaxl", 36500},
    // Industrial and utility
    {"baletrailer", 14000}, {"graintrailer", 38000}, {"muckspreader", 26000}, {"spreader", 18000}, {"airtug", 24000},
    {"benson", 72000}, {"biff", 118000}, {"bulldozer", 185000}, {"caddy", 8500}, {"caddy2", 6500}, {"crane", 340000},
    {"digger", 145000}, {"dump", 420000}, {"forklift", 28500}, {"furrowtc2350", 215000}, {"golfcarthotrod", 16500},
    {"guardiantx2", 125000}, {"hauler", 135000}, {"iota", 52000}, {"mb210", 58000}, {"mule", 64000},
    {"packer", 155000}, {"phantom3", 185000}, {"ripley", 95000}, {"rubble", 138000}, {"sprayer", 165000},
    {"telehandler", 88000}, {"tiptruck", 98000}, {"towtruck", 54000}, {"tractor2", 78000},
    // Boats a length can't price
    {"kayak", 850}, {"inflatableflamingo", 180}, {"inflatabletowring", 240},
    // Planes and helicopters
    {"216cstreamer", 780000}, {"dodo", 340000}, {"duster", 165000}, {"duster2", 240000}, {"dzy200", 520000},
    {"dzy80", 380000}, {"jet", 4800000}, {"jet2", 4200000}, {"mallard", 295000}, {"mammatus", 260000},
    {"nimbus", 3400000}, {"shamal", 2200000},
    {"buzzard", 1350000}, {"maverick", 780000}, {"seasparrow", 460000}, {"supervolito", 2400000}, {"swift", 1950000},
    {"volatus", 2600000},
};
