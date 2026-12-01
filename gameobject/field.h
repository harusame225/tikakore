#pragma once

#include	<cstdint>
#include	<vector>
#include	<array>
#include	<span>
#include	<memory>
#include	"gameobject.h"
#include	"../system/commontypes.h"	
#include	"../system/IScene.h"
#include	"../system/CIndexBuffer.h"
#include	"../system/CVertexBuffer.h"
#include	"../system/CShader.h"
#include	"../system/CMaterial.h"
#include	"../system/CTexture.h"
#include	"../system/CPlaneMesh.h"
#include	"../system/CMeshRenderer.h"
#include	"../system/CPlane.h"
#include	"../system/collision.h"

struct RaisedFloorArea;

class field : public gameobject {
public:

	struct Face {					// 三角形のインデックスデータ
		int32_t		idx[3];
	};

	// ISceneのポインタを受け取るコンストラクタを追加
	field(IScene* scene) :gameobject(scene) {}

	void update(uint64_t delta) override;
	void draw(uint64_t delta) override;
	void draw(CShader& shader);
	void drawRaisedGeometryOnly();
	void init() override;
	void dispose() override;
	void setRaisedFloorAreas(std::span<const RaisedFloorArea> areas);
	bool setSealedFloorMask(std::span<const uint8_t> texels, uint32_t width, uint32_t height);

	Vector2 sizeXZ() const { return { m_sizex, m_sizez }; }

	void setsize(float sizex, float sizez) {
		m_sizex = sizex;
		m_sizez = sizez;
	}

	void setdivide(int divx, int divz) {
		m_divx = divx;
		m_divz = divz;
	}

	void makeundulationwithperlin(
		float min,					// 最小
		float max,					// 最大
		float scale,				// スケール
		float offsetx,				// オフセットX
		float offsetz);				// オフセットZ

	void makeundulationwithrandom(float min, float max);

	void makeplaneequatation();

	
	float GetHeight(Vector3 pos);	// 現在位置の高さ情報を取得する（全面検索）	
	float GetHeight2(Vector3 pos);	// 現在位置の高さ情報を取得する（簡単な枝刈り付き）
	int GetSquareNo(Vector3 pos);	// 何番目の四角形かを見つける
	
	bool GetFace(Vector3 pos, std::array<field::Face, 2>& retdata);// 指定した位置矩形内の三角形情報を２個分取得する	
	void GetFaceVertex(int triangleindex, std::array<Vector3, 3>& vertices);// 指定した三角形インデックスの頂点データを取得する
	 
	std::vector<Vector3> GetFieldPositionFromLine(GM31::GE::Collision::Line line);// 指定したマウス座標からフィールド座標を取得する

	std::array<Vector3, 4> GetCurrentCellVertices(const Vector3& pos);

private:
	ComPtr<ID3D11ShaderResourceView> m_sealedFloorMask;
	ComPtr<ID3D11Buffer> m_sealedFloorMaskConstants;

	// 描画の為の情報（見た目に関わる部分）
	CShader						m_Shader;					// シェーダー
	CMaterial					m_Material;					// マテリアル
	CTexture					m_Texture;					// テクスチャ

	// プレーンメッシュ
	CPlaneMesh					m_planemesh;
	CMeshRenderer				m_planerenderer;
	std::unique_ptr<CMeshRenderer> m_raisedFloorRenderer;

	// サイズ
	float						m_sizex{1000};
	float						m_sizez{1000};

	// 分割数
	int32_t						m_divx = 100;
	int32_t						m_divz = 100;

	// 平面の方程式情報
	std::vector<CPlane>			m_planeeq;
};