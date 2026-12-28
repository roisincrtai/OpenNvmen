#pragma once

namespace nvmen::audio {

class Generator {
public:
    virtual ~Generator() = default;
    virtual void render(float *mono, int frames, int sampleRate) = 0;
};

}
