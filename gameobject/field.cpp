#include	<cstdint>
#include	<vector>
#include	<cassert>
#include	<cmath>
#include	"field.h"	
#include	"../scene/Stage.h"
#include	"../system/commontypes.h"
#include	"../system/renderer.h"
#include	"../system/stb_perlin.h"
#include	"../system/RandomEngine.h"
#include <algorithm>
#include <utility>

namespace
{
    constexpr float FLOOR_DRAW_OFFSET = 0.2f;
    constexpr float RAISED_FLOOR_BRIGHTNESS = 0.9f;

    class RaisedFloorMesh : public CMesh
    {
    public:
        RaisedFloorMesh(Vector2 halfFieldSize, Vector2 cellsPerUnit)
            : m_halfFieldSize(halfFieldSize), m_cellsPerUnit(cellsPerUnit) {}

        void addFace(const std::array<Vector3, 4>& corners, float brightness, Vector2 uvInset = {})
        {
            const auto start = static_cast<uint32_t>(m_vertices.size());
            for (const auto& corner : corners)
            {
                VERTEX_3D vertex{};
                vertex.Position = corner;
                vertex.Normal = Vector3(0.0f, 1.0f, 0.0f);
                vertex.Diffuse = Color(brightness, brightness, brightness, 1.0f);
                vertex.TexCoord = Vector2(
                    (corner.x + m_halfFieldSize.x + uvInset.x) * m_cellsPerUnit.x,
                    (corner.z + m_halfFieldSize.y + uvInset.y) * m_cellsPerUnit.y);
                m_vertices.push_back(vertex);
            }
            m_indices.insert(m_indices.end(),
                { start, start + 2, start + 1, start, start + 3, start + 2 });
        }

    private:
        Vector2 m_halfFieldSize;
        Vector2 m_cellsPerUnit;
    };
}

void field::init() {

	m_srt.pos = Vector3(0, 0, 0);
	m_srt.scale = Vector3(1.0f, 1.0f, 1.0f);
	m_srt.rot = Vector3(0, 0, 0);

	// ステージ1と同じ岩肌を、すべてのマップの床に使う。
	m_Shader.Create("shader/vertexLightingVS.hlsl", "shader/caveFloorPS.hlsl");

	// マテリアル生成
	MATERIAL	mtrl;
	mtrl.Ambient = Color(0, 0, 0, 0);
	mtrl.Diffuse = Color(1, 1, 1, 1);
	mtrl.Emission = Color(0, 0, 0, 0);
	mtrl.Specular = Color(0, 0, 0, 0);
	mtrl.Shiness = 0;
	mtrl.TextureEnable = true;

	m_Material.Create(mtrl);

	// テクスチャロード
	bool sts = m_Texture.Load("assets/model/kenney-cave/Textures/floor-detail-a.png");
	assert(sts == true);

	m_planemesh.Init(m_divx, m_divz, 
		m_sizex, m_sizez,
		Color(1, 1, 1, 1), 
		Vector3(0,1,0),
		true);

	makeplaneequatation();

	m_planerenderer.Init(m_planemesh);
	setSealedFloorMask({}, 1, 1);
}

