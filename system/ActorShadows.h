#pragma once

#include "renderer.h"
#include "transform.h"
#include <array>
#include <string>
#include <unordered_map>
#include <vector>

// Gameplay receivers read only the footprints overlapping their patch of the stage.
class ActorShadows
{
public:
    void registerMesh(const std::string& id, const std::vector<VERTEX_3D>& vertices);
    void beginFrame();
    void addModel(const char* id, const SRT& pose);
    void add(const Vector3& feet, float halfWidth, float halfDepth, float yaw);
    bool bind();
    static void unbind();

private:
    struct Bounds { Vector3 feet; float halfWidth, halfDepth; };
    struct Footprint { Vector4 center; Vector4 axes; };
    static constexpr int GRID_SIZE = 16;
    static constexpr float CELL_SIZE = 64.0f;
    std::unordered_map<std::string, Bounds> m_bounds;
    std::array<std::vector<Footprint>, GRID_SIZE * GRID_SIZE> m_cells;
    std::vector<Vector4> m_upload;
    ComPtr<ID3D11Buffer> m_buffer;
    ComPtr<ID3D11ShaderResourceView> m_view;
    UINT m_capacity{};
};
