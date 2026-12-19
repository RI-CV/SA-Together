#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace coop::launcher::rw {

// A skin's .dff (RenderWare clump) with its .txd's textures, read for a preview: the geometries in the pose the file keeps
// them (a ped's own), Z up.
struct Texture {
    int w = 0, h = 0;
    std::vector<uint32_t> px;  // 0xAARRGGBB, rows top to bottom
    bool alpha = false;        // some texel is not opaque
};

struct Material {
    uint32_t color = 0xFFFFFFFF;  // 0xAARRGGBB
    int texture = -1;             // in Model::textures
};

struct Vertex {
    float x, y, z;
    float nx, ny, nz;
    float u, v;
};

struct Triangle {
    uint32_t a, b, c;
    uint32_t material;  // in Model::materials
};

struct Model {
    std::vector<Vertex> vertices;
    std::vector<Triangle> triangles;
    std::vector<Material> materials;
    std::vector<Texture> textures;
    float min[3] = {0, 0, 0}, max[3] = {0, 0, 0};
};

// The .txd may be missing or unreadable: the model is drawn in its materials' colours. False when the .dff gives no
// triangles (unreadable, a console's native geometry).
bool Load(const std::wstring& dff, const std::wstring& txd, Model& out);

}  // namespace coop::launcher::rw
