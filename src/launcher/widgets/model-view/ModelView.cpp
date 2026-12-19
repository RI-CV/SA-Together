#include "widgets/model-view/ModelView.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "shared/lib/i18n/Lang.h"
#include "shared/lib/task/Task.h"

namespace coop::launcher::widgets {

using namespace gfx;

namespace {

constexpr int kSuper = 2;  // samples per pixel side: smooth edges

std::wstring Stamp(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)) return L"-;";
    wchar_t b[64];
    swprintf(b, 64, L"%lu.%lu.%lu;", a.nFileSizeLow, a.ftLastWriteTime.dwLowDateTime, a.ftLastWriteTime.dwHighDateTime);
    return b;
}

uint32_t Lerp(uint32_t a, uint32_t b, int t) {  // t of 256
    uint32_t r = 0;
    for (int s = 0; s < 32; s += 8) {
        int x = (a >> s) & 255, y = (b >> s) & 255;
        r |= (uint32_t)(x + (y - x) * t / 256) << s;
    }
    return r;
}

uint32_t Modulate(uint32_t a, uint32_t b) {
    uint32_t r = 0;
    for (int s = 0; s < 32; s += 8) r |= (((a >> s) & 255) * ((b >> s) & 255) / 255) << s;
    return r;
}

uint32_t Sample(const rw::Texture& t, float u, float v) {  // bilinear, the texture repeated
    if (!(u > -1e5f && u < 1e5f)) u = 0;
    if (!(v > -1e5f && v < 1e5f)) v = 0;
    float fu = u * t.w - 0.5f, fv = v * t.h - 0.5f, flu = std::floor(fu), flv = std::floor(fv);
    int x0 = (int)flu, y0 = (int)flv, fx = (int)((fu - flu) * 256), fy = (int)((fv - flv) * 256);
    auto wrap = [](int i, int n) {
        i %= n;
        return i < 0 ? i + n : i;
    };
    int xa = wrap(x0, t.w), xb = wrap(x0 + 1, t.w), ya = wrap(y0, t.h), yb = wrap(y0 + 1, t.h);
    const uint32_t* p = t.px.data();
    uint32_t top = Lerp(p[(size_t)ya * t.w + xa], p[(size_t)ya * t.w + xb], fx);
    uint32_t bottom = Lerp(p[(size_t)yb * t.w + xa], p[(size_t)yb * t.w + xb], fx);
    return Lerp(top, bottom, fy);
}

}  // namespace

void ModelView::Show(const std::wstring& dff, const std::wstring& txd) {
    if (m_state != State::None && dff == m_dff && txd == m_txd) return;
    std::wstring stamp = Stamp(dff) + Stamp(txd);
    bool same = m_model && stamp == m_stamp;  // turned on or off: the files only moved
    m_dff = dff, m_txd = txd, m_stamp = stamp;
    if (same) return;
    ++*m_asked;
    m_model.reset();
    m_state = State::Waiting;
    m_readAt = GetTickCount64() + 150;  // a moment after the last choice: the arrows run through the list
    m_yaw = 0.35f, m_zoom = 1;
    m_dirty = true;
}

void ModelView::Clear() {
    if (m_state == State::None) return;
    ++*m_asked;
    m_dff.clear(), m_txd.clear(), m_stamp.clear();
    m_model.reset();
    m_state = State::None;
}

void ModelView::Turn(float angle) {
    if (m_state == State::Ready) m_yaw += angle, m_dirty = true;
}

void ModelView::Read() {
    m_state = State::Loading;
    std::weak_ptr<unsigned> asked = m_asked;  // gone with the page
    task::Async([this, asked, mine = *m_asked, dff = m_dff, txd = m_txd] {
        auto model = std::make_shared<rw::Model>();
        bool ok = rw::Load(dff, txd, *model);
        task::Post([this, asked, mine, model, ok] {
            auto now = asked.lock();
            if (!now || *now != mine) return;
            if (ok) m_model = std::make_unique<rw::Model>(std::move(*model));
            m_state = ok ? State::Ready : State::Failed;
            m_dirty = true;
        });
    });
}

