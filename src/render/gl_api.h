#pragma once

#include <cstddef>
#include <cstdint>

namespace gl {
typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef float GLfloat;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef char GLchar;
typedef ptrdiff_t GLsizeiptr;
typedef ptrdiff_t GLintptr;
typedef unsigned char GLubyte;

enum : GLenum {
    ZERO = 0,
    ONE = 1,
    TRIANGLES = 0x0004,
    NEVER = 0x0200,
    LESS = 0x0201,
    EQUAL = 0x0202,
    LEQUAL = 0x0203,
    GEQUAL = 0x0206,
    ALWAYS = 0x0207,
    SRC_ALPHA = 0x0302,
    ONE_MINUS_SRC_ALPHA = 0x0303,
    CULL_FACE = 0x0B44,
    DEPTH_TEST = 0x0B71,
    STENCIL_TEST = 0x0B90,
    VIEWPORT = 0x0BA2,
    BLEND = 0x0BE2,
    SCISSOR_BOX = 0x0C10,
    SCISSOR_TEST = 0x0C11,
    COLOR_CLEAR_VALUE = 0x0C22,
    COLOR_WRITEMASK = 0x0C23,
    DEPTH_WRITEMASK = 0x0B72,
    DEPTH_FUNC = 0x0B74,
    UNPACK_ALIGNMENT = 0x0CF5,
    MAX_TEXTURE_SIZE = 0x0D33,
    TEXTURE_2D = 0x0DE1,
    UNSIGNED_BYTE = 0x1401,
    UNSIGNED_SHORT = 0x1403,
    UNSIGNED_INT = 0x1405,
    FLOAT = 0x1406,
    KEEP = 0x1E00,
    REPLACE = 0x1E01,
    VERSION = 0x1F02,
    NEAREST = 0x2600,
    LINEAR = 0x2601,
    LINEAR_MIPMAP_LINEAR = 0x2703,
    TEXTURE_MAG_FILTER = 0x2800,
    TEXTURE_MIN_FILTER = 0x2801,
    TEXTURE_WRAP_S = 0x2802,
    TEXTURE_WRAP_T = 0x2803,
    REPEAT = 0x2901,
    CLAMP_TO_EDGE = 0x812F,
    RGBA = 0x1908,
    RGBA8 = 0x8058,
    RGBA16F = 0x881A,
    BLEND_EQUATION_RGB = 0x8009,
    BLEND_EQUATION_ALPHA = 0x883D,
    FUNC_ADD = 0x8006,
    BLEND_DST_RGB = 0x80C8,
    BLEND_SRC_RGB = 0x80C9,
    BLEND_DST_ALPHA = 0x80CA,
    BLEND_SRC_ALPHA = 0x80CB,
    TEXTURE0 = 0x84C0,
    ACTIVE_TEXTURE = 0x84E0,
    TEXTURE_BINDING_2D = 0x8069,
    TEXTURE_2D_ARRAY = 0x8C1A,
    TEXTURE_BINDING_2D_ARRAY = 0x8C1D,
    ARRAY_BUFFER = 0x8892,
    ELEMENT_ARRAY_BUFFER = 0x8893,
    ARRAY_BUFFER_BINDING = 0x8894,
    STATIC_DRAW = 0x88E4,
    STREAM_DRAW = 0x88E0,
    FRAGMENT_SHADER = 0x8B30,
    VERTEX_SHADER = 0x8B31,
    COMPILE_STATUS = 0x8B81,
    LINK_STATUS = 0x8B82,
    INFO_LOG_LENGTH = 0x8B84,
    CURRENT_PROGRAM = 0x8B8D,
    VERTEX_ARRAY_BINDING = 0x85B5,
    FRAMEBUFFER = 0x8D40,
    READ_FRAMEBUFFER = 0x8CA8,
    DRAW_FRAMEBUFFER = 0x8CA9,
    DRAW_FRAMEBUFFER_BINDING = 0x8CA6,
    READ_FRAMEBUFFER_BINDING = 0x8CAA,
    RENDERBUFFER = 0x8D41,
    RENDERBUFFER_BINDING = 0x8CA7,
    COLOR_ATTACHMENT0 = 0x8CE0,
    DEPTH_STENCIL_ATTACHMENT = 0x821A,
    DEPTH24_STENCIL8 = 0x88F0,
    FRAMEBUFFER_COMPLETE = 0x8CD5,
    POLYGON_OFFSET_FILL = 0x8037,
    DEPTH_COMPONENT = 0x1902,
    DEPTH_COMPONENT24 = 0x81A6,
    DEPTH_ATTACHMENT = 0x8D00,
    NO_BUFFER = 0,
    COLOR_BUFFER_BIT = 0x4000,
    DEPTH_BUFFER_BIT = 0x0100,
    STENCIL_BUFFER_BIT = 0x0400,
};

#define GL_FUNCS(X)                                                                                                            \
    X(const GLubyte *, GetString, (GLenum))                                                                                    \
    X(void, GetIntegerv, (GLenum, GLint *))                                                                                    \
    X(void, GetFloatv, (GLenum, GLfloat *)) X(void, GetBooleanv, (GLenum, GLboolean *)) X(                                     \
        GLboolean,                                                                                                             \
        IsEnabled,                                                                                                             \
        (GLenum)) X(void, Enable, (GLenum)) X(void,                                                                            \
                                              Disable,                                                                         \
                                              (GLenum)) X(void,                                                                \
                                                          Viewport,                                                            \
                                                          (GLint, GLint, GLsizei, GLsizei))                                    \
        X(void, Scissor, (GLint, GLint, GLsizei, GLsizei)) X(                                                                  \
            void,                                                                                                              \
            ClearColor,                                                                                                        \
            (GLfloat,                                                                                                          \
             GLfloat,                                                                                                          \
             GLfloat,                                                                                                          \
             GLfloat)) X(void,                                                                                                 \
                         ClearStencil,                                                                                         \
                         (GLint)) X(void, Clear, (GLbitfield))                                                                 \
            X(void, ColorMask, (GLboolean, GLboolean, GLboolean, GLboolean)) X(void, DepthMask, (GLboolean)) X(                \
                void,                                                                                                          \
                DepthFunc,                                                                                                     \
                (                                                                                                              \
                    GLenum)) X(void,                                                                                           \
                               BlendFunc,                                                                                      \
                               (GLenum, GLenum)) X(void, BlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum))                  \
                X(void, BlendEquationSeparate, (GLenum, GLenum)) X(void, StencilFunc, (GLenum, GLint, GLuint)) X(              \
                    void,                                                                                                      \
                    StencilOp,                                                                                                 \
                    (                                                                                                          \
                        GLenum,                                                                                                \
                        GLenum,                                                                                                \
                        GLenum)) X(void,                                                                                       \
                                   StencilMask,                                                                                \
                                   (GLuint)) X(void, PixelStorei, (GLenum, GLint))                                             \
                    X(void, GenTextures, (GLsizei, GLuint *)) X(void, DeleteTextures, (GLsizei, const GLuint *)) X(            \
                        void,                                                                                                  \
                        BindTexture,                                                                                           \
                        (                                                                                                      \
                            GLenum,                                                                                            \
                            GLuint)) X(void,                                                                                   \
                                       ActiveTexture,                                                                          \
                                       (GLenum)) X(void, TexParameteri, (GLenum, GLenum, GLint))                               \
                        X(void, GenerateMipmap, (GLenum)) X(                                                                   \
                            void,                                                                                              \
                            TexImage2D,                                                                                        \
                            (GLenum,                                                                                           \
                             GLint,                                                                                            \
                             GLint,                                                                                            \
                             GLsizei,                                                                                          \
                             GLsizei,                                                                                          \
                             GLint,                                                                                            \
                             GLenum,                                                                                           \
                             GLenum,                                                                                           \
                             const void                                                                                        \
                                 *)) X(void,                                                                                   \
                                       TexImage3D,                                                                             \
                                       (GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
                            X(void, GenBuffers, (GLsizei, GLuint *)) X(void, DeleteBuffers, (GLsizei, const GLuint *)) X(      \
                                void,                                                                                          \
                                BindBuffer,                                                                                    \
                                (                                                                                              \
                                    GLenum,                                                                                    \
                                    GLuint)) X(void,                                                                           \
                                               BufferData,                                                                     \
                                               (GLenum, GLsizeiptr, const void *, GLenum))                                     \
                                X(void, BufferSubData, (GLenum, GLintptr, GLsizeiptr, const void *)) X(                        \
                                    void,                                                                                      \
                                    GenVertexArrays,                                                                           \
                                    (GLsizei,                                                                                  \
                                     GLuint                                                                                    \
                                         *)) X(void,                                                                           \
                                               DeleteVertexArrays,                                                             \
                                               (GLsizei, const GLuint *)) X(void, BindVertexArray, (GLuint))                   \
                                    X(void, EnableVertexAttribArray, (GLuint)) X(                                              \
                                        void,                                                                                  \
                                        VertexAttribPointer,                                                                   \
                                        (GLuint,                                                                               \
                                         GLint,                                                                                \
                                         GLenum,                                                                               \
                                         GLboolean,                                                                            \
                                         GLsizei,                                                                              \
                                         const void                                                                            \
                                             *)) X(void, DrawArrays, (GLenum, GLint, GLsizei))                                 \
                                        X(void, DrawElements, (GLenum, GLsizei, GLenum, const void *)) X(                      \
                                            GLuint,                                                                            \
                                            CreateShader,                                                                      \
                                            (                                                                                  \
                                                GLenum)) X(void,                                                               \
                                                           ShaderSource,                                                       \
                                                           (GLuint, GLsizei, const GLchar *const *, const GLint *))            \
                                            X(void, CompileShader, (GLuint)) X(                                                \
                                                void,                                                                          \
                                                GetShaderiv,                                                                   \
                                                (GLuint,                                                                       \
                                                 GLenum,                                                                       \
                                                 GLint                                                                         \
                                                     *)) X(void,                                                               \
                                                           GetShaderInfoLog,                                                   \
                                                           (GLuint, GLsizei, GLsizei *, GLchar *)) X(void,                     \
                                                                                                     DeleteShader,             \
                                                                                                     (GLuint))                 \
                                                X(GLuint, CreateProgram, ()) X(void, AttachShader, (GLuint, GLuint)) X(        \
                                                    void,                                                                      \
                                                    BindAttribLocation,                                                        \
                                                    (GLuint,                                                                   \
                                                     GLuint,                                                                   \
                                                     const GLchar                                                              \
                                                         *)) X(void, LinkProgram, (GLuint))                                    \
                                                    X(void, GetProgramiv, (GLuint, GLenum, GLint *)) X(                        \
                                                        void,                                                                  \
                                                        GetProgramInfoLog,                                                     \
                                                        (GLuint,                                                               \
                                                         GLsizei,                                                              \
                                                         GLsizei                                                               \
                                                             *,                                                                \
                                                         GLchar                                                                \
                                                             *)) X(void, DeleteProgram, (GLuint))                              \
                                                        X(void, UseProgram, (GLuint)) X(                                       \
                                                            GLint,                                                             \
                                                            GetUniformLocation,                                                \
                                                            (GLuint,                                                           \
                                                             const GLchar                                                      \
                                                                 *)) X(void,                                                   \
                                                                       Uniform1i,                                              \
                                                                       (GLint, GLint))                                         \
                                                            X(void, Uniform1f, (GLint, GLfloat)) X(                            \
                                                                void,                                                          \
                                                                Uniform2f,                                                     \
                                                                (GLint,                                                        \
                                                                 GLfloat,                                                      \
                                                                 GLfloat)) X(void,                                             \
                                                                             Uniform3f,                                        \
                                                                             (GLint, GLfloat, GLfloat, GLfloat))               \
                                                                X(void,                                                        \
                                                                  Uniform4f,                                                   \
                                                                  (GLint,                                                      \
                                                                   GLfloat,                                                    \
                                                                   GLfloat,                                                    \
                                                                   GLfloat,                                                    \
                                                                   GLfloat)) X(void,                                           \
                                                                               UniformMatrix4fv,                               \
                                                                               (GLint, GLsizei, GLboolean, const GLfloat *))   \
                                                                    X(void,                                                    \
                                                                      UniformMatrix3fv,                                        \
                                                                      (GLint,                                                  \
                                                                       GLsizei,                                                \
                                                                       GLboolean,                                              \
                                                                       const GLfloat                                           \
                                                                           *)) X(void,                                         \
                                                                                 GenFramebuffers,                              \
                                                                                 (GLsizei, GLuint *))                          \
                                                                        X(void,                                                \
                                                                          DeleteFramebuffers,                                  \
                                                                          (GLsizei,                                            \
                                                                           const GLuint                                        \
                                                                               *)) X(void,                                     \
                                                                                     BindFramebuffer,                          \
                                                                                     (GLenum, GLuint))                         \
                                                                            X(void,                                            \
                                                                              FramebufferTexture2D,                            \
                                                                              (GLenum,                                         \
                                                                               GLenum,                                         \
                                                                               GLenum,                                         \
                                                                               GLuint,                                         \
                                                                               GLint)) X(GLenum,                               \
                                                                                         CheckFramebufferStatus,               \
                                                                                         (GLenum))                             \
                                                                                X(void,                                        \
                                                                                  GenRenderbuffers,                            \
                                                                                  (GLsizei,                                    \
                                                                                   GLuint *))                                  \
                                                                                    X(void,                                    \
                                                                                      DeleteRenderbuffers,                     \
                                                                                      (GLsizei,                                \
                                                                                       const GLuint                            \
                                                                                           *)) X(void,                         \
                                                                                                 BindRenderbuffer,             \
                                                                                                 (GLenum, GLuint))             \
                                                                                        X(void,                                \
                                                                                          RenderbufferStorage,                 \
                                                                                          (GLenum,                             \
                                                                                           GLenum,                             \
                                                                                           GLsizei,                            \
                                                                                           GLsizei))                           \
                                                                                            X(void,                            \
                                                                                              FramebufferRenderbuffer,         \
                                                                                              (GLenum,                         \
                                                                                               GLenum,                         \
                                                                                               GLenum,                         \
                                                                                               GLuint))                        \
                                                                                                X(void,                        \
                                                                                                  DrawBuffers,                 \
                                                                                                  (GLsizei,                    \
                                                                                                   const GLenum                \
                                                                                                       *))                     \
                                                                                                    X(void,                    \
                                                                                                      ReadBuffer,              \
                                                                                                      (GLenum))                \
                                                                                                        X(void,                \
                                                                                                          PolygonOffset,       \
                                                                                                          (GLfloat,            \
                                                                                                           GLfloat))

#define GL_DECL(ret, name, args) extern ret(*name) args;
GL_FUNCS(GL_DECL)
#undef GL_DECL

bool load(bool *isES, char *why, size_t whyLen);

struct SavedState {
    GLint program, vao, arrayBuf, activeTex, tex2D[3], tex2DArray, drawFb, readFb, rb, viewport[4],
        scissor[4], unpack;
    GLint blendSrcRgb, blendDstRgb, blendSrcA, blendDstA, blendEqRgb, blendEqA, depthFunc;
    GLboolean blend, depthTest, cull, scissorTest, stencilTest, polyOffset, depthMask, colorMask[4];
    GLfloat clear[4];
    void save();
    void restore() const;
};
} // namespace gl
