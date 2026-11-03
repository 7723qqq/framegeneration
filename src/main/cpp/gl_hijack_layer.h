#pragma once

#include <stdint.h>
#include <stdbool.h>

#ifdef _WIN32
#include <windows.h>
#include <GL/gl.h>
#endif

// GL constants if not defined
#ifndef GL_API
#define GL_API
#endif

#ifndef GL_ONE
#define GL_ONE 0x0001
#endif

#ifndef GL_ZERO
#define GL_ZERO 0x0000
#endif

#ifndef GL_FUNC_ADD
#define GL_FUNC_ADD 0x8006
#endif

#ifndef GL_LESS
#define GL_LESS 0x0201
#endif

#ifndef GL_ALWAYS
#define GL_ALWAYS 0x0207
#endif

#ifndef GL_BACK
#define GL_BACK 0x0405
#endif

#ifndef GL_CCW
#define GL_CCW 0x0901
#endif

#ifndef GL_TEXTURE_2D
#define GL_TEXTURE_2D 0x0DE1
#endif

#ifndef GL_RASTERIZER_DISCARD
#define GL_RASTERIZER_DISCARD 0x8C89
#endif

#ifndef GL_PRIMITIVE_RESTART
#define GL_PRIMITIVE_RESTART 0x8F9D
#endif

#ifndef GL_ARRAY_BUFFER
#define GL_ARRAY_BUFFER 0x8892
#endif

#ifndef GL_ELEMENT_ARRAY_BUFFER
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#endif

#ifndef GL_PIXEL_PACK_BUFFER
#define GL_PIXEL_PACK_BUFFER 0x88EB
#endif

#ifndef GL_PIXEL_UNPACK_BUFFER
#define GL_PIXEL_UNPACK_BUFFER 0x88EC
#endif

#ifndef GL_COPY_READ_BUFFER
#define GL_COPY_READ_BUFFER 0x8F36
#endif

#ifndef GL_COPY_WRITE_BUFFER
#define GL_COPY_WRITE_BUFFER 0x8F37
#endif

#ifndef GL_DRAW_INDIRECT_BUFFER
#define GL_DRAW_INDIRECT_BUFFER 0x8F3F
#endif

#ifndef GL_DISPATCH_INDIRECT_BUFFER
#define GL_DISPATCH_INDIRECT_BUFFER 0x8FEE
#endif

#ifndef GL_UNIFORM_BUFFER
#define GL_UNIFORM_BUFFER 0x8A11
#endif

#ifndef GL_SHADER_STORAGE_BUFFER
#define GL_SHADER_STORAGE_BUFFER 0x90D2
#endif

#ifndef GL_ATOMIC_COUNTER_BUFFER
#define GL_ATOMIC_COUNTER_BUFFER 0x92C0
#endif

#ifndef GL_TRANSFORM_FEEDBACK_BUFFER
#define GL_TRANSFORM_FEEDBACK_BUFFER 0x8C8E
#endif

#ifndef GL_CURRENT_PROGRAM
#define GL_CURRENT_PROGRAM 0x8B8D
#endif

typedef intptr_t GLintptr;
typedef uintptr_t GLsizeiptr;
typedef int64_t GLint64;
typedef uint64_t GLuint64;

#ifndef GL_UNIFORM_MATRIX
#define GL_UNIFORM_MATRIX 0x8A11
#endif

#ifndef GL_FRAMEBUFFER_COMPLETE
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#endif

#ifndef GL_FRAMEBUFFER_BINDING
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#endif

// GLHijackConfig structure
typedef struct {
    bool enableDrawCallLogging;
    bool enableStateTracking;
    bool enableForwardToGL;
    bool enableValidation;
    int maxDrawCallsPerFrame;
    int commandBufferSize;
} GLHijackConfig;

