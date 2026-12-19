#include "Blur.hpp"

#include <array>

using namespace geode::prelude;

// Dual Kawase blur: downsample the screen a few times with a 5-tap filter,
// then upsample back with an 8-tap filter. Cheap and very smooth.

namespace {
    constexpr int kLevels = 4;        // screen -> 1/2 -> 1/4 -> 1/8 -> 1/16
    constexpr float kOffset = 2.5f;   // spread per pass; higher = blurrier

    char const* kVertex = R"(
attribute vec4 a_position;
attribute vec2 a_texCoord;
varying vec2 v_uv;
void main() {
    gl_Position = vec4(a_position.xy, 0.0, 1.0);
    v_uv = a_texCoord;
}
)";

    char const* kDown = R"(
#ifdef GL_ES
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
#endif
uniform sampler2D u_tex;
uniform vec2 u_halfPixel;
uniform float u_offset;
varying vec2 v_uv;
void main() {
    vec2 o = u_halfPixel * u_offset;
    vec4 sum = texture2D(u_tex, v_uv) * 4.0;
    sum += texture2D(u_tex, v_uv - o);
    sum += texture2D(u_tex, v_uv + o);
    sum += texture2D(u_tex, v_uv + vec2(o.x, -o.y));
    sum += texture2D(u_tex, v_uv - vec2(o.x, -o.y));
    gl_FragColor = vec4((sum / 8.0).rgb, 1.0);
}
)";

    char const* kUp = R"(