void field::setRaisedFloorAreas(std::span<const RaisedFloorArea> areas)
{
    m_raisedFloorRenderer.reset();
    if (areas.empty()) return;

    RaisedFloorMesh mesh({ m_sizex * 0.5f, m_sizez * 0.5f },
        { m_divx / m_sizex, m_divz / m_sizez });
    for (const auto& area : areas)
    {
        const float left = area.center.x - area.width * 0.5f;
        const float right = area.center.x + area.width * 0.5f;
        const float nearZ = area.center.z - area.depth * 0.5f;
        const float farZ = area.center.z + area.depth * 0.5f;
        const float topY = area.height + FLOOR_DRAW_OFFSET;
        const std::array<Vector3, 4> top{ {
            { left, topY, nearZ }, { right, topY, nearZ },
            { right, topY, farZ }, { left, topY, farZ }
        } };
        mesh.addFace(top, RAISED_FLOOR_BRIGHTNESS);

        // 隣の奈落で段差の側面が隠れないよう、段差タイルの少し内側をサンプリングする。
        constexpr float inset = 0.01f;
        const std::array<Vector2, 4> insetBySide{ {
            { 0.0f, inset }, { -inset, 0.0f }, { 0.0f, -inset }, { inset, 0.0f }
        } };
        for (size_t i = 0; i < top.size(); ++i)
        {
            const auto& a = top[i];
            const auto& b = top[(i + 1) % top.size()];
            // 床の材質を使い、垂直面を暗くして段差を表現する。
            mesh.addFace({ Vector3(a.x, 0.0f, a.z), Vector3(b.x, 0.0f, b.z), b, a },
                RAISED_FLOOR_BRIGHTNESS * 0.8f, insetBySide[i]);
        }
    }
    m_raisedFloorRenderer = std::make_unique<CMeshRenderer>();
    m_raisedFloorRenderer->Init(mesh);
}

bool field::setSealedFloorMask(std::span<const uint8_t> texels, uint32_t width, uint32_t height)
{
	constexpr uint8_t openFloor = 0;
	if (texels.empty())
	{
		texels = std::span<const uint8_t>(&openFloor, 1);
		width = height = 1;
	}
	if (width == 0 || height == 0 || texels.size() != static_cast<size_t>(width) * height) return false;
	struct MaskConstants
	{
		float scaleX, scaleZ;
		uint32_t width, height;
	};
	const MaskConstants mask{ static_cast<float>(width) / m_divx,
		static_cast<float>(height) / m_divz, width, height };
	// 橋の建設では寸法が変わらない。同じGPUリソースへ内容だけを書き戻す。
	if (m_sealedFloorMask && m_sealedFloorMaskConstants)
	{
		ComPtr<ID3D11Resource> resource;
		m_sealedFloorMask->GetResource(resource.GetAddressOf());
		ComPtr<ID3D11Texture2D> texture;
		if (SUCCEEDED(resource.As(&texture)))
		{
			D3D11_TEXTURE2D_DESC current{};
			texture->GetDesc(&current);
			if (current.Width == width && current.Height == height)
			{
				auto* context = Renderer::GetDeviceContext();
				context->UpdateSubresource(texture.Get(), 0, nullptr, texels.data(), width, 0);
				context->UpdateSubresource(m_sealedFloorMaskConstants.Get(), 0, nullptr, &mask, 0, 0);
				return true;
			}
		}
	}

	D3D11_TEXTURE2D_DESC textureDesc{};
	textureDesc.Width = width;
	textureDesc.Height = height;
	textureDesc.MipLevels = 1;
	textureDesc.ArraySize = 1;
	textureDesc.Format = DXGI_FORMAT_R8_UNORM;
	textureDesc.SampleDesc.Count = 1;
	textureDesc.Usage = D3D11_USAGE_DEFAULT;
	textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	const D3D11_SUBRESOURCE_DATA textureData{ texels.data(), width, 0 };
	auto* device = Renderer::GetDevice();
	ComPtr<ID3D11Texture2D> texture;
	ComPtr<ID3D11ShaderResourceView> view;
	if (FAILED(device->CreateTexture2D(&textureDesc, &textureData, texture.GetAddressOf())) ||
		FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, view.GetAddressOf()))) return false;

	D3D11_BUFFER_DESC bufferDesc{};
	bufferDesc.ByteWidth = sizeof(MaskConstants);
	bufferDesc.Usage = D3D11_USAGE_DEFAULT;
	bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	const D3D11_SUBRESOURCE_DATA bufferData{ &mask, 0, 0 };
	ComPtr<ID3D11Buffer> constants;
	if (FAILED(device->CreateBuffer(&bufferDesc, &bufferData, constants.GetAddressOf()))) return false;

	m_sealedFloorMask = std::move(view);
	m_sealedFloorMaskConstants = std::move(constants);
	return true;
}

