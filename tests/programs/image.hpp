#pragma once

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace numen::testing::programs {

struct Image {
    long width = 0;
    long height = 0;
    std::vector<std::uint8_t> rgba;

    bool empty() const { return rgba.empty(); }
    const std::uint8_t *at(long x, long y) const { return rgba.data() + (y * width + x) * 4; }
};

inline Image loadPNG(const std::string &path) {
    Image image;
    CFStringRef text = CFStringCreateWithCString(nullptr, path.c_str(), kCFStringEncodingUTF8);
    CFURLRef url = CFURLCreateWithFileSystemPath(nullptr, text, kCFURLPOSIXPathStyle, false);
    CFRelease(text);
    CGImageSourceRef source = CGImageSourceCreateWithURL(url, nullptr);
    CFRelease(url);
    if (!source) return image;
    CGImageRef picture = CGImageSourceCreateImageAtIndex(source, 0, nullptr);
    CFRelease(source);
    if (!picture) return image;
    long width = static_cast<long>(CGImageGetWidth(picture)), height = static_cast<long>(CGImageGetHeight(picture));
    if (CGImageGetBitsPerPixel(picture) == 32) {
        CFDataRef data = CGDataProviderCopyData(CGImageGetDataProvider(picture));
        if (data) {
            long row = static_cast<long>(CGImageGetBytesPerRow(picture));
            const std::uint8_t *bytes = CFDataGetBytePtr(data);
            image.width = width;
            image.height = height;
            image.rgba.resize(static_cast<std::size_t>(width * height * 4));
            for (long y = 0; y < height; ++y)
                std::copy(bytes + y * row, bytes + y * row + width * 4, image.rgba.begin() + y * width * 4);
            CFRelease(data);
        }
    }
    CGImageRelease(picture);
    return image;
}

struct Difference {
    double channel[3] = {0, 0, 0};
    double mean = 0;
    double outliers = 0;
    int largest = 0;
};

inline Difference compare(const Image &a, const Image &b, int outlier = 16) {
    Difference d;
    if (a.empty() || a.width != b.width || a.height != b.height) {
        d.mean = 255;
        d.outliers = 1;
        d.largest = 255;
        return d;
    }
    long count = a.width * a.height, far = 0;
    for (long i = 0; i < count; ++i) {
        int most = 0;
        for (int c = 0; c < 3; ++c) {
            int e = std::abs(int(a.rgba[std::size_t(i * 4 + c)]) - int(b.rgba[std::size_t(i * 4 + c)]));
            d.channel[c] += e;
            most = std::max(most, e);
        }
        if (most > outlier) ++far;
        d.largest = std::max(d.largest, most);
    }
    for (double &c : d.channel) c /= double(count);
    d.mean = (d.channel[0] + d.channel[1] + d.channel[2]) / 3;
    d.outliers = double(far) / double(count);
    return d;
}

struct Patch {
    double red = 0, green = 0, blue = 0;
    double brightness() const { return (red + green + blue) / 3; }
};

inline Patch average(const Image &image, double fx, double fy, double fw, double fh) {
    Patch p;
    if (image.empty()) return p;
    long x0 = long(fx * double(image.width)), y0 = long(fy * double(image.height));
    long x1 = std::max(x0 + 1, long((fx + fw) * double(image.width))), y1 = std::max(y0 + 1, long((fy + fh) * double(image.height)));
    x1 = std::min(x1, image.width);
    y1 = std::min(y1, image.height);
    long n = 0;
    for (long y = y0; y < y1; ++y)
        for (long x = x0; x < x1; ++x) {
            const std::uint8_t *c = image.at(x, y);
            p.red += c[0];
            p.green += c[1];
            p.blue += c[2];
            ++n;
        }
    if (n > 0) {
        p.red /= double(n);
        p.green /= double(n);
        p.blue /= double(n);
    }
    return p;
}


inline double brightness(const Image &image) {
    return average(image, 0, 0, 1, 1).brightness();
}

inline double detail(const Image &image, double fx, double fy, double fw, double fh, long step = 2) {
    if (image.empty()) return 0;
    long x0 = long(fx * double(image.width)), y0 = long(fy * double(image.height));
    long x1 = std::min(long((fx + fw) * double(image.width)), image.width - step), y1 = std::min(long((fy + fh) * double(image.height)), image.height - step);
    auto luma = [&](long x, long y) {
        const std::uint8_t *c = image.at(x, y);
        return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2];
    };
    double sum = 0;
    long n = 0;
    for (long y = y0; y < y1; ++y)
        for (long x = x0; x < x1; ++x) {
            double l = luma(x, y);
            sum += std::fabs(l - luma(x + step, y)) + std::fabs(l - luma(x, y + step));
            ++n;
        }
    return n > 0 ? sum / double(n) : 0;
}

}
