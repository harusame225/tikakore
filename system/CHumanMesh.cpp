#include "commontypes.h"
#include "CHumanMesh.h"
#include "CHumanSkeleton.h"
#include <cmath>

// =============================================================
//  15個のカプセルで人型メッシュを生成（バインドポーズ = Aポーズ）
//   ・CHumanSkeleton のバインドポーズに合わせてカプセルを配置する
//   ・+X = 右 / -X = 左 / +Y = 上 / +Z = 前
//   ・rotZ が + のとき、カプセルの上端は -X（左）側へ倒れる
//   ・左右対称パーツは「X と rotZ の符号を反転」させるだけ
// =============================================================
void CHumanMesh::Init(Color color)
{
    // 既存のデータをクリア
    m_vertices.clear();
    m_indices.clear();

    // 全体的な分割数（軽くするなら小さくする）
    constexpr int divX = 16;
    constexpr int divY = 8;

    // ---------------- 体幹 ----------------
    // 頭（首の付け根 y=47 あたりから上）
    AddCapsule(15.0f, 5.0f, color, 0.0f, 65.0f, 0.0f, 0.0f, 0.0f, divX, divY, CHumanSkeleton::JOINT::JOINT_HEAD);
    // 背骨（胸から腹まで：y=62 ～ -2）
    AddCapsule(TORSO_RADIUS, 28.0f, color, 0.0f, 30.0f, 0.0f, 0.0f, 0.0f, divX, divY, CHumanSkeleton::JOINT::JOINT_SPINE);
    // 腰（骨盤：y=29 ～ -13）
    AddCapsule(16.0f, 10.0f, color, 0.0f, 8.0f, 0.0f, 0.0f, 0.0f, divX, divY, CHumanSkeleton::JOINT::JOINT_HIP);

    // ---------------- 腕 ----------------
    // 肩＝上腕（肩関節 (±20,42) → ひじ (±27,20)）
    AddCapsule(7.0f, 22.0f, color, -23.5f, 31.0f, 0.0f, -18.0f, 0.0f, divX, divY, CHumanSkeleton::JOINT::JOINT_SHOULDER_L);
    AddCapsule(7.0f, 22.0f, color, 23.5f, 31.0f, 0.0f, 18.0f, 0.0f, divX, divY, CHumanSkeleton::JOINT::JOINT_SHOULDER_R);

    // ひじ＝前腕（ひじ (±27,20) → 手首 (±32,3)）
    AddCapsule(6.0f, 14.0f, color, -29.5f, 11.0f, 0.0f, -16.0f, 0.0f, divX, divY, CHumanSkeleton::JOINT::JOINT_ELBOW_L);
    AddCapsule(6.0f, 14.0f, color, 29.5f, 11.0f, 0.0f, 16.0f, 0.0f, divX, divY, CHumanSkeleton::JOINT::JOINT_ELBOW_R);

    // こぶし（ほぼ球）
    AddCapsule(6.5f, 2.0f, color, -33.0f, -1.0f, 0.0f, -16.0f, 0.0f, divX, divY, CHumanSkeleton::JOINT::JOINT_FIST_L);
    AddCapsule(6.5f, 2.0f, color, 33.0f, -1.0f, 0.0f, 16.0f, 0.0f, divX, divY, CHumanSkeleton::JOINT::JOINT_FIST_R);

    // ---------------- 脚 ----------------
    // もも（股関節 (±9,0) → ひざ (±11,-38)）
    AddCapsule(9.0f, 24.0f, color, -10.0f, -19.0f, 0.0f, -3.0f, 0.0f, divX, divY, CHumanSkeleton::JOINT::JOINT_THIGH_L);
    AddCapsule(9.0f, 24.0f, color, 10.0f, -19.0f, 0.0f, 3.0f, 0.0f, divX, divY, CHumanSkeleton::JOINT::JOINT_THIGH_R);

    // ひざ＝すね（ひざ (±11,-38) → 足首 (±12,-72)）
    AddCapsule(7.0f, 22.0f, color, -11.5f, -54.0f, 0.0f, -2.0f, 0.0f, divX, divY, CHumanSkeleton::JOINT::JOINT_KNEE_L);
    AddCapsule(7.0f, 22.0f, color, 11.5f, -54.0f, 0.0f, 2.0f, 0.0f, divX, divY, CHumanSkeleton::JOINT::JOINT_KNEE_R);

    // 靴（X軸まわりに90度倒して前(+Z)を向かせる。後ろ向きなら -90 にする）
    AddCapsule(6.0f, 10.0f, color, -12.0f, -78.0f, 4.0f, 0.0f, 90.0f, divX, divY, CHumanSkeleton::JOINT::JOINT_SHOE_L);
    AddCapsule(6.0f, 10.0f, color, 12.0f, -78.0f, 4.0f, 0.0f, 90.0f, divX, divY, CHumanSkeleton::JOINT::JOINT_SHOE_R);
}

