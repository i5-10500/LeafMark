#pragma once
#include <wincodec.h>
#include <unordered_map>

// Markdown URLs are UTF-8. Resolve against the document, never the process directory.
inline wstring localImagePath(string_view url, const wstring &document) {
    if (url.empty() || url.size() > 100000)
        return {};
    auto hex = [](char c) {
        if (c >= '0' && c <= '9')
            return c - '0';
        if (c >= 'a' && c <= 'f')
            return c - 'a' + 10;
        if (c >= 'A' && c <= 'F')
            return c - 'A' + 10;
        return -1;
    };
    string s;
    for (size_t i = 0; i < url.size(); ++i) {
        if (url[i] == '%' && i + 2 < url.size()) {
            int a = hex(url[i + 1]), b = hex(url[i + 2]);
            if (a >= 0 && b >= 0) {
                s += char(a * 16 + b);
                i += 2;
                continue;
            }
        }
        if (url.substr(i, 5) == "&amp;") {
            s += '&';
            i += 4;
        } else
            s += url[i];
    }
    if (s.find('\0') != s.npos)
        return {};
    wstring path(s.size(), 0);
    auto n =
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), s.size(), path.data(), path.size());
    if (!n)
        return {};
    path.resize(n);
    if (!_wcsnicmp(path.c_str(), L"file:///", 8))
        path.erase(0, 8);
    if (path.empty())
        return {};
    replace(path.begin(), path.end(), L'/', L'\\');
    auto drive = [](const wstring &p) {
        return p.size() >= 3 && ((p[0] >= L'A' && p[0] <= L'Z') || (p[0] >= L'a' && p[0] <= L'z')) &&
               p[1] == L':' && p[2] == L'\\';
    };
    if (!drive(path)) {
        if (!drive(document) || path.find(L':') != path.npos || path.rfind(L"\\\\", 0) == 0)
            return {};
        path = document.substr(0, path.front() == L'\\' ? 2 : document.find_last_of(L"\\/") + 1) + path;
    }
    if (!drive(path) || path.find(L':', 2) != path.npos)
        return {};
    wchar_t full[32768];
    auto length = GetFullPathNameW(path.c_str(), 32768, full, nullptr);
    if (!length || length >= 32768)
        return {};
    auto type = GetDriveTypeW(wstring(full, 3).c_str());
    if (type != DRIVE_FIXED && type != DRIVE_REMOVABLE && type != DRIVE_CDROM && type != DRIVE_RAMDISK)
        return {};
    return wstring(full, length);
}

template <class T> struct ComObject {
    T *ptr = nullptr;
    ComObject() = default;
    ComObject(const ComObject &) = delete;
    ~ComObject() {
        if (ptr)
            ptr->Release();
    }
    T *operator->() const { return ptr; }
};

class ImageLoader {
    ComObject<IWICImagingFactory> factory;
    unordered_map<wstring, Page::Picture> cache;
    size_t remaining = 96u * 1024 * 1024;
    Page::Picture decode(const wstring &path, int width, int em) {
        if (!factory.ptr &&
            FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_IWICImagingFactory, reinterpret_cast<void **>(&factory.ptr))))
            return {};
        ComObject<IWICBitmapDecoder> decoder;
        ComObject<IWICBitmapFrameDecode> frame;
        UINT sw = 0, sh = 0;
        if (FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                      WICDecodeMetadataCacheOnDemand, &decoder.ptr)) ||
            FAILED(decoder->GetFrame(0, &frame.ptr)) || FAILED(frame->GetSize(&sw, &sh)) || !sw || !sh ||
            uint64_t(sw) * sh > 100000000)
            return {};
        double scale = min({em / 16.0, double(width) / sw, 8192.0 / sh, 8192.0 / sw});
        int w = max(1, int(sw * scale + .5)), h = max(1, int(sh * scale + .5));
        unsigned bytes = w * h * 4;
        if (bytes > remaining)
            return {};
        IWICBitmapSource *input = frame.ptr;
        ComObject<IWICBitmapScaler> scaler;
        if (unsigned(w) != sw || unsigned(h) != sh) {
            if (FAILED(factory->CreateBitmapScaler(&scaler.ptr)) ||
                FAILED(scaler->Initialize(input, w, h, WICBitmapInterpolationModeFant)))
                return {};
            input = scaler.ptr;
        }
        ComObject<IWICFormatConverter> converter;
        if (FAILED(factory->CreateFormatConverter(&converter.ptr)) ||
            FAILED(converter->Initialize(input, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                         nullptr, 0, WICBitmapPaletteTypeCustom)))
            return {};
        BITMAPINFO info{};
        auto &header = info.bmiHeader;
        header.biSize = sizeof(header);
        header.biWidth = w;
        header.biHeight = -h;
        header.biPlanes = 1;
        header.biBitCount = 32;
        void *bits = nullptr;
        shared_ptr<void> bitmap(CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0),
                                [](void *h) {
                                    if (h)
                                        DeleteObject(h);
                                });
        if (!bitmap || !bits || FAILED(converter->CopyPixels(nullptr, w * 4, bytes, (BYTE *)bits)))
            return {};
        remaining -= bytes;
        return make_shared<Page::Raster>(Page::Raster{w, h, move(bitmap)});
    }

  public:
    Page::Picture get(string_view url, const wstring &document, int width, int em) {
        auto path = localImagePath(url, document);
        if (path.empty())
            return {};
        auto hit = cache.find(path);
        if (hit != cache.end())
            return hit->second;
        if (cache.size() >= 512)
            return {};
        return cache.emplace(path, decode(path, width, em)).first->second;
    }
};