// GLStateSnapshot structure
typedef struct {
    bool blendEnabled;
    GLenum blendSrcRGB;
    GLenum blendDstRGB;
    GLenum blendSrcAlpha;
    GLenum blendDstAlpha;
    GLenum blendEqRGB;
    GLenum blendEqAlpha;

    bool depthTestEnabled;
    bool depthWriteEnabled;
    GLenum depthFunc;
    float depthClearValue;

    bool stencilTestEnabled;
    GLenum stencilFrontFunc;
    GLint stencilFrontRef;
    GLuint stencilFrontMask;
    GLenum stencilBackFunc;
    GLint stencilBackRef;
    GLuint stencilBackMask;
    GLenum stencilFrontFail;
    GLenum stencilFrontDepthFail;
    GLenum stencilFrontPass;
    GLenum stencilBackFail;
    GLenum stencilBackDepthFail;
    GLenum stencilBackPass;

    bool cullFaceEnabled;
    GLenum cullFaceMode;
    GLenum frontFace;
    bool scissorTestEnabled;
    bool polygonOffsetFillEnabled;
    bool rasterizerDiscardEnabled;

    GLint viewportX;
    GLint viewportY;
    GLsizei viewportWidth;
    GLsizei viewportHeight;
    float viewportNear;
    float viewportFar;

    GLuint activeTextureUnit;
    GLuint textureBindings[16];
    GLenum textureTargets[16];
    GLuint uniformBufferBindings[16];
    bool vertexAttribArrayEnabled[16];

    float clearColor[4];

    bool primitiveRestartEnabled;
    GLuint primitiveRestartIndex;

    // Additional state
    GLuint currentProgram;
    GLuint currentVAO;
    GLuint currentFramebuffer;
    GLfloat blendColor[4];
    GLfloat polygonOffsetFactor;
    GLfloat polygonOffsetUnits;
    GLuint arrayBufferBinding;
    GLuint elementArrayBufferBinding;
    GLuint pixelPackBufferBinding;
    GLuint pixelUnpackBufferBinding;
    GLuint copyReadBufferBinding;
    GLuint copyWriteBufferBinding;
    GLuint drawIndirectBufferBinding;
    GLuint dispatchIndirectBufferBinding;
    GLuint shaderStorageBufferBindings[16];
    GLuint atomicCounterBufferBindings[16];
    GLuint transformFeedbackBufferBindings[16];
    GLuint currentRenderbuffer;
    GLint stencilClearValue;
    GLint scissorX;
    GLint scissorY;
    GLsizei scissorWidth;
    GLsizei scissorHeight;
} GLStateSnapshot;

// DrawCallInfo structure
typedef struct {
    GLenum mode;
    GLint first;
    GLsizei count;
    GLenum type;
    const void* indices;
    GLsizei instanceCount;
    GLuint baseInstance;
    GLuint baseVertex;
    uint64_t timestamp;
    GLuint program;
    GLuint vao;
    GLuint framebuffer;
    uint64_t frameIndex;
    GLenum indexType;
} DrawCallInfo;

// Callback types
typedef void (*DrawCallCallback)(const DrawCallInfo* info, void* userData);
typedef void (*StateChangeCallback)(GLenum state, const GLint* params, void* userData);
typedef void (*FrameBoundaryCallback)(uint64_t frameNumber, void* userData);
typedef void (*ErrorCallback)(const char* message, void* userData);

// Function declarations
int gl_hijack_initialize(const GLHijackConfig* config);
void gl_hijack_shutdown(void);
bool gl_hijack_is_initialized(void);
bool gl_hijack_is_active(void);

void gl_hijack_set_draw_call_callback(DrawCallCallback callback, void* userData);
void gl_hijack_set_state_change_callback(StateChangeCallback callback, void* userData);
void gl_hijack_set_frame_boundary_callback(FrameBoundaryCallback callback, void* userData);
void gl_hijack_set_error_callback(ErrorCallback callback, void* userData);

void gl_hijack_begin_frame(void);
void gl_hijack_end_frame(void);

