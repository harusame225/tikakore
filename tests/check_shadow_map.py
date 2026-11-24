"""Compile the real shadow resource/pass code against a recording D3D11 adapter."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent
adapter = r'''
#pragma once
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
using UINT = unsigned;
using HRESULT = int;
constexpr bool TRUE = true;
#define FAILED(value) ((value) < 0)
enum { DXGI_FORMAT_R32_TYPELESS=1, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_R32_FLOAT,
 D3D11_BIND_DEPTH_STENCIL=8, D3D11_BIND_SHADER_RESOURCE=16, D3D11_BIND_CONSTANT_BUFFER=32,
 D3D11_DSV_DIMENSION_TEXTURE2D, D3D11_SRV_DIMENSION_TEXTURE2D,
 D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT, D3D11_TEXTURE_ADDRESS_BORDER,
 D3D11_COMPARISON_LESS_EQUAL, D3D11_USAGE_DEFAULT, D3D11_FILL_SOLID, D3D11_CULL_NONE,
 D3D11_DEPTH_WRITE_MASK_ALL, D3D11_CLEAR_DEPTH };
constexpr UINT D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT=8;
constexpr UINT D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE=16;
constexpr float D3D11_FLOAT32_MAX=3.402823e38f;
template<class T> struct ComPtr {
 T* ptr{};
 T* Get() const {return ptr;}
 T** GetAddressOf() {return &ptr;}
 T* const* GetAddressOf() const {return &ptr;}
 T* operator->() const {return ptr;}
 explicit operator bool() const {return ptr!=nullptr;}
 void Attach(T* value) {assert(!ptr);ptr=value;}
 void Reset() {ptr=nullptr;}
};
struct Vector3 {
 float x{},y{},z{};
 Vector3()=default;
 Vector3(float a,float b,float c):x(a),y(b),z(c){}
 Vector3 operator+(Vector3 b) const {return {x+b.x,y+b.y,z+b.z};}
 Vector3 operator-(Vector3 b) const {return {x-b.x,y-b.y,z-b.z};}
 Vector3 operator*(float s) const {return {x*s,y*s,z*s};}
 float LengthSquared() const {return x*x+y*y+z*z;}
 float Length() const {return std::sqrt(LengthSquared());}
 void Normalize(){auto n=Length();x/=n;y/=n;z/=n;}
 template<class Matrix> static Vector3 Transform(Vector3 v,const Matrix&){return v;}
};
struct Vector4 {float x,y,z,w;Vector4(float a,float b,float c,float d):x(a),y(b),z(c),w(d){}};
struct Matrix4x4 {
 float values[16]{};
 Matrix4x4 operator*(const Matrix4x4&) const{return {};}
 Matrix4x4 Transpose() const{return *this;}
};
namespace DirectX {
inline Matrix4x4 XMMatrixLookAtLH(Vector3,Vector3,Vector3){return {};}
inline Matrix4x4 XMMatrixOrthographicOffCenterLH(float left,float right,float bottom,float top,float nearZ,float farZ){
 assert(right>left && top>bottom && nearZ>0 && farZ>nearZ);return {};
}
}
struct D3D11_TEXTURE2D_DESC {UINT Width{},Height{},MipLevels{},ArraySize{},Format{};struct {UINT Count{};} SampleDesc;UINT BindFlags{};};
struct D3D11_DEPTH_STENCIL_VIEW_DESC {UINT Format{},ViewDimension{};};
struct D3D11_SHADER_RESOURCE_VIEW_DESC {UINT Format{},ViewDimension{};struct {UINT MipLevels{};} Texture2D;};
struct D3D11_SAMPLER_DESC {UINT Filter{},AddressU{},AddressV{},AddressW{};float BorderColor[4]{};UINT ComparisonFunc{};float MaxLOD{};};
struct D3D11_BUFFER_DESC {UINT ByteWidth{},Usage{},BindFlags{};};
struct D3D11_RASTERIZER_DESC {UINT FillMode{},CullMode{};bool DepthClipEnable{};int DepthBias{};float SlopeScaledDepthBias{},DepthBiasClamp{};};
struct D3D11_DEPTH_STENCIL_DESC {bool DepthEnable{};UINT DepthWriteMask{},DepthFunc{};};
struct D3D11_VIEWPORT {float TopLeftX{},TopLeftY{},Width{},Height{},MinDepth{},MaxDepth{};};
struct ID3D11Texture2D {};
struct ID3D11DepthStencilView {ID3D11Texture2D* texture{};};
struct ID3D11ShaderResourceView {ID3D11Texture2D* texture{};};
struct ID3D11RenderTargetView {};
struct ID3D11SamplerState {};
struct ID3D11Buffer {};
struct ID3D11RasterizerState {};
struct ID3D11DepthStencilState {};
struct ID3D11BlendState {};
struct Device {
 int creates{}, failAt{};
 ID3D11Texture2D texture;
 ID3D11DepthStencilView depth;
 ID3D11ShaderResourceView view;
 ID3D11SamplerState sampler;
 ID3D11Buffer buffer;
 ID3D11RasterizerState rasterizer;
 ID3D11DepthStencilState depthState;
 template<class T> HRESULT make(T* resource,T** output){if(++creates==failAt)return -1;*output=resource;return 0;}
 HRESULT CreateTexture2D(const D3D11_TEXTURE2D_DESC* d,void*,ID3D11Texture2D** out){
  assert(d->Width==4096 && d->Height==4096 && d->MipLevels==1 && d->SampleDesc.Count==1);
  assert(d->Format==DXGI_FORMAT_R32_TYPELESS && d->BindFlags==(D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE));
  return make(&texture,out);
 }
 HRESULT CreateDepthStencilView(ID3D11Texture2D* t,const D3D11_DEPTH_STENCIL_VIEW_DESC* d,ID3D11DepthStencilView** out){
  assert(d->Format==DXGI_FORMAT_D32_FLOAT);depth.texture=t;return make(&depth,out);
 }
 HRESULT CreateShaderResourceView(ID3D11Texture2D* t,const D3D11_SHADER_RESOURCE_VIEW_DESC* d,ID3D11ShaderResourceView** out){
  assert(d->Format==DXGI_FORMAT_R32_FLOAT);view.texture=t;return make(&view,out);
 }
 HRESULT CreateSamplerState(const D3D11_SAMPLER_DESC* d,ID3D11SamplerState** out){
  assert(d->ComparisonFunc==D3D11_COMPARISON_LESS_EQUAL && d->BorderColor[0]==1);return make(&sampler,out);
 }
 HRESULT CreateBuffer(const D3D11_BUFFER_DESC* d,void*,ID3D11Buffer** out){assert(d->ByteWidth%16==0);return make(&buffer,out);}
 HRESULT CreateRasterizerState(const D3D11_RASTERIZER_DESC* d,ID3D11RasterizerState** out){assert(d->DepthBias>0);return make(&rasterizer,out);}
 HRESULT CreateDepthStencilState(const D3D11_DEPTH_STENCIL_DESC* d,ID3D11DepthStencilState** out){assert(d->DepthEnable);return make(&depthState,out);}
};
struct Context {
 std::array<ID3D11RenderTargetView*,8> targets{};
 ID3D11DepthStencilView* depth{};
 ID3D11RasterizerState* rasterizer{};
 ID3D11DepthStencilState* depthState{};
 ID3D11BlendState* blend{};
 ID3D11ShaderResourceView* shadow{};
 ID3D11Buffer* vsBuffer{};
 ID3D11Buffer* psBuffer{};
 ID3D11SamplerState* sampler{};
 UINT stencil{73},mask{123};float blendFactors[4]{1,2,3,4};
 std::vector<D3D11_VIEWPORT> viewports{{4,5,1920,1080,0,1}};
 int clears{};
 void UpdateSubresource(ID3D11Buffer*,UINT,void*,const void*,UINT,UINT){}
 void VSSetConstantBuffers(UINT slot,UINT,ID3D11Buffer* const* b){assert(slot==8);vsBuffer=*b;}
 void PSSetConstantBuffers(UINT slot,UINT,ID3D11Buffer* const* b){assert(slot==8);psBuffer=*b;}
 void OMGetRenderTargets(UINT count,ID3D11RenderTargetView** t,ID3D11DepthStencilView** d){std::copy_n(targets.data(),count,t);*d=depth;}
 void RSGetState(ID3D11RasterizerState** out){*out=rasterizer;}
 void OMGetDepthStencilState(ID3D11DepthStencilState** out,UINT* s){*out=depthState;*s=stencil;}
 void OMGetBlendState(ID3D11BlendState** out,float* f,UINT* m){*out=blend;std::copy_n(blendFactors,4,f);*m=mask;}
 void RSGetViewports(UINT* count,D3D11_VIEWPORT* out){assert(*count>=viewports.size());*count=static_cast<UINT>(viewports.size());std::copy(viewports.begin(),viewports.end(),out);}
 void OMSetRenderTargets(UINT count,ID3D11RenderTargetView* const* t,ID3D11DepthStencilView* d){
  assert(!d || !shadow || d->texture!=shadow->texture);targets.fill(nullptr);std::copy_n(t,count,targets.data());depth=d;
 }
 void ClearDepthStencilView(ID3D11DepthStencilView*,UINT,float value,UINT){assert(value==1);++clears;}
 void OMSetDepthStencilState(ID3D11DepthStencilState* d,UINT s){depthState=d;stencil=s;}
 void OMSetBlendState(ID3D11BlendState* b,const float* f,UINT m){blend=b;if(f)std::copy_n(f,4,blendFactors);mask=m;}
 void RSSetState(ID3D11RasterizerState* r){rasterizer=r;}
 void RSSetViewports(UINT count,const D3D11_VIEWPORT* v){viewports.assign(v,v+count);}
 void PSSetShaderResources(UINT slot,UINT,ID3D11ShaderResourceView* const* r){assert(slot==2);assert(!*r||!depth||(*r)->texture!=depth->texture);shadow=*r;}
 void PSSetSamplers(UINT slot,UINT,ID3D11SamplerState* const* s){assert(slot==1);sampler=*s;}
};
struct Renderer {static inline Device device;static inline Context context;static Device* GetDevice(){return &device;}static Context* GetDeviceContext(){return &context;}};
struct CShader {void Create(const char*,const char*){}bool isReady()const{return true;}void SetGPU(){}};
namespace ImGui {inline bool Begin(const char*){return false;}inline void End(){}inline void Checkbox(const char*,bool*){}inline void SliderFloat(const char*,float*,float,float,const char*="%.3f"){}inline void TextUnformatted(const char*){}}
'''

harness = r'''
#include "adapter.h"
#define private public
#include "ShadowMap.h"
#undef private
int main() {
 auto& device=Renderer::device;auto& context=Renderer::context;
 ID3D11RenderTargetView target;ID3D11DepthStencilView depth;
 ID3D11RasterizerState rasterizer;ID3D11DepthStencilState depthState;ID3D11BlendState blend;
 context.targets[0]=&target;context.depth=&depth;context.rasterizer=&rasterizer;context.depthState=&depthState;context.blend=&blend;
 ShadowMap shadow;assert(shadow.create());
 const int resources=device.creates;
 for(int i=0;i<3;++i){
  assert(shadow.begin({-600,-100,-600},{600,700,600},{0.35f,-1,0.25f}));
  assert(context.targets[0]==nullptr && context.depth==&device.depth && !context.shadow);
  assert(context.viewports.size()==1 && context.viewports[0].Width==4096);
  shadow.endDepthPass();
  assert(context.targets[0]==&target && context.depth==&depth && context.rasterizer==&rasterizer);
  assert(context.blend==&blend && context.depthState==&depthState && context.stencil==73 && context.mask==123);
  assert(context.viewports[0].Width==1920 && context.viewports[0].TopLeftX==4);
  assert(context.shadow==&device.view && context.sampler==&device.sampler && context.vsBuffer && context.psBuffer);
 }
 assert(device.creates==resources && context.clears==3);
 shadow.unbind();assert(!context.shadow && !context.sampler && !context.vsBuffer && !context.psBuffer);
 shadow.m_settings.enabled=false;assert(!shadow.begin({-600,-100,-600},{600,700,600},{0,-1,0}));
 assert(context.depth==&depth && !context.shadow);
 shadow.release();
 shadow.m_settings.enabled=true;
 for(int fail=1;fail<=7;++fail){device.creates=0;device.failAt=fail;assert(!shadow.create());assert(!shadow.begin({-600,-100,-600},{600,700,600},{0,-1,0}));shadow.release();}
}
'''

with tempfile.TemporaryDirectory(prefix="shadow-map-") as tmp:
    directory = Path(tmp)
    (directory / "imgui").mkdir()
    (directory / "adapter.h").write_text(adapter.replace('const char*="', 'const char* = "'))
    for name in ("CShader.h", "commontypes.h", "renderer.h", "imgui/imgui.h"):
        (directory / name).write_text('#include "adapter.h"\n')
    for name in ("ShadowMap.h", "ShadowMap.cpp"):
        (directory / name).write_bytes((root / "system" / name).read_bytes())
    (directory / "check.cpp").write_text(harness)
    executable = directory / "check"
    subprocess.run(["g++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-I", tmp,
                    str(directory / "check.cpp"), str(directory / "ShadowMap.cpp"), "-o", str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
print("Shadow map passed. Reused resources, depth/read hazards, state restoration, disable and creation failures.")
