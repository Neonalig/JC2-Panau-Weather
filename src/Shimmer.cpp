#include "Shimmer.h"
#include "JC2Display.h"
#include <d3d10.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace shimmer {
namespace {
using Microsoft::WRL::ComPtr;

// CRenderEngine at 0x1191AB4. Its depth_buffer_copy render texture at +0x15C (0x92CA30) is a full size R32_FLOAT
// target that the game's linear depth pass fills with the distance along the camera axis. A render texture keeps
// its texture at +0 and shader resource view at +8 (0x950420).
constexpr DWORD kRenderEngine = 0xD91AB4, kDepthCopy = 0x15C, kRenderTexture = 0, kRenderTextureView = 8;
// Camera manager at 0x11919F4. Its current camera getter (0x942830) returns the override camera at +0xC when set,
// else the active camera at +0x10. A camera keeps its world matrix at +0x24 and its vertical field of view in radians
// at +0x618 (0x92C620).
constexpr DWORD kCameraWorld = 0xD919F4, kCameraOverride = 0xC, kCamera = 0x10, kCameraTransform = 0x24;
constexpr DWORD kCameraFieldOfView = 0x618;
// Far end of the linear depth range, in metres.
constexpr float kFarPlane = 50000.0f;

// Distant pixels, and the sky in a thin band at the horizon, sample the scene at a rising sine offset. A sample that
// lands on something nearer keeps the pixel, so shimmer never pulls near objects into the distance.
constexpr char kShaders[] = R"(
cbuffer Shimmer : register(b0)
{
    float4 depthTerms;
    float4 wave;
    float4 sizes;
};

Texture2D<float4> image : register(t0);
Texture2D<float> sceneDepth : register(t1);
SamplerState linearClamp : register(s0);

float4 VertexMain(uint id : SV_VertexID) : SV_Position
{
    float2 uv = float2((id << 1) & 2, id & 2);
    return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
}

float Reach(float2 uv)
{
    uint width, height;
    sceneDepth.GetDimensions(width, height);
    float distance = sceneDepth.Load(int3(clamp(int2(uv * float2(width, height)), 0, int2(width, height) - 1), 0));
    if (distance >= depthTerms.x)
        return saturate(1.0 - abs(uv.y - wave.z) * 30.0);
    return smoothstep(250.0, 1500.0, distance);
}

float4 ShimmerMain(float4 position : SV_Position) : SV_Target
{
    float2 uv = position.xy * sizes.zw;
    float4 color = image.Load(int3(position.xy, 0));
    float reach = Reach(uv);
    if (reach <= 0.001)
        return color;
    float t = wave.x;
    float swell = sin(uv.y * 520.0 + t * 6.1 + sin(uv.x * 37.0 + t * 1.3) * 2.0) * 0.6 +
        sin(uv.y * 1210.0 - t * 8.7 + uv.x * 19.0) * 0.4;
    float2 offset = float2(swell, swell * 0.3) * wave.y * reach * float2(sizes.y / 1080.0, sizes.y / 1080.0) * sizes.zw;
    float2 sampleUv = uv + offset;
    if (Reach(sampleUv) < reach * 0.5)
        return color;
    return float4(image.SampleLevel(linearClamp, sampleUv, 0).rgb, color.a);
}
)";

struct alignas(16) Constants
{
    float depthTerms[4];
    float wave[4];
    float sizes[4];
};

struct Resources
{
    ComPtr<ID3D10Device> device;
    ComPtr<ID3D10VertexShader> vertex;
    ComPtr<ID3D10PixelShader> pixel;
    ComPtr<ID3D10SamplerState> sampler;
    ComPtr<ID3D10RasterizerState> raster;
    ComPtr<ID3D10Buffer> constants;
    ComPtr<ID3D10StateBlock> state;
    ComPtr<ID3D10Texture2D> copy;
    ComPtr<ID3D10ShaderResourceView> view;
    D3D10_TEXTURE2D_DESC copyDesc{};
};

std::atomic<float> strength{};
BYTE* gameImage{};
LogLine log{};
Resources resources;
bool failed{}, drawn{}, foundDepth{};
// Why the pass last skipped a frame, logged once per reason: 1 no camera, 2 no depth copy, 3 wrong depth format.
int skipped{};

void Write(const char* message);

void Skip(int reason, const char* message)
{
    if (skipped == reason)
        return;
    skipped = reason;
    Write(message);
}

void Write(const char* message)
{
    if (log)
        log(message);
}

void Fail(const char* message)
{
    if (!failed)
        Write(message);
    failed = true;
}

bool Compile(const char* entry, const char* profile, ID3DBlob** output)
{
    ComPtr<ID3DBlob> errors;
    const auto result = D3DCompile(kShaders, sizeof(kShaders) - 1, "Shimmer", nullptr, nullptr, entry, profile,
        D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, output, &errors);
    if (FAILED(result) && errors)
        Write(static_cast<const char*>(errors->GetBufferPointer()));
    return SUCCEEDED(result);
}

