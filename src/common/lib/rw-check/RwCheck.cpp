#include "common/lib/rw-check/RwCheck.h"

#include <cstring>
#include <vector>

namespace coop::rwcheck {

namespace {

enum : uint32_t {
    kStruct = 0x01, kString = 0x02, kExtension = 0x03, kTexture = 0x06, kMaterial = 0x07, kMaterialList = 0x08,
    kFrameList = 0x0E, kGeometry = 0x0F, kClump = 0x10, kLight = 0x12, kAtomic = 0x14, kTextureNative = 0x15,
    kTexDictionary = 0x16, kGeometryList = 0x1A, kHAnim = 0x11E, kSkin = 0x116, kBinMesh = 0x50E, kNightColours = 0x253F2F9,
    kFrameName = 0x253F2FE,
};

constexpr uint32_t kMaxCount = 4096, kMaxVerts = 1 << 16, kMaxTriangles = 1 << 18, kMaxSide = 4096;

struct Chunk {
    uint32_t type = 0, size = 0, version = 0;
    const uint8_t* body = nullptr;
};

// A run of bytes read from the front; any read past its end fails and every later one with it
class Reader {
public:
    Reader(const uint8_t* p, size_t n) : m_p(p), m_end(p + n) {}
    bool Ok() const { return m_ok; }
    size_t Left() const { return m_ok ? (size_t)(m_end - m_p) : 0; }
    const uint8_t* At() const { return m_p; }
    uint32_t U32() { return Take(4) ? Le(m_p - 4, 4) : 0; }
    uint32_t U16() { return Take(2) ? Le(m_p - 2, 2) : 0; }
    uint32_t U8() { return Take(1) ? m_p[-1] : 0; }
    bool Skip(uint64_t n) { return Take(n); }
    bool Next(Chunk& c, uint32_t sizeMask = 0xFFFFFFFF) {
        if (Left() < 12) return m_ok = false;
        c.type = U32(), c.size = U32() & sizeMask, c.version = U32();
        c.body = m_p;
        return Take(c.size);
    }

private:
    bool Take(uint64_t n) {
        if (!m_ok || n > (uint64_t)(m_end - m_p)) return m_ok = false;
        m_p += n;
        return true;
    }
    static uint32_t Le(const uint8_t* p, int n) {
        uint32_t v = 0;
        for (int i = n - 1; i >= 0; --i) v = v << 8 | p[i];
        return v;
    }
    const uint8_t* m_p;
    const uint8_t* m_end;
    bool m_ok = true;
};

// RenderWare's library stamp: 0x1803FFFF -> 0x36003; an old one is the version itself
uint32_t LibraryVersion(uint32_t stamp) {
    if (!(stamp & 0xFFFF0000)) return stamp << 8;
    return (((stamp >> 14) & 0x3FF00) + 0x30000) | ((stamp >> 16) & 0x3F);
}

bool Plausible(uint32_t stamp) {
    uint32_t v = LibraryVersion(stamp);
    return v >= 0x30000 && v < 0x38000;
}

// An extension: every child a chunk that fits; the known ones are looked at closer by the caller's check
template <typename F>
bool Children(const Chunk& c, F&& each) {
    Reader r(c.body, c.size);
    int count = 0;
    while (r.Left()) {
        Chunk child;
        if (!r.Next(child) || ++count > 64 || !each(child)) return false;
    }
    return r.Ok();
}

bool OpaqueExtension(const Chunk& c) {
    return c.type == kExtension && Children(c, [](const Chunk&) { return true; });
}

// What is left of a chunk after its known parts: RenderWare looks for the extension past anything else (an extra texture
// some tools write) and does without it. Every chunk there must fit.
bool Tail(Reader& r) {
    for (int i = 0; r.Left(); ++i) {
        Chunk c;
        if (i >= 8 || !r.Next(c) || (c.type == kExtension && !OpaqueExtension(c))) return false;
    }
    return r.Ok();
}

// A name or mask of a texture: the game copies it into 32 bytes, its end included
bool NameString(const Chunk& c) {
    return c.type == kString && c.size <= 32 && c.size && memchr(c.body, 0, c.size);
}

struct Model {
    uint32_t frames = 0, geometries = 0;
    std::string why;
    bool Fail(const char* reason) {
        if (why.empty()) why = reason;
        return false;
    }
};

bool FrameList(Model& m, const Chunk& list) {
    Reader r(list.body, list.size);
    Chunk s;
    if (!r.Next(s) || s.type != kStruct || s.size < 4) return m.Fail("frame list without its struct");
    Reader f(s.body, s.size);
    uint32_t n = f.U32();
    if (n == 0 || n > kMaxCount || s.size != 4 + 56ull * n) return m.Fail("frame count does not match its data");
    for (uint32_t i = 0; i < n; ++i) {
        f.Skip(48);
        uint32_t parent = f.U32();
        f.Skip(4);
        if (parent != 0xFFFFFFFF && parent >= n) return m.Fail("frame parent out of range");
    }
    for (uint32_t i = 0; i < n; ++i) {
        Chunk e;
        if (!r.Next(e) || e.type != kExtension) return m.Fail("frame without its extension");
        bool ok = Children(e, [&](const Chunk& c) {
            // the game copies the name into 24 bytes and puts a zero after it (0x72FA50): 24 overwrites one byte with a zero,
            // as skins that work do (a name padded to 24); a longer one writes past the frame's data
            if (c.type == kFrameName) return c.size <= 24 || m.Fail("frame name longer than the game's buffer");
            if (c.type != kHAnim) return true;
            Reader h(c.body, c.size);
            h.U32(), h.U32();
            uint32_t bones = h.U32();
            if (bones > 256 || c.size != 12 + (bones ? 8 + 12ull * bones : 0)) return m.Fail("bone hierarchy size does not match");
            if (bones) h.Skip(8);
            for (uint32_t b = 0; b < bones; ++b) {
                h.U32();
                uint32_t index = h.U32();
                h.U32();
                if (index >= bones) return m.Fail("bone index out of range");
            }
            return h.Ok();
        });
        if (!ok) return m.Fail("bad frame extension");
    }
    m.frames = n;
    return true;
}

bool Material(Model& m, const Chunk& mat) {
    Reader r(mat.body, mat.size);
    Chunk s;
    if (!r.Next(s) || s.type != kStruct || (s.size != 28 && s.size != 16)) return m.Fail("material struct size");
    Reader f(s.body, s.size);
    f.Skip(12);
    uint32_t textured = f.U32();  // any other than 0 is one for RenderWare (some tools write 2)
    if (textured) {
        Chunk t;
        if (!r.Next(t) || t.type != kTexture) return m.Fail("textured material without texture");
        Reader tr(t.body, t.size);
        Chunk ts, name, mask;
        if (!tr.Next(ts) || ts.type != kStruct || ts.size != 4) return m.Fail("texture struct");
        if (!tr.Next(name) || !NameString(name) || !tr.Next(mask) || !NameString(mask)) return m.Fail("texture name");
        if (!Tail(tr)) return m.Fail("texture extension");
    }
    if (!Tail(r)) return m.Fail("material extension");
    return true;
}

bool Geometry(Model& m, const Chunk& geo) {
    Reader r(geo.body, geo.size);
    Chunk s;
    if (!r.Next(s) || s.type != kStruct) return m.Fail("geometry without its struct");
    Reader f(s.body, s.size);
    uint32_t format = f.U32(), triangles = f.U32(), verts = f.U32(), morphs = f.U32();
    if (format & 0x01000000) return m.Fail("native geometry");  // a console's: nothing a PC skin has
    if (triangles > kMaxTriangles || verts == 0 || verts > kMaxVerts || morphs == 0 || morphs > 16) return m.Fail("geometry counts");
    if (LibraryVersion(s.version) < 0x34000) f.Skip(12);
    uint32_t sets = (format >> 16) & 0xFF;
    if (!sets) sets = format & 0x80 ? 2 : format & 0x04 ? 1 : 0;
    if (sets > 8) return m.Fail("texture coordinate sets");
    if (format & 0x08) f.Skip(4ull * verts);
    f.Skip(8ull * sets * verts);
    std::vector<uint16_t> materialOf;
    for (uint32_t i = 0; i < triangles; ++i) {
        uint32_t v2 = f.U16(), v1 = f.U16(), mat = f.U16(), v3 = f.U16();
        if (v1 >= verts || v2 >= verts || v3 >= verts) return m.Fail("triangle vertex out of range");
        materialOf.push_back((uint16_t)mat);
    }
    for (uint32_t i = 0; i < morphs; ++i) {
        f.Skip(16);
        uint32_t points = f.U32(), normals = f.U32();
        if (points > 1 || normals > 1) return m.Fail("morph target flags");
        f.Skip((points + normals) * 12ull * verts);
    }
    if (!f.Ok() || f.Left()) return m.Fail("geometry struct size does not match its counts");

    Chunk list, ls;
    if (!r.Next(list) || list.type != kMaterialList) return m.Fail("geometry without materials");
    Reader lr(list.body, list.size);
    if (!lr.Next(ls) || ls.type != kStruct || ls.size < 4) return m.Fail("material list struct");
    Reader lf(ls.body, ls.size);
    uint32_t materials = lf.U32(), own = 0;
    if (materials == 0 || materials > 1024 || ls.size != 4 + 4ull * materials) return m.Fail("material count");
    for (uint32_t i = 0; i < materials; ++i) {
        int32_t index = (int32_t)lf.U32();
        if (index == -1) ++own;
        else if (index < 0 || (uint32_t)index >= i) return m.Fail("material reference");
    }
    for (uint32_t i = 0; i < own; ++i) {
        Chunk mat;
        if (!lr.Next(mat) || mat.type != kMaterial || !Material(m, mat)) return m.Fail("material");
    }
    if (lr.Left()) return m.Fail("material list size");
    for (uint16_t mat : materialOf)
        if (mat >= materials) return m.Fail("triangle material out of range");

    Chunk e;
    if (!r.Next(e) || e.type != kExtension || r.Left()) return m.Fail("geometry extension");
    bool ok = Children(e, [&](const Chunk& c) {
        Reader x(c.body, c.size);
        if (c.type == kBinMesh) {
            x.U32();
            uint32_t meshes = x.U32(), total = x.U32(), sum = 0;
            if (meshes == 0 || meshes > 1024) return m.Fail("mesh count");
            for (uint32_t i = 0; i < meshes; ++i) {
                uint32_t count = x.U32(), mat = x.U32();
                if (count > kMaxTriangles * 3 || mat >= materials) return m.Fail("mesh material or size");
                sum += count;
                for (uint32_t k = 0; k < count; ++k)
                    if (x.U32() >= verts) return m.Fail("mesh index out of range");
            }
            return (x.Ok() && !x.Left() && sum == total) || m.Fail("mesh size does not match");
        }
        if (c.type == kSkin) {
            uint32_t bones = x.U8(), used = x.U8();
            x.U8(), x.U8();
            if (bones == 0 || used > bones) return m.Fail("skin bone counts");
            for (uint32_t i = 0; i < used; ++i)
                if (x.U8() >= bones) return m.Fail("skin bone out of range");
            for (uint32_t i = 0; i < 4 * verts; ++i)
                if (x.U8() >= bones) return m.Fail("skin vertex bone out of range");
            uint64_t need = 16ull * verts + 64ull * bones;
            return (x.Ok() && x.Left() >= need) || m.Fail("skin shorter than its bones");
        }
        if (c.type == kNightColours) {
            uint32_t has = x.U32();
            return c.size == 4 || (has && c.size == 4 + 4ull * verts) || m.Fail("night colours size");
        }
        return true;
    });
    return ok || m.Fail("bad geometry extension");
}

bool Atomic(Model& m, const Chunk& atomic) {
    Reader r(atomic.body, atomic.size);
    Chunk s;
    if (!r.Next(s) || s.type != kStruct || s.size != 16) return m.Fail("atomic struct");
    Reader f(s.body, s.size);
    uint32_t frame = f.U32(), geometry = f.U32();
    if (frame >= m.frames || geometry >= m.geometries) return m.Fail("atomic frame or geometry out of range");
    if (!Tail(r)) return m.Fail("atomic extension");
    return true;
}

// The bytes a level of a texture takes in its format
uint64_t LevelBytes(uint32_t w, uint32_t h, uint32_t depth, int dxt) {
    if (dxt) return (uint64_t)((w + 3) / 4) * ((h + 3) / 4) * (dxt == 1 ? 8 : 16);
    return ((uint64_t)w * h * depth + 7) / 8;
}

bool Texture(std::string& why, const Chunk& tex) {
    auto fail = [&](const char* reason) { return why = reason, false; };
    Reader r(tex.body, tex.size);
    Chunk s;
    if (!r.Next(s) || s.type != kStruct) return fail("texture native without its struct");
    Reader f(s.body, s.size);
    uint32_t platform = f.U32();
    if (platform != 8 && platform != 9) return fail("texture platform is not Direct3D");
    f.U32();
    const uint8_t* name = f.At();
    f.Skip(32);
    const uint8_t* mask = f.At();
    f.Skip(32);
    if (!f.Ok() || !memchr(name, 0, 32) || !memchr(mask, 0, 32)) return fail("texture name not ended");
    uint32_t raster = f.U32(), d3d = f.U32(), w = f.U16(), h = f.U16(), depth = f.U8(), levels = f.U8();
    f.U8();
    uint32_t flags = f.U8();
    if (!f.Ok() || w == 0 || h == 0 || w > kMaxSide || h > kMaxSide || levels == 0 || levels > 13) return fail("texture size or levels");
    int dxt = 0;
    if (platform == 9 && (flags & 0x02)) return fail("cube texture");
    if (platform == 9 && (d3d == 0x31545844 || d3d == 0x33545844 || d3d == 0x35545844 || d3d == 0x32545844 || d3d == 0x34545844))
        dxt = d3d == 0x31545844 ? 1 : 3;  // 'DXT1', the others 16 bytes a block
    if (platform == 8 && flags) {
        if (flags != 1 && flags != 3 && flags != 5) return fail("texture compression");
        dxt = flags == 1 ? 1 : 3;
    }
    if (!dxt && depth != 4 && depth != 8 && depth != 16 && depth != 24 && depth != 32) return fail("texture depth");
    if (raster & 0x2000) f.Skip(256 * 4);  // PAL8
    else if (raster & 0x4000) f.Skip(platform == 9 ? 32 * 4 : 16 * 4);  // PAL4
    for (uint32_t i = 0; i < levels; ++i) {
        uint32_t size = f.U32();
        uint32_t lw = w >> i ? w >> i : 1, lh = h >> i ? h >> i : 1;
        // the reader copies the stated size into a raster made for the format: a larger one would write past it. Rockstar's
        // own leave the smallest levels empty (size 0)
        if (!f.Ok() || size > LevelBytes(lw, lh, dxt ? 0 : depth, dxt) || !f.Skip(size)) return fail("texture level larger than its format");
    }
    if (f.Left()) return fail("texture struct longer than its levels");
    if (!Tail(r)) return fail("texture extension");
    return true;
}

}  // namespace

std::string WhatIsWrongDff(const uint8_t* data, size_t size) {
    Reader top(data, size);
    Chunk clump;
    // the game looks for the clump past other chunks (an UV animation dictionary)
    for (int i = 0; i < 8 && top.Next(clump) && clump.type != kClump;) ++i;
    if (!top.Ok() || clump.type != kClump) return "not a model (no clump)";
    if (!Plausible(clump.version)) return "unknown RenderWare version";
    Model m;
    Reader r(clump.body, clump.size);
    Chunk s, frames, geos;
    // RenderWare reads the counts and goes on right after them, whatever size the struct says: some tools set its high
    // byte (0x0100000C). Its low bytes still have to be the counts' size.
    if (!r.Next(s, 0xFFFFFF) || s.type != kStruct || (s.size != 12 && s.size != 4)) return "clump struct";
    Reader f(s.body, s.size);
    uint32_t atomics = f.U32(), lights = s.size == 12 ? f.U32() : 0, cameras = s.size == 12 ? f.U32() : 0;
    if (atomics > 256 || lights > 1024 || cameras > 16) return "clump counts";
    if (!r.Next(frames) || frames.type != kFrameList || !FrameList(m, frames)) return m.why.empty() ? "frame list" : m.why;
    if (!r.Next(geos) || geos.type != kGeometryList) return "no geometry list";
    Reader gr(geos.body, geos.size);
    Chunk gs;
    if (!gr.Next(gs) || gs.type != kStruct || gs.size != 4) return "geometry list struct";
    Reader gf(gs.body, gs.size);
    m.geometries = gf.U32();
    if (m.geometries > 256) return "geometry count";
    for (uint32_t i = 0; i < m.geometries; ++i) {
        Chunk g;
        if (!gr.Next(g) || g.type != kGeometry || !Geometry(m, g)) return m.why.empty() ? "geometry" : m.why;
    }
    if (gr.Left()) return "geometry list size";
    for (uint32_t i = 0; i < atomics; ++i) {
        Chunk a;
        if (!r.Next(a) || a.type != kAtomic || !Atomic(m, a)) return m.why.empty() ? "atomic" : m.why;
    }
    for (uint32_t i = 0; i < lights + cameras; ++i) {  // each a struct with its frame, and the light or camera
        Chunk ls, l;
        if (!r.Next(ls) || ls.type != kStruct || !r.Next(l)) return "light or camera";
    }
    if (!Tail(r)) return "clump extension";
    return "";
}

std::string WhatIsWrongTxd(const uint8_t* data, size_t size) {
    Reader top(data, size);
    Chunk dict;
    if (!top.Next(dict) || dict.type != kTexDictionary) return "not a texture dictionary";
    if (!Plausible(dict.version)) return "unknown RenderWare version";
    Reader r(dict.body, dict.size);
    Chunk s;
    if (!r.Next(s) || s.type != kStruct || s.size != 4) return "dictionary struct";
    Reader f(s.body, s.size);
    uint32_t count = f.U16();
    if (count > 512) return "texture count";
    std::string why;
    for (uint32_t i = 0; i < count; ++i) {
        Chunk t;
        if (!r.Next(t) || t.type != kTextureNative) return "texture missing";
        if (!Texture(why, t)) return why;
    }
    if (!Tail(r)) return "dictionary extension";
    return "";
}

}  // namespace coop::rwcheck
