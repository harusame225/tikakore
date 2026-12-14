#include "../system/DustParticles.h"
#include <cassert>
#include <iostream>
#include <limits>

std::size_t count(const Dust::Pool& pool)
{
    return std::count_if(pool.particles().begin(), pool.particles().end(),
        [](const auto& p) { return p.active; });
}

int main()
{
    int player{}, mole{};
    Dust::Pool pool;
    pool.emitTrail(&player, {}, {}, 10, Dust::PLAYER, 1000000);
    assert(count(pool) == 0);
    pool.emitTrail(&player, {}, {10, 0, 0}, 10, Dust::PLAYER, 0);
    assert(count(pool) == 0);

    // 壁に押し付けた入力・上下だけの移動・転送には煙を出さない。
    pool.emitTrail(&player, {}, {0, 100, 0}, 10, Dust::PLAYER, 100000);
    pool.emitTrail(&player, {}, {1000, 0, 0}, 10, Dust::PLAYER, 100000);
    pool.emitTrail(&player, {}, {std::numeric_limits<float>::quiet_NaN(), 0, 0},
        10, Dust::PLAYER, 100000);
    assert(count(pool) == 0);
    pool.emitTrail(&player, {}, {10, 0, 0}, 10, Dust::PLAYER, 100000);
    assert(count(pool) == 1);
    const auto initial = pool.particles()[0];
    assert(initial.velocity.x < 0 && initial.velocity.y > 0);
    assert(initial.lifetime >= 0.4f && initial.lifetime <= 0.8f);
    assert(initial.initialSize >= 4.8f && initial.initialSize <= 7.2f);
    pool.update(100000);
    const auto expanded = pool.particles()[0];
    assert(expanded.position.y > initial.position.y);
    assert(expanded.size() > initial.size());
    assert(expanded.alpha() > 0 && expanded.alpha() <= 0.4f);
    pool.update(300000);
    const auto fading = pool.particles()[0];
    if (fading.active) assert(fading.alpha() < expanded.alpha());
    pool.update(1000000);
    assert(count(pool) == 0);

    // 各個体の発生タイマーを分離し、描画回数には依存させない。
    pool.clear();
    pool.emitTrail(&player, {}, {1, 0, 0}, 10, Dust::PLAYER, 40000);
    pool.emitTrail(&mole, {}, {1, 0, 0}, 10, Dust::PLAYER, 40000);
    assert(count(pool) == 0);
    pool.emitTrail(&player, {1, 0, 0}, {2, 0, 0}, 10, Dust::PLAYER, 40000);
    assert(count(pool) == 1);
    const auto paused = pool.particles();
    pool.update(0);
    assert(pool.particles()[0].age == paused[0].age);

    // 30/60/120FPSで、同じ経過時間なら同じ数を生成する。
    for (int fps : {30, 60, 120})
    {
        pool.clear();
        uint64_t elapsed = 0;
        for (int i = 1; i <= fps; ++i)
        {
            const uint64_t next = uint64_t(i) * 1000000 / fps;
            pool.emitTrail(&player, {float(i - 1), 0, 0}, {float(i), 0, 0},
                10, Dust::PLAYER, next - elapsed);
            elapsed = next;
        }
        assert(count(pool) == 13);
    }
    // 更新を細かく分割しても、既存の煙の軌跡と消滅時刻が揃う。
    Dust::Pool whole, split;
    for (auto* p : {&whole, &split})
        p->emitTrail(&player, {}, {10, 0, 0}, 10, Dust::PLAYER, 100000);
    whole.update(200000);
    for (int i = 0; i < 20; ++i) split.update(10000);
    assert(std::abs(whole.particles()[0].position.x - split.particles()[0].position.x) < 0.0001f);
    assert(std::abs(whole.particles()[0].position.y - split.particles()[0].position.y) < 0.0001f);

    pool.clear();
    pool.emitTrail(&player, {}, {10, 0, 0}, 10, Dust::PLAYER, UINT64_MAX);
    assert(count(pool) <= Dust::MAX_EMISSIONS_PER_FRAME);
    for (int i = 0; i < 100; ++i)
        pool.emitTrail(&player, {}, {10, 0, 0}, 10, Dust::MOLE, 300000);
    assert(count(pool) == Dust::MAX_PARTICLES);
    pool.clear();
    assert(count(pool) == 0);
    pool.emitTrail(&player, {}, {10, 0, 0}, 10, Dust::PLAYER, 40000);
    assert(count(pool) == 0);

    Dust::Pool digging;
    digging.emitDig({0, 10, 0}, 30, 0, 0, 0);
    assert(count(digging) == 0);
    digging.emitDig({0, 10, 0}, 30, 0, 0, 4);
    digging.emitDig({0, 10, 0}, 30, 0, 4, 8);
    assert(count(digging) == 8);
    assert(digging.particles()[0].velocity.x < 0 && digging.particles()[4].velocity.x > 0);
    assert(digging.particles()[0].position.y > 10);
    digging.update(900000);
    assert(count(digging) == 0);

    Dust::Pool small, large;
    small.emitTrail(&player, {}, {10, 0, 0}, 10, Dust::PLAYER, 100000);
    large.emitTrail(&mole, {}, {10, 0, 0}, 10, Dust::MOLE, 100000);
    assert(large.particles()[0].initialSize > small.particles()[0].initialSize);
    std::cout << "Movement dust lifecycle, emission rates and bounds passed\n";
}
