#include <windows.h>
#include <cstring>
#include <cmath>
#include <cstdlib>  // for rand/srand
#include <algorithm>  // for std::swap, std::max, std::min

// Quick hash to get seed from uniqueName
unsigned int hash(const char* str) {
    unsigned int h = 0;
    while (*str) h = h * 31 + *str++;
    return h;
}

// Perm table for Perlin noise (basic array for fake randomness)
static int permutation[512] = {0};  // Global, set up with seed

// Fade func (smoothstep style)
float fade(float t) {
    return t * t * t * (t * (t * 6 - 15) + 10);
}

// Gradient func (dot product) with norm (divide by sqrt(2) to make it unit length)
float grad(int hash, float x, float y) {
    float g;
    switch (hash & 3) {
        case 0: g = x + y; break;
        case 1: g = -x + y; break;
        case 2: g = x - y; break;
        case 3: g = -x - y; break;
        default: g = 0;
    }
    return g / 1.41421356237f;  // Norm: sqrt(2) ≈ 1.414
}

// Classic 2D Perlin noise
float perlinNoise(float x, float y, unsigned int seed) {
    // Set up perm table from seed (we do it every time for simplicity)
    srand(seed);
    for (int i = 0; i < 256; ++i) {
        permutation[i] = i;
    }
    for (int i = 255; i > 0; --i) {
        int j = rand() % (i + 1);
        std::swap(permutation[i], permutation[j]);
    }
    for (int i = 0; i < 256; ++i) {
        permutation[256 + i] = permutation[i];
    }

    int xi = (int)floor(x) & 255;
    int yi = (int)floor(y) & 255;
    x -= floor(x);
    y -= floor(y);

    float u = fade(x);
    float v = fade(y);

    int aa = permutation[permutation[xi] + yi];
    int ab = permutation[permutation[xi] + yi + 1];
    int ba = permutation[permutation[xi + 1] + yi];
    int bb = permutation[permutation[xi + 1] + yi + 1];

    float gaa = grad(aa, x, y);
    float gba = grad(ba, x - 1, y);
    float gab = grad(ab, x, y - 1);
    float gbb = grad(bb, x - 1, y - 1);

    float x1 = gaa + u * (gba - gaa);
    float x2 = gab + u * (gbb - gab);
    float interp = x1 + v * (x2 - x1);
    return (interp + 1.0f) * 0.5f;  // Scale to [0,1]
}

// fBm using Perlin (fractal Brownian motion) for layered noise
float fbm(float x, float y, unsigned int seed, int octaves = 8, float lacunarity = 2.05f, float gain = 0.55f) {
    float sum = 0.0f, amp = 1.0f, freq = 1.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * perlinNoise(x * freq, y * freq, seed);
        amp *= gain;  // Bump gain for bushier vibe
        freq *= lacunarity;  // Tiny lacunarity tweak for organic look
    }
    return sum;
}

