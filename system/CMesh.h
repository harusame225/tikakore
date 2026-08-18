#pragma once
#include	<vector>
#include	"renderer.h"

class CMesh {
protected:
	std::vector<VERTEX_3D>	m_vertices;		// 頂点座標群
	std::vector<uint32_t>	m_indices;		// インデックスデータ群
public:
	virtual ~CMesh() {

	}
	// 頂点データ取得
	const std::vector<VERTEX_3D>& GetVertices() const{
		return m_vertices;
	}

	// 頂点データ設定（起伏変更後にメッシュ本体へ書き戻す）
	void SetVertices(const std::vector<VERTEX_3D>& vertices) {
		m_vertices = vertices;
	}

	// インデックスデータ取得
	const std::vector<uint32_t>& GetIndices() const {
		return m_indices;
	}
};

