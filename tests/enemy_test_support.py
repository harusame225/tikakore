"""Real enemy behavior used by the headless C++ harnesses (rendering excluded)."""
from pathlib import Path

def block(source, marker):
    start = source.index(marker)
    end = source.index("{", start) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]

def enemy_logic():
    source = (Path(__file__).resolve().parent.parent / "gameobject/enemy.cpp").read_text(encoding="utf-8-sig")
    return "\n".join(block(source, marker) for marker in (
        "namespace", "int enemy::contactDamage", "float enemy::getVisionRange", "float enemy::getChaseReleaseDistance",
        "uint64_t enemy::getDefeatTransportDelayMicroseconds",
        "void enemy::beginReturnHome", "TransportNavigation::Point enemy::getReturnHomeMove",
        "TransportNavigation::Point enemy::navigate", "const EnemySettings& enemy::getSettings",
        "const EnemyAttackSettings& enemy::getAttackSettings", "float enemy::updateIdleScan", "int enemy::selectChaseTarget",
        "uint64_t enemy::attackSpinDurationMicroseconds", "void enemy::updateAttackAnimation",
        "float enemy::attackSpinAngle", "int enemy::updateFollowerAttack", "float enemy::getChaseMoveDistance",
        "const std::vector<Vector3>& enemy::getSpawnPositions", "void enemy::init()"))
