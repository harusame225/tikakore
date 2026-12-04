"""砂煙の寿命・発生数と、ゲーム中およびタイトルの対象への接続を検証する。"""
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
    if path.name not in ("WallScene.cpp", "TitleScene.cpp"):
        assert "m_dustParticles" not in path.read_text(encoding="utf-8-sig")
title = (root / "scene/TitleScene.cpp").read_text(encoding="utf-8-sig")
crossing = block(title, "void TitleScene::updateCrossing(")
assert crossing.count("m_dustParticles->EmitTrail(") == 1
assert "Dust::MOLE" in crossing and "Dust::PLAYER" not in title
assert "movingMicroseconds != 0" in crossing
assert "m_dustParticles->Clear();" in block(title, "void TitleScene::onEnter()")
assert "m_dustParticles->Update(deltatime);" in block(title, "void TitleScene::update(")
title_draw = block(title, "void TitleScene::draw(")
assert title_draw.count("m_dustParticles->Draw(view);") == 1
assert title_draw.index("m_dustParticles->Draw(view);") > title_draw.rindex("drawModels();")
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
print("Gameplay player/mole and title mole dust integration passed")
