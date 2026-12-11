// Pictures in the steps ("[path] text"): game icons (.dds as unpacked from the game files, also the small "*path"
// files that point to another one) and .png / .jpg / .bmp / .gif. Paths are full, or relative to the icons folder
// ("IconFolder" in [Steps] of settings.ini, else %APPDATA%\Poe2MapStat\icons; a game unpack folder works as it is),
// or to %APPDATA%\Poe2MapStat itself.
// Each picture is scaled down once per size, smoothly, and kept.
#include "app.h"

#include <memory>

#include <gdiplus.h>
#include <shlwapi.h>

#include <cmath>
#include <map>

#include "dds.h"

namespace {

struct Cached {
    StepIcon icon;
    ULONGLONG failedAt = 0;  // not found / not readable: tried again after a while (the file may come later)
};
std::map<std::pair<std::wstring, int>, Cached> gIcons;

void gdipStart() {
    static ULONG_PTR token = 0;
    if (token) return;
    Gdiplus::GdiplusStartupInput in;
    Gdiplus::GdiplusStartup(&token, &in, nullptr);
}

bool readFile(const std::wstring& path, std::string& out) {
    HANDLE f =
        CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    bool ok = GetFileSizeEx(f, &sz) && sz.QuadPart > 0 && sz.QuadPart < (64 << 20);
    if (ok) {
        out.resize((size_t)sz.QuadPart);
        DWORD got = 0;
        ok = ReadFile(f, out.data(), (DWORD)out.size(), &got, nullptr) && got == out.size();
    }
    CloseHandle(f);
    return ok;
}

// The path with each part spelled as it is on disk, matched without caring about upper / lower case. Windows already
// ignores case, but a folder made case-sensitive (unpacked from WSL, for one) does not: "art/2ditems" finds
// "Art/2DItems".
std::wstring matchCase(const std::wstring& path) {
    size_t start = path.find(L'\\');  // after "C:" (a network share's parts just stay as written)
    if (start == std::wstring::npos) return path;
    std::wstring out = path.substr(0, start);
    size_t at = start + 1;
    while (at <= path.size()) {
        size_t end = path.find(L'\\', at);
        std::wstring part = path.substr(at, end == std::wstring::npos ? std::wstring::npos : end - at);
        at = end == std::wstring::npos ? path.size() + 1 : end + 1;
        if (part.empty()) continue;
        std::wstring found = part;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((out + L"\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (CompareStringOrdinal(fd.cFileName, -1, part.c_str(), -1, TRUE) == CSTR_EQUAL) {
                    found = fd.cFileName;
                    break;
                }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        out += L"\\" + found;
    }
    return out;
}

bool readFileAnyCase(const std::wstring& path, std::string& out) {
    return readFile(path, out) || readFile(matchCase(path), out);
}

// a drive path (C:\...); network paths are not used (resolve() strips leading backslashes)
bool isFull(const std::wstring& p) { return p.size() > 1 && p[1] == L':'; }

std::wstring resolve(std::wstring p) {
    for (auto& c : p)
        if (c == L'/') c = L'\\';
    while (!p.empty() && p[0] == L'\\') p.erase(0, 1);
    if (isFull(p)) return p;
    // the icons folder first, then the data folder itself (game folders copied straight into it)
    for (const std::wstring& root : {iconsFolder(), gDataDir}) {
        std::wstring f = root + L"\\" + p;
        if (GetFileAttributesW(f.c_str()) != INVALID_FILE_ATTRIBUTES) return f;
        std::wstring m = matchCase(f);
        if (GetFileAttributesW(m.c_str()) != INVALID_FILE_ATTRIBUTES) return m;
    }
    return iconsFolder() + L"\\" + p;
}

// The picture as 8-bit RGBA.
bool load(const std::wstring& path, dds::Image& img) {
    std::wstring p = path;
    std::string bytes;
    for (int hops = 0; hops < 4; ++hops) {
        if (!readFileAnyCase(p, bytes)) return false;
        if (bytes.empty() || bytes[0] != '*') break;
        // "*Art/...": the game keeps one copy of a picture, this file names it
        std::string to = bytes.substr(1);
        while (!to.empty() && (to.back() == '\r' || to.back() == '\n' || to.back() == ' ' || to.back() == 0))
            to.pop_back();
        p = resolve(W(to));
    }
    if (bytes.size() >= 4 && bytes.compare(0, 4, "DDS ") == 0) return dds::decode(bytes, img);
    gdipStart();
    IStream* s = SHCreateMemStream((const BYTE*)bytes.data(), (UINT)bytes.size());
    if (!s) return false;
    bool ok = false;
    {
        Gdiplus::Bitmap b(s);
        if (b.GetLastStatus() == Gdiplus::Ok && b.GetWidth() && b.GetHeight()) {
            Gdiplus::Rect r(0, 0, (INT)b.GetWidth(), (INT)b.GetHeight());
            Gdiplus::BitmapData d;
            if (b.LockBits(&r, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &d) == Gdiplus::Ok) {
                img.w = r.Width, img.h = r.Height;
                img.rgba.resize((size_t)img.w * img.h * 4);
                for (int y = 0; y < img.h; ++y) {
                    const uint8_t* row = (const uint8_t*)d.Scan0 + (ptrdiff_t)y * d.Stride;
                    for (int x = 0; x < img.w; ++x) {
                        uint8_t* o = &img.rgba[((size_t)y * img.w + x) * 4];
                        o[0] = row[x * 4 + 2], o[1] = row[x * 4 + 1], o[2] = row[x * 4], o[3] = row[x * 4 + 3];
                    }
                }
                b.UnlockBits(&d);
                ok = true;
            }
        }
    }
    s->Release();
    return ok;
}

// Transparent edges cut off (game icons have room around them), then scaled to fit size x size: every source pixel
// adds to the target pixels it covers (smooth when scaling far down), premultiplied for AlphaBlend.
StepIcon make(const dds::Image& im, int size) {
    int x0 = im.w, y0 = im.h, x1 = -1, y1 = -1;
    for (int y = 0; y < im.h; ++y)
        for (int x = 0; x < im.w; ++x)
            if (im.rgba[((size_t)y * im.w + x) * 4 + 3] > 8)
                x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
    if (x1 < 0) return {};
    int sw = x1 - x0 + 1, sh = y1 - y0 + 1;
    double sc = std::min(1.0, std::min((double)size / sw, (double)size / sh));
    int tw = std::max(1, (int)std::lround(sw * sc)), th = std::max(1, (int)std::lround(sh * sc));
    // averaged in linear light (in sRGB numbers small bright details turn dark and muddy when scaled far down)
    static double lin[256];
    if (lin[255] == 0)
        for (int i = 0; i < 256; ++i) {
            double c = i / 255.0;
            lin[i] = c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
        }
    std::vector<double> acc((size_t)tw * th * 4, 0), wsum((size_t)tw * th, 0);
    double fx = (double)tw / sw, fy = (double)th / sh;
    for (int y = 0; y < sh; ++y) {
        double ty0 = y * fy, ty1 = (y + 1) * fy;
        for (int x = 0; x < sw; ++x) {
            const uint8_t* p = &im.rgba[((size_t)(y + y0) * im.w + x + x0) * 4];
            double a = p[3] / 255.0, tx0 = x * fx, tx1 = (x + 1) * fx;
            for (int ty = (int)ty0; ty < th && ty < ty1; ++ty) {
                double hy = std::min(ty1, ty + 1.0) - std::max(ty0, (double)ty);
                if (hy <= 0) continue;
                for (int tx = (int)tx0; tx < tw && tx < tx1; ++tx) {
                    double wv = hy * (std::min(tx1, tx + 1.0) - std::max(tx0, (double)tx));
                    if (wv <= 0) continue;
                    double* q = &acc[((size_t)ty * tw + tx) * 4];
                    q[0] += lin[p[0]] * a * wv, q[1] += lin[p[1]] * a * wv, q[2] += lin[p[2]] * a * wv;
                    q[3] += p[3] * wv;
                    wsum[(size_t)ty * tw + tx] += wv;
                }
            }
        }
    }
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = tw;
    bi.bmiHeader.biHeight = -th;  // top row first
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp) return {};
    uint8_t* o = (uint8_t*)bits;
    // back to sRGB, then a light sharpen (the average softens edges): colour = average + 0.6 * (it - neighbours)
    std::vector<double> col((size_t)tw * th * 3), alpha((size_t)tw * th);
    for (size_t i = 0; i < (size_t)tw * th; ++i) {
        double ws = wsum[i] > 0 ? wsum[i] : 1, a = acc[i * 4 + 3] / ws / 255.0;
        alpha[i] = a;
        for (int c = 0; c < 3; ++c) {
            double v = a > 0 ? acc[i * 4 + c] / ws / a : 0;  // unpremultiplied, linear
            v = v <= 0.0031308 ? v * 12.92 : 1.055 * std::pow(v, 1 / 2.4) - 0.055;
            col[i * 3 + c] = v;
        }
    }
    for (int y = 0; y < th; ++y)
        for (int x = 0; x < tw; ++x) {
            size_t i = (size_t)y * tw + x;
            for (int c = 0; c < 3; ++c) {
                double sum = 0;
                int n = 0;
                for (auto [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                    int X = x + dx, Y = y + dy;
                    if (X < 0 || Y < 0 || X >= tw || Y >= th || alpha[(size_t)Y * tw + X] < 0.5) continue;
                    sum += col[((size_t)Y * tw + X) * 3 + c], ++n;
                }
                double v = col[i * 3 + c];
                if (n) v += 0.6 * (v - sum / n);
                v = std::clamp(v, 0.0, 1.0) * alpha[i];  // premultiplied for AlphaBlend
                o[i * 4 + 2 - c] = (uint8_t)(v * 255 + 0.5);  // BGRA
            }
            o[i * 4 + 3] = (uint8_t)(alpha[i] * 255 + 0.5);
        }
    return {bmp, tw, th};
}

}  // namespace

std::wstring iconsFolder() {
    wchar_t buf[MAX_PATH] = {};
    GetPrivateProfileStringW(L"Steps", L"IconFolder", L"", buf, MAX_PATH, iniPath().c_str());
    std::wstring f = buf[0] ? buf : gDataDir + L"\\icons";
    while (!f.empty() && (f.back() == L'\\' || f.back() == L'/')) f.pop_back();
    return f;
}

const StepIcon* stepIcon(const std::string& path, int size) {
    if (path.empty() || size <= 0) return nullptr;
    std::wstring full = resolve(W(path));
    std::wstring low = full;
    CharLowerBuffW(low.data(), (DWORD)low.size());  // "Art" and "art" are one picture
    auto key = std::make_pair(low, size);
    auto it = gIcons.find(key);
    if (it != gIcons.end()) {
        if (it->second.icon.bmp) return &it->second.icon;
        if (GetTickCount64() - it->second.failedAt < 5000) return nullptr;
    }
    Cached c;
    dds::Image img;
    if (load(full, img)) c.icon = make(img, size);
    if (!c.icon.bmp) c.failedAt = GetTickCount64();
    Cached& slot = gIcons[key];
    if (slot.icon.bmp) DeleteObject(slot.icon.bmp);
    slot = c;
    return slot.icon.bmp ? &slot.icon : nullptr;
}

void drawStepIcon(HDC dc, const StepIcon* ic, int x, int y, int alpha) {
    if (!ic || !ic->bmp) return;
    HDC m = CreateCompatibleDC(dc);
    HGDIOBJ o = SelectObject(m, ic->bmp);
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)std::clamp(alpha, 0, 255), AC_SRC_ALPHA};
    AlphaBlend(dc, x, y, ic->w, ic->h, m, 0, 0, ic->w, ic->h, bf);
    SelectObject(m, o);
    DeleteDC(m);
}

