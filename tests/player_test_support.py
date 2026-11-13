"""Production player health methods; only input/rendering vtable entries are stubbed."""
from pathlib import Path
from enemy_test_support import block

root = Path(__file__).resolve().parent.parent

def player_health_logic():
    source = (root / 'gameobject/player.cpp').read_text(encoding='utf-8-sig')
    return '\n'.join(block(source, marker) for marker in (
        'const PlayerHealthSettings& player::getHealthSettings', 'void player::resetHealth',
        'void player::updateHealth', 'bool player::takeContactDamage',
        'float player::getHealthRatio', 'void player::init()')) + '\n' + (
        'void player::update(uint64_t) {}\nvoid player::draw(uint64_t) {}\nvoid player::dispose() {}\n')

def player_capsule_types():
    collision = (root / 'system/collision.h').read_text(encoding='cp932')
    return ('namespace GM31::GE::Collision {\n' + block(collision, 'struct BoundingCapsule') + ';\n}\n' + r'''
struct HumanActor {
    static float bodyRadius() { return 6.3f; }
    float standingHeight() const { return 58.275f; }
    void reset() {}
};
''')

def player_capsule_logic():
    scene = (root / 'scene/WallScene.cpp').read_text(encoding='utf-8-sig')
    return '\n'.join(block(scene, marker) for marker in (
        'GM31::GE::Collision::BoundingCapsule WallScene::getPlayerCollisionCapsule',
        'GM31::GE::Collision::BoundingSphere WallScene::getPlayerFootprint'))
