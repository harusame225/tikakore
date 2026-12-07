"""入力と描画に関する仮想関数だけをスタブ化し、実際のプレイヤーの体力処理を使う。"""
from pathlib import Path
from enemy_test_support import block

root = Path(__file__).resolve().parent.parent

def player_model_scale_declaration():
    header = (root / 'system/HumanActor.h').read_text(encoding='utf-8-sig')
    return next(line.strip() for line in header.splitlines()
                if 'static constexpr float DEFAULT_MODEL_SCALE =' in line)

def player_health_logic():
    source = (root / 'gameobject/player.cpp').read_text(encoding='utf-8-sig')
    return '\n'.join(block(source, marker) for marker in (
        'const PlayerHealthSettings& player::getHealthSettings', 'void player::resetHealth',
        'void player::updateHealth', 'bool player::takeContactDamage',
        'float player::getHealthRatio', 'void player::init()')) + '\n' + (
        'void player::update(uint64_t) {}\nvoid player::draw(uint64_t) {}\nvoid player::dispose() {}\n')

def player_capsule_types():
    raw = (root / 'system/collision.h').read_bytes()
    try:
        collision = raw.decode('utf-8-sig')
    except UnicodeDecodeError:
        collision = raw.decode('cp932')
    return ('namespace GM31::GE::Collision {\n' + block(collision, 'struct BoundingCapsule') + ';\n}\n' + r'''
struct HumanActor {
    PLAYER_MODEL_SCALE_DECLARATION
    static float bodyRadius() { return 6.3f; }
    float standingHeight() const { return 58.275f; }
    void reset() {}
};
'''.replace('PLAYER_MODEL_SCALE_DECLARATION', player_model_scale_declaration()))

def player_capsule_logic():
    scene = (root / 'scene/WallScene.cpp').read_text(encoding='utf-8-sig')
    return '\n'.join(block(scene, marker) for marker in (
        'GM31::GE::Collision::BoundingCapsule WallScene::getPlayerCollisionCapsule',
        'GM31::GE::Collision::BoundingSphere WallScene::getPlayerFootprint'))
