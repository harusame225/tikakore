"""Exercise real delivery and follower creation code without DirectX rendering.

Compiles CollectibleItem/FollowerCar plus the actual WallScene delivery block,
spawn method, state declarations and reset statements with small engine stubs.
Requires Python 3 and g++; address/undefined sanitizers check vector growth.
Without /proc access, run with ASAN_OPTIONS=detect_leaks=0 to skip LeakSanitizer.
"""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent
scene = (root / "scene/WallScene.cpp").read_text(encoding="utf-8-sig")
header = (root / "scene/WallScene.h").read_text(encoding="utf-8-sig")


def block(source, marker):
    start = source.index(marker)
    opening = source.index("{", start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def declaration(name):
    return re.search(r"[^\n]*\b" + name + r"[^;]*;", header)[0]


spawn = block(scene, "void WallScene::spawnFollowerCars")
delivery = scene[scene.index("\t\tconst bool delivered ="):
                 scene.index("\n\t// 投擲中・待機中・収集アイテムへ接続中の車を隊列から除外する。")]
# The final brace closes the surrounding collectible loop, supplied by the harness.
assert delivery.rstrip().endswith("}")
delivery = delivery.rstrip()[:-1]
minimum = re.search(r"const int requiredFollowerCount =[^;]+;", scene)[0]
reset = block(scene, "void WallScene::resetGame()")
reset_growth = "\n".join(re.search(name + r"\.clear\(\);", reset)[0] for name in
                         ("m_followerCars", "m_followerCarStates", "m_followerAvoidSides"))
reset_growth += reset[reset.index("\tconst SRT initialPlayerSrt"):].rstrip()[:-1]

engine = r'''
#pragma once
#include <cstdint>
struct Vector3 {
    float x{}, y{}, z{};
    Vector3() = default;
    Vector3(float a, float b, float c) : x(a), y(b), z(c) {}
    Vector3 operator+(Vector3 v) const { return {x+v.x, y+v.y, z+v.z}; }
    Vector3 operator-(Vector3 v) const { return {x-v.x, y-v.y, z-v.z}; }
    Vector3 operator*(float k) const { return {x*k, y*k, z*k}; }
};
struct SRT { Vector3 pos{}, rot{}, scale{1,1,1}; };
struct IScene {};
class gameobject {
public:
    explicit gameobject(IScene* scene) : m_ownerscene(scene) {}
    virtual ~gameobject() = default;
    virtual void init() {}
    virtual void update(uint64_t) {}
    virtual void draw(uint64_t) {}
    virtual void dispose() {}
    SRT getSRT() const { return m_srt; }
    void setSRT(const SRT& srt) { m_srt = srt; }
protected:
    SRT m_srt;
    IScene* m_ownerscene;
};
'''

harness = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>
#include "gameobject/CollectibleItem.h"
#include "gameobject/FollowerCar.h"
struct enemy {};
struct field { float GetHeight2(Vector3) const { return 7.0f; } };
struct WallScene : IScene {
DECLARATIONS
    std::unique_ptr<field> m_field = std::make_unique<field>();
    std::unique_ptr<gameobject> m_player = std::make_unique<gameobject>(this);
    Vector3 m_playerRespawnPosition{-250,7,-250};
    void spawnFollowerCars(int count, const Vector3& center,
                           const Vector3& rotation, bool waitingForRecall);
    void resetFollowers() {
        const auto& followerSettings = FollowerCar::getSettings();
RESET
    }
    void deliver(CollectibleItem& item, const Vector3& resolvedTransportMove) {
        // Attachment geometry is unchanged and independent of the reward count.
        const auto getCollectibleAttachmentRadius = [](const CollectibleItem&) { return 20.0f; };
        for (auto* collectible : { &item }) {
MINIMUM
DELIVERY
        }
    }
};
SPAWN

void matchingSizes(const WallScene& scene) {
    assert(scene.m_followerCars.size() == scene.m_followerCarStates.size());
    assert(scene.m_followerCars.size() == scene.m_followerAvoidSides.size());
}

void completeDelivery(WallScene& scene, int required, int attached) {
    CollectibleItem item(&scene, required, required == 0
        ? CollectibleItem::VisualType::Humanoid : CollectibleItem::VisualType::DefeatedEnemy);
    item.init();
    SRT transform;
    transform.pos = scene.m_playerRespawnPosition + Vector3(100,0,0);
    item.setSRT(transform);
    const auto before = scene.m_followerCars.size();
    std::vector<FollowerCar*> originalCars;
    for (const auto& car : scene.m_followerCars) originalCars.push_back(car.get());
    for (int i = 0; i < attached; ++i) {
        assert(item.tryAttachFollower(static_cast<size_t>(i)));
        scene.m_followerCarStates[i].attachedCollectibleIndex = 0;
        scene.m_followerCarStates[i].isWaitingForRecall = false;
    }
    const size_t reward = static_cast<size_t>(item.getRequiredFollowerCount());
    assert(item.isTransporting());
    scene.deliver(item, {});
    assert(scene.m_followerCars.size() == before); // Still away from home.
    scene.deliver(item, {-100,0,0});
    assert(item.isDelivered());
    assert(scene.m_followerCars.size() == before + reward);
    matchingSizes(scene);
    for (size_t i = 0; i < before; ++i) assert(scene.m_followerCars[i].get() == originalCars[i]);
    for (int i = 0; i < attached; ++i) {
        assert(scene.m_followerCarStates[i].attachedCollectibleIndex == -1);
        assert(scene.m_followerCarStates[i].isWaitingForRecall);
    }
    for (size_t i = before; i < scene.m_followerCars.size(); ++i) {
        const auto& state = scene.m_followerCarStates[i];
        assert(!state.isThrown && state.isWaitingForRecall && state.attachedCollectibleIndex == -1);
        assert(state.throwTime == 0 && state.throwVelocity.x == 0 && state.throwVelocity.y == 0);
        assert(state.hasDamagedBossThisThrow.size() == scene.m_enemies.size());
        for (bool hit : state.hasDamagedBossThisThrow) assert(!hit);
        for (bool hit : state.hasDamagedBreakableWallThisThrow) assert(!hit);
        assert(scene.m_followerAvoidSides[i] == 0);
        const auto srt = scene.m_followerCars[i]->getSRT();
        assert(srt.pos.y == 7.0f);
        assert(std::hypot(srt.pos.x + 250, srt.pos.z + 250) <= FollowerCar::getSettings().followGroupRadius + 0.001f);
        assert(srt.scale.x == FollowerCar::getSettings().followerScale);
        // Added indices remain valid for attachments and per-enemy hit bookkeeping.
        CollectibleItem next(&scene, 1);
        next.init();
        assert(next.tryAttachFollower(i));
        assert(next.getAttachedFollowerIndices().front() == i);
        auto released = next.cancelTransportAndReleaseFollowers();
        assert(released.size() == 1 && released.front() == i);
        scene.m_followerCarStates[i].isWaitingForRecall = false;
        scene.m_followerCarStates[i].isThrown = true;
        scene.m_followerCarStates[i].hasDamagedBossThisThrow.back() = true;
    }
    for (int frame = 0; frame < 120; ++frame) scene.deliver(item, {});
    assert(scene.m_followerCars.size() == before + reward); // Reward only once.
}

int main() {
    WallScene scene;
    scene.m_enemies.resize(5);
    scene.resetFollowers();
    assert(scene.m_followerCars.size() == WallScene::FOLLOWER_CAR_INITIAL_COUNT);
    matchingSizes(scene);
    // Protect an unrelated follower's active state across vector reallocations.
    scene.m_followerCarStates[15].isThrown = true;
    scene.m_followerCarStates[15].throwTime = 9.0f;
    scene.m_followerCarStates[15].hasDamagedBossThisThrow[0] = true;
    scene.m_followerAvoidSides[15] = -1;
    completeDelivery(scene, 3, 3);
    completeDelivery(scene, 3, 4); // User example: four carriers still award three.
    completeDelivery(scene, 3, 6);
    completeDelivery(scene, 0, 2); // Normal item uses configured minimum (two).
    completeDelivery(scene, 0, 4);
    completeDelivery(scene, 7, 10); // Reads the minimum rather than hard-coding 2/3.
    assert(scene.m_followerCarStates[15].isThrown && scene.m_followerCarStates[15].throwTime == 9.0f);
    assert(scene.m_followerCarStates[15].hasDamagedBossThisThrow[0]);
    assert(scene.m_followerAvoidSides[15] == -1);

    const auto before = scene.m_followerCars.size();
    CollectibleItem cancelled(&scene, 3);
    cancelled.init();
    for (size_t i = 0; i < 3; ++i) assert(cancelled.tryAttachFollower(i));
    cancelled.cancelTransportAndReleaseFollowers();
    scene.deliver(cancelled, scene.m_playerRespawnPosition);
    assert(scene.m_followerCars.size() == before);
    for (size_t i = 0; i < 3; ++i) assert(cancelled.tryAttachFollower(i));
    auto cargoSrt = cancelled.getSRT();
    cargoSrt.pos = scene.m_playerRespawnPosition; // Already inside the arrival circle.
    cancelled.setSRT(cargoSrt);
    scene.deliver(cancelled, {});
    assert(scene.m_followerCars.size() == before + 3);
    scene.deliver(cancelled, {});
    assert(scene.m_followerCars.size() == before + 3);

    // A new game discards rewards and all old throw/attachment/collision states.
    scene.resetFollowers();
    assert(scene.m_followerCars.size() == WallScene::FOLLOWER_CAR_INITIAL_COUNT);
    matchingSizes(scene);
    for (const auto& state : scene.m_followerCarStates) {
        assert(!state.isThrown && !state.isWaitingForRecall && state.attachedCollectibleIndex == -1);
        for (bool hit : state.hasDamagedBossThisThrow) assert(!hit);
    }
    // Collect every item in the current map: 20 + seven x 2 + five x 3 = 49.
    for (int i = 0; i < 7; ++i) completeDelivery(scene, 0, 2);
    for (int i = 0; i < 5; ++i) completeDelivery(scene, 3, 4);
    assert(scene.m_followerCars.size() == 49);
    matchingSizes(scene);
    std::cout << "Delivery reward checks passed: minimum counts, overstaffing, one-time rewards, "
                 "cancel/reconnect, growth to 49, preserved states, base spawns and restart.\n";
}
'''

state_declarations = "\n".join(declaration(name) for name in
    ("BREAKABLE_WALL_COUNT", "FOLLOWER_CAR_INITIAL_COUNT", "m_followerCars", "m_enemies"))
state_declarations += "\n" + block(header, "struct FollowerCarState") + ";\n"
state_declarations += "\n".join(declaration(name) for name in ("m_followerCarStates", "m_followerAvoidSides"))
for marker, code in {"DECLARATIONS": state_declarations, "RESET": reset_growth,
                     "MINIMUM": minimum, "DELIVERY": delivery, "SPAWN": spawn}.items():
    harness = harness.replace(marker, code)

with tempfile.TemporaryDirectory(prefix="delivery-rewards-") as temporary:
    directory = Path(temporary)
    (directory / "gameobject").mkdir()
    (directory / "system").mkdir()
    (directory / "gameobject/gameobject.h").write_text(engine)
    for name in ("IScene.h", "commontypes.h"):
        (directory / "system" / name).write_text('#pragma once\n#include "../gameobject/gameobject.h"\n')
    for name in ("CollectibleItem.cpp", "CollectibleItem.h", "FollowerCar.cpp", "FollowerCar.h"):
        (directory / "gameobject" / name).write_bytes((root / "gameobject" / name).read_bytes())
    source = directory / "check.cpp"
    source.write_text(harness)
    executable = directory / "check"
    subprocess.run(["g++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
        "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-g", "-I", temporary,
        str(source), str(directory / "gameobject/CollectibleItem.cpp"),
        str(directory / "gameobject/FollowerCar.cpp"), "-o", str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
