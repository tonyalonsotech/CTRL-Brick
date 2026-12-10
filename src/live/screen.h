// Access to the pixels the display is currently scanning out.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

namespace ctbk {

// A mapped scan-out buffer, 32-bit XRGB/ARGB little-endian (pixel = 0x??RRGGBB).
struct FrameBuffer {
    uint32_t id = 0;
    uint32_t* px = nullptr;
    int width = 0, height = 0;
    int stride = 0;  // in pixels
    uint32_t get(int x, int y) const { return px[size_t(y) * stride + x]; }
    void set(int x, int y, uint32_t v) { px[size_t(y) * stride + x] = v; }
};

using LogFn = std::function<void(const char*)>;

class ScreenDevice {
public:
    virtual ~ScreenDevice() = default;
    virtual bool open(const LogFn& log) = 0;
    virtual void close() = 0;
    // Id of the buffer being shown right now (0 = none). Changes on every page flip.
    virtual uint32_t currentBuffer() = 0;
    // Map (cached) a buffer by id; nullptr if it cannot be accessed.
    virtual FrameBuffer* map(uint32_t id, const LogFn& log) = 0;
    // Time (CLOCK_MONOTONIC seconds) of the last vertical blank, if the device can tell.
    virtual bool lastVblank(double& t) { (void)t; return false; }
    // Display refresh period in seconds.
    virtual double refreshPeriod() { return 1.0 / 60.0; }
    virtual const char* name() const = 0;
};

ScreenDevice* createDrmDevice();

}  // namespace ctbk
