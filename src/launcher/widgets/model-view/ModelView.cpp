#include "widgets/model-view/ModelView.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <thread>

#include "shared/i18n/Lang.h"
#include "shared/ui/Theme.h"

namespace launcher {

namespace {

constexpr UINT WM_MODEL_LOADED = WM_APP + 40;  // wParam: the generation asked, lParam: a heap Loaded
constexpr UINT_PTR kTimerLoad = 1;             // a moment after the last choice: the arrows run through the list
constexpr int kSuper = 2;                      // samples per pixel side: smooth edges
const wchar_t kClass[] = L"SATogetherModelView";

struct Loaded {
    bool ok = false;
    rw::Model model;
};

std::wstring Stamp(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)) return L"-;";
    wchar_t b[64];
    swprintf(b, 64, L"%lu.%lu.%lu;", a.nFileSizeLow, a.ftLastWriteTime.dwLowDateTime, a.ftLastWriteTime.dwHighDateTime);
    return b;
}

uint32_t Argb(COLORREF c) { return 0xFF000000u | (uint32_t)GetRValue(c) << 16 | (uint32_t)GetGValue(c) << 8 | GetBValue(c); }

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

HWND ModelView::Create(HWND parent, int x, int y, int w, int h) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc{};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = Proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = kClass;
        RegisterClassW(&wc);
        registered = true;
    }
    CreateWindowExW(0, kClass, L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), this);
    ui::Place(m_hwnd, x, y, w, h);
    return m_hwnd;
}

void ModelView::Show(const std::wstring& dff, const std::wstring& txd) {
    std::wstring stamp = Stamp(dff) + Stamp(txd);
    if (m_state != State::None && dff == m_dff && txd == m_txd && stamp == m_stamp) return;
    m_dff = dff, m_txd = txd, m_stamp = stamp;
    ++m_generation;
    m_model.reset();
    m_state = State::Waiting;
    m_yaw = 0, m_zoom = 1;
    SetTimer(m_hwnd, kTimerLoad, 150, nullptr);
    Invalidate();
}

void ModelView::Clear() {
    if (m_state == State::None) return;
    m_dff.clear(), m_txd.clear(), m_stamp.clear();
    ++m_generation;
    KillTimer(m_hwnd, kTimerLoad);
    m_model.reset();
    m_state = State::None;
    Invalidate();
}

void ModelView::Start() {
    m_state = State::Loading;
    HWND hwnd = m_hwnd;
    unsigned generation = m_generation;
    std::wstring dff = m_dff, txd = m_txd;
    std::thread([hwnd, generation, dff, txd] {
        auto* r = new Loaded;
        r->ok = rw::Load(dff, txd, r->model);
        if (!PostMessageW(hwnd, WM_MODEL_LOADED, generation, (LPARAM)r)) delete r;
    }).detach();
    Invalidate();
}

void ModelView::Invalidate() {
    m_dirty = true;
    if (m_hwnd) InvalidateRect(m_hwnd, nullptr, FALSE);
}

