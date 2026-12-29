// Standalone, headless D3D11 material test. WARP keeps results independent of the display driver.
// render.exe shader.hlsl out.bin width height [t0.dds ... t3.dds]
// Reads settings.bin from the working directory.
// Texture samples are raw UNORM even for sRGB DDS. Output is top-down packed float4.
#define NOMINMAX
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
using Microsoft::WRL::ComPtr;
using Path = std::filesystem::path;

static void check(HRESULT hr, const char* operation) {
    if (FAILED(hr)) {
        std::cerr << operation << " failed with 0x" << std::hex << static_cast<UINT>(hr) << "\n";
        throw std::runtime_error("D3D11 error");
    }
}

static UINT dimension(const wchar_t* value) {
    int n = std::stoi(value);
    if (n < 1 || n > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)
        throw std::runtime_error("Invalid render size");
    return static_cast<UINT>(n);
}

static ComPtr<ID3D11ShaderResourceView> texture(ID3D11Device* device, const Path& path) {
    std::ifstream file(path, std::ios::binary);
    UINT header[32];
    if (!file.read(reinterpret_cast<char*>(header), sizeof(header)) ||
        header[0] != 0x20534444 || header[1] != 124 || header[19] != 32 || header[28])
        throw std::runtime_error("Expected a 2D DDS file");
    DXGI_FORMAT format;
    switch (header[21]) {
        case '01XD': {
            UINT dx10[5];
            if (!file.read(reinterpret_cast<char*>(dx10), sizeof(dx10)) ||
                dx10[1] != D3D11_RESOURCE_DIMENSION_TEXTURE2D || dx10[3] != 1 || (dx10[2] & 4))
                throw std::runtime_error("Expected one 2D DDS texture");
            format = static_cast<DXGI_FORMAT>(dx10[0]);
            if (format == DXGI_FORMAT_BC7_UNORM_SRGB) format = DXGI_FORMAT_BC7_UNORM;
            if (format == DXGI_FORMAT_BC1_UNORM_SRGB) format = DXGI_FORMAT_BC1_UNORM;
            if (format == DXGI_FORMAT_BC3_UNORM_SRGB) format = DXGI_FORMAT_BC3_UNORM;
            break;
        }
        case '1TXD': format = DXGI_FORMAT_BC1_UNORM; break;
        case '5TXD': format = DXGI_FORMAT_BC3_UNORM; break;
        case 'U4CB': case '1ITA': format = DXGI_FORMAT_BC4_UNORM; break;
        case 'U5CB': case '2ITA': format = DXGI_FORMAT_BC5_UNORM; break;
        default: throw std::runtime_error("Unsupported DDS fourCC");
    }
    UINT blockBytes;
    switch (format) {
        case DXGI_FORMAT_BC1_UNORM: case DXGI_FORMAT_BC4_UNORM: blockBytes = 8; break;
        case DXGI_FORMAT_BC3_UNORM: case DXGI_FORMAT_BC5_UNORM:
        case DXGI_FORMAT_BC7_UNORM: blockBytes = 16; break;
        default: throw std::runtime_error("Expected BC1/3/4/5/7 UNORM");
    }
    UINT w = header[4], h = header[3], levels = std::max(1u, header[7]);
    if (!w || !h || w > 16384 || h > 16384 || levels > 15)
        throw std::runtime_error("Invalid DDS dimensions");
    D3D11_TEXTURE2D_DESC desc{w, h, levels, 1, format, {1, 0},
        D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
    std::vector<std::vector<char>> data(levels);
    std::vector<D3D11_SUBRESOURCE_DATA> sub(levels);
    for (UINT i = 0; i < levels; ++i) {
        UINT row = ((w + 3) / 4) * blockBytes;
        data[i].resize(row * ((h + 3) / 4));
        if (!file.read(data[i].data(), data[i].size())) throw std::runtime_error("Truncated DDS");
        sub[i] = {data[i].data(), row, 0};
        w = std::max(1u, w / 2);
        h = std::max(1u, h / 2);
    }
    ComPtr<ID3D11Texture2D> tex;
    check(device->CreateTexture2D(&desc, sub.data(), &tex), "DDS texture");
    ComPtr<ID3D11ShaderResourceView> srv;
    check(device->CreateShaderResourceView(tex.Get(), nullptr, &srv), "DDS view");
    return srv;
}

int wmain(int argc, wchar_t** argv) try {
    if (argc < 5 || argc > 9)
        throw std::runtime_error("render.exe shader.hlsl out.bin width height [t0.dds ... t3.dds]");
    const UINT width = dimension(argv[3]), height = dimension(argv[4]);
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &level, 1,
        D3D11_SDK_VERSION, &device, nullptr, &ctx), "WARP");
    constexpr char triangle[] =
        "float4 main(uint i : SV_VertexID) : SV_Position {"
        "return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }";
    ComPtr<ID3DBlob> code, log;
    check(D3DCompile(triangle, sizeof(triangle)-1, nullptr, nullptr, nullptr,
        "main", "vs_5_0", 0, 0, &code, &log), "Vertex shader compile");
    ComPtr<ID3D11VertexShader> vs;
    check(device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(),
        nullptr, &vs), "Vertex shader");
    HRESULT hr = D3DCompileFromFile(std::filesystem::absolute(argv[1]).c_str(), nullptr,
        D3D_COMPILE_STANDARD_FILE_INCLUDE, "main", "ps_5_0",
        D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3 | D3DCOMPILE_WARNINGS_ARE_ERRORS, 0, &code, &log);
    if (log) std::cerr << static_cast<const char*>(log->GetBufferPointer());
    check(hr, "Pixel shader compile");
    ComPtr<ID3D11PixelShader> ps;
    check(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(),
        nullptr, &ps), "Pixel shader");

    // The isolated Microgeometry block starts at byte 0 of the fixture's b6.
    std::array<unsigned char, 48> settings{};
    std::ifstream input("settings.bin", std::ios::binary);
    if (!input.read(reinterpret_cast<char*>(settings.data()), settings.size()) || input.peek() != EOF)
        throw std::runtime_error("Expected 48 bytes of Microgeometry settings");
    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = sizeof(settings);
    buffer.Usage = D3D11_USAGE_IMMUTABLE;
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA data{settings.data(), 0, 0};
    ComPtr<ID3D11Buffer> constants;
    check(device->CreateBuffer(&buffer, &data, &constants), "Microgeometry settings");
    ctx->PSSetConstantBuffers(6, 1, constants.GetAddressOf());

    for (int i = 5; i < argc; ++i) {
        auto srv = texture(device.Get(), argv[i]);
        ctx->PSSetShaderResources(i-5, 1, srv.GetAddressOf());
    }
    D3D11_SAMPLER_DESC sd = CD3D11_SAMPLER_DESC(D3D11_DEFAULT);
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    ComPtr<ID3D11SamplerState> sampler;
    check(device->CreateSamplerState(&sd, &sampler), "Sampler");
    ctx->PSSetSamplers(0, 1, sampler.GetAddressOf());
    D3D11_TEXTURE2D_DESC desc{width, height, 1, 1, DXGI_FORMAT_R32G32B32A32_FLOAT, {1, 0},
        D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0};
    ComPtr<ID3D11Texture2D> target, staging;
    ComPtr<ID3D11RenderTargetView> rtv;
    check(device->CreateTexture2D(&desc, nullptr, &target), "Render target");
    check(device->CreateRenderTargetView(target.Get(), nullptr, &rtv), "Render view");
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    check(device->CreateTexture2D(&desc, nullptr, &staging), "Readback");
    D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    ctx->RSSetViewports(1, &viewport);
    ctx->OMSetRenderTargets(1, rtv.GetAddressOf(), nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(vs.Get(), nullptr, 0);
    ctx->PSSetShader(ps.Get(), nullptr, 0);
    ctx->Draw(3, 0);
    ctx->CopyResource(staging.Get(), target.Get());
    D3D11_MAPPED_SUBRESOURCE mapped;
    check(ctx->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Map");
    std::ofstream out(Path(argv[2]), std::ios::binary);
    for (UINT y = 0; y < height; ++y)
        out.write(static_cast<const char*>(mapped.pData) + size_t(y)*mapped.RowPitch, width*16);
    ctx->Unmap(staging.Get(), 0);
    out.close();
    if (!out) throw std::runtime_error("Could not write output");
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << "\n";
    return 1;
}