void field::makeundulationwithperlin(
	float min,
	float max,
	float scale,
	float offsetx,
	float offsetz)
{
	std::vector<VERTEX_3D> vertices  = m_planemesh.GetVertices();
	const std::vector<uint32_t>& indices = m_planemesh.GetIndices();

	const int width = m_divx + 1;
	const int height = m_divz + 1;

	for (int i = 0; i < static_cast<int>(vertices.size()); ++i)
	{
		// 1次元から2次元へ変換
		int x = i % width;     // ← 幅で割る
		int z = i / width;      // ← こちらも幅で割る（何行目かを求める）

		// 浮動小数にしてスケール＆オフセット
		float fx = x * scale + offsetx;
		float fz = z * scale + offsetz;

		// 2Dノイズ（y=0に固定）
		float n = stb_perlin_noise3(fx, 0.0f, fz, 0, 0, 0); // [-1,1]

		// [-1,1] -> [0,1] -> [hMin, hMax]
		float h01 = (n + 1.0f) * 0.5f;
		float h = min + (max - min) * h01;

		vertices[i].Position.y = h;
	}

	for (int trianglenum = 0; trianglenum < indices.size() / 3; trianglenum++) {

		int idx0 = indices[trianglenum * 3 + 0];
		int idx1 = indices[trianglenum * 3 + 1];
		int idx2 = indices[trianglenum * 3 + 2];

		Vector3 normal;
		Vector3 edge01 = vertices[idx1].Position - vertices[idx0].Position;
		Vector3 edge02 = vertices[idx2].Position - vertices[idx0].Position;

		normal = edge01.Cross(edge02);
		normal.Normalize();

		vertices[idx0].Normal = normal;
		vertices[idx1].Normal = normal;
		vertices[idx2].Normal = normal;
	}

	m_planemesh.SetVertices(vertices);	// 当たり判定用にメッシュ本体へ書き戻す
	m_planerenderer.Modify(vertices); // 頂点バッファ更新

	// 平面の方程式を生成（全面）
	makeplaneequatation();
}


void field::update(uint64_t dt) {

}

void field::draw(uint64_t) {
	draw(m_Shader);
}

void field::draw(CShader& shader) {

	Matrix4x4 mtx = m_srt.GetMatrix();
	mtx._42 -= FLOOR_DRAW_OFFSET;
	Renderer::SetWorldMatrix(&mtx);

	shader.SetGPU();
	m_Material.SetGPU();
	m_Texture.SetGPU();

	auto* context = Renderer::GetDeviceContext();
	context->PSSetShaderResources(1, 1, m_sealedFloorMask.GetAddressOf());
	context->PSSetConstantBuffers(7, 1, m_sealedFloorMaskConstants.GetAddressOf());
	m_planerenderer.Draw();
	if (m_raisedFloorRenderer) m_raisedFloorRenderer->Draw();
	ID3D11ShaderResourceView* noMask = nullptr;
	ID3D11Buffer* noConstants = nullptr;
	context->PSSetShaderResources(1, 1, &noMask);
	context->PSSetConstantBuffers(7, 1, &noConstants);
}

void field::drawRaisedGeometryOnly()
{
	if (!m_raisedFloorRenderer) return;
	Matrix4x4 world = m_srt.GetMatrix();
	world._42 -= FLOOR_DRAW_OFFSET;
	Renderer::SetWorldMatrix(&world);
	m_raisedFloorRenderer->Draw();
}

void field::dispose() {

}