// Basic DXT1 (BC1) squeeze for 4x4 RGBA block
// In: rgba[16*4] - 16 pixels array (4 bytes each: R,G,B,A)
// Out: dxt[8] - squeezed block
void compressDXT1Block(const unsigned char* rgba, unsigned char* dxt) {
    // Grab min/max colors (skip alpha for DXT1, flip to 1-bit alpha if A<128)
    unsigned int minColor[3] = {255, 255, 255};
    unsigned int maxColor[3] = {0, 0, 0};
    bool hasAlpha = false;
    for (int i = 0; i < 16; ++i) {
        unsigned char r = rgba[i*4 + 0];
        unsigned char g = rgba[i*4 + 1];
        unsigned char b = rgba[i*4 + 2];
        unsigned char a = rgba[i*4 + 3];
        if (a < 255) hasAlpha = true;  // Alpha mode if transparent
        minColor[0] = (std::min)(minColor[0], (unsigned int)r);
        minColor[1] = (std::min)(minColor[1], (unsigned int)g);
        minColor[2] = (std::min)(minColor[2], (unsigned int)b);
        maxColor[0] = (std::max)(maxColor[0], (unsigned int)r);
        maxColor[1] = (std::max)(maxColor[1], (unsigned int)g);
        maxColor[2] = (std::max)(maxColor[2], (unsigned int)b);
    }

    // Squash colors to 565
    unsigned short c0 = ((maxColor[0] >> 3) << 11) | ((maxColor[1] >> 2) << 5) | (maxColor[2] >> 3);
    unsigned short c1 = ((minColor[0] >> 3) << 11) | ((minColor[1] >> 2) << 5) | (minColor[2] >> 3);
    if (hasAlpha && c0 > c1) std::swap(c0, c1);  // For alpha, c0 <= c1 flips to 1-bit mode

    dxt[0] = c0 & 0xFF;
    dxt[1] = (c0 >> 8) & 0xFF;
    dxt[2] = c1 & 0xFF;
    dxt[3] = (c1 >> 8) & 0xFF;

    // Pixel indices
    unsigned int indices = 0;
    for (int i = 0; i < 16; ++i) {
        unsigned char r = rgba[i*4 + 0];
        unsigned char g = rgba[i*4 + 1];
        unsigned char b = rgba[i*4 + 2];
        unsigned char a = rgba[i*4 + 3];

        // Closest color calc (basic, no fancy opt)
        unsigned int dr0 = std::abs(r - ((c0 >> 11) << 3));
        unsigned int dg0 = std::abs(g - (((c0 >> 5) & 0x3F) << 2));
        unsigned int db0 = std::abs(b - ((c0 & 0x1F) << 3));
        unsigned int dist0 = dr0*dr0 + dg0*dg0 + db0*db0;

        unsigned int dr1 = std::abs(r - ((c1 >> 11) << 3));
        unsigned int dg1 = std::abs(g - (((c1 >> 5) & 0x3F) << 2));
        unsigned int db1 = std::abs(b - ((c1 & 0x1F) << 3));
        unsigned int dist1 = dr1*dr1 + dg1*dg1 + db1*db1;

        unsigned int idx;
        if (hasAlpha && a < 128) {
            idx = 3;  // Transparent (black) for alpha DXT1
        } else if (dist0 < dist1) {
            idx = 0;
        } else {
            idx = 1;
        }
        indices |= (idx << (i * 2));
    }

    dxt[4] = indices & 0xFF;
    dxt[5] = (indices >> 8) & 0xFF;
    dxt[6] = (indices >> 16) & 0xFF;
    dxt[7] = (indices >> 24) & 0xFF;
}

extern "C" {
    __declspec(dllexport) void __stdcall RVExtension(char* output, int outputSize, const char* function);
    __declspec(dllexport) void __stdcall RVExtensionFillTextureSource(const char* uniqueName, uint16_t width, uint16_t height, uint16_t pitch, uint8_t mipLevel, uint32_t format, void* buffer);
}

void __stdcall RVExtension(char* output, int outputSize, const char* function) {
    strncpy_s(output, outputSize, "SnowMaskExtension loaded! Perlin noise ready.", _TRUNCATE);
}

