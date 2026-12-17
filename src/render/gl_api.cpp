#include "render/gl_api.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstring>

namespace gl {
#define GL_DEF(ret, name, args) ret(*name) args = nullptr;
GL_FUNCS(GL_DEF)
#undef GL_DEF

bool load(bool* isES, char* why, size_t whyLen) {
    bool ok = true;
#define GL_LOAD(ret, name, args)                                                                   \
    name = reinterpret_cast<ret(*) args>(SDL_GL_GetProcAddress("gl" #name));                       \
    if (!name && ok) {                                                                             \
        ok = false;                                                                                \
        std::snprintf(why, whyLen, "missing gl" #name);                                            \
    }
    GL_FUNCS(GL_LOAD)
#undef GL_LOAD
    if (!ok) {
        return false;
    }
    const char* v = reinterpret_cast<const char*>(GetString(VERSION));
    if (!v) {
        std::snprintf(why, whyLen, "no GL_VERSION (no current context?)");
        return false;
    }
    const char* es = std::strstr(v, "OpenGL ES ");
    *isES = es != nullptr;
    int major = 0, minor = 0;
    std::sscanf(es ? es + 10 : v, "%d.%d", &major, &minor);
    if (major < 3) {
        std::snprintf(why, whyLen, "context is %s, need GL 3.0 / GLES 3.0", v);
        return false;
    }
    return true;
}

void SavedState::save() {
    GetIntegerv(CURRENT_PROGRAM, &program);
    GetIntegerv(VERTEX_ARRAY_BINDING, &vao);
    GetIntegerv(ARRAY_BUFFER_BINDING, &arrayBuf);
    GetIntegerv(ACTIVE_TEXTURE, &activeTex);
    for (int i = 0; i < 3; ++i) {
        ActiveTexture(TEXTURE0 + i);
        GetIntegerv(TEXTURE_BINDING_2D, &tex2D[i]);
    }
    ActiveTexture(TEXTURE0);
    GetIntegerv(TEXTURE_BINDING_2D_ARRAY, &tex2DArray);
    GetIntegerv(DRAW_FRAMEBUFFER_BINDING, &drawFb);
    GetIntegerv(READ_FRAMEBUFFER_BINDING, &readFb);
    GetIntegerv(RENDERBUFFER_BINDING, &rb);
    GetIntegerv(VIEWPORT, viewport);
    GetIntegerv(SCISSOR_BOX, scissor);
    GetIntegerv(UNPACK_ALIGNMENT, &unpack);
    GetIntegerv(BLEND_SRC_RGB, &blendSrcRgb);
    GetIntegerv(BLEND_DST_RGB, &blendDstRgb);
    GetIntegerv(BLEND_SRC_ALPHA, &blendSrcA);
    GetIntegerv(BLEND_DST_ALPHA, &blendDstA);
    GetIntegerv(BLEND_EQUATION_RGB, &blendEqRgb);
    GetIntegerv(BLEND_EQUATION_ALPHA, &blendEqA);
    GetIntegerv(DEPTH_FUNC, &depthFunc);
    blend = IsEnabled(BLEND);
    depthTest = IsEnabled(DEPTH_TEST);
    cull = IsEnabled(CULL_FACE);
    scissorTest = IsEnabled(SCISSOR_TEST);
    stencilTest = IsEnabled(STENCIL_TEST);
    polyOffset = IsEnabled(POLYGON_OFFSET_FILL);
    GetBooleanv(DEPTH_WRITEMASK, &depthMask);
    GetBooleanv(COLOR_WRITEMASK, colorMask);
    GetFloatv(COLOR_CLEAR_VALUE, clear);
}

void SavedState::restore() const {
    auto en = [](GLenum c, GLboolean on) {
        if (on) {
            Enable(c);
        } else {
            Disable(c);
        }
    };
    UseProgram(GLuint(program));
    BindVertexArray(GLuint(vao));
    BindBuffer(ARRAY_BUFFER, GLuint(arrayBuf));
    for (int i = 0; i < 3; ++i) {
        ActiveTexture(TEXTURE0 + i);
        BindTexture(TEXTURE_2D, GLuint(tex2D[i]));
    }
    ActiveTexture(TEXTURE0);
    BindTexture(TEXTURE_2D_ARRAY, GLuint(tex2DArray));
    ActiveTexture(GLenum(activeTex));
    BindFramebuffer(DRAW_FRAMEBUFFER, GLuint(drawFb));
    BindFramebuffer(READ_FRAMEBUFFER, GLuint(readFb));
    BindRenderbuffer(RENDERBUFFER, GLuint(rb));
    Viewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    Scissor(scissor[0], scissor[1], scissor[2], scissor[3]);
    PixelStorei(UNPACK_ALIGNMENT, unpack);
    BlendFuncSeparate(GLenum(blendSrcRgb), GLenum(blendDstRgb), GLenum(blendSrcA),
                      GLenum(blendDstA));
    BlendEquationSeparate(GLenum(blendEqRgb), GLenum(blendEqA));
    DepthFunc(GLenum(depthFunc));
    en(BLEND, blend);
    en(DEPTH_TEST, depthTest);
    en(CULL_FACE, cull);
    en(SCISSOR_TEST, scissorTest);
    en(STENCIL_TEST, stencilTest);
    en(POLYGON_OFFSET_FILL, polyOffset);
    DepthMask(depthMask);
    ColorMask(colorMask[0], colorMask[1], colorMask[2], colorMask[3]);
    ClearColor(clear[0], clear[1], clear[2], clear[3]);
}
} // namespace gl