void field::makeundulationwithrandom(float min, float max)
{
	std::vector<VERTEX_3D> vertices = m_planemesh.GetVertices();
	const std::vector<uint32_t>& indices = m_planemesh.GetIndices();

	RandomEngine rnd;
	rnd.tls();

	for (auto& v : vertices) {
		v.Position.y = static_cast<float>(rnd.uniformReal(static_cast<double>(min), static_cast<double>(max)));
	}

	for (int trianglenum = 0; trianglenum < indices.size() / 3; trianglenum++) {

		int idx0 = indices[trianglenum * 3 + 0];
		int idx1 = indices[trianglenum * 3 + 1];
		int idx2 = indices[trianglenum * 3 + 2];

		Vector3 normal;
		Vector3 edge01 = vertices[idx1].Position - vertices[idx0].Position;
		Vector3 edge02 = vertices[idx2].Position - vertices[idx0].Position;

		normal = edge01.Cross(edge02);
		normal.Normalize();

		vertices[idx0].Normal = normal;
		vertices[idx1].Normal = normal;
		vertices[idx2].Normal = normal;
	}

	m_planemesh.SetVertices(vertices);	// 当たり判定用にメッシュ本体へ書き戻す
	m_planerenderer.Modify(vertices); // 頂点バッファ更新

	// 平面の方程式を生成（全面）
	makeplaneequatation();
}

void field::makeplaneequatation() {

	m_planeeq.clear();

	const std::vector<VERTEX_3D>& vertices = m_planemesh.GetVertices();
	const std::vector<uint32_t>& indices = m_planemesh.GetIndices();

	// 三角形数分ループ
	for (int trianglenum = 0; trianglenum < indices.size() / 3; trianglenum++) {

		int idx0 = indices[trianglenum * 3 + 0];
		int idx1 = indices[trianglenum * 3 + 1];
		int idx2 = indices[trianglenum * 3 + 2];

		CPlane p;
		p.MakeEquatation(
			vertices[idx0].Position,
			vertices[idx1].Position,
			vertices[idx2].Position);

		m_planeeq.emplace_back(p);

	}
}

// 現在位置の高さ情報を取得する（全面検索）
float field::GetHeight(Vector3 pos)
{
	const std::vector<VERTEX_3D>& vertices = m_planemesh.GetVertices();
	const std::vector<uint32_t>& indices = m_planemesh.GetIndices();

	// ３角形数分ループ
	for (int trianglenum = 0; trianglenum < indices.size() / 3; trianglenum++) {
		Vector3 up = { 0,1,0 };							// 上向きベクトル
		Vector3 startpoint = { pos.x,0,pos.z };			// 直線上の点
		Vector3 ans;									// 交点（平面と直線の交点）
		float t = 0.0f;									// 媒介変数

		PLANEINFO pinfo = m_planeeq[trianglenum].GetPlaneInfo();				// あらかじめ作成していた平面のデータを取得

		// 交点を求める
		bool sts = GM31::GE::Collision::LinetoPlaneCross(pinfo.plane, startpoint, up, t, ans);
		// 交点が存在していた場合
		if (sts) {
			// 内外判定
			bool sts = GM31::GE::Collision::CheckInTriangle(
				pinfo.p0,
				pinfo.p1,
				pinfo.p2,
				ans);
			// 内側だった場合
			if (sts) {
				return ans.y;							// 高さを戻す
			}
		}
	}

	// 見つからなかった場合は高さ０
	return 0;
}

