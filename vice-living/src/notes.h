// Corner messages that don't fit ViceHook's box (v1.24): in a wider one, over as many lines as they need.
#pragma once
namespace notes {
void begin();  // from now on util::notify and util::toast ask here first
void frame();  // draws them; every frame
}  // namespace notes