bool Initialize(ID3D10Device* device)
{
    Resources next;
    ComPtr<ID3DBlob> vertexCode, pixelCode;
    D3D10_RASTERIZER_DESC raster{};
    raster.FillMode = D3D10_FILL_SOLID;
    raster.CullMode = D3D10_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    D3D10_SAMPLER_DESC sampler{};
    sampler.Filter = D3D10_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D10_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc = D3D10_COMPARISON_NEVER;
    sampler.MaxLOD = D3D10_FLOAT32_MAX;
    D3D10_BUFFER_DESC constants{};
    constants.ByteWidth = sizeof(Constants);
    constants.Usage = D3D10_USAGE_DYNAMIC;
    constants.BindFlags = D3D10_BIND_CONSTANT_BUFFER;
    constants.CPUAccessFlags = D3D10_CPU_ACCESS_WRITE;
    D3D10_STATE_BLOCK_MASK mask{};
    if (!Compile("VertexMain", "vs_4_0", &vertexCode) || !Compile("ShimmerMain", "ps_4_0", &pixelCode) ||
        FAILED(device->CreateVertexShader(vertexCode->GetBufferPointer(), vertexCode->GetBufferSize(), &next.vertex)) ||
        FAILED(device->CreatePixelShader(pixelCode->GetBufferPointer(), pixelCode->GetBufferSize(), &next.pixel)) ||
        FAILED(device->CreateRasterizerState(&raster, &next.raster)) ||
        FAILED(device->CreateSamplerState(&sampler, &next.sampler)) ||
        FAILED(device->CreateBuffer(&constants, nullptr, &next.constants)) || FAILED(D3D10StateBlockMaskEnableAll(&mask)) ||
        FAILED(D3D10CreateStateBlock(device, &mask, &next.state)))
        return false;
    next.device = device;
    resources = std::move(next);
    return true;
}

bool PrepareCopy(const D3D10_TEXTURE2D_DESC& scene)
{
    auto& desc = resources.copyDesc;
    if (resources.copy && desc.Width == scene.Width && desc.Height == scene.Height && desc.Format == scene.Format)
        return true;
    resources.view.Reset();
    resources.copy.Reset();
    desc = {};
    desc.Width = scene.Width;
    desc.Height = scene.Height;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = scene.Format;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D10_USAGE_DEFAULT;
    desc.BindFlags = D3D10_BIND_SHADER_RESOURCE;
    if (FAILED(resources.device->CreateTexture2D(&desc, nullptr, &resources.copy)) ||
        FAILED(resources.device->CreateShaderResourceView(resources.copy.Get(), nullptr, &resources.view)))
    {
        resources.copy.Reset();
        resources.view.Reset();
        return false;
    }
    char line[128];
    std::snprintf(line, sizeof(line), "Heat shimmer draws over a %ux%u scene, format %d, %u samples.", scene.Width,
        scene.Height, static_cast<int>(scene.Format), scene.SampleDesc.Count);
    Write(line);
    return true;
}

template<class T>
T Read(const BYTE* base, DWORD offset)
{
    T value;
    std::memcpy(&value, base + offset, sizeof(value));
    return value;
}

/// <summary>Returns the game's linear depth target, or null during loading or when it is not the expected
/// format.</summary>
ID3D10ShaderResourceView* LinearDepth()
{
    const auto* engine = Read<const BYTE*>(gameImage, kRenderEngine);
    const auto* depthCopy = engine ? Read<const BYTE*>(engine, kDepthCopy) : nullptr;
    auto* texture = depthCopy ? Read<ID3D10Texture2D*>(depthCopy, kRenderTexture) : nullptr;
    auto* view = depthCopy ? Read<ID3D10ShaderResourceView*>(depthCopy, kRenderTextureView) : nullptr;
    if (!texture || !view)
    {
        Skip(2, "Heat shimmer found no depth copy on the render engine and waits for one.");
        return nullptr;
    }
    D3D10_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    if (desc.Format != DXGI_FORMAT_R32_FLOAT || desc.SampleDesc.Count != 1)
    {
        char line[128];
        std::snprintf(line, sizeof(line), "Heat shimmer skips a depth copy of format %d with %u samples.",
            static_cast<int>(desc.Format), desc.SampleDesc.Count);
        Skip(3, line);
        return nullptr;
    }
    if (!foundDepth)
    {
        foundDepth = true;
        char line[96];
        std::snprintf(line, sizeof(line), "Heat shimmer reads the %ux%u linear depth copy.", desc.Width, desc.Height);
        Write(line);
    }
    return view;
}

