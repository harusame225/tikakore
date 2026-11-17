#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>
#include "../system/TransportNavigation.h"
#include "Stage.h"

// 自陣から固定壁を越えずに行ける範囲を調べ、描画と消滅判定で共有する。
class StageFloorMask
{
public:
	static constexpr int RESOLUTION = 400;

	void rebuild(float width, float depth, TransportNavigation::Point start,
		std::span<const TransportNavigation::Wall> walls)
	{
		m_halfWidth = width * 0.5f;
		m_halfDepth = depth * 0.5f;
		m_cellWidth = width / RESOLUTION;
		m_cellDepth = depth / RESOLUTION;
		m_texels.clear();
		if (width <= 0.0f || depth <= 0.0f || walls.empty()) return;

		m_texels.assign(RESOLUTION * RESOLUTION, SEALED);
		for (const auto& wall : walls) rasterizeWall(wall);

		std::vector<int> reached;
		reached.reserve(m_texels.size());
		const auto visit = [&](int index)
		{
			if (m_texels[index] != SEALED) return;
			m_texels[index] = OPEN;
			reached.push_back(index);
		};
		const int seed = findSeed(start);
		if (seed >= 0) visit(seed);
		for (size_t next = 0; next < reached.size(); ++next)
		{
			const int index = reached[next];
			const int x = index % RESOLUTION;
			const int z = index / RESOLUTION;
			if (x > 0) visit(index - 1);
			if (x + 1 < RESOLUTION) visit(index + 1);
			if (z > 0) visit(index - RESOLUTION);
			if (z + 1 < RESOLUTION) visit(index + RESOLUTION);
		}
		std::replace(m_texels.begin(), m_texels.end(), WALL, OPEN);
		if (std::find(m_texels.begin(), m_texels.end(), SEALED) == m_texels.end()) m_texels.clear();
	}

    // Stage 0 uses a deliberately disconnected set of safe floor islands.
    // The same mask drives rendering and follower abyss deaths.
    void rebuildFromAreas(float width, float depth,
        std::span<const PlayableFloorArea> areas)
    {
        m_halfWidth = width * 0.5f;
        m_halfDepth = depth * 0.5f;
        m_cellWidth = width / RESOLUTION;
        m_cellDepth = depth / RESOLUTION;
        m_texels.assign(RESOLUTION * RESOLUTION, SEALED);
        for (const auto& area : areas)
        {
            if (area.width <= 0.0f || area.depth <= 0.0f) continue;
            const float x0 = area.center.x - area.width * 0.5f;
            const float x1 = area.center.x + area.width * 0.5f;
            const float z0 = area.center.z - area.depth * 0.5f;
            const float z1 = area.center.z + area.depth * 0.5f;
            const int firstX = cellCoordinate(x0, m_halfWidth, m_cellWidth);
            const int lastX = cellCoordinate(x1, m_halfWidth, m_cellWidth);
            const int firstZ = cellCoordinate(z0, m_halfDepth, m_cellDepth);
            const int lastZ = cellCoordinate(z1, m_halfDepth, m_cellDepth);
            for (int z = firstZ; z <= lastZ; ++z)
                for (int x = firstX; x <= lastX; ++x)
                {
                    const auto center = cellCenter(x, z);
                    if (center.x >= x0 && center.x < x1 &&
                        center.z >= z0 && center.z < z1)
                        m_texels[z * RESOLUTION + x] = OPEN;
                }
        }
    }

    // Convert void tiles into rectangular XZ obstacles for transport routes.
    // Sampling at 25 units also represents all four quarters of a bridge tile.
    // Adjacent unsafe cells are merged so the waypoint planner stays small.
    std::vector<TransportNavigation::Wall> restrictedNavigationWalls(float step = 25.0f) const
    {
        std::vector<TransportNavigation::Wall> obstacles;
        if (m_texels.empty() || m_cellWidth <= 0.0f ||
            m_cellDepth <= 0.0f || step <= 0.0f) return obstacles;
        const int columns = static_cast<int>(std::round(2.0f * m_halfWidth / step));
        const int rows = static_cast<int>(std::round(2.0f * m_halfDepth / step));
        if (columns <= 0 || rows <= 0) return obstacles;
        std::vector<uint8_t> blocked(rows * columns, 0);
        std::vector<uint8_t> consumed(rows * columns, 0);
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < columns; ++c)
            {
                const TransportNavigation::Point center{
                    -m_halfWidth + (c + 0.5f) * step,
                    -m_halfDepth + (r + 0.5f) * step
                };
                blocked[r * columns + c] = isRestricted(center) ? 1 : 0;
            }
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < columns; ++c)
            {
                if (!blocked[r * columns + c] || consumed[r * columns + c]) continue;
                int maxWidth = columns - c;
                int bestWidth = 1, bestHeight = 1, bestArea = 0;
                for (int nextRow = r; nextRow < rows; ++nextRow)
                {
                    int available = 0;
                    for (int nextCol = c; nextCol < c + maxWidth; ++nextCol)
                    {
                        const int index = nextRow * columns + nextCol;
                        if (!blocked[index] || consumed[index]) break;
                        ++available;
                    }
                    maxWidth = available;
                    if (maxWidth == 0) break;
                    const int rectangleHeight = nextRow - r + 1;
                    if (maxWidth * rectangleHeight > bestArea)
                    {
                        bestArea = maxWidth * rectangleHeight;
                        bestWidth = maxWidth;
                        bestHeight = rectangleHeight;
                    }
                }
                for (int rr = r; rr < r + bestHeight; ++rr)
                    for (int cc = c; cc < c + bestWidth; ++cc)
                        consumed[rr * columns + cc] = 1;
                obstacles.push_back({
                    { -m_halfWidth + (c + bestWidth * 0.5f) * step,
                      -m_halfDepth + (r + bestHeight * 0.5f) * step },
                    0.0f, bestWidth * step, bestHeight * step
                });
            }
        return obstacles;
    }

	bool isRestricted(TransportNavigation::Point position) const
	{
		if (m_cellWidth <= 0.0f || m_cellDepth <= 0.0f) return false;
		if (!(std::abs(position.x) <= m_halfWidth && std::abs(position.z) <= m_halfDepth)) return true;
		return !m_texels.empty() && m_texels[cellIndex(position)] == SEALED;
	}

	const std::vector<uint8_t>& texels() const { return m_texels; }
	void clearInteriorMask() { m_texels.clear(); }

