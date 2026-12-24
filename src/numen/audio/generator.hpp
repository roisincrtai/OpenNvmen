#pragma once

namespace numen::audio {

class Generator {
public:
    virtual ~Generator() = default;
    virtual void render(float *mono, int frames, int sampleRate) = 0;
};

}