void ModelView::Frame(ui::Ui& ui, const ui::Rect& box) {
    auto& g = ui.g;
    if (m_state == State::Waiting && GetTickCount64() >= m_readAt) Read();
    if (m_state != State::Ready) {
        const wchar_t* text = m_state == State::None     ? L""
                              : m_state == State::Failed ? TR(L"Не удалось прочитать модель этого скина.", L"This skin's model could not be read.")
                                                         : TR(L"Загрузка модели...", L"Loading the model...");
        g.Text(style::kBody, box.x + box.w / 2, box.y + box.h / 2, text, colour::kDim, Edge::Thin, Align::Center);
        return;
    }
    if (float moved = ui.Drag(box)) Turn(moved * 0.012f);
    if (float wheel = ui.In().wheel; wheel && ui.Over(box)) m_zoom = std::clamp(m_zoom * std::pow(1.12f, wheel), 0.7f, 3.0f), m_dirty = true;
    int w = (int)(box.w * g.Scale()), h = (int)(box.h * g.Scale());
    if (m_dirty || w != m_w || h != m_h) Render(w, h), m_dirty = false;
    g.Pixels(m_frame.data(), m_w, m_h, box.x, box.y);
}

// The model drawn into m_frame over nothing: kSuper x kSuper samples a pixel, a depth buffer, the textures' texels
// bilinear, the light from the front above.
void ModelView::Render(int w, int h) {
    m_w = w, m_h = h;
    if (w < 1 || h < 1) return;
    int W = w * kSuper, H = h * kSuper;
    std::vector<uint32_t> color((size_t)W * H);

    if (m_model) {
        const rw::Model& m = *m_model;
        float c[3], hz = std::max((m.max[2] - m.min[2]) * 0.5f, 1e-3f), rxy = 1e-3f;
        for (int k = 0; k < 3; ++k) c[k] = (m.min[k] + m.max[k]) * 0.5f;
        for (const auto& v : m.vertices) rxy = std::max(rxy, std::hypot(v.x - c[0], v.y - c[1]));
        const int room = H;
        float midY = room * 0.5f;
        const float tanHalf = 0.2679f;  // 30 degrees of view, top to bottom
        float f = room * 0.5f / tanHalf, aspect = (float)W / room;
        float dist = std::max(hz / (0.86f * tanHalf), rxy / (0.86f * tanHalf * aspect)) + rxy;
        dist = std::max(dist / m_zoom, rxy * 1.05f + 1e-3f);

        // the shadow on the floor
        float ex = W * 0.5f, ey = midY - f * (m.min[2] - c[2]) / dist, rx = f * rxy * 0.8f / dist, ry = rx * 0.2f;
        for (int y = std::max(0, (int)(ey - ry)); y < std::min(H, (int)(ey + ry) + 1); ++y)
            for (int x = std::max(0, (int)(ex - rx)); x < std::min(W, (int)(ex + rx) + 1); ++x) {
                float dx = (x - ex) / rx, dy = (y - ey) / ry, d = dx * dx + dy * dy;
                if (d < 1) color[(size_t)y * W + x] = (uint32_t)((1 - d) * 150) << 24;
            }

        // the camera in front (the model's +Y, a ped's front), turned by m_yaw around Z
        size_t n = m.vertices.size();
        std::vector<float> sx(n), sy(n), iw(n), light(n);
        float cs = std::cos(m_yaw), sn = std::sin(m_yaw);
        const float L[3] = {0.43f, 0.72f, 0.54f};
        for (size_t i = 0; i < n; ++i) {
            const auto& v = m.vertices[i];
            float X = v.x - c[0], Y = v.y - c[1], Z = v.z - c[2];
            float xr = X * cs - Y * sn, yr = X * sn + Y * cs, d = dist - yr;
            iw[i] = d > 1e-4f ? 1.0f / d : -1.0f;
            sx[i] = W * 0.5f - f * xr * iw[i];
            sy[i] = midY - f * Z * iw[i];
            float nx = v.nx * cs - v.ny * sn, ny = v.nx * sn + v.ny * cs;
            light[i] = 0.42f + 0.72f * std::fabs(nx * L[0] + ny * L[1] + v.nz * L[2]);
        }
        std::vector<float> depth((size_t)W * H, 0.0f);  // 1 / distance: the nearer, the larger
        for (const auto& t : m.triangles) {
            uint32_t a = t.a, b = t.b, d = t.c;
            if (iw[a] <= 0 || iw[b] <= 0 || iw[d] <= 0) continue;
            const rw::Material& mat = m.materials[t.material];
            if ((mat.color >> 24) == 0) continue;
            const rw::Texture* tex = mat.texture >= 0 ? &m.textures[mat.texture] : nullptr;
            float x0 = sx[a], y0 = sy[a], x1 = sx[b], y1 = sy[b], x2 = sx[d], y2 = sy[d];
            float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
            // the game draws only the faces turned to it: a toon outline (a black shell, its faces inward) stays an edge
            if (area > -1e-6f) continue;
            float inv = 1.0f / area;
            int minX = std::max(0, (int)std::floor(std::min({x0, x1, x2})));
            int maxX = std::min(W - 1, (int)std::ceil(std::max({x0, x1, x2})));
            int minY = std::max(0, (int)std::floor(std::min({y0, y1, y2})));
            int maxY = std::min(H - 1, (int)std::ceil(std::max({y0, y1, y2})));
            const auto &va = m.vertices[a], &vb = m.vertices[b], &vd = m.vertices[d];
            float u0 = va.u * iw[a], u1 = vb.u * iw[b], u2 = vd.u * iw[d];
            float v0 = va.v * iw[a], v1 = vb.v * iw[b], v2 = vd.v * iw[d];
            for (int y = minY; y <= maxY; ++y) {
                float py = y + 0.5f;
                for (int x = minX; x <= maxX; ++x) {
                    float px = x + 0.5f;
                    float b0 = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) * inv;
                    float b1 = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) * inv;
                    float b2 = 1.0f - b0 - b1;
                    if (b0 < 0 || b1 < 0 || b2 < 0) continue;
                    float z = b0 * iw[a] + b1 * iw[b] + b2 * iw[d];
                    size_t idx = (size_t)y * W + x;
                    if (z <= depth[idx]) continue;
                    uint32_t texel = mat.color;
                    if (tex)
                        texel = Modulate(Sample(*tex, (b0 * u0 + b1 * u1 + b2 * u2) / z, (b0 * v0 + b1 * v1 + b2 * v2) / z),
                                         mat.color);
                    if ((texel >> 24) < 110) continue;  // a cut-out's hole (hair, laces)
                    float li = b0 * light[a] + b1 * light[b] + b2 * light[d];
                    uint32_t out = 0xFF000000;
                    for (int s = 0; s < 24; s += 8) out |= (uint32_t)std::min(255, (int)(((texel >> s) & 255) * li)) << s;
                    color[idx] = out;
                    depth[idx] = z;
                }
            }
        }
    }

    m_frame.resize((size_t)w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint32_t sum[4] = {};
            for (int j = 0; j < kSuper; ++j)
                for (int i = 0; i < kSuper; ++i) {
                    uint32_t p = color[(size_t)(y * kSuper + j) * W + x * kSuper + i];
                    for (int s = 0; s < 4; ++s) sum[s] += (p >> (8 * s)) & 255;
                }
            constexpr uint32_t k = kSuper * kSuper;
            m_frame[(size_t)y * w + x] = (sum[3] / k) << 24 | (sum[2] / k) << 16 | (sum[1] / k) << 8 | sum[0] / k;
        }
}

}  // namespace coop::launcher::widgets