private:
	static constexpr uint8_t OPEN = 0;
	static constexpr uint8_t WALL = 1;
	static constexpr uint8_t SEALED = 255;
	float m_halfWidth{}, m_halfDepth{}, m_cellWidth{}, m_cellDepth{};
	std::vector<uint8_t> m_texels;

	static int cellCoordinate(float value, float halfSize, float cellSize)
	{
		return static_cast<int>(std::clamp((value + halfSize) / cellSize,
			0.0f, static_cast<float>(RESOLUTION - 1)));
	}

	int cellIndex(TransportNavigation::Point position) const
	{
		return cellCoordinate(position.z, m_halfDepth, m_cellDepth) * RESOLUTION +
			cellCoordinate(position.x, m_halfWidth, m_cellWidth);
	}

	TransportNavigation::Point cellCenter(int x, int z) const
	{
		return { (x + 0.5f) * m_cellWidth - m_halfWidth, (z + 0.5f) * m_cellDepth - m_halfDepth };
	}

	int findSeed(TransportNavigation::Point start) const
	{
		const int index = cellIndex(start);
		if (m_texels[index] != WALL) return index;

		// デバッグ中に壁を自陣へ動かした場合は、最も近い空きマスから調べる。
		int nearest = -1;
		float bestDistance = (std::numeric_limits<float>::max)();
		for (int i = 0; i < RESOLUTION * RESOLUTION; ++i)
		{
			if (m_texels[i] == WALL) continue;
			const auto offset = TransportNavigation::subtract(cellCenter(i % RESOLUTION, i / RESOLUTION), start);
			const float distance = offset.x * offset.x + offset.z * offset.z;
			if (distance >= bestDistance) continue;
			nearest = i;
			bestDistance = distance;
		}
		return nearest;
	}

	void rasterizeWall(const TransportNavigation::Wall& wall)
	{
		if (wall.width <= 0.0f || wall.depth <= 0.0f) return;
		const float c = std::cos(wall.rotationY), s = std::sin(wall.rotationY);
		const float absC = std::abs(c), absS = std::abs(s);
		const float halfWidth = wall.width * 0.5f, halfDepth = wall.depth * 0.5f;
		const float extentX = halfWidth * absC + halfDepth * absS;
		const float extentZ = halfWidth * absS + halfDepth * absC;
		const int firstX = cellCoordinate(wall.center.x - extentX, m_halfWidth, m_cellWidth);
		const int lastX = cellCoordinate(wall.center.x + extentX, m_halfWidth, m_cellWidth);
		const int firstZ = cellCoordinate(wall.center.z - extentZ, m_halfDepth, m_cellDepth);
		const int lastZ = cellCoordinate(wall.center.z + extentZ, m_halfDepth, m_cellDepth);
		const float halfCellX = m_cellWidth * 0.5f, halfCellZ = m_cellDepth * 0.5f;
		// 壁とマスの両方の軸を使い、斜めの壁も通路をまたがないようにする。
		// 境界に触れるだけのマスは壁扱いせず、90度回転の丸め誤差も除く。
		constexpr float tolerance = 0.0001f;
		const float limitX = extentX + halfCellX - tolerance;
		const float limitZ = extentZ + halfCellZ - tolerance;
		const float limitWidth = halfWidth + absC * halfCellX + absS * halfCellZ - tolerance;
		const float limitDepth = halfDepth + absS * halfCellX + absC * halfCellZ - tolerance;
		for (int z = firstZ; z <= lastZ; ++z)
			for (int x = firstX; x <= lastX; ++x)
			{
				const auto offset = TransportNavigation::subtract(cellCenter(x, z), wall.center);
				if (std::abs(offset.x) < limitX && std::abs(offset.z) < limitZ &&
					std::abs(offset.x * c - offset.z * s) < limitWidth &&
					std::abs(offset.x * s + offset.z * c) < limitDepth)
					m_texels[z * RESOLUTION + x] = WALL;
			}
	}
};
