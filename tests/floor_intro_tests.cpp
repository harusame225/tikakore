#include "../system/FloorIntro.h"
#include <cassert>
#include <limits>
#include <iostream>
int main() {
    FloorIntro intro;
    assert(!intro.isActive() && intro.opacity()==0);
    intro.start({.6f,1,.6f,72,.35f});
    assert(intro.isActive() && intro.opacity()==0);
    intro.updateMicroseconds(300000); assert(intro.opacity()==.5f);
    intro.updateMicroseconds(300000); assert(intro.opacity()==1);
    intro.updateMicroseconds(1000000); assert(intro.opacity()==1);
    intro.updateMicroseconds(300000); assert(intro.opacity()==.5f);
    intro.updateMicroseconds(300000); assert(!intro.isActive() && intro.opacity()==0);
    intro.start({.2f,.3f,.4f,96,.5f});
    intro.updateMicroseconds(100000); assert(intro.opacity()==.5f);
    assert(intro.getSettings().fontSize==96 && intro.getSettings().backgroundOpacity==.5f);
    intro.updateMicroseconds(std::numeric_limits<uint64_t>::max());
    assert(!intro.isActive());
    intro.start({0,0,0,48,0}); assert(!intro.isActive());
    intro.start({0,1,0,48,0}); assert(intro.isActive() && intro.opacity()==1);
    intro.updateMicroseconds(1000000); assert(!intro.isActive());
    intro.start({0,0,1,48,0}); assert(intro.opacity()==1);
    intro.updateMicroseconds(500000); assert(intro.opacity()==.5f);
    intro.reset(); assert(!intro.isActive());
    intro.start({-1,-2,-3,-1,2});
    assert(!intro.isActive() && intro.getSettings().fontSize==1 && intro.getSettings().backgroundOpacity==1);
    intro.start({std::numeric_limits<float>::infinity(),0,0,72,.35f});
    assert(!intro.isActive());
    std::cout<<"Floor intro fade timing, settings, zero/invalid durations and reset passed.\n";
}
