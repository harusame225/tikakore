#include "ActorShadows.h"
#include <algorithm>
#include <cmath>
#include <cstring>

void ActorShadows::registerMesh(const std::string& id, const std::vector<VERTEX_3D>& vertices)
{
    if (vertices.empty()) return;
    Vector3 low = vertices.front().Position, high = low;
    for (const auto& vertex : vertices)
    {
        low = Vector3::Min(low, vertex.Position);
        high = Vector3::Max(high, vertex.Position);
    }
    const Vector3 half = (high - low) * 0.5f;
    m_bounds[id] = {Vector3(low.x + half.x, low.y, low.z + half.z), half.x, half.z};
}

void ActorShadows::beginFrame()
{
    for (auto& cell : m_cells) cell.clear();
}

void ActorShadows::addModel(const char* id, const SRT& pose)
{
    const auto found = m_bounds.find(id);
    if (found == m_bounds.end()) return;
    const auto& bounds = found->second;
    Vector3 feet = Vector3::Transform(bounds.feet, pose.GetMatrix());
    feet.y = (std::max)(feet.y, pose.pos.y); // Gameplay places model origins on their support surface.
    add(feet, bounds.halfWidth * std::abs(pose.scale.x),
        bounds.halfDepth * std::abs(pose.scale.z), pose.rot.y);
}

void ActorShadows::add(const Vector3& feet, float halfWidth, float halfDepth, float yaw)
{
    if (halfWidth < 0.01f || halfDepth < 0.01f) return;
    // Extend the penumbra past the model silhouette so it reads in the overhead view.
    const float width = halfWidth * 1.45f, depth = halfDepth * 1.45f;
    const float size = (std::max)(width, depth);
    const float x = feet.x + size * 0.14f, z = feet.z + size * 0.10f;
    const float c = std::cos(yaw), s = std::sin(yaw);
    const Footprint shadow{{x, feet.y, z, size}, {c / width, -s / width, s / depth, c / depth}};
    const auto cell = [](float coordinate)
    {
        return std::clamp(static_cast<int>(std::floor(coordinate / CELL_SIZE + GRID_SIZE / 2)), 0, GRID_SIZE - 1);
    };
    const int firstX = cell(x - size), lastX = cell(x + size);
    const int firstZ = cell(z - size), lastZ = cell(z + size);
    for (int row = firstZ; row <= lastZ; ++row)
        for (int col = firstX; col <= lastX; ++col)
            m_cells[row * GRID_SIZE + col].push_back(shadow);
}

bool ActorShadows::bind()
{
    // Header, then one (offset,count) per cell, then pairs of float4 per footprint.
    m_upload.resize(1 + m_cells.size());
    m_upload[0] = Vector4(1.0f / CELL_SIZE, GRID_SIZE / 2, GRID_SIZE, 1);
    for (size_t i = 0; i < m_cells.size(); ++i)
    {
        m_upload[i + 1] = Vector4(static_cast<float>(m_upload.size()), static_cast<float>(m_cells[i].size()), 0, 0);
        for (const auto& footprint : m_cells[i])
        {
            m_upload.push_back(footprint.center);
            m_upload.push_back(footprint.axes);
        }
    }
    if (m_upload.size() > m_capacity)
    {
        const UINT capacity = (std::max)(static_cast<UINT>(m_upload.size()), 2 * m_capacity);
        D3D11_BUFFER_DESC buffer{};
        buffer.ByteWidth = capacity * sizeof(Vector4);
        buffer.Usage = D3D11_USAGE_DYNAMIC;
        buffer.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        ComPtr<ID3D11Buffer> nextBuffer;
        auto* device = Renderer::GetDevice();
        if (FAILED(device->CreateBuffer(&buffer, nullptr, nextBuffer.GetAddressOf()))) return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
        desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        desc.Buffer.NumElements = capacity;
        ComPtr<ID3D11ShaderResourceView> nextView;
        if (FAILED(device->CreateShaderResourceView(nextBuffer.Get(), &desc, nextView.GetAddressOf()))) return false;
        m_buffer.Swap(nextBuffer);
        m_view.Swap(nextView);
        m_capacity = capacity;
    }
    auto* context = Renderer::GetDeviceContext();
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(m_buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return false;
    std::memcpy(mapped.pData, m_upload.data(), m_upload.size() * sizeof(Vector4));
    context->Unmap(m_buffer.Get(), 0);
    context->PSSetShaderResources(3, 1, m_view.GetAddressOf());
    return true;
}

void ActorShadows::unbind()
{
    ID3D11ShaderResourceView* none = nullptr;
    Renderer::GetDeviceContext()->PSSetShaderResources(3, 1, &none);
}