// GL function replacements
void GL_API gl_hijack_DrawArrays(GLenum mode, GLint first, GLsizei count);
void GL_API gl_hijack_DrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices);
void GL_API gl_hijack_DrawRangeElements(GLenum mode, GLuint start, GLuint end, GLsizei count, GLenum type, const void* indices);
void GL_API gl_hijack_DrawArraysInstanced(GLenum mode, GLint first, GLsizei count, GLsizei instanceCount);
void GL_API gl_hijack_DrawElementsInstanced(GLenum mode, GLsizei count, GLenum type, const void* indices, GLsizei instanceCount);
void GL_API gl_hijack_DrawArraysInstancedBaseInstance(GLenum mode, GLint first, GLsizei count, GLsizei instanceCount, GLuint baseInstance);
void GL_API gl_hijack_DrawElementsInstancedBaseInstance(GLenum mode, GLsizei count, GLenum type, const void* indices, GLsizei instanceCount, GLuint baseInstance);
void GL_API gl_hijack_DrawElementsInstancedBaseVertexBaseInstance(GLenum mode, GLsizei count, GLenum type, const void* indices, GLsizei instanceCount, GLint baseVertex, GLuint baseInstance);
void GL_API gl_hijack_MultiDrawArrays(GLenum mode, const GLint* first, const GLsizei* count, GLsizei drawcount);
void GL_API gl_hijack_MultiDrawElements(GLenum mode, const GLsizei* count, GLenum type, const void* const* indices, GLsizei drawcount);
void GL_API gl_hijack_MultiDrawElementsBaseVertex(GLenum mode, const GLsizei* count, GLenum type, const void* const* indices, GLsizei drawcount, const GLint* baseVertex);
void GL_API gl_hijack_DrawArraysIndirect(GLenum mode, const void* indirect);
void GL_API gl_hijack_DrawElementsIndirect(GLenum mode, GLenum type, const void* indirect);

// State tracking functions
void GL_API gl_hijack_Enable(GLenum cap);
void GL_API gl_hijack_Disable(GLenum cap);
void GL_API gl_hijack_Enablei(GLenum cap, GLuint index);
void GL_API gl_hijack_Disablei(GLenum cap, GLuint index);
void GL_API gl_hijack_BlendFunc(GLenum sfactor, GLenum dfactor);
void GL_API gl_hijack_BlendFuncSeparate(GLenum srcRGB, GLenum dstRGB, GLenum srcAlpha, GLenum dstAlpha);
void GL_API gl_hijack_BlendFunci(GLuint buf, GLenum src, GLenum dst);
void GL_API gl_hijack_BlendFuncSeparatei(GLuint buf, GLenum srcRGB, GLenum dstRGB, GLenum srcAlpha, GLenum dstAlpha);
void GL_API gl_hijack_BlendEquation(GLenum mode);
void GL_API gl_hijack_BlendEquationSeparate(GLenum modeRGB, GLenum modeAlpha);
void GL_API gl_hijack_BlendEquationi(GLuint buf, GLenum mode);
void GL_API gl_hijack_BlendEquationSeparatei(GLuint buf, GLenum modeRGB, GLenum modeAlpha);
void GL_API gl_hijack_DepthFunc(GLenum func);
void GL_API gl_hijack_DepthMask(GLboolean flag);
void GL_API gl_hijack_StencilFunc(GLenum func, GLint ref, GLuint mask);
void GL_API gl_hijack_StencilFuncSeparate(GLenum face, GLenum func, GLint ref, GLuint mask);
void GL_API gl_hijack_StencilOp(GLenum sfail, GLenum dpfail, GLenum dppass);
void GL_API gl_hijack_StencilOpSeparate(GLenum face, GLenum sfail, GLenum dpfail, GLenum dppass);
void GL_API gl_hijack_StencilMask(GLuint mask);
void GL_API gl_hijack_StencilMaskSeparate(GLenum face, GLuint mask);
void GL_API gl_hijack_CullFace(GLenum mode);
void GL_API gl_hijack_FrontFace(GLenum mode);
void GL_API gl_hijack_Scissor(GLint x, GLint y, GLsizei width, GLsizei height);
void GL_API gl_hijack_Viewport(GLint x, GLint y, GLsizei width, GLsizei height);
void GL_API gl_hijack_ClearColor(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha);
void GL_API gl_hijack_ClearDepth(GLdouble depth);
void GL_API gl_hijack_ClearStencil(GLint s);
void GL_API gl_hijack_PrimitiveRestartIndex(GLuint index);

// Query functions
uint64_t gl_hijack_get_frame_count(void);
uint64_t gl_hijack_get_draw_call_count(void);
uint64_t gl_hijack_get_state_change_count(void);
const GLStateSnapshot* gl_hijack_get_current_state(void);