// 現在位置の高さ情報を取得する（簡単な枝刈り付き）
float field::GetHeight2(Vector3 pos)
{
	std::array<Vector3, 3> vertices1;				// 矩形を構成する三角形１構成頂点３個
	std::array<Vector3, 3> vertices2;				// 矩形を構成する三角形２構成頂点３個

	int sqno = GetSquareNo(pos);					// 現在位置から矩形インデックスを取得する

	// 範囲外だった場合は高さ０
	if (sqno == -1) {
		return 0;
	}

	GetFaceVertex(sqno * 2, vertices1);				// 矩形を構成する三角形１の頂点情報取得
	GetFaceVertex(sqno * 2 + 1, vertices2);			// 矩形を構成する三角形２の頂点情報取得

	Vector3 up = { 0, 1, 0 };						// 上向きベクトル
	Vector3 startpoint = { pos.x, 0, pos.z };		// 直線上の点

	// 三角形１と判定（先に交点を求めてから交点で内外判定する）
	{
		CPlane pl;
		pl.MakeEquatation(
			vertices1[0],
			vertices1[1],
			vertices1[2]);

		float t = 0.0f;
		Vector3 ans;

		// 交点を求める
		bool sts = GM31::GE::Collision::LinetoPlaneCross(
			pl.GetPlaneInfo().plane,
			startpoint, up, t, ans);

		// 交点が三角形１の内側だった場合
		if (sts && GM31::GE::Collision::CheckInTriangle(
			vertices1[0],
			vertices1[1],
			vertices1[2],
			ans)) {
			return ans.y;							// 高さを返す
		}
	}

	// 三角形２と判定（矩形内で三角形１の外なら三角形２側）
	{
		CPlane pl;
		pl.MakeEquatation(
			vertices2[0],
			vertices2[1],
			vertices2[2]);

		float t = 0.0f;
		Vector3 ans;

		// 交点を求める
		bool sts = GM31::GE::Collision::LinetoPlaneCross(
			pl.GetPlaneInfo().plane,
			startpoint, up, t, ans);

		if (sts) {
			return ans.y;							// 高さを返す
		}
	}

	return 0;		// 見つからなかった場合
}


// 何番目の四角形かを見つける
int field::GetSquareNo(Vector3 pos)
{
	// 範囲チェック
	if (pos.x < -m_sizex / 2.0f) {
		return -1;
	}
	// 範囲チェック
	if (pos.x > m_sizex / 2.0f) {
		return -1;
	}
	// 範囲チェック
	if (pos.z > m_sizez / 2.0f) {
		return -1;
	}
	// 範囲チェック
	if (pos.z < -m_sizez / 2.0f) {
		return -1;
	}

	// 床メッシュはXZ平面をベースで作成している
	double x = pos.x;
	double z = pos.z;

	// 平面の幅
	double planewidth = m_sizex;

	// 平面の奥行
	double planedepth = m_sizez;

	// マップチップサイズ（絶対値で計算）
	double mapchipwidth = fabs(planewidth / m_divx);
	double mapchipheight = fabs(planedepth / m_divz);

	// 左下原点の相対座標に変換
	double relativex = x + (planewidth / 2.0);
	double relativez = z + (planedepth / 2.0);

	// 左から何番目か？
	unsigned int mapchipx = static_cast<unsigned int>(relativex / mapchipwidth);

	// 下から何番目か？
	unsigned int mapchipz = static_cast<unsigned int>(relativez / mapchipheight);

	// 左下を０番目とした場合の順番を計算
	int squareno;
	squareno = mapchipz * m_divx + mapchipx;

	if (squareno < 0) {
		squareno = 0;
	}
	else {
		if (squareno > static_cast<int>(m_divx) * static_cast<int>(m_divz) - 1) {
			squareno = m_divx * m_divz - 1;
		}
	}

	return squareno;
}

// 指定した位置矩形内の三角形情報を２個分取得する
bool field::GetFace(Vector3 pos, std::array<field::Face, 2>& retdata) {

	const std::vector<VERTEX_3D>& vertices = m_planemesh.GetVertices();
	const std::vector<uint32_t>& indices = m_planemesh.GetIndices();

	// 現在位置の四角形を取得
	int sqno = GetSquareNo(pos);
	if (sqno == -1) {
		return false;
	}

	int triangleindex1 = sqno * 2;
	int triangleindex2 = sqno * 2 + 1;

	retdata[0].idx[0] = indices[triangleindex1 * 3 + 0];
	retdata[0].idx[1] = indices[triangleindex1 * 3 + 1];
	retdata[0].idx[2] = indices[triangleindex1 * 3 + 2];

	retdata[1].idx[0] = indices[triangleindex2 * 3 + 0];
	retdata[1].idx[1] = indices[triangleindex2 * 3 + 1];
	retdata[1].idx[2] = indices[triangleindex2 * 3 + 2];

	return true;
}