// ---- Options > Imports > Import icons: pictures copied into the icons folder. A path with an "Art" folder in it
// keeps its path from there on (so "[Art/2DItems/...dds]" finds it); other pictures go in as "<picked folder>\..."
// for a folder, or straight into the icons folder for single files. Runs in the background; existing files are
// replaced.
void importIcons() {
    enum { CMD_FILES = 1, CMD_FOLDER };
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, CMD_FILES, L"Icon files...");
    AppendMenuW(m, MF_STRING, CMD_FOLDER, L"A folder (every picture in it, with its folders)...");
    RECT r;
    GetWindowRect(hImportIcons, &r);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, r.left, r.bottom, 0, hMain, nullptr);
    DestroyMenu(m);
    auto isPicture = [](const std::wstring& f) {
        std::wstring l = lowerW(f);
        for (const wchar_t* e : {L".dds", L".png", L".jpg", L".jpeg", L".bmp", L".gif"})
            if (l.size() > wcslen(e) && l.compare(l.size() - wcslen(e), wcslen(e), e) == 0) return true;
        return false;
    };
    // the file's path inside the icons folder: from its "Art" folder on, else under base
    auto target = [](const std::wstring& file, const std::wstring& base) {
        std::wstring l = L"\\" + lowerW(file);
        size_t a = l.rfind(L"\\art\\");
        if (a != std::wstring::npos) return file.substr(a);  // l has one "\" more in front: this starts at "Art\"
        return file.substr(base.size() + (base.empty() ? 0 : 1));
    };
    std::vector<std::pair<std::wstring, std::wstring>> jobs;  // from, to (relative)
    if (cmd == CMD_FILES) {
        for (auto& f : pickFiles(hMain, L"Icons", L"Pictures", L"*.dds;*.png;*.jpg;*.jpeg;*.bmp;*.gif")) {
            size_t slash = f.find_last_of(L'\\');
            jobs.push_back({f, target(f, f.substr(0, slash))});
        }
    } else if (cmd == CMD_FOLDER) {
        std::wstring root = pickFolder(hMain, L"Folder with icons");
        if (root.empty()) return;
        while (!root.empty() && root.back() == L'\\') root.pop_back();
        std::wstring parent = root.substr(0, root.find_last_of(L'\\'));
        std::vector<std::wstring> dirs = {root};
        while (!dirs.empty()) {
            std::wstring dir = dirs.back();
            dirs.pop_back();
            WIN32_FIND_DATAW fd;
            HANDLE f = FindFirstFileW((dir + L"\\*").c_str(), &fd);
            if (f == INVALID_HANDLE_VALUE) continue;
            do {
                std::wstring n = fd.cFileName;
                if (n == L"." || n == L"..") continue;
                std::wstring p = dir + L"\\" + n;
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) dirs.push_back(p);
                else if (isPicture(n)) jobs.push_back({p, target(p, parent)});
            } while (FindNextFileW(f, &fd));
            FindClose(f);
        }
    }
    if (jobs.empty()) {
        if (cmd)
            MessageBoxW(hMain, L"No pictures (.dds, .png, .jpg, .bmp, .gif) found.", L"Import icons",
                        MB_ICONINFORMATION);
        return;
    }
    SetWindowTextW(hImportIcons, L"Importing...");  // until the copy is done
    EnableWindow(hImportIcons, FALSE);
    std::thread([jobs] {
        std::wstring dest = iconsFolder();
        CreateDirectoryW(dest.c_str(), nullptr);  // before its subfolders
        int done = 0, failed = 0;
        for (auto& [from, rel] : jobs) {
            std::wstring to = dest + L"\\" + rel;
            for (size_t i = dest.size() + 1; i < to.size(); ++i)  // its folders
                if (to[i] == L'\\') CreateDirectoryW(to.substr(0, i).c_str(), nullptr);
            if (CopyFileW(from.c_str(), to.c_str(), FALSE)) ++done;
            else ++failed;
        }
        auto* r = new IconsImported{std::to_wstring(done) + L" pictures imported into " + dest +
                                        (failed ? L"\n" + std::to_wstring(failed) + L" could not be copied." : L""),
                                    failed > 0};
        if (!PostMessageW(hMain, WM_ICONS_IMPORTED, 0, (LPARAM)r)) delete r;  // the window is shown on the UI thread
    }).detach();
}

// WM_ICONS_IMPORTED: the copy is done (UI thread)
void iconsImported(LPARAM lp) {
    std::unique_ptr<IconsImported> r((IconsImported*)lp);
    SetWindowTextW(hImportIcons, L"Import icons...");
    EnableWindow(hImportIcons, TRUE);
    MessageBoxW(hMain, r->msg.c_str(), L"Import icons", r->failed ? MB_ICONWARNING : MB_ICONINFORMATION);
}