/// <summary>Reads the depth copy and the camera. Returns false during loading.</summary>
bool ReadView(ID3D10ShaderResourceView*& depth, Constants& constants)
{
    const auto* cameras = Read<const BYTE*>(gameImage, kCameraWorld);
    const auto* camera = cameras ? Read<const BYTE*>(cameras, kCameraOverride) : nullptr;
    if (!camera && cameras)
        camera = Read<const BYTE*>(cameras, kCamera);
    if (!camera)
    {
        Skip(1, "Heat shimmer found no camera and waits for one.");
        return false;
    }
    depth = LinearDepth();
    if (!depth)
        return false;
    float m[16];
    std::memcpy(m, camera + kCameraTransform, sizeof(m));
    const float fieldOfView = Read<float>(camera, kCameraFieldOfView);
    if (!std::isfinite(fieldOfView) || fieldOfView < 0.05f || fieldOfView > 3.0f)
        return false;
    constants.depthTerms[0] = 0.95f * kFarPlane;
    // Horizon row: the level direction ahead of the camera, projected. Rows are right, up and back.
    const float forward[3]{-m[8], 0.0f, -m[10]};
    const float length = std::sqrt(forward[0] * forward[0] + forward[2] * forward[2]);
    constants.wave[2] = -10.0f;
    if (length > 1e-3f)
    {
        const float h[3]{forward[0] / length, 0.0f, forward[2] / length};
        const float vy = h[0] * m[4] + h[2] * m[6], vz = h[0] * m[8] + h[2] * m[10];
        if (-vz > 1e-4f)
            constants.wave[2] = 0.5f - 0.5f * vy / (-vz * std::tan(0.5f * fieldOfView));
    }
    return std::isfinite(constants.wave[2]);
}

void __cdecl BeforeHud(ID3D10Device* device, ID3D10Texture2D* scene)
{
    const float pixels = strength.load(std::memory_order_relaxed);
    if (pixels <= 0.01f || failed || !device || !scene)
        return;
    Constants constants{};
    ID3D10ShaderResourceView* depth{};
    if (!ReadView(depth, constants))
        return;
    if (resources.device.Get() != device && !Initialize(device))
        return Fail("Could not create the heat shimmer shaders. Heat shimmer is off.");
    D3D10_TEXTURE2D_DESC sceneDesc{};
    scene->GetDesc(&sceneDesc);
    ComPtr<ID3D10RenderTargetView> target;
    if (!PrepareCopy(sceneDesc) || FAILED(device->CreateRenderTargetView(scene, nullptr, &target)) ||
        FAILED(resources.state->Capture()))
        return Fail("Could not draw to the scene image. Heat shimmer is off.");

    if (sceneDesc.SampleDesc.Count > 1)
        device->ResolveSubresource(resources.copy.Get(), 0, scene, 0, sceneDesc.Format);
    else
        device->CopyResource(resources.copy.Get(), scene);
    const float width = static_cast<float>(sceneDesc.Width), height = static_cast<float>(sceneDesc.Height);
    constants.wave[0] = static_cast<float>(GetTickCount64() % 1000000ull) / 1000.0f;
    constants.wave[1] = pixels;
    constants.sizes[0] = width;
    constants.sizes[1] = height;
    constants.sizes[2] = 1.0f / width;
    constants.sizes[3] = 1.0f / height;
    void* data{};
    if (SUCCEEDED(resources.constants->Map(D3D10_MAP_WRITE_DISCARD, 0, &data)))
    {
        std::memcpy(data, &constants, sizeof(constants));
        resources.constants->Unmap();
    }

    D3D10_VIEWPORT viewport{0, 0, sceneDesc.Width, sceneDesc.Height, 0.0f, 1.0f};
    const auto rtv = target.Get();
    const auto sampler = resources.sampler.Get();
    const auto buffer = resources.constants.Get();
    ID3D10ShaderResourceView* const views[2]{resources.view.Get(), depth};
    ID3D10Buffer* const noBuffer{};
    const UINT noOffset{};
    device->OMSetRenderTargets(1, &rtv, nullptr);
    device->OMSetBlendState(nullptr, nullptr, ~0u);
    device->OMSetDepthStencilState(nullptr, 0);
    device->RSSetState(resources.raster.Get());
    device->RSSetViewports(1, &viewport);
    device->SetPredication(nullptr, FALSE);
    device->SOSetTargets(1, &noBuffer, &noOffset);
    device->IASetInputLayout(nullptr);
    device->IASetPrimitiveTopology(D3D10_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    device->VSSetShader(resources.vertex.Get());
    device->GSSetShader(nullptr);
    device->PSSetShader(resources.pixel.Get());
    device->PSSetSamplers(0, 1, &sampler);
    device->PSSetConstantBuffers(0, 1, &buffer);
    device->PSSetShaderResources(0, 2, views);
    device->Draw(3, 0);
    ID3D10ShaderResourceView* const none[2]{};
    device->PSSetShaderResources(0, 2, none);
    const auto restored = resources.state->Apply();
    resources.state->ReleaseAllDeviceObjects();
    if (FAILED(restored))
        return Fail("Could not restore the game's device state. Heat shimmer is off.");
    if (!drawn)
    {
        drawn = true;
        char line[96];
        std::snprintf(line, sizeof(line), "Drew the first heat shimmer frame at %.2f px, horizon at %.2f.", pixels,
            constants.wave[2]);
        Write(line);
    }
}
}

void SetStrength(float pixels) noexcept
{
    strength.store(pixels, std::memory_order_relaxed);
}

bool Install(BYTE* image, LogLine logLine)
{
    gameImage = image;
    log = logLine;
    return jc2::SubscribeBeforeHud("PanauWeather::HeatShimmer", &BeforeHud);
}
}