void __stdcall RVExtensionFillTextureSource(const char* uniqueName, uint16_t width, uint16_t height, uint16_t pitch, uint8_t mipLevel, uint32_t format, void* buffer) {
    unsigned int seed = hash(uniqueName);
    
    unsigned char* buf = (unsigned char*)buffer;
    
    // Figure out channels from format and if it's compressed
    int channels = 4;  // Default RGBA
    bool isBGR = false;
    bool isCompressed = false;
    if (format == 61) {  // DXGI_FORMAT_R8G8B8_UNORM
        channels = 3;
    } else if (format == 87 || format == 88) {  // B8G8R8A8_UNORM or B8G8R8X8_UNORM
        channels = (format == 87) ? 4 : 3;
        isBGR = true;
    } else if (format == 71) {  // DXGI_FORMAT_BC1_UNORM (DXT1)
        isCompressed = true;
        channels = 4;  // We gen RGBA then squeeze to DXT1
    } // Toss in more formats if ya need

    float scale = 5.0f / (1 << mipLevel);  // Scale for mip levels (less detail on low mips)
    
    if (!isCompressed) {
        // Uncompressed vibe (same as before)
        for (uint16_t y = 0; y < height; ++y) {
            for (uint16_t x = 0; x < width; ++x) {
                float fx = (float)x / width * scale;
                float fy = (float)y / height * scale;
                
                float noise = fbm(fx, fy, seed);     // Whip up some Perlin noise
                noise = (noise + 1.0f) * 0.5f;
                noise = pow(noise, 1.8f) * 0.65f;    // Tweak for bushier feel
                noise = (std::max)(0.0f, (std::min)(1.0f, noise));  // Clamp to [0,1] to dodge negatives/NaN
                
                unsigned char val = (unsigned char)(noise * 255.0f);
                
                size_t idx = (size_t)y * pitch + (size_t)x * channels;
                
                if (isBGR) {
                    buf[idx + 0] = 0;    // B=0
                    buf[idx + 1] = 0;    // G=0
                    buf[idx + 2] = val;  // R=red noise
                    if (channels == 4) buf[idx + 3] = 255;  // A
                } else {
                    buf[idx + 0] = val;  // R=red noise
                    buf[idx + 1] = 0;    // G=0
                    buf[idx + 2] = 0;    // B=0
                    if (channels == 4) buf[idx + 3] = 255;  // A
                }
            }
        }
    } else {
        // Compressed DXT1: handle 4x4 blocks
        unsigned int blockWidth = (width + 3) / 4;
        unsigned int blockHeight = (height + 3) / 4;
        unsigned int blockSize = 8;  // 8 bytes per DXT1 block
        
        // Temp buffer for 4x4 RGBA (64 bytes)
        unsigned char blockRGBA[64];
        
        for (uint16_t by = 0; by < blockHeight; ++by) {
            for (uint16_t bx = 0; bx < blockWidth; ++bx) {
                // Fill up the 4x4 RGBA block
                memset(blockRGBA, 0, sizeof(blockRGBA));
                for (uint16_t py = 0; py < 4; ++py) {
                    for (uint16_t px = 0; px < 4; ++px) {
                        uint16_t x = bx * 4 + px;
                        uint16_t y = by * 4 + py;
                        if (x >= width || y >= height) continue;
                        
                        float fx = (float)x / width * scale;
                        float fy = (float)y / height * scale;
                        
                        float noise = fbm(fx, fy, seed);
                        noise = (noise + 1.0f) * 0.5f;
                        noise = pow(noise, 1.8f) * 0.65f;
                        noise = (std::max)(0.0f, (std::min)(1.0f, noise));  // Clamp to [0,1] for no negatives/NaN
                        
                        unsigned char val = (unsigned char)(noise * 255.0f);
                        
                        size_t pidx = (py * 4 + px) * 4;
                        blockRGBA[pidx + 0] = val;  // R
                        blockRGBA[pidx + 1] = 0;    // G
                        blockRGBA[pidx + 2] = 0;    // B
                        blockRGBA[pidx + 3] = 255;  // A (full, but DXT1 uses 1-bit if needed)
                    }
                }
                
                // Squeeze the block
                unsigned char dxtBlock[8];
                compressDXT1Block(blockRGBA, dxtBlock);
                
                // Copy to buffer (pitch for compressed = blockWidth * blockSize)
                size_t blockIdx = (size_t)by * pitch + (size_t)bx * blockSize;
                memcpy(buf + blockIdx, dxtBlock, blockSize);
            }
        }
    }
}