#ifdef GL_ES
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
#endif
uniform sampler2D u_tex;
uniform vec2 u_halfPixel;
uniform float u_offset;
varying vec2 v_uv;
void main() {
    vec2 o = u_halfPixel * u_offset;
    vec4 sum = texture2D(u_tex, v_uv + vec2(-o.x * 2.0, 0.0));
    sum += texture2D(u_tex, v_uv + vec2(-o.x, o.y)) * 2.0;
    sum += texture2D(u_tex, v_uv + vec2(0.0, o.y * 2.0));
    sum += texture2D(u_tex, v_uv + vec2(o.x, o.y)) * 2.0;
    sum += texture2D(u_tex, v_uv + vec2(o.x * 2.0, 0.0));
    sum += texture2D(u_tex, v_uv + vec2(o.x, -o.y)) * 2.0;
    sum += texture2D(u_tex, v_uv + vec2(0.0, -o.y * 2.0));
    sum += texture2D(u_tex, v_uv + vec2(-o.x, -o.y)) * 2.0;
    gl_FragColor = vec4((sum / 12.0).rgb, 1.0);
}
)";

    struct Level {
        GLuint tex = 0;
        GLuint fbo = 0;
        int width = 0;
        int height = 0;
    };

    struct Pass {
        CCGLProgram* program = nullptr;
        GLint uTex = -1;
        GLint uHalfPixel = -1;
        GLint uOffset = -1;
    };

    std::array<Level, kLevels + 1> s_levels; // [0] = screen copy
    int s_width = 0;
    int s_height = 0;
    Pass s_down, s_up;
    bool s_ready = false;
    bool s_failed = false;

    bool makePass(Pass& pass, char const* frag) {
        auto program = new CCGLProgram();
        if (!program->initWithVertexShaderByteArray(kVertex, frag)) {
            program->release();
            return false;
        }
        program->addAttribute(kCCAttributeNamePosition, kCCVertexAttrib_Position);
        program->addAttribute(kCCAttributeNameTexCoord, kCCVertexAttrib_TexCoords);
        if (!program->link()) {
            program->release();
            return false;
        }
        program->updateUniforms();
        pass.program = program; // keep our reference
        pass.uTex = program->getUniformLocationForName("u_tex");
        pass.uHalfPixel = program->getUniformLocationForName("u_halfPixel");
        pass.uOffset = program->getUniformLocationForName("u_offset");
        return true;
    }

    GLuint makeTexture(int width, int height) {
        GLuint tex = 0;
        glGenTextures(1, &tex);
        ccGLBindTexture2D(tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        return tex;
    }

    void freeLevels() {
        for (auto& level : s_levels) {
            if (level.fbo) glDeleteFramebuffers(1, &level.fbo);
            if (level.tex) ccGLDeleteTexture(level.tex);
            level = {};
        }
        s_width = s_height = 0;
    }

    bool buildLevels(int width, int height) {
        freeLevels();
        s_width = width;
        s_height = height;
        for (int i = 0; i <= kLevels; ++i) {
            auto& level = s_levels[i];
            level.width = std::max(1, width >> i);
            level.height = std::max(1, height >> i);
            level.tex = makeTexture(level.width, level.height);
            if (i == 0) continue; // the screen copy needs no framebuffer
            glGenFramebuffers(1, &level.fbo);
            glBindFramebuffer(GL_FRAMEBUFFER, level.fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, level.tex, 0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
                return false;
            }
        }
        return true;
    }

    void drawPass(Pass const& pass, Level const& src, Level const& dst) {
        glBindFramebuffer(GL_FRAMEBUFFER, dst.fbo);
        glViewport(0, 0, dst.width, dst.height);

        pass.program->use();
        pass.program->setUniformLocationWith1i(pass.uTex, 0);
        pass.program->setUniformLocationWith2f(pass.uHalfPixel, 0.5f / src.width, 0.5f / src.height);
        pass.program->setUniformLocationWith1f(pass.uOffset, kOffset);
        ccGLBindTexture2D(src.tex);

        static constexpr GLfloat positions[] = {-1.f, -1.f, 1.f, -1.f, -1.f, 1.f, 1.f, 1.f};
        static constexpr GLfloat uvs[] = {0.f, 0.f, 1.f, 0.f, 0.f, 1.f, 1.f, 1.f};
        ccGLEnableVertexAttribs(kCCVertexAttribFlag_Position | kCCVertexAttribFlag_TexCoords);
        glVertexAttribPointer(kCCVertexAttrib_Position, 2, GL_FLOAT, GL_FALSE, 0, positions);
        glVertexAttribPointer(kCCVertexAttrib_TexCoords, 2, GL_FLOAT, GL_FALSE, 0, uvs);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
}

void blur::capture() {
    if (s_failed) return;

    if (!s_down.program) {
        if (!makePass(s_down, kDown) || !makePass(s_up, kUp)) {
            log::error("Blur shaders failed to compile; menu falls back to a plain tint");
            s_failed = true;
            return;
        }
    }

    auto frame = CCDirector::get()->getOpenGLView()->getFrameSize() * utils::getDisplayFactor();
    int width = static_cast<int>(frame.width);
    int height = static_cast<int>(frame.height);
    if (width <= 0 || height <= 0) return;

    // Save the GL state we touch, so GD and ImGui draw exactly as before.
    GLint prevFbo = 0, prevArrayBuffer = 0, prevProgram = 0, prevTex = 0;
    GLint prevViewport[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevArrayBuffer);
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProgram);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    glGetIntegerv(GL_VIEWPORT, prevViewport);
    GLboolean blend = glIsEnabled(GL_BLEND);
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);

    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    if (width != s_width || height != s_height) {
        s_ready = buildLevels(width, height);
        glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
        if (!s_ready) {
            log::error("Blur framebuffers are incomplete; menu falls back to a plain tint");
            freeLevels();
            s_failed = true;
        }
    }

    if (s_ready) {
        // Copy what GD just drew.
        glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
        ccGLBindTexture2D(s_levels[0].tex);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);

        for (int i = 0; i < kLevels; ++i) {
            drawPass(s_down, s_levels[i], s_levels[i + 1]);
        }
        for (int i = kLevels; i > 1; --i) {
            drawPass(s_up, s_levels[i], s_levels[i - 1]);
        }
    }

    // Restore.
    glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
    glBindBuffer(GL_ARRAY_BUFFER, prevArrayBuffer);
    ccGLUseProgram(prevProgram);
    ccGLBindTexture2D(prevTex);
    if (blend) glEnable(GL_BLEND);
    if (scissor) glEnable(GL_SCISSOR_TEST);
}

unsigned int blur::texture() {
    // Level 1 is the final upsampled result (half resolution).
    return s_ready ? s_levels[1].tex : 0;
}

void blur::reset() {
    freeLevels();
    s_ready = false;
    s_failed = false;
}
