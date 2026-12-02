"""Compile the actual distance-driven gait and check the rig's limb labels."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent
source = (root / "gameobject/ChaseEnemy.cpp").read_text(encoding="utf-8-sig")
start = source.index("void ChaseEnemy::updateWalk(")
end = source.index("\nbool ChaseEnemy::touchesFollower", start)
method = source[start:end]
code = r'''
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cassert>
constexpr float PI=3.14159265358979323846f;
struct ChaseEnemy {
    struct { struct { float x=2; } scale; } m_srt;
    float m_walkPhase{}, m_walkStrength{};
    void updateWalk(uint64_t, float);
};
'''+method+r'''
int main() {
    ChaseEnemy a,b;
    a.updateWalk(100000,4);
    for (int i=0;i<10;++i) b.updateWalk(10000,0.4f);
    assert(std::abs(a.m_walkPhase-b.m_walkPhase)<1e-5);
    assert(std::abs(a.m_walkStrength-b.m_walkStrength)<1e-5);
    assert(a.m_walkStrength>0.8f && a.m_walkStrength<1);
    const float phase=a.m_walkPhase, strength=a.m_walkStrength;
    a.updateWalk(0,100);
    assert(a.m_walkPhase==phase && a.m_walkStrength==strength);
    a.updateWalk(1000000,0);
    assert(a.m_walkPhase==phase && a.m_walkStrength<0.0001f);
    for (int i=0;i<10000;++i) a.updateWalk(16667,3);
    assert(std::abs(a.m_walkPhase)<=PI && a.m_walkStrength<=1);
    ChaseEnemy bigger; bigger.m_srt.scale.x=4;
    bigger.updateWalk(100000,8);
    assert(std::abs(bigger.m_walkPhase-phase)<1e-5);
}
'''
with tempfile.TemporaryDirectory() as temp:
    cpp = Path(temp)/"gait.cpp"; exe = Path(temp)/"gait"
    cpp.write_text(code)
    subprocess.run(["g++","-std=c++20","-Wall","-Wextra","-Werror",str(cpp),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
uvs = [int(line.split()[1]) for line in (root/"assets/model/chase_mole.obj").read_text().splitlines() if line.startswith("vt ")]
assert set(uvs)=={0,1,2,3,4} and len(uvs)==2657
assert "m_walkPhase = m_walkStrength = 0" in source
print("Mole gait passed: resolved distance, frame partitioning, stopping, pause, scale and all four limb labels.")