// 指定した三角形インデックスの頂点データを取得する
void field::GetFaceVertex(int triangleindex, std::array<Vector3, 3>& trianglevertices) {

	const std::vector<VERTEX_3D>& vertices = m_planemesh.GetVertices();
	const std::vector<uint32_t>& indices = m_planemesh.GetIndices();

	int idx[3]{};

	idx[0] = indices[triangleindex * 3 + 0];
	idx[1] = indices[triangleindex * 3 + 1];
	idx[2] = indices[triangleindex * 3 + 2];

	trianglevertices[0] = vertices[idx[0]].Position;
	trianglevertices[1] = vertices[idx[1]].Position;
	trianglevertices[2] = vertices[idx[2]].Position;
}

// 指定したマウス座標からフィールド座標を取得する 
std::vector<Vector3>  field::GetFieldPositionFromLine(GM31::GE::Collision::Line line)
{
	std::vector<Vector3> intersectionpoins{};

	const std::vector<VERTEX_3D>& vertices = m_planemesh.GetVertices();
	const std::vector<uint32_t>& indices = m_planemesh.GetIndices();

	// ３角形数分ループ
	for (int trianglenum = 0; trianglenum < indices.size() / 3; trianglenum++) {
		Vector3 ans;									// 交点（平面と直線の交点）
		float t = 0.0f;									// 媒介変数

		PLANEINFO pinfo = m_planeeq[trianglenum].GetPlaneInfo();				// あらかじめ作成していた平面のデータを取得

		// 交点を求める
		bool sts = GM31::GE::Collision::LinetoPlaneCross(pinfo.plane, line.point, line.direction, t, ans);
		// 交点が存在していた場合
		if (sts) {
			// 内外判定
			bool sts = GM31::GE::Collision::CheckInTriangle(
				pinfo.p0,
				pinfo.p1,
				pinfo.p2,
				ans);
			// 内側だった場合
			if (sts) {
				intersectionpoins.push_back(ans);
			}
		}
	}

	return intersectionpoins;
}

std::array<Vector3, 4> field::GetCurrentCellVertices(const Vector3& pos) {
	std::array<Vector3, 4> verts{};

	// ※ m_fieldXSize, m_fieldZSize, m_divX, m_divZ はフィールド生成時のパラメータ
	float cellWidth = m_sizex / m_divx;
	float cellDepth = m_sizez / m_divx;

	// フィールドの左上(最小X, 最小Z)の起点
	float startX = -m_sizex * 0.5f;
	float startZ = -m_sizez * 0.5f;

	// 現在の座標がどのグリッド（インデックス）にあるか計算
	int gridX = static_cast<int>((pos.x - startX) / cellWidth);
	int gridZ = static_cast<int>((pos.z - startZ) / cellDepth);

	// 範囲外のクリッピング（安全対策）
	gridX = std::max(0, std::min(gridX, m_divx - 1));
	gridZ = std::max(0, std::min(gridZ, m_divz - 1));

	// 4頂点の X, Z 座標を計算
	float x0 = startX + gridX * cellWidth;
	float z0 = startZ + gridZ * cellDepth;
	float x1 = x0 + cellWidth;
	float z1 = z0 + cellDepth;

	// 各頂点の高さを取得 (GetHeight2 等の既存メソッドを利用)
	verts[0] = Vector3(x0, GetHeight2(Vector3(x0, 0, z0)), z0); // 左上
	verts[1] = Vector3(x1, GetHeight2(Vector3(x1, 0, z0)), z0); // 右上
	verts[2] = Vector3(x1, GetHeight2(Vector3(x1, 0, z1)), z1); // 右下
	verts[3] = Vector3(x0, GetHeight2(Vector3(x0, 0, z1)), z1); // 左下

	return verts;
}
