"""砂煙の寿命・発生数と、プレイヤーおよび地上のモグラだけへの接続を検証する。"""
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET

from enemy_test_support import block

root = Path(__file__).resolve().parent.parent
scene = (root / "scene/WallScene.cpp").read_text(encoding="utf-8-sig")
update = block(scene, "void WallScene::update(")
assert update.count("m_dustParticles.EmitTrail(") == 2
assert update.index("if (updatePauseMenu()) return;") < update.index("m_dustParticles.Update(")
assert update.index("if (m_floorIntro.isActive())") < update.index("m_dustParticles.Update(")
assert update.index("if (m_exitConfirmationOpen)") < update.index("m_dustParticles.Update(")
assert "m_player.get(), beforePlayerSrt.pos, resolvedPlayerSrt.pos" in update
assert update.index("m_player->setSRT(resolvedPlayerSrt);") < update.index("Dust::PLAYER")
chase = block(update, "for (auto& chaseEnemy : m_chaseEnemies)")
assert chase.index("if (!chaseEnemy->canTouchFollowers()) continue;") < chase.index("beforeChasePosition")
assert "chaseEnemy.get(), beforeChasePosition, chaseSrt.pos" in chase
assert "Dust::MOLE" in chase
assert "m_dustParticles.Clear();" in block(scene, "void WallScene::initializeStage(")
draw = block(scene, "void WallScene::draw(")
assert draw.index("drawStagePuzzles();") < draw.index("m_dustParticles.Draw(")
for path in (root / "scene").glob("*.cpp"):
    if path.name != "WallScene.cpp":
        assert "m_dustParticles" not in path.read_text(encoding="utf-8-sig")
for path in root.glob("*.vcxproj*"):
    entries = [node.attrib.get("Include") for node in ET.parse(path).iter()]
    for name in ("system\\DustParticles.h", "system\\DustParticleSystem.h",
                 "system\\DustParticleSystem.cpp", "shader\\dustPS.hlsl"):
        assert entries.count(name) == 1, (path, name)

with tempfile.TemporaryDirectory(prefix="movement-dust-") as temporary:
    executable = Path(temporary) / "check"
    subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                    str(root / "tests/movement_dust_tests.cpp"), "-o", str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
print("Player and grounded mole dust integration passed")
