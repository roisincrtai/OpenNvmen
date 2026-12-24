#include "sources.hpp"

namespace numen::light::text {
extern const char *const prelude_metal;
extern const char *const hook_metal;
extern const char *const kernels_metal;
extern const char *const prelude_glsl;
extern const char *const hook_glsl;
extern const char *const passes_glsl;
extern const char *const layout_shade;
extern const char *const common_shade;
extern const char *const trace_shade;
extern const char *const path_shade;
extern const char *const denoise_shade;
extern const char *const tracing_shade;
extern const char *const tracekernels_metal;
extern const char *const tracepasses_glsl;
}

namespace numen::light {

namespace {

std::string shared() {
    return std::string(text::layout_shade) + text::common_shade + text::trace_shade;
}

}

std::string metalSource(bool hardware) {
    return std::string("#define TRACE_HARDWARE ") + (hardware ? "1\n" : "0\n") + text::prelude_metal + shared() + text::hook_metal + text::path_shade +
           text::denoise_shade + text::tracing_shade + text::kernels_metal + text::tracekernels_metal;
}

std::string openglFragmentSource(Pass pass) {
    return std::string("#version 410 core\n#define FRAGMENT 1\n#define VERTEX 0\n#define PASS ") + std::to_string(static_cast<int>(pass)) + "\n" + text::prelude_glsl +
           shared() + text::hook_glsl + text::path_shade + text::denoise_shade + text::tracing_shade + text::passes_glsl + text::tracepasses_glsl;
}

std::string openglVertexSource(Pass pass) {
    return std::string("#version 410 core\n#define VERTEX 1\n#define FRAGMENT 0\n#define PASS ") + std::to_string(static_cast<int>(pass)) + "\n" + text::prelude_glsl +
           text::layout_shade + text::common_shade + text::passes_glsl;
}

}
