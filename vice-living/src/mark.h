// mark.h: one objective marker of ours on the map, that can move (v1.24, for more than one part since v1.28).
#pragma once
#include "engine.h"
#include "labels.h"
#include <string>

struct Mark {
    int blip = 0;
    void at(const Vector3& p, const char* icon, const std::string& name, const char* key = "crime_") {
        if (!engine::blips::available()) return;
        const engine::Vec3 v{p.x, p.y, p.z};
        if (blip && engine::blips::exists(blip)) { engine::blips::moveTo(blip, v); return; }
        const uint32_t i = labels::icon(icon);
        blip = engine::blips::addAt(v, labels::goThere(i));
        engine::blips::setIcon(blip, i);
        engine::blips::setPriority(blip, 10);
        labels::nameBlip(blip, std::string(key) + icon, name);
    }
    void off() { if (blip) engine::blips::remove(blip); blip = 0; }
};
