#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace GrassPlacement
{
    // ===== 草のサイズ・配置密度の調整 =====
    // 変更後はビルドし直してゲームを起動してください。

    // 草の最小の高さ
    constexpr float GRASS_MIN_HEIGHT = 13.0f;

    // 草の最大の高さ
    constexpr float GRASS_MAX_HEIGHT = 20.0f;

    // 草の基本配置密度：大きいほど増え、小さいほど減る
    // 実際の配置確率はパーリンノイズで変化し、8～90％に制限される
    constexpr float GRASS_DENSITY = 0.05f;

    // 全体の配置数を変えずに、草60％・白い花40％に振り分ける。
    constexpr float WHITE_FLOWER_RATIO = 0.4f;

    // マップ画像の1マス（50×50）を縦横2分割した区画の大きさ
    // ループの区画数と連動しているため、配置数は基本配置密度で調整する
    constexpr float CELL_SIZE = 25.0f;

    // 壁や配置禁止領域との間に確保する余白
    constexpr float CLEARANCE = 7.0f;

    // 配置を再現するための固定シード
    // この値を変えると草の配置パターンが変わる
    constexpr uint32_t SEED = 0x51A63u;

    enum class Kind { Grass, WhiteFlower };

    // 草または白い花1株分の配置情報
    struct Instance
    {
        float x, z;   // 地面上の位置
        float yaw;    // Y軸まわりの回転角度（ラジアン）
        float height; // 高さ
        float tint;   // 色の明るさの倍率
        Kind kind{Kind::Grass}; // 使用するモデル
    };

    // 整数を混ぜ合わせて、疑似乱数の元になる値を作る
    inline uint32_t hash(uint32_t value)
    {
        value ^= value >> 16;
        value *= 0x7feb352du;
        value ^= value >> 15;
        value *= 0x846ca68bu;
        return value ^ (value >> 16);
    }

    // シードから0以上1未満の疑似乱数を作る
    inline float random(uint32_t seed)
    {
        return (hash(seed) >> 8) * (1.0f / 16777216.0f);
    }

    // 格子点ごとの勾配を使い、パーリンノイズの計算に必要な値を求める
    inline float gradient(int x, int z, float dx, float dz, uint32_t seed)
    {
        const auto h = hash(
            uint32_t(x) * 0x9e3779b9u ^
            uint32_t(z) * 0x85ebca6bu ^
            seed
        ) & 7;

        const float u = h < 4 ? dx : dz;
        const float v = h < 4 ? dz : dx;

        return ((h & 1) ? -u : u) + ((h & 2) ? -v : v);
    }

    // 位置に応じて滑らかに変化する2次元パーリンノイズを求める
    inline float perlin(float x, float z, uint32_t seed = SEED)
    {
        // 現在位置を囲む格子と、格子内での相対位置
        const int ix = int(std::floor(x));
        const int iz = int(std::floor(z));
        const float dx = x - ix;
        const float dz = z - iz;

        // 格子の境界で値が滑らかにつながる補間係数
        const auto fade = [](float t)
            {
                return t * t * t * (t * (t * 6 - 15) + 10);
            };

        // 2つの値を補間する
        const auto mix = [](float a, float b, float t)
            {
                return a + (b - a) * t;
            };

        // 周囲4つの格子点の値をX方向、Z方向の順に補間する
        return mix(
            mix(
                gradient(ix, iz, dx, dz, seed),
                gradient(ix + 1, iz, dx - 1, dz, seed),
                fade(dx)
            ),
            mix(
                gradient(ix, iz + 1, dx, dz - 1, seed),
                gradient(ix + 1, iz + 1, dx - 1, dz - 1, seed),
                fade(dx)
            ),
            fade(dz)
        );
    }

    // 配置を増減せず、固定シードで種類だけをランダムに割り当てる。
    // 端数は最も近い整数に丸め、各マップで花が約40％になるようにする。
    inline void assignKinds(std::vector<Instance>& plants, uint32_t seed = SEED)
    {
        std::vector<size_t> order;
        order.reserve(plants.size());
        for (size_t i = 0; i < plants.size(); ++i)
        {
            plants[i].kind = Kind::Grass;
            order.push_back(i);
        }
        std::sort(order.begin(), order.end(), [seed](size_t a, size_t b)
        {
            const auto ha = hash(uint32_t(a) ^ seed ^ 0xf10a4u);
            const auto hb = hash(uint32_t(b) ^ seed ^ 0xf10a4u);
            return ha == hb ? a < b : ha < hb;
        });
        const auto count = static_cast<size_t>(std::round(plants.size() * WHITE_FLOWER_RATIO));
        for (size_t i = 0; i < count; ++i)
            plants[order[i]].kind = Kind::WhiteFlower;
    }

    // 草と白い花の配置情報を生成する
    // allowed(x, z, 余白) は、その場所に草を置ける場合にtrueを返す
    template<class Allowed>
    std::vector<Instance> generate(
        int /* stage：タイトルと全ステージで同じ設定を使う */,
        Allowed allowed,
        uint32_t seed = SEED)
    {
        std::vector<Instance> result;

        // -500～500の範囲を25単位の40×40区画に分ける
        for (int row = 0; row < 40; ++row)
        {
            for (int col = 0; col < 40; ++col)
            {
                // 区画ごとに固定の乱数の元を作る
                const uint32_t key = hash(uint32_t(row * 40 + col) ^ seed);

                // ジッターサンプリング：
                // 区画の中心から位置をランダムにずらし、規則的な並びを崩す
                const float x =
                    -500 + (col + 0.5f) * CELL_SIZE +
                    (random(key + 1) - 0.5f) * CELL_SIZE * 0.8f;

                const float z =
                    -500 + (row + 0.5f) * CELL_SIZE +
                    (random(key + 2) - 0.5f) * CELL_SIZE * 0.8f;

                // 大小2種類のノイズを混ぜ、草が密集する場所と少ない場所を作る
                const float noise =
                    perlin(x / 160, z / 160, seed) * 0.75f +
                    perlin(x / 65, z / 65, seed + 1) * 0.25f;

                // 基本配置密度にノイズを加え、配置確率を8～90％に制限する
                const float density = std::clamp(
                    GRASS_DENSITY + noise * 0.8f,
                    0.08f,
                    0.90f
                );

                // 配置確率の抽選に外れた場所、壁や拠点付近などの禁止場所は除外する
                if (random(key + 3) >= density || !allowed(x, z, CLEARANCE))
                    continue;

                // 回転・高さ・明るさをランダムに変えて配置情報を追加する
                result.push_back({
                    x,
                    z,
                    random(key + 4) * 6.283185307f, // 回転：0～360度未満
                    GRASS_MIN_HEIGHT + random(key + 5) *
                        (GRASS_MAX_HEIGHT - GRASS_MIN_HEIGHT),
                    0.85f + random(key + 6) * 0.25f // 明るさ：0.85～1.10未満
                    });
            }
        }

        assignKinds(result, seed);
        return result;
    }
}