void CHumanMesh::AddCapsule(
    float radius, float cylinderHeight, Color color,
    float offsetX, float offsetY, float offsetZ,
    float rotZDegrees, float rotXDegrees,
    int divX, int divY, int joint)
{
    // 分割数の安全対策
    if (divX < 3) divX = 3;
    if (divY < 2) divY = 2;
    if (divY % 2 != 0) divY++;

    // ■ 現在の頂点数を取得（インデックスのオフセットとして使用）
    const auto indexOffset = static_cast<unsigned int>(m_vertices.size());

    const unsigned int halfY = divY / 2;
    const float halfHeight = cylinderHeight * 0.5f;
    const unsigned int divCyl = CYLINDER_DIVISIONS;

    // 回転計算の準備（X軸回転 → Z軸回転 の順で適用）
    const float radX = rotXDegrees * PI / 180.0f;
    const float cosX = std::cos(radX);
    const float sinX = std::sin(radX);

    const float radZ = rotZDegrees * PI / 180.0f;
    const float cosZ = std::cos(radZ);
    const float sinZ = std::sin(radZ);

    // ローカル座標 → 回転（平行移動なし）
    auto rotate = [&](float x, float y, float z, float& ox, float& oy, float& oz) {
        // X軸まわり
        float y1 = y * cosX - z * sinX;
        float z1 = y * sinX + z * cosX;
        // Z軸まわり
        ox = x * cosZ - y1 * sinZ;
        oy = x * sinZ + y1 * cosZ;
        oz = z1;
    };

    const auto addRing = [&](float r, float hNorm, float yLocal) {
        for (unsigned int x = 0; x <= (unsigned int)divX; x++) {
            float azimuth = (2.0f * PI * (float)x) / (float)divX;

            VERTEX_3D v{};

            // ローカル座標（原点中心・Y軸が高さ方向）
            float lx = r * std::cos(azimuth);
            float ly = yLocal;
            float lz = r * std::sin(azimuth);

            // 回転と平行移動を適用してワールド座標へ変換
            float wx, wy, wz;
            rotate(lx, ly, lz, wx, wy, wz);
            v.Position.x = wx + offsetX;
            v.Position.y = wy + offsetY;
            v.Position.z = wz + offsetZ;

            // ローカル法線 → 同じ回転を適用（平行移動は不要）
            float nx, ny, nz;
            rotate(lx, hNorm, lz, nx, ny, nz);
            v.Normal = Vector3(nx, ny, nz);
            v.Normal.Normalize();

            v.Diffuse = color;

            v.BoneIndex[0] = joint;
            v.BoneWeight[0] = 1.0f;
            m_vertices.emplace_back(v);
        }
    };

    // ---- 上半球 ----
    for (unsigned int y = 0; y <= halfY; y++) {
        float elevation = (PI * (float)y) / (float)divY;
        float r = radius * std::sin(elevation);
        float h = radius * std::cos(elevation);
        addRing(r, h, h + halfHeight);
    }

    // ---- 円柱側面 ----
    for (unsigned int i = 1; i < divCyl; i++) {
        float t = (float)i / (float)divCyl;
        float yPos = halfHeight - cylinderHeight * t;
        addRing(radius, 0.0f, yPos);
    }

    // ---- 下半球 ----
    for (unsigned int y = halfY; y <= (unsigned int)divY; y++) {
        float elevation = (PI * (float)y) / (float)divY;
        float r = radius * std::sin(elevation);
        float h = radius * std::cos(elevation);
        addRing(r, h, h - halfHeight);
    }

    // ---- インデックス生成 ----
    const unsigned int stacks = divY + CYLINDER_DIVISIONS;
    const unsigned int ringVerts = divX + 1;

    for (unsigned int y = 0; y < stacks; y++) {
        for (unsigned int x = 0; x < (unsigned int)divX; x++) {
            // インデックスにオフセットを足すことで、複数のカプセルを繋げずに独立させる
            unsigned int count = indexOffset + ringVerts * y + x;

            // 上三角形
            m_indices.emplace_back(count);
            m_indices.emplace_back(count + 1);
            m_indices.emplace_back(count + 1 + ringVerts);

            // 下三角形
            m_indices.emplace_back(count);
            m_indices.emplace_back(count + ringVerts + 1);
            m_indices.emplace_back(count + ringVerts);
        }
    }
}