LRESULT CALLBACK ModelView::Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* self = (ModelView*)((CREATESTRUCTW*)lp)->lpCreateParams;
        self->m_hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
    }
    auto* self = (ModelView*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    return self ? self->Handle(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT ModelView::Handle(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_TIMER:
            // read only once it is seen: not for the tab left behind or the window's start
            if (wp == kTimerLoad && IsWindowVisible(m_hwnd)) {
                KillTimer(m_hwnd, kTimerLoad);
                Start();
            }
            return 0;
        case WM_MODEL_LOADED: {
            std::unique_ptr<Loaded> r((Loaded*)lp);
            if (wp != m_generation) return 0;
            if (r->ok) m_model = std::make_unique<rw::Model>(std::move(r->model));
            m_state = r->ok ? State::Ready : State::Failed;
            Invalidate();
            return 0;
        }
        case WM_LBUTTONDOWN:
            SetFocus(m_hwnd);
            if (m_state != State::Ready) return 0;
            m_dragging = true, m_dragX = GET_X_LPARAM(lp), m_dragYaw = m_yaw;
            SetCapture(m_hwnd);
            return 0;
        case WM_MOUSEMOVE:
            if (m_dragging) {
                m_yaw = m_dragYaw + (GET_X_LPARAM(lp) - m_dragX) * 0.012f;
                Invalidate();
            }
            return 0;
        case WM_LBUTTONUP:
            if (m_dragging) ReleaseCapture();
            return 0;
        case WM_CAPTURECHANGED:
            m_dragging = false;
            return 0;
        case WM_LBUTTONDBLCLK:
            m_yaw = 0, m_zoom = 1;
            Invalidate();
            return 0;
        case WM_MOUSEWHEEL:
            if (m_state == State::Ready) {
                m_zoom = std::clamp(m_zoom * std::pow(1.12f, GET_WHEEL_DELTA_WPARAM(wp) / 120.0f), 0.7f, 3.0f);
                Invalidate();
            }
            return 0;
        case WM_SETCURSOR:
            if (m_state == State::Ready && LOWORD(lp) == HTCLIENT) {
                SetCursor(LoadCursorW(nullptr, (LPCWSTR)IDC_SIZEWE));
                return TRUE;
            }
            break;
        case WM_SIZE:
            m_dirty = true;
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            Paint();
            return 0;
    }
    return DefWindowProcW(m_hwnd, msg, wp, lp);
}

// The model drawn into m_frame: kSuper x kSuper samples a pixel, a depth buffer, the textures' texels bilinear, the
// light from the front above.
void ModelView::Render(int w, int h) {
    int W = w * kSuper, H = h * kSuper;
    std::vector<uint32_t> color((size_t)W * H);
    uint32_t top = Argb(RGB(46, 46, 52)), bottom = Argb(RGB(20, 20, 23));
    for (int y = 0; y < H; ++y) std::fill_n(color.begin() + (size_t)y * W, W, Lerp(top, bottom, y * 256 / H));

    if (m_state == State::Ready && m_model) {
        const rw::Model& m = *m_model;
        float c[3], hz = std::max((m.max[2] - m.min[2]) * 0.5f, 1e-3f), rxy = 1e-3f;
        for (int k = 0; k < 3; ++k) c[k] = (m.min[k] + m.max[k]) * 0.5f;
        for (const auto& v : m.vertices) rxy = std::max(rxy, std::hypot(v.x - c[0], v.y - c[1]));
        // the model above the hint's line
        int room = H - ui::Px(20) * kSuper;
        float midY = room * 0.5f + kSuper * 2;
        const float tanHalf = 0.2679f;  // 30 degrees of view, top to bottom
        float f = room * 0.5f / tanHalf, aspect = (float)W / room;
        float dist = std::max(hz / (0.86f * tanHalf), rxy / (0.86f * tanHalf * aspect)) + rxy;
        dist = std::max(dist / m_zoom, rxy * 1.05f + 1e-3f);

        // the shadow on the floor
        float ex = W * 0.5f, ey = midY - f * (m.min[2] - c[2]) / dist, rx = f * rxy * 0.8f / dist, ry = rx * 0.2f;
        for (int y = std::max(0, (int)(ey - ry)); y < std::min(H, (int)(ey + ry) + 1); ++y)
            for (int x = std::max(0, (int)(ex - rx)); x < std::min(W, (int)(ex + rx) + 1); ++x) {
                float dx = (x - ex) / rx, dy = (y - ey) / ry, d = dx * dx + dy * dy;
                if (d < 1) color[(size_t)y * W + x] = Lerp(color[(size_t)y * W + x], 0xFF000000, (int)((1 - d) * 150));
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

    m_frame.assign((size_t)w * h, 0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint32_t sum[3] = {0, 0, 0};
            for (int j = 0; j < kSuper; ++j)
                for (int i = 0; i < kSuper; ++i) {
                    uint32_t p = color[(size_t)(y * kSuper + j) * W + x * kSuper + i];
                    sum[0] += p & 255, sum[1] += (p >> 8) & 255, sum[2] += (p >> 16) & 255;
                }
            int k = kSuper * kSuper;
            m_frame[(size_t)y * w + x] = 0xFF000000u | (sum[2] / k) << 16 | (sum[1] / k) << 8 | sum[0] / k;
        }
}

void ModelView::Paint() {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(m_hwnd, &ps);
    RECT rc;
    GetClientRect(m_hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w > 0 && h > 0) {
        if (m_dirty || w != m_frameW || h != m_frameH) {
            Render(w, h);
            m_frameW = w, m_frameH = h, m_dirty = false;
        }
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;  // top-down
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (mem && bmp && bits) {
            memcpy(bits, m_frame.data(), m_frame.size() * 4);
            HGDIOBJ oldBmp = SelectObject(mem, bmp);
            HGDIOBJ oldFont = SelectObject(mem, ui::GetFont(ui::Font::Normal));
            SetBkMode(mem, TRANSPARENT);
            SetTextColor(mem, ui::kMuted);
            S text = m_state == State::None     ? S::PreviewNone
                     : m_state == State::Failed ? S::PreviewFailed
                                                : S::PreviewLoading;
            if (m_state != State::Ready) {
                RECT r = {ui::Px(20), 0, w - ui::Px(20), h};
                RECT calc = r;
                DrawTextW(mem, Tr(text), -1, &calc, DT_CENTER | DT_WORDBREAK | DT_CALCRECT);
                int th = calc.bottom - calc.top;
                r.top = (h - th) / 2, r.bottom = r.top + th;
                DrawTextW(mem, Tr(text), -1, &r, DT_CENTER | DT_WORDBREAK);
            } else {
                SelectObject(mem, ui::GetFont(ui::Font::Small));
                RECT r = {ui::Px(8), 0, w - ui::Px(8), h - ui::Px(8)};
                DrawTextW(mem, Tr(S::PreviewHint), -1, &r, DT_CENTER | DT_BOTTOM | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
            HBRUSH line = CreateSolidBrush(ui::kLine);
            FrameRect(mem, &rc, line);
            DeleteObject(line);
            BitBlt(dc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
            SelectObject(mem, oldFont);
            SelectObject(mem, oldBmp);
        }
        if (bmp) DeleteObject(bmp);
        if (mem) DeleteDC(mem);
    }
    EndPaint(m_hwnd, &ps);
}

}  // namespace launcher
