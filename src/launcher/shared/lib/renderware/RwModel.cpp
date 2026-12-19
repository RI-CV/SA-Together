#include "shared/lib/renderware/RwModel.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace coop::launcher::rw {

namespace {

bool ReadAll(const std::wstring& path, std::vector<uint8_t>& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < (1LL << 30);
    if (ok) {
        out.resize((size_t)size.QuadPart);
        size_t done = 0;
        while (ok && done < out.size()) {
            DWORD got = 0, want = (DWORD)std::min<size_t>(out.size() - done, 1u << 24);
            ok = ReadFile(f, out.data() + done, want, &got, nullptr) && got > 0;
            done += got;
        }
    }
    CloseHandle(f);
    return ok;
}

// Bytes read forward: past the end it fails (ok false, zeros) instead of reading out of the file
struct Span {
    const uint8_t* p = nullptr;
    const uint8_t* end = nullptr;
    bool ok = true;
    size_t Left() const { return ok ? (size_t)(end - p) : 0; }
    const uint8_t* Take(size_t n) {
        if (!ok || n > (size_t)(end - p)) {
            ok = false;
            return nullptr;
        }
        const uint8_t* r = p;
        p += n;
        return r;
    }
    template <typename T>
    T Get() {
        T v{};
        if (const uint8_t* s = Take(sizeof(T))) memcpy(&v, s, sizeof(T));
        return v;
    }
    void Skip(size_t n) { Take(n); }
};

enum : uint32_t {
    kStruct = 0x01,
    kString = 0x02,
    kExtension = 0x03,
    kTexture = 0x06,
    kMaterial = 0x07,
    kMaterialList = 0x08,
    kFrameList = 0x0E,
    kGeometry = 0x0F,
    kClump = 0x10,
    kAtomic = 0x14,
    kTextureNative = 0x15,
    kTexDictionary = 0x16,
    kGeometryList = 0x1A,
    kSkin = 0x116,
    kHAnim = 0x11E,
    kBinMesh = 0x50E,
};

struct Chunk {
    uint32_t type = 0, version = 0;
    Span body;
};

// RenderWare's library id to its version (0x36003 for San Andreas)
uint32_t Version(uint32_t lib) {
    return (lib & 0xFFFF0000) ? (((lib >> 14) & 0x3FF00) + 0x30000) | ((lib >> 16) & 0x3F) : lib << 8;
}

bool Next(Span& s, Chunk& c) {
    if (s.Left() < 12) return false;
    uint32_t type = s.Get<uint32_t>(), size = s.Get<uint32_t>(), lib = s.Get<uint32_t>();
    const uint8_t* body = s.Take(size);
    if (!body) return false;
    c.type = type;
    c.version = Version(lib);
    c.body = Span{body, body + size};
    return true;
}

bool Find(Span s, uint32_t type, Chunk& c) {
    while (Next(s, c))
        if (c.type == type) return true;
    return false;
}

std::string Lower(const char* s, size_t n) {
    std::string r;
    for (size_t i = 0; i < n && s[i]; ++i) r += (char)tolower((unsigned char)s[i]);
    return r;
}

// ---- textures ----

constexpr int kMaxTexture = 512;  // a preview's texels: larger levels are halved down to it

uint32_t Argb(int r, int g, int b, int a) { return (uint32_t)a << 24 | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b; }

uint32_t Mix(uint32_t a, uint32_t b, int wa, int wb) {  // per channel (a * wa + b * wb) / (wa + wb)
    uint32_t r = 0;
    for (int s = 0; s < 32; s += 8)
        r |= ((((a >> s) & 255) * wa + ((b >> s) & 255) * wb) / (wa + wb)) << s;
    return r;
}

uint32_t From565(uint16_t c) {
    return Argb(((c >> 11) & 31) * 255 / 31, ((c >> 5) & 63) * 255 / 63, (c & 31) * 255 / 31, 255);
}

bool DecodeDxt(const uint8_t* d, size_t size, int w, int h, int kind, std::vector<uint32_t>& px) {
    int bw = (w + 3) / 4, bh = (h + 3) / 4, bs = kind == 1 ? 8 : 16;
    if ((size_t)bw * bh * bs > size) return false;
    px.assign((size_t)w * h, 0);
    for (int by = 0; by < bh; ++by)
        for (int bx = 0; bx < bw; ++bx) {
            const uint8_t* blk = d + ((size_t)by * bw + bx) * bs;
            const uint8_t* col = kind == 1 ? blk : blk + 8;
            uint16_t c0 = (uint16_t)(col[0] | col[1] << 8), c1 = (uint16_t)(col[2] | col[3] << 8);
            uint32_t pal[4] = {From565(c0), From565(c1), 0, 0};
            if (kind != 1 || c0 > c1) {
                pal[2] = Mix(pal[0], pal[1], 2, 1);
                pal[3] = Mix(pal[0], pal[1], 1, 2);
            } else {
                pal[2] = Mix(pal[0], pal[1], 1, 1);
                pal[3] = 0;  // transparent black
            }
            uint32_t bits = (uint32_t)col[4] | (uint32_t)col[5] << 8 | (uint32_t)col[6] << 16 | (uint32_t)col[7] << 24;
            uint8_t alpha[16];
            if (kind == 3) {
                for (int i = 0; i < 16; ++i) alpha[i] = (uint8_t)(((blk[i / 2] >> (4 * (i & 1))) & 15) * 17);
            } else if (kind == 5) {
                int a0 = blk[0], a1 = blk[1], table[8] = {a0, a1};
                if (a0 > a1) {
                    for (int j = 2; j < 8; ++j) table[j] = ((8 - j) * a0 + (j - 1) * a1) / 7;
                } else {
                    for (int j = 2; j < 6; ++j) table[j] = ((6 - j) * a0 + (j - 1) * a1) / 5;
                    table[6] = 0, table[7] = 255;
                }
                uint64_t ab = 0;
                for (int j = 0; j < 6; ++j) ab |= (uint64_t)blk[2 + j] << (8 * j);
                for (int i = 0; i < 16; ++i) alpha[i] = (uint8_t)table[(ab >> (3 * i)) & 7];
            }
            for (int i = 0; i < 16; ++i) {
                int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                if (x >= w || y >= h) continue;
                uint32_t c = pal[(bits >> (2 * i)) & 3];
                if (kind != 1) c = (c & 0xFFFFFF) | (uint32_t)alpha[i] << 24;
                px[(size_t)y * w + x] = c;
            }
        }
    return true;
}

bool DecodePlain(const uint8_t* d, size_t size, int w, int h, uint32_t raster, const uint32_t* palette,
                 std::vector<uint32_t>& px) {
    size_t n = (size_t)w * h;
    px.resize(n);
    if (palette) {  // PAL8: one byte a texel
        if (size < n) return false;
        for (size_t i = 0; i < n; ++i) px[i] = palette[d[i]];
        return true;
    }
    uint32_t format = raster & 0xF00;
    size_t bpp = format == 0x500 || format == 0x600 ? 4 : format == 0x400 ? 1 : 2;
    if (size < n * bpp) return false;
    for (size_t i = 0; i < n; ++i) {
        const uint8_t* t = d + i * bpp;
        uint16_t c = bpp == 2 ? (uint16_t)(t[0] | t[1] << 8) : 0;
        switch (format) {
            case 0x500: px[i] = Argb(t[2], t[1], t[0], t[3]); break;  // 8888: B G R A
            case 0x600: px[i] = Argb(t[2], t[1], t[0], 255); break;   // 888: B G R x
            case 0x400: px[i] = Argb(t[0], t[0], t[0], 255); break;   // LUM8
            case 0x100:  // 1555
            case 0xA00:  // 555
                px[i] = Argb(((c >> 10) & 31) * 255 / 31, ((c >> 5) & 31) * 255 / 31, (c & 31) * 255 / 31,
                             format == 0xA00 || (c & 0x8000) ? 255 : 0);
                break;
            case 0x200: px[i] = From565(c); break;
            case 0x300:  // 4444
                px[i] = Argb(((c >> 8) & 15) * 17, ((c >> 4) & 15) * 17, (c & 15) * 17, ((c >> 12) & 15) * 17);
                break;
            default: return false;
        }
    }
    return true;
}

void Halve(Texture& t) {
    int w = std::max(1, t.w / 2), h = std::max(1, t.h / 2);
    std::vector<uint32_t> out((size_t)w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int x0 = std::min(x * 2, t.w - 1), x1 = std::min(x * 2 + 1, t.w - 1);
            int y0 = std::min(y * 2, t.h - 1), y1 = std::min(y * 2 + 1, t.h - 1);
            uint32_t a = Mix(t.px[(size_t)y0 * t.w + x0], t.px[(size_t)y0 * t.w + x1], 1, 1);
            uint32_t b = Mix(t.px[(size_t)y1 * t.w + x0], t.px[(size_t)y1 * t.w + x1], 1, 1);
            out[(size_t)y * w + x] = Mix(a, b, 1, 1);
        }
    t.w = w, t.h = h, t.px.swap(out);
}

// One Texture Native (PC: platform 8, Direct3D 8, or 9, Direct3D 9 as San Andreas') into the model
void ReadTexture(Span body, Model& m, std::unordered_map<std::string, int>& names) {
    Chunk st;
    if (!Find(body, kStruct, st)) return;
    Span s = st.body;
    uint32_t platform = s.Get<uint32_t>();
    s.Skip(4);  // filtering
    const char* name = (const char*)s.Take(32);
    s.Skip(32);  // mask
    uint32_t raster = s.Get<uint32_t>(), fourcc = s.Get<uint32_t>();
    int w = s.Get<uint16_t>(), h = s.Get<uint16_t>();
    s.Skip(1);  // depth
    int levels = s.Get<uint8_t>();
    s.Skip(1);  // raster type
    int flags = s.Get<uint8_t>();
    if (!s.ok || !name || (platform != 8 && platform != 9) || w <= 0 || h <= 0) return;
    int dxt = 0;
    if (platform == 9) {
        if (fourcc == 0x31545844) dxt = 1;       // "DXT1"
        else if (fourcc == 0x33545844) dxt = 3;  // "DXT3"
        else if (fourcc == 0x35545844) dxt = 5;  // "DXT5"
    } else if (flags == 1 || flags == 3) {
        dxt = flags;  // Direct3D 8's compression byte
    }
    if (platform == 9 && !dxt && !(raster & 0x6000)) {  // the Direct3D 9 format says it when RenderWare's bits do not
        static const std::pair<uint32_t, uint32_t> kD3d[] = {{21, 0x500}, {22, 0x600}, {23, 0x200},
                                                             {24, 0xA00}, {25, 0x100}, {26, 0x300}, {50, 0x400}};
        for (auto [d3d, rw] : kD3d)
            if (fourcc == d3d) raster = (raster & ~0xF00u) | rw;
    }
    uint32_t palette[256];
    bool paletted = !dxt && (raster & 0x2000);
    if (!dxt && (raster & 0x4000)) return;  // PAL4: not on PC skins
    if (paletted) {
        const uint8_t* p = s.Take(256 * 4);
        if (!p) return;
        for (int i = 0; i < 256; ++i) palette[i] = Argb(p[i * 4], p[i * 4 + 1], p[i * 4 + 2], p[i * 4 + 3]);
    }
    Texture t;
    for (int level = 0; level < std::max(levels, 1); ++level) {
        int lw = std::max(1, w >> level), lh = std::max(1, h >> level);
        uint32_t size = s.Get<uint32_t>();
        const uint8_t* data = s.Take(size);
        if (!data) break;
        bool last = level + 1 >= levels || std::max(lw, lh) <= kMaxTexture;
        if (!last) continue;
        t.w = lw, t.h = lh;
        bool ok = dxt ? DecodeDxt(data, size, lw, lh, dxt, t.px)
                      : DecodePlain(data, size, lw, lh, raster, paletted ? palette : nullptr, t.px);
        if (!ok) return;
        break;
    }
    if (t.px.empty()) return;
    while (std::max(t.w, t.h) > kMaxTexture) Halve(t);
    for (uint32_t c : t.px)
        if ((c >> 24) < 250) {
            t.alpha = true;
            break;
        }
    std::string key = Lower(name, 32);
    if (names.count(key)) return;
    names[key] = (int)m.textures.size();
    m.textures.push_back(std::move(t));
}

void ReadTxd(const std::wstring& path, Model& m, std::unordered_map<std::string, int>& names) {
    std::vector<uint8_t> bytes;
    if (!ReadAll(path, bytes)) return;
    Span file{bytes.data(), bytes.data() + bytes.size()};
    Chunk dict, c;
    if (!Find(file, kTexDictionary, dict)) return;
    while (Next(dict.body, c))
        if (c.type == kTextureNative) ReadTexture(c.body, m, names);
}

// ---- the clump ----

struct Matrix {
    float r[3] = {1, 0, 0}, u[3] = {0, 1, 0}, a[3] = {0, 0, 1}, p[3] = {0, 0, 0};
    void Point(const float in[3], float out[3]) const {
        for (int i = 0; i < 3; ++i) out[i] = r[i] * in[0] + u[i] * in[1] + a[i] * in[2] + p[i];
    }
    void Dir(const float in[3], float out[3]) const {
        for (int i = 0; i < 3; ++i) out[i] = r[i] * in[0] + u[i] * in[1] + a[i] * in[2];
    }
};

Matrix Mul(const Matrix& parent, const Matrix& local) {
    Matrix m;
    parent.Dir(local.r, m.r);
    parent.Dir(local.u, m.u);
    parent.Dir(local.a, m.a);
    parent.Point(local.p, m.p);
    return m;
}

struct Geometry {
    std::vector<Vertex> vertices;
    std::vector<Triangle> triangles;  // materials of the geometry's own list
    std::vector<uint32_t> colors;
    std::vector<std::string> textures;  // a material's texture name, lowercase ("" none)
    bool skin = false;
    std::vector<std::array<float, 3>> bones;  // a skin's bones where they stand, in the geometry's space
};

// The skin plugin: the bones' inverse matrices of the pose the geometry was made in, so where each bone stands
void ReadSkin(Span s, uint32_t numVerts, Geometry& g) {
    int bones = s.Get<uint8_t>(), used = s.Get<uint8_t>();
    s.Skip(2);
    s.Skip(used + (size_t)numVerts * 20);  // the bones used, each vertex's 4 bones and 4 weights
    Span peek = s;
    bool marked = peek.Get<uint32_t>() == 0xDEADDEAD;  // the old layout: a mark before each matrix
    for (int k = 0; k < bones && s.ok; ++k) {
        if (marked) s.Skip(4);
        float m[16];
        for (float& f : m) f = s.Get<float>();
        // point' = R * point + t: the bone's origin is -R^T t
        std::array<float, 3> p;
        for (int i = 0; i < 3; ++i) p[i] = -(m[i * 4] * m[12] + m[i * 4 + 1] * m[13] + m[i * 4 + 2] * m[14]);
        g.bones.push_back(p);
    }
    if (!s.ok) g.bones.clear();
}

void ReadMaterials(Span body, Geometry& g) {
    Chunk st, c;
    if (!Find(body, kStruct, st)) return;
    uint32_t count = st.body.Get<uint32_t>();
    if (!st.body.ok || count > 4096) return;
    std::vector<int32_t> refs(count);
    for (auto& r : refs) r = st.body.Get<int32_t>();
    Span rest = body;
    Next(rest, c);  // the struct
    for (uint32_t i = 0; i < count; ++i) {
        if (refs[i] >= 0 && (uint32_t)refs[i] < i) {  // the same as an earlier one
            g.colors.push_back(g.colors[refs[i]]);
            g.textures.push_back(g.textures[refs[i]]);
            continue;
        }
        uint32_t color = 0xFFFFFFFF;
        std::string texture;
        if (Find(rest, kMaterial, c)) {
            rest.p = c.body.end;
            Chunk ms, tex, str;
            if (Find(c.body, kStruct, ms)) {
                ms.body.Skip(4);  // flags
                const uint8_t* rgba = ms.body.Take(4);
                if (rgba) color = Argb(rgba[0], rgba[1], rgba[2], rgba[3]);
            }
            if (Find(c.body, kTexture, tex) && Find(tex.body, kString, str))
                texture = Lower((const char*)str.body.p, str.body.Left());
        }
        g.colors.push_back(color);
        g.textures.push_back(texture);
    }
}

bool ReadGeometry(Span body, Geometry& g) {
    Chunk st;
    if (!Find(body, kStruct, st)) return false;
    Span s = st.body;
    uint32_t flags = s.Get<uint32_t>(), numTris = s.Get<uint32_t>(), numVerts = s.Get<uint32_t>();
    s.Skip(4);  // morph targets
    if (st.version < 0x34000) s.Skip(12);  // surface properties
    if (!s.ok || (flags & 0x01000000) || numVerts == 0 || numVerts > 1000000 || numTris > 2000000) return false;
    g.vertices.assign(numVerts, Vertex{});
    if (flags & 0x08) s.Skip((size_t)numVerts * 4);  // prelit colours
    int uvSets = (flags >> 16) & 0xFF;
    if (!uvSets) uvSets = (flags & 0x80) ? 2 : (flags & 0x04) ? 1 : 0;
    for (int set = 0; set < uvSets; ++set)
        for (auto& v : g.vertices) {
            float u = s.Get<float>(), t = s.Get<float>();
            if (set == 0) v.u = u, v.v = t;
        }
    for (uint32_t i = 0; i < numTris; ++i) {
        uint16_t v2 = s.Get<uint16_t>(), v1 = s.Get<uint16_t>(), mat = s.Get<uint16_t>(), v3 = s.Get<uint16_t>();
        g.triangles.push_back({v1, v2, v3, mat});
    }
    s.Skip(16);  // bounding sphere
    uint32_t hasVerts = s.Get<uint32_t>(), hasNormals = s.Get<uint32_t>();
    if (!s.ok || !hasVerts) return false;
    for (auto& v : g.vertices) v.x = s.Get<float>(), v.y = s.Get<float>(), v.z = s.Get<float>();
    if (hasNormals)
        for (auto& v : g.vertices) v.nx = s.Get<float>(), v.ny = s.Get<float>(), v.nz = s.Get<float>();
    if (!s.ok) return false;

    Chunk c, ext;
    if (Find(body, kMaterialList, c)) ReadMaterials(c.body, g);
    if (Find(body, kExtension, ext)) {
        if (Find(ext.body, kSkin, c)) {
            g.skin = true;
            ReadSkin(c.body, numVerts, g);
        }
        // the meshes are what the game draws: a file's triangle list may give all of them the first material
        if (Find(ext.body, kBinMesh, c)) {
            std::vector<Triangle> listed;
            listed.swap(g.triangles);
            Span b = c.body;
            uint32_t strip = b.Get<uint32_t>(), meshes = b.Get<uint32_t>();
            b.Skip(4);
            for (uint32_t m = 0; m < meshes && b.ok; ++m) {
                uint32_t n = b.Get<uint32_t>(), mat = b.Get<uint32_t>();
                if (n > 4000000) break;
                std::vector<uint32_t> idx(n);
                for (auto& i : idx) i = b.Get<uint32_t>();
                if (!b.ok) break;
                if (strip == 1) {
                    for (uint32_t i = 2; i < n; ++i)
                        if (idx[i - 2] != idx[i - 1] && idx[i - 1] != idx[i] && idx[i - 2] != idx[i])
                            g.triangles.push_back(i & 1 ? Triangle{idx[i - 1], idx[i - 2], idx[i], mat}
                                                        : Triangle{idx[i - 2], idx[i - 1], idx[i], mat});
                } else {
                    for (uint32_t i = 2; i < n; i += 3) g.triangles.push_back({idx[i - 2], idx[i - 1], idx[i], mat});
                }
            }
            if (!b.ok || g.triangles.empty()) g.triangles.swap(listed);  // unreadable meshes: the list after all
        }
    }
    // the file's own normals, or the faces' around each vertex
    if (!hasNormals) {
        for (const auto& t : g.triangles) {
            if (t.a >= numVerts || t.b >= numVerts || t.c >= numVerts) continue;
            Vertex &a = g.vertices[t.a], &b = g.vertices[t.b], &d = g.vertices[t.c];
            float e1[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, e2[3] = {d.x - a.x, d.y - a.y, d.z - a.z};
            float n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
            for (Vertex* v : {&a, &b, &d}) v->nx += n[0], v->ny += n[1], v->nz += n[2];
        }
    }
    for (auto& v : g.vertices) {
        float l = std::sqrt(v.nx * v.nx + v.ny * v.ny + v.nz * v.nz);
        if (l > 1e-12f) v.nx /= l, v.ny /= l, v.nz /= l;
    }
    return true;
}

using Vec = std::array<float, 3>;
Vec Sub(const Vec& a, const Vec& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Vec Cross(const Vec& a, const Vec& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
bool Normalize(Vec& a) {
    float l = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    if (l < 1e-6f) return false;
    for (float& x : a) x /= l;
    return true;
}

// Each exporter leaves a skin lying its own way (X, Y or Z up, facing anywhere): the game stands it up with its
// skeleton. Its bones say the same here: up from the pelvis (1) to the head (5), the right from the left thigh (41) to
// the right one (51). The model turned to Z up, facing +Y.
void Orient(const std::vector<Geometry>& geometries, const std::vector<int32_t>& boneIds, Model& m) {
    for (const auto& g : geometries) {
        if (g.bones.empty() || g.bones.size() != boneIds.size()) continue;
        const Vec *pelvis = nullptr, *head = nullptr, *left = nullptr, *right = nullptr;
        for (size_t i = 0; i < boneIds.size(); ++i) {
            int id = boneIds[i];
            if (id == 1 || (id == 2 && !pelvis)) pelvis = &g.bones[i];
            if (id == 5) head = &g.bones[i];
            if (id == 41) left = &g.bones[i];
            if (id == 51) right = &g.bones[i];
        }
        if (!pelvis || !head || !left || !right) continue;
        Vec up = Sub(*head, *pelvis), side = Sub(*right, *left);
        if (!Normalize(up)) continue;
        Vec front = Cross(up, side);
        if (!Normalize(front)) continue;
        Vec x = Cross(front, up);  // the model's right
        Normalize(x);
        for (auto& v : m.vertices) {
            Vec p = {v.x, v.y, v.z}, n = {v.nx, v.ny, v.nz};
            v.x = p[0] * x[0] + p[1] * x[1] + p[2] * x[2];
            v.y = p[0] * front[0] + p[1] * front[1] + p[2] * front[2];
            v.z = p[0] * up[0] + p[1] * up[1] + p[2] * up[2];
            v.nx = n[0] * x[0] + n[1] * x[1] + n[2] * x[2];
            v.ny = n[0] * front[0] + n[1] * front[1] + n[2] * front[2];
            v.nz = n[0] * up[0] + n[1] * up[1] + n[2] * up[2];
        }
        return;
    }
}

}  // namespace

bool Load(const std::wstring& dffPath, const std::wstring& txdPath, Model& m) {
    m = Model{};
    std::vector<uint8_t> bytes;
    if (!ReadAll(dffPath, bytes)) return false;
    Span file{bytes.data(), bytes.data() + bytes.size()};
    Chunk clump;
    if (!Find(file, kClump, clump)) return false;

    std::vector<Matrix> frames;
    std::vector<Geometry> geometries;
    std::vector<std::pair<uint32_t, uint32_t>> atomics;  // frame, geometry
    std::vector<int32_t> boneIds;                        // the skeleton's bones in the skin's order (HAnim)
    Chunk c;
    Span body = clump.body;
    {  // a protected file's clump says its 12 bytes are 16 MB: the game reads its 12 and goes on
        Span peek = body;
        uint32_t type = peek.Get<uint32_t>(), size = peek.Get<uint32_t>();
        peek.Skip(4);
        if (peek.ok && type == kStruct && size > peek.Left()) body.Skip(12 + 12);
    }
    while (Next(body, c)) {
        if (c.type == kFrameList) {
            Chunk st;
            if (!Find(c.body, kStruct, st)) continue;
            uint32_t n = st.body.Get<uint32_t>();
            for (uint32_t i = 0; i < n && n < 4096 && st.body.ok; ++i) {
                Matrix f;
                for (float* row : {f.r, f.u, f.a, f.p})
                    for (int k = 0; k < 3; ++k) row[k] = st.body.Get<float>();
                int32_t parent = st.body.Get<int32_t>();
                st.body.Skip(4);
                if (parent >= 0 && (size_t)parent < frames.size()) f = Mul(frames[parent], f);
                frames.push_back(f);
            }
            Chunk ext, h;
            Span rest = c.body;
            while (Next(rest, ext))
                if (ext.type == kExtension && Find(ext.body, kHAnim, h)) {
                    h.body.Skip(8);  // version, the frame's own bone
                    uint32_t nodes = h.body.Get<uint32_t>();
                    if (!nodes || nodes > 512) continue;
                    h.body.Skip(8);  // flags, key frame size
                    boneIds.clear();
                    for (uint32_t i = 0; i < nodes && h.body.ok; ++i) {
                        boneIds.push_back(h.body.Get<int32_t>());
                        h.body.Skip(8);
                    }
                    if (!h.body.ok) boneIds.clear();
                }
        } else if (c.type == kGeometryList) {
            Chunk g;
            Span list = c.body;
            while (Next(list, g))
                if (g.type == kGeometry) {
                    geometries.emplace_back();
                    if (!ReadGeometry(g.body, geometries.back())) geometries.back() = Geometry{};
                }
        } else if (c.type == kAtomic) {
            Chunk st;
            if (Find(c.body, kStruct, st)) {
                uint32_t frame = st.body.Get<uint32_t>(), geometry = st.body.Get<uint32_t>();
                if (st.body.ok) atomics.push_back({frame, geometry});
            }
        }
    }
    if (atomics.empty())
        for (uint32_t i = 0; i < geometries.size(); ++i) atomics.push_back({~0u, i});

    std::unordered_map<std::string, int> names;
    ReadTxd(txdPath, m, names);

    bool any = false;
    for (auto [frame, gi] : atomics) {
        if (gi >= geometries.size()) continue;
        const Geometry& g = geometries[gi];
        if (g.triangles.empty()) continue;
        // a skinned geometry is in the skeleton's space already; the others hang from their frame
        Matrix at = !g.skin && frame < frames.size() ? frames[frame] : Matrix{};
        uint32_t base = (uint32_t)m.vertices.size(), matBase = (uint32_t)m.materials.size();
        for (Vertex v : g.vertices) {
            float p[3] = {v.x, v.y, v.z}, n[3] = {v.nx, v.ny, v.nz}, q[3], o[3];
            at.Point(p, q);
            at.Dir(n, o);
            v.x = q[0], v.y = q[1], v.z = q[2], v.nx = o[0], v.ny = o[1], v.nz = o[2];
            m.vertices.push_back(v);
        }
        for (size_t i = 0; i < g.colors.size(); ++i) {
            auto it = names.find(g.textures[i]);
            m.materials.push_back({g.colors[i], it == names.end() ? -1 : it->second});
        }
        if (g.colors.empty()) m.materials.push_back({});
        uint32_t mats = (uint32_t)std::max<size_t>(g.colors.size(), 1);
        for (const auto& t : g.triangles) {
            if (t.a >= g.vertices.size() || t.b >= g.vertices.size() || t.c >= g.vertices.size()) continue;
            m.triangles.push_back({base + t.a, base + t.b, base + t.c, matBase + (t.material < mats ? t.material : 0)});
        }
        any = true;
    }
    if (!any || m.triangles.empty()) return false;
    Orient(geometries, boneIds, m);
    for (int k = 0; k < 3; ++k) m.min[k] = 1e30f, m.max[k] = -1e30f;
    for (const auto& v : m.vertices) {
        const float p[3] = {v.x, v.y, v.z};
        for (int k = 0; k < 3; ++k) m.min[k] = std::min(m.min[k], p[k]), m.max[k] = std::max(m.max[k], p[k]);
    }
    return true;
}

}  // namespace coop::launcher::rw
