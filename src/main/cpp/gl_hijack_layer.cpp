#ifndef GL_UNIFORM
#define GL_UNIFORM 0x8A11
#endif
#include "gl_hijack_layer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mutex>
#include <atomic>
#include <vector>
#include <chrono>
#include <algorithm>

static bool g_initialized = false;
static bool g_active = false;
static std::mutex g_stateMutex;
static std::mutex g_callbackMutex;
static std::mutex g_logMutex;

static GLStateSnapshot g_currentState = {};
static GLHijackConfig g_config = {};
static std::vector<DrawCallInfo> g_drawCallBuffer;

static std::atomic<uint64_t> g_frameCount{0};
static std::atomic<uint64_t> g_drawCallCount{0};
static std::atomic<uint64_t> g_stateChangeCount{0};

static std::atomic<uint64_t> g_totalDrawCalls{0};
static std::atomic<uint64_t> g_totalStateChanges{0};
static std::atomic<uint64_t> g_totalFrames{0};

static DrawCallCallback g_drawCallCallback = nullptr;
static void* g_drawCallCallbackUserData = nullptr;
static StateChangeCallback g_stateChangeCallback = nullptr;
static void* g_stateChangeCallbackUserData = nullptr;
static FrameBoundaryCallback g_frameBoundaryCallback = nullptr;
static void* g_frameBoundaryCallbackUserData = nullptr;
static ErrorCallback g_errorCallback = nullptr;
static void* g_errorCallbackUserData = nullptr;

static bool g_loggingEnabled = false;
static int g_logLevel = 1;

static void log_message(int level, const char* format, ...) {
 bool loggingEnabled;
 int logLevel;
 {
 std::lock_guard<std::mutex> lock(g_logMutex);
 loggingEnabled = g_loggingEnabled;
 logLevel = g_logLevel;
 }
 
 if (!loggingEnabled || level > logLevel) {
 return;
 }
 
 va_list args;
 va_start(args, format);
 
 const char* levelStr = "UNKNOWN";
 switch (level) {
 case 0: levelStr = "ERROR"; break;
 case 1: levelStr = "INFO"; break;
 case 2: levelStr = "DEBUG"; break;
 case 3: levelStr = "TRACE"; break;
 }
 
 printf("[GL Hijack %s] ", levelStr);
 vprintf(format, args);
 printf("\n");
 
 va_end(args);
}

static void report_error(const char* message) {
 log_message(0, "%s", message);
 
 ErrorCallback callback = nullptr;
 void* userData = nullptr;
 {
 std::lock_guard<std::mutex> lock(g_callbackMutex);
 callback = g_errorCallback;
 userData = g_errorCallbackUserData;
 }
 
 if (callback) {
 callback(message, userData);
 }
}

static uint64_t get_timestamp_ns(void) {
 auto now = std::chrono::high_resolution_clock::now();
 auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
 now.time_since_epoch());
 return ns.count();
}

int gl_hijack_initialize(const GLHijackConfig* config) {
 if (g_initialized) {
 log_message(1, "GL hijack layer shutdown complete");
 return 0;
 }
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 
 if (config) {
 memcpy(&g_config, config, sizeof(GLHijackConfig));
 } else {
 g_config.enableDrawCallLogging = false;
 g_config.enableStateTracking = true;
 g_config.enableForwardToGL = true;
 g_config.enableValidation = false;
 g_config.maxDrawCallsPerFrame = 10000;
 g_config.commandBufferSize = 1024 * 1024;
 }
 
 memset(&g_currentState, 0, sizeof(GLStateSnapshot));
 
 g_currentState.blendEnabled = false;
 g_currentState.blendSrcRGB = GL_ONE;
 g_currentState.blendDstRGB = GL_ZERO;
 g_currentState.blendSrcAlpha = GL_ONE;
 g_currentState.blendDstAlpha = GL_ZERO;
 g_currentState.blendEqRGB = GL_FUNC_ADD;
 g_currentState.blendEqAlpha = GL_FUNC_ADD;
 
 g_currentState.depthTestEnabled = true;
 g_currentState.depthWriteEnabled = true;
 g_currentState.depthFunc = GL_LESS;
 g_currentState.depthClearValue = 1.0;
 
 g_currentState.stencilTestEnabled = false;
 g_currentState.stencilFrontFunc = GL_ALWAYS;
 g_currentState.stencilFrontRef = 0;
 g_currentState.stencilFrontMask = 0xFFFFFFFF;
 g_currentState.stencilBackFunc = GL_ALWAYS;
 g_currentState.stencilBackRef = 0;
 g_currentState.stencilBackMask = 0xFFFFFFFF;
 
 g_currentState.cullFaceEnabled = false;
 g_currentState.cullFaceMode = GL_BACK;
 g_currentState.frontFace = GL_CCW;
 g_currentState.scissorTestEnabled = false;
 g_currentState.polygonOffsetFillEnabled = false;
 g_currentState.rasterizerDiscardEnabled = false;
 
 g_currentState.viewportX = 0;
 g_currentState.viewportY = 0;
 g_currentState.viewportWidth = 0;
 g_currentState.viewportHeight = 0;
 g_currentState.viewportNear = 0.0f;
 g_currentState.viewportFar = 1.0f;
 
 g_currentState.activeTextureUnit = 0;
 for (int i = 0; i < 16; i++) {
 g_currentState.textureBindings[i] = 0;
 g_currentState.textureTargets[i] = GL_TEXTURE_2D;
 g_currentState.uniformBufferBindings[i] = 0;
 g_currentState.vertexAttribArrayEnabled[i] = false;
 }
 
 g_currentState.clearColor[0] = 0.0f;
 g_currentState.clearColor[1] = 0.0f;
 g_currentState.clearColor[2] = 0.0f;
 g_currentState.clearColor[3] = 0.0f;
 
 g_currentState.primitiveRestartEnabled = false;
 g_currentState.primitiveRestartIndex = 0xFFFFFFFF;
 
 g_drawCallBuffer.clear();
 g_drawCallBuffer.reserve(g_config.maxDrawCallsPerFrame);
 
 g_frameCount = 0;
 g_drawCallCount = 0;
 g_stateChangeCount = 0;
 g_totalDrawCalls = 0;
 g_totalStateChanges = 0;
 g_totalFrames = 0;
 
 g_initialized = true;
 g_active = true;
 
 log_message(1, "GL hijack layer initialized");
 return 0;
}

void gl_hijack_shutdown(void) {
 if (!g_initialized) {
 return;
 }
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 
 g_active = false;
 g_drawCallBuffer.clear();
 
 g_drawCallCallback = nullptr;
 g_drawCallCallbackUserData = nullptr;
 g_stateChangeCallback = nullptr;
 g_stateChangeCallbackUserData = nullptr;
 g_frameBoundaryCallback = nullptr;
 g_frameBoundaryCallbackUserData = nullptr;
 g_errorCallback = nullptr;
 g_errorCallbackUserData = nullptr;
 
 g_initialized = false;
 
 log_message(1, "GL hijack layer initialized");
}

bool gl_hijack_is_initialized(void) {
 return g_initialized;
}

bool gl_hijack_is_active(void) {
 return g_active && g_initialized;
}

static void record_draw_call(DrawCallInfo* info) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 
 info->program = g_currentState.currentProgram;
 info->vao = g_currentState.currentVAO;
 info->framebuffer = g_currentState.currentFramebuffer;
 info->frameIndex = g_frameCount.load();
 info->timestamp = get_timestamp_ns();
 
 g_drawCallCount++;
 g_totalDrawCalls++;
 
 if (g_drawCallBuffer.size() < g_config.maxDrawCallsPerFrame) {
 g_drawCallBuffer.push_back(*info);
 }
 
 DrawCallCallback callback = nullptr;
 void* userData = nullptr;
 {
 std::lock_guard<std::mutex> cbLock(g_callbackMutex);
 callback = g_drawCallCallback;
 userData = g_drawCallCallbackUserData;
 }
 
 if (callback) {
 callback(info, userData);
 }
 
 if (g_config.enableDrawCallLogging) {
 log_message(2, "DrawCall: mode=%u, count=%u, instances=%u, program=%u",
 info->mode, info->count, info->instanceCount, info->program);
 }
}

void GL_API gl_hijack_DrawArrays(GLenum mode, GLint first, GLsizei count) {
 DrawCallInfo info = {};
 info.mode = mode;
 info.first = first;
 info.count = count;
 info.indexType = 0;
 info.indices = nullptr;
 info.instanceCount = 1;
 info.baseInstance = 0;
 info.baseVertex = 0;
 
 record_draw_call(&info);
}

void GL_API gl_hijack_DrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices) {
 DrawCallInfo info = {};
 info.mode = mode;
 info.first = 0;
 info.count = count;
 info.indexType = type;
 info.indices = indices;
 info.instanceCount = 1;
 info.baseInstance = 0;
 info.baseVertex = 0;
 
 record_draw_call(&info);
}

void GL_API gl_hijack_DrawRangeElements(GLenum mode, GLuint start, GLuint end,
 GLsizei count, GLenum type, const void* indices) {
 DrawCallInfo info = {};
 info.mode = mode;
 info.first = (GLint)start;
 info.count = count;
 info.indexType = type;
 info.indices = indices;
 info.instanceCount = 1;
 info.baseInstance = 0;
 info.baseVertex = 0;
 
 record_draw_call(&info);
}

void GL_API gl_hijack_DrawArraysInstanced(GLenum mode, GLint first, GLsizei count,
 GLsizei instanceCount) {
 DrawCallInfo info = {};
 info.mode = mode;
 info.first = first;
 info.count = count;
 info.indexType = 0;
 info.indices = nullptr;
 info.instanceCount = instanceCount;
 info.baseInstance = 0;
 info.baseVertex = 0;
 
 record_draw_call(&info);
}

void GL_API gl_hijack_DrawElementsInstanced(GLenum mode, GLsizei count, GLenum type,
 const void* indices, GLsizei instanceCount) {
 DrawCallInfo info = {};
 info.mode = mode;
 info.first = 0;
 info.count = count;
 info.indexType = type;
 info.indices = indices;
 info.instanceCount = instanceCount;
 info.baseInstance = 0;
 info.baseVertex = 0;
 
 record_draw_call(&info);
}

void GL_API gl_hijack_DrawArraysInstancedBaseInstance(GLenum mode, GLint first, GLsizei count,
 GLsizei instanceCount, GLuint baseInstance) {
 DrawCallInfo info = {};
 info.mode = mode;
 info.first = first;
 info.count = count;
 info.indexType = 0;
 info.indices = nullptr;
 info.instanceCount = instanceCount;
 info.baseInstance = baseInstance;
 info.baseVertex = 0;
 
 record_draw_call(&info);
}

void GL_API gl_hijack_DrawElementsInstancedBaseInstance(GLenum mode, GLsizei count, GLenum type,
 const void* indices, GLsizei instanceCount,
 GLuint baseInstance) {
 DrawCallInfo info = {};
 info.mode = mode;
 info.first = 0;
 info.count = count;
 info.indexType = type;
 info.indices = indices;
 info.instanceCount = instanceCount;
 info.baseInstance = baseInstance;
 info.baseVertex = 0;
 
 record_draw_call(&info);
}

void GL_API gl_hijack_DrawElementsInstancedBaseVertexBaseInstance(GLenum mode, GLsizei count,
 GLenum type, const void* indices,
 GLsizei instanceCount, GLint baseVertex,
 GLuint baseInstance) {
 DrawCallInfo info = {};
 info.mode = mode;
 info.first = 0;
 info.count = count;
 info.indexType = type;
 info.indices = indices;
 info.instanceCount = instanceCount;
 info.baseInstance = baseInstance;
 info.baseVertex = baseVertex;
 
 record_draw_call(&info);
}

void GL_API gl_hijack_MultiDrawArrays(GLenum mode, const GLint* first, const GLsizei* count,
 GLsizei drawcount) {
 for (GLsizei i = 0; i < drawcount; i++) {
 DrawCallInfo info = {};
 info.mode = mode;
 info.first = first[i];
 info.count = count[i];
 info.indexType = 0;
 info.indices = nullptr;
 info.instanceCount = 1;
 info.baseInstance = 0;
 info.baseVertex = 0;
 
 record_draw_call(&info);
 }
}

void GL_API gl_hijack_MultiDrawElements(GLenum mode, const GLsizei* count, GLenum type,
 const void* const* indices, GLsizei drawcount) {
 for (GLsizei i = 0; i < drawcount; i++) {
 DrawCallInfo info = {};
 info.mode = mode;
 info.first = 0;
 info.count = count[i];
 info.indexType = type;
 info.indices = indices[i];
 info.instanceCount = 1;
 info.baseInstance = 0;
 info.baseVertex = 0;
 
 record_draw_call(&info);
 }
}

void GL_API gl_hijack_MultiDrawElementsBaseVertex(GLenum mode, const GLsizei* count, GLenum type,
 const void* const* indices, GLsizei drawcount,
 const GLint* baseVertex) {
 for (GLsizei i = 0; i < drawcount; i++) {
 DrawCallInfo info = {};
 info.mode = mode;
 info.first = 0;
 info.count = count[i];
 info.indexType = type;
 info.indices = indices[i];
 info.instanceCount = 1;
 info.baseInstance = 0;
 info.baseVertex = baseVertex[i];
 
 record_draw_call(&info);
 }
}

void GL_API gl_hijack_DrawArraysIndirect(GLenum mode, const void* indirect) {
 DrawCallInfo info = {};
 info.mode = mode;
 info.first = 0;
 info.count = 0;
 info.indexType = 0;
 info.indices = indirect;
 info.instanceCount = 0;
 info.baseInstance = 0;
 info.baseVertex = 0;
 
 record_draw_call(&info);
}

void GL_API gl_hijack_DrawElementsIndirect(GLenum mode, GLenum type, const void* indirect) {
 DrawCallInfo info = {};
 info.mode = mode;
 info.first = 0;
 info.count = 0;
 info.indexType = type;
 info.indices = indirect;
 info.instanceCount = 0;
 info.baseInstance = 0;
 info.baseVertex = 0;
 
 record_draw_call(&info);
}

static void record_state_change(GLenum pname, const void* params) {
 if (!g_active) return;

 g_stateChangeCount++;
 g_totalStateChanges++;

 StateChangeCallback callback = nullptr;
 void* userData = nullptr;
 {
 std::lock_guard<std::mutex> lock(g_callbackMutex);
 callback = g_stateChangeCallback;
 userData = g_stateChangeCallbackUserData;
 }

 if (callback) {
 callback(pname, reinterpret_cast<const GLint*>(params), userData);
 }
}

void GL_API gl_hijack_Enable(GLenum cap) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 
 switch (cap) {
 case GL_BLEND:
 g_currentState.blendEnabled = true;
 break;
 case GL_DEPTH_TEST:
 g_currentState.depthTestEnabled = true;
 break;
 case GL_STENCIL_TEST:
 g_currentState.stencilTestEnabled = true;
 break;
 case GL_CULL_FACE:
 g_currentState.cullFaceEnabled = true;
 break;
 case GL_SCISSOR_TEST:
 g_currentState.scissorTestEnabled = true;
 break;
 case GL_POLYGON_OFFSET_FILL:
 g_currentState.polygonOffsetFillEnabled = true;
 break;
 case GL_RASTERIZER_DISCARD:
 g_currentState.rasterizerDiscardEnabled = true;
 break;
 case GL_PRIMITIVE_RESTART:
 g_currentState.primitiveRestartEnabled = true;
 break;
 default:
 break;
 }
 
 record_state_change(cap, nullptr);
}

void GL_API gl_hijack_Disable(GLenum cap) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 
 switch (cap) {
 case GL_BLEND:
 g_currentState.blendEnabled = false;
 break;
 case GL_DEPTH_TEST:
 g_currentState.depthTestEnabled = false;
 break;
 case GL_STENCIL_TEST:
 g_currentState.stencilTestEnabled = false;
 break;
 case GL_CULL_FACE:
 g_currentState.cullFaceEnabled = false;
 break;
 case GL_SCISSOR_TEST:
 g_currentState.scissorTestEnabled = false;
 break;
 case GL_POLYGON_OFFSET_FILL:
 g_currentState.polygonOffsetFillEnabled = false;
 break;
 case GL_RASTERIZER_DISCARD:
 g_currentState.rasterizerDiscardEnabled = false;
 break;
 case GL_PRIMITIVE_RESTART:
 g_currentState.primitiveRestartEnabled = false;
 break;
 default:
 break;
 }
 
 record_state_change(cap, nullptr);
}

void GL_API gl_hijack_Enablei(GLenum cap, GLuint index) {
 gl_hijack_Enable(cap);
}

void GL_API gl_hijack_Disablei(GLenum cap, GLuint index) {
 gl_hijack_Disable(cap);
}

void GL_API gl_hijack_BlendFunc(GLenum sfactor, GLenum dfactor) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.blendSrcRGB = sfactor;
 g_currentState.blendDstRGB = dfactor;
 g_currentState.blendSrcAlpha = sfactor;
 g_currentState.blendDstAlpha = dfactor;
 
 GLint params[2] = { (GLint)sfactor, (GLint)dfactor };
 record_state_change(GL_BLEND, params);
}

void GL_API gl_hijack_BlendFuncSeparate(GLenum srcRGB, GLenum dstRGB,
 GLenum srcAlpha, GLenum dstAlpha) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.blendSrcRGB = srcRGB;
 g_currentState.blendDstRGB = dstRGB;
 g_currentState.blendSrcAlpha = srcAlpha;
 g_currentState.blendDstAlpha = dstAlpha;
 
 GLint params[4] = { (GLint)srcRGB, (GLint)dstRGB, (GLint)srcAlpha, (GLint)dstAlpha };
 record_state_change(GL_BLEND, params);
}

void GL_API gl_hijack_BlendFunci(GLuint buf, GLenum src, GLenum dst) {
 gl_hijack_BlendFunc(src, dst);
}

void GL_API gl_hijack_BlendFuncSeparatei(GLuint buf, GLenum srcRGB, GLenum dstRGB,
 GLenum srcAlpha, GLenum dstAlpha) {
 gl_hijack_BlendFuncSeparate(srcRGB, dstRGB, srcAlpha, dstAlpha);
}

void GL_API gl_hijack_BlendEquation(GLenum mode) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.blendEqRGB = mode;
 g_currentState.blendEqAlpha = mode;
 
 record_state_change(GL_BLEND, &mode);
}

void GL_API gl_hijack_BlendEquationSeparate(GLenum modeRGB, GLenum modeAlpha) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.blendEqRGB = modeRGB;
 g_currentState.blendEqAlpha = modeAlpha;
 
 GLint params[2] = { (GLint)modeRGB, (GLint)modeAlpha };
 record_state_change(GL_BLEND, params);
}

void GL_API gl_hijack_BlendEquationi(GLuint buf, GLenum mode) {
 gl_hijack_BlendEquation(mode);
}

void GL_API gl_hijack_BlendEquationSeparatei(GLuint buf, GLenum modeRGB, GLenum modeAlpha) {
 gl_hijack_BlendEquationSeparate(modeRGB, modeAlpha);
}

void GL_API gl_hijack_BlendColor(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.blendColor[0] = red;
 g_currentState.blendColor[1] = green;
 g_currentState.blendColor[2] = blue;
 g_currentState.blendColor[3] = alpha;
}

void GL_API gl_hijack_DepthFunc(GLenum func) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.depthFunc = func;
 
 record_state_change(GL_DEPTH_FUNC, &func);
}

void GL_API gl_hijack_DepthMask(GLboolean flag) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.depthWriteEnabled = (flag != GL_FALSE);
 
 record_state_change(GL_DEPTH_WRITEMASK, &flag);
}

void GL_API gl_hijack_DepthRange(GLdouble nearVal, GLdouble farVal) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.viewportNear = (float)nearVal;
 g_currentState.viewportFar = (float)farVal;
}

void GL_API gl_hijack_DepthRangef(GLfloat nearVal, GLfloat farVal) {
 gl_hijack_DepthRange(nearVal, farVal);
}

void GL_API gl_hijack_DepthRangeIndexed(GLuint index, GLdouble n, GLdouble f) {
 gl_hijack_DepthRange(n, f);
}

void GL_API gl_hijack_DepthBoundsEXT(GLclampd zmin, GLclampd zmax) {
}

void GL_API gl_hijack_DepthClamp(GLboolean enable) {
}

void GL_API gl_hijack_StencilFunc(GLenum func, GLint ref, GLuint mask) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.stencilFrontFunc = func;
 g_currentState.stencilFrontRef = ref;
 g_currentState.stencilFrontMask = mask;
 g_currentState.stencilBackFunc = func;
 g_currentState.stencilBackRef = ref;
 g_currentState.stencilBackMask = mask;
}

void GL_API gl_hijack_StencilFuncSeparate(GLenum face, GLenum func, GLint ref, GLuint mask) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 if (face == GL_FRONT || face == GL_FRONT_AND_BACK) {
 g_currentState.stencilFrontFunc = func;
 g_currentState.stencilFrontRef = ref;
 g_currentState.stencilFrontMask = mask;
 }
 if (face == GL_BACK || face == GL_FRONT_AND_BACK) {
 g_currentState.stencilBackFunc = func;
 g_currentState.stencilBackRef = ref;
 g_currentState.stencilBackMask = mask;
 }
}

void GL_API gl_hijack_StencilOp(GLenum sfail, GLenum dpfail, GLenum dppass) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.stencilFrontFail = sfail;
 g_currentState.stencilFrontDepthFail = dpfail;
 g_currentState.stencilFrontPass = dppass;
 g_currentState.stencilBackFail = sfail;
 g_currentState.stencilBackDepthFail = dpfail;
 g_currentState.stencilBackPass = dppass;
}

void GL_API gl_hijack_StencilOpSeparate(GLenum face, GLenum sfail, GLenum dpfail, GLenum dppass) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 if (face == GL_FRONT || face == GL_FRONT_AND_BACK) {
 g_currentState.stencilFrontFail = sfail;
 g_currentState.stencilFrontDepthFail = dpfail;
 g_currentState.stencilFrontPass = dppass;
 }
 if (face == GL_BACK || face == GL_FRONT_AND_BACK) {
 g_currentState.stencilBackFail = sfail;
 g_currentState.stencilBackDepthFail = dpfail;
 g_currentState.stencilBackPass = dppass;
 }
}

void GL_API gl_hijack_StencilMask(GLuint mask) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.stencilFrontMask = mask;
 g_currentState.stencilBackMask = mask;
}

void GL_API gl_hijack_StencilMaskSeparate(GLenum face, GLuint mask) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 if (face == GL_FRONT || face == GL_FRONT_AND_BACK) {
 g_currentState.stencilFrontMask = mask;
 }
 if (face == GL_BACK || face == GL_FRONT_AND_BACK) {
 g_currentState.stencilBackMask = mask;
 }
}

void GL_API gl_hijack_CullFace(GLenum mode) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.cullFaceMode = mode;
}

void GL_API gl_hijack_FrontFace(GLenum mode) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.frontFace = mode;
}

void GL_API gl_hijack_PolygonMode(GLenum face, GLenum mode) {
}

void GL_API gl_hijack_PolygonOffset(GLfloat factor, GLfloat units) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.polygonOffsetFactor = factor;
 g_currentState.polygonOffsetUnits = units;
}

void GL_API gl_hijack_PolygonOffsetClamp(GLfloat factor, GLfloat units, GLfloat clamp) {
 gl_hijack_PolygonOffset(factor, units);
}

void GL_API gl_hijack_SampleCoverage(GLfloat value, GLboolean invert) {
}

void GL_API gl_hijack_SampleMaski(GLuint maskNumber, GLbitfield mask) {
}

void GL_API gl_hijack_MinSampleShading(GLfloat value) {
}

void GL_API gl_hijack_PrimitiveRestartIndex(GLuint index) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.primitiveRestartIndex = index;
}

void GL_API gl_hijack_BindTexture(GLenum target, GLuint texture) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 uint32_t slot = g_currentState.activeTextureUnit;
 if (slot < 16) {
 g_currentState.textureBindings[slot] = texture;
 g_currentState.textureTargets[slot] = target;
 }
}

void GL_API gl_hijack_BindTextureUnit(GLuint unit, GLuint texture) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 if (unit < 16) {
 g_currentState.textureBindings[unit] = texture;
 }
}

void GL_API gl_hijack_ActiveTexture(GLenum texture) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.activeTextureUnit = texture - 0x84C0;
}

void GL_API gl_hijack_BindBuffer(GLenum target, GLuint buffer) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 switch (target) {
 case GL_ARRAY_BUFFER:
 g_currentState.arrayBufferBinding = buffer;
 break;
 case GL_ELEMENT_ARRAY_BUFFER:
 g_currentState.elementArrayBufferBinding = buffer;
 break;
 case GL_PIXEL_PACK_BUFFER:
 g_currentState.pixelPackBufferBinding = buffer;
 break;
 case GL_PIXEL_UNPACK_BUFFER:
 g_currentState.pixelUnpackBufferBinding = buffer;
 break;
 case GL_COPY_READ_BUFFER:
 g_currentState.copyReadBufferBinding = buffer;
 break;
 case GL_COPY_WRITE_BUFFER:
 g_currentState.copyWriteBufferBinding = buffer;
 break;
 case GL_DRAW_INDIRECT_BUFFER:
 g_currentState.drawIndirectBufferBinding = buffer;
 break;
 case GL_DISPATCH_INDIRECT_BUFFER:
 g_currentState.dispatchIndirectBufferBinding = buffer;
 break;
 default:
 break;
 }
}

void GL_API gl_hijack_BindBufferBase(GLenum target, GLuint index, GLuint buffer) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 switch (target) {
 case GL_UNIFORM_BUFFER:
 if (index < 16) g_currentState.uniformBufferBindings[index] = buffer;
 break;
 case GL_SHADER_STORAGE_BUFFER:
 if (index < 16) g_currentState.shaderStorageBufferBindings[index] = buffer;
 break;
 case GL_ATOMIC_COUNTER_BUFFER:
 if (index < 16) g_currentState.atomicCounterBufferBindings[index] = buffer;
 break;
 case GL_TRANSFORM_FEEDBACK_BUFFER:
 if (index < 16) g_currentState.transformFeedbackBufferBindings[index] = buffer;
 break;
 default:
 break;
 }
}

void GL_API gl_hijack_BindBufferRange(GLenum target, GLuint index, GLuint buffer,
 GLintptr offset, GLsizeiptr size) {
 gl_hijack_BindBufferBase(target, index, buffer);
}

void GL_API gl_hijack_BindFramebuffer(GLenum target, GLuint framebuffer) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.currentFramebuffer = framebuffer;
}

void GL_API gl_hijack_BindRenderbuffer(GLenum target, GLuint renderbuffer) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.currentRenderbuffer = renderbuffer;
}

void GL_API gl_hijack_BindVertexArray(GLuint array) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.currentVAO = array;
}

void GL_API gl_hijack_UseProgram(GLuint program) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.currentProgram = program;
 
 record_state_change(GL_CURRENT_PROGRAM, &program);
}

void GL_API gl_hijack_UseProgramStages(GLuint pipeline, GLbitfield stages, GLuint program) {
}

void GL_API gl_hijack_BindProgramPipeline(GLuint pipeline) {
}

void GL_API gl_hijack_BindImageTexture(GLuint unit, GLuint texture, GLint level,
 GLboolean layered, GLint layer, GLenum access,
 GLenum format) {
}

void GL_API gl_hijack_Uniform1i(GLint location, GLint v0) {
 if (!g_active) return;
 GLint params[1] = { v0 };
 record_state_change(GL_UNIFORM, params);
}

void GL_API gl_hijack_Uniform2i(GLint location, GLint v0, GLint v1) {
 if (!g_active) return;
 GLint params[2] = { v0, v1 };
 record_state_change(GL_UNIFORM, params);
}

void GL_API gl_hijack_Uniform3i(GLint location, GLint v0, GLint v1, GLint v2) {
 if (!g_active) return;
 GLint params[3] = { v0, v1, v2 };
 record_state_change(GL_UNIFORM, params);
}

void GL_API gl_hijack_Uniform4i(GLint location, GLint v0, GLint v1, GLint v2, GLint v3) {
 if (!g_active) return;
 GLint params[4] = { v0, v1, v2, v3 };
 record_state_change(GL_UNIFORM, params);
}

void GL_API gl_hijack_Uniform1f(GLint location, GLfloat v0) {
 if (!g_active) return;
 GLfloat params[1] = { v0 };
 record_state_change(GL_UNIFORM, params);
}

void GL_API gl_hijack_Uniform2f(GLint location, GLfloat v0, GLfloat v1) {
 if (!g_active) return;
 GLfloat params[2] = { v0, v1 };
 record_state_change(GL_UNIFORM, params);
}

void GL_API gl_hijack_Uniform3f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2) {
 if (!g_active) return;
 GLfloat params[3] = { v0, v1, v2 };
 record_state_change(GL_UNIFORM, params);
}

void GL_API gl_hijack_Uniform4f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3) {
 if (!g_active) return;
 GLfloat params[4] = { v0, v1, v2, v3 };
 record_state_change(GL_UNIFORM, params);
}

void GL_API gl_hijack_Uniform1d(GLint location, GLdouble v0) {
 if (!g_active) return;
 GLdouble params[1] = { v0 };
 record_state_change(GL_UNIFORM, params);
}

void GL_API gl_hijack_Uniform2d(GLint location, GLdouble v0, GLdouble v1) {
 if (!g_active) return;
 GLdouble params[2] = { v0, v1 };
 record_state_change(GL_UNIFORM, params);
}

void GL_API gl_hijack_Uniform3d(GLint location, GLdouble v0, GLdouble v1, GLdouble v2) {
 if (!g_active) return;
 GLdouble params[3] = { v0, v1, v2 };
 record_state_change(GL_UNIFORM, params);
}

void GL_API gl_hijack_Uniform4d(GLint location, GLdouble v0, GLdouble v1, GLdouble v2, GLdouble v3) {
 if (!g_active) return;
 GLdouble params[4] = { v0, v1, v2, v3 };
 record_state_change(GL_UNIFORM, params);
}

void GL_API gl_hijack_Uniform1iv(GLint location, GLsizei count, const GLint* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM, value);
}

void GL_API gl_hijack_Uniform2iv(GLint location, GLsizei count, const GLint* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM, value);
}

void GL_API gl_hijack_Uniform3iv(GLint location, GLsizei count, const GLint* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM, value);
}

void GL_API gl_hijack_Uniform4iv(GLint location, GLsizei count, const GLint* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM, value);
}

void GL_API gl_hijack_Uniform1fv(GLint location, GLsizei count, const GLfloat* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM, value);
}

void GL_API gl_hijack_Uniform2fv(GLint location, GLsizei count, const GLfloat* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM, value);
}

void GL_API gl_hijack_Uniform3fv(GLint location, GLsizei count, const GLfloat* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM, value);
}

void GL_API gl_hijack_Uniform4fv(GLint location, GLsizei count, const GLfloat* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM, value);
}

void GL_API gl_hijack_Uniform1dv(GLint location, GLsizei count, const GLdouble* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM, value);
}

void GL_API gl_hijack_Uniform2dv(GLint location, GLsizei count, const GLdouble* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM, value);
}

void GL_API gl_hijack_Uniform3dv(GLint location, GLsizei count, const GLdouble* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM, value);
}

void GL_API gl_hijack_Uniform4dv(GLint location, GLsizei count, const GLdouble* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM, value);
}

void GL_API gl_hijack_UniformMatrix2fv(GLint location, GLsizei count, GLboolean transpose,
 const GLfloat* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM_MATRIX, value);
}

void GL_API gl_hijack_UniformMatrix3fv(GLint location, GLsizei count, GLboolean transpose,
 const GLfloat* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM_MATRIX, value);
}

void GL_API gl_hijack_UniformMatrix4fv(GLint location, GLsizei count, GLboolean transpose,
 const GLfloat* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM_MATRIX, value);
}

void GL_API gl_hijack_UniformMatrix2x3fv(GLint location, GLsizei count, GLboolean transpose,
 const GLfloat* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM_MATRIX, value);
}

void GL_API gl_hijack_UniformMatrix3x2fv(GLint location, GLsizei count, GLboolean transpose,
 const GLfloat* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM_MATRIX, value);
}

void GL_API gl_hijack_UniformMatrix2x4fv(GLint location, GLsizei count, GLboolean transpose,
 const GLfloat* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM_MATRIX, value);
}

void GL_API gl_hijack_UniformMatrix4x2fv(GLint location, GLsizei count, GLboolean transpose,
 const GLfloat* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM_MATRIX, value);
}

void GL_API gl_hijack_UniformMatrix3x4fv(GLint location, GLsizei count, GLboolean transpose,
 const GLfloat* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM_MATRIX, value);
}

void GL_API gl_hijack_UniformMatrix4x3fv(GLint location, GLsizei count, GLboolean transpose,
 const GLfloat* value) {
 if (!g_active) return;
 record_state_change(GL_UNIFORM_MATRIX, value);
}

void GL_API gl_hijack_UniformBlockBinding(GLuint program, GLuint uniformBlockIndex,
 GLuint uniformBlockBinding) {
}

void GL_API gl_hijack_EnableVertexAttribArray(GLuint index) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 if (index < 16) {
 g_currentState.vertexAttribArrayEnabled[index] = true;
 }
}

void GL_API gl_hijack_DisableVertexAttribArray(GLuint index) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 if (index < 16) {
 g_currentState.vertexAttribArrayEnabled[index] = false;
 }
}

void GL_API gl_hijack_VertexAttribPointer(GLuint index, GLint size, GLenum type,
 GLboolean normalized, GLsizei stride,
 const void* pointer) {
}

void GL_API gl_hijack_VertexAttribIPointer(GLuint index, GLint size, GLenum type,
 GLsizei stride, const void* pointer) {
}

void GL_API gl_hijack_VertexAttribLPointer(GLuint index, GLint size, GLenum type,
 GLsizei stride, const void* pointer) {
}

void GL_API gl_hijack_VertexAttribDivisor(GLuint index, GLuint divisor) {
}

void GL_API gl_hijack_VertexAttribBinding(GLuint attribindex, GLuint bindingindex) {
}

void GL_API gl_hijack_VertexAttribFormat(GLuint attribindex, GLint size, GLenum type,
 GLboolean normalized, GLuint relativeoffset) {
}

void GL_API gl_hijack_VertexAttribIFormat(GLuint attribindex, GLint size, GLenum type,
 GLuint relativeoffset) {
}

void GL_API gl_hijack_VertexAttribLFormat(GLuint attribindex, GLint size, GLenum type,
 GLuint relativeoffset) {
}

void GL_API gl_hijack_VertexBindingDivisor(GLuint bindingindex, GLuint divisor) {
}

void GL_API gl_hijack_Clear(GLbitfield mask) {
 if (!g_active) return;
 record_state_change(GL_CLEAR, &mask);
}

void GL_API gl_hijack_ClearColor(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.clearColor[0] = red;
 g_currentState.clearColor[1] = green;
 g_currentState.clearColor[2] = blue;
 g_currentState.clearColor[3] = alpha;
}

void GL_API gl_hijack_ClearDepth(GLdouble depth) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.depthClearValue = depth;
}

void GL_API gl_hijack_ClearDepthf(GLfloat depth) {
 gl_hijack_ClearDepth(depth);
}

void GL_API gl_hijack_ClearStencil(GLint s) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.stencilClearValue = s;
}

void GL_API gl_hijack_ClearBufferiv(GLenum buffer, GLint drawbuffer, const GLint* value) {
}

void GL_API gl_hijack_ClearBufferuiv(GLenum buffer, GLint drawbuffer, const GLuint* value) {
}

void GL_API gl_hijack_ClearBufferfv(GLenum buffer, GLint drawbuffer, const GLfloat* value) {
}

void GL_API gl_hijack_ClearBufferfi(GLenum buffer, GLint drawbuffer, GLfloat depth, GLint stencil) {
}

void GL_API gl_hijack_Finish(void) {
}

void GL_API gl_hijack_Flush(void) {
}

void GL_API gl_hijack_Viewport(GLint x, GLint y, GLsizei width, GLsizei height) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.viewportX = x;
 g_currentState.viewportY = y;
 g_currentState.viewportWidth = width;
 g_currentState.viewportHeight = height;
 
 GLint params[4] = { x, y, width, height };
 record_state_change(GL_VIEWPORT, params);
}

void GL_API gl_hijack_ViewportIndexedf(GLuint index, GLfloat x, GLfloat y,
 GLfloat w, GLfloat h) {
 if (index == 0) {
 gl_hijack_Viewport((GLint)x, (GLint)y, (GLsizei)w, (GLsizei)h);
 }
}

void GL_API gl_hijack_ViewportIndexedfv(GLuint index, const GLfloat* v) {
 if (index == 0) {
 gl_hijack_Viewport((GLint)v[0], (GLint)v[1], (GLsizei)v[2], (GLsizei)v[3]);
 }
}

void GL_API gl_hijack_ViewportArrayv(GLuint first, GLsizei count, const GLfloat* v) {
 for (GLsizei i = 0; i < count; i++) {
 gl_hijack_ViewportIndexedf(first + i, v[i*4], v[i*4+1], v[i*4+2], v[i*4+3]);
 }
}

void GL_API gl_hijack_Scissor(GLint x, GLint y, GLsizei width, GLsizei height) {
 if (!g_active) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_currentState.scissorX = x;
 g_currentState.scissorY = y;
 g_currentState.scissorWidth = width;
 g_currentState.scissorHeight = height;
}

void GL_API gl_hijack_ScissorIndexed(GLuint index, GLint left, GLint bottom,
 GLsizei width, GLsizei height) {
 if (index == 0) {
 gl_hijack_Scissor(left, bottom, width, height);
 }
}

void GL_API gl_hijack_ScissorIndexedv(GLuint index, const GLint* v) {
 if (index == 0) {
 gl_hijack_Scissor(v[0], v[1], v[2], v[3]);
 }
}

void GL_API gl_hijack_ScissorArrayv(GLuint first, GLsizei count, const GLint* v) {
 for (GLsizei i = 0; i < count; i++) {
 gl_hijack_ScissorIndexed(first + i, v[i*4], v[i*4+1], v[i*4+2], v[i*4+3]);
 }
}

void GL_API gl_hijack_BlitFramebuffer(GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1,
 GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1,
 GLbitfield mask, GLenum filter) {
}

GLenum GL_API gl_hijack_CheckFramebufferStatus(GLenum target) {
 return GL_FRAMEBUFFER_COMPLETE;
}

void GL_API gl_hijack_InvalidateFramebuffer(GLenum target, GLsizei numAttachments,
 const GLenum* attachments) {
}

void GL_API gl_hijack_InvalidateSubFramebuffer(GLenum target, GLsizei numAttachments,
 const GLenum* attachments,
 GLint x, GLint y, GLsizei width, GLsizei height) {
}

void GL_API gl_hijack_ReadBuffer(GLenum mode) {
}

void GL_API gl_hijack_DrawBuffer(GLenum buf) {
}

void GL_API gl_hijack_DrawBuffers(GLsizei n, const GLenum* bufs) {
}

void GL_API gl_hijack_GetIntegerv(GLenum pname, GLint* params) {
 if (!g_active || !params) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 
 switch (pname) {
 case GL_CURRENT_PROGRAM:
 *params = (GLint)g_currentState.currentProgram;
 break;
 case GL_FRAMEBUFFER_BINDING:
 *params = (GLint)g_currentState.currentFramebuffer;
 break;
 default:
 *params = 0;
 break;
 }
}

void GL_API gl_hijack_GetIntegeri_v(GLenum pname, GLuint index, GLint* params) {
 if (!g_active || !params) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 
 switch (pname) {
 case GL_UNIFORM_BUFFER:
 if (index < 16) *params = (GLint)g_currentState.uniformBufferBindings[index];
 break;
 default:
 *params = 0;
 break;
 }
}

void GL_API gl_hijack_GetInteger64v(GLenum pname, GLint64* params) {
 if (params) *params = 0;
}

void GL_API gl_hijack_GetInteger64i_v(GLenum pname, GLuint index, GLint64* params) {
 if (params) *params = 0;
}

void GL_API gl_hijack_GetBooleanv(GLenum pname, GLboolean* params) {
 if (!g_active || !params) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 
 switch (pname) {
 case GL_BLEND:
 *params = g_currentState.blendEnabled ? GL_TRUE : GL_FALSE;
 break;
 case GL_DEPTH_TEST:
 *params = g_currentState.depthTestEnabled ? GL_TRUE : GL_FALSE;
 break;
 case GL_STENCIL_TEST:
 *params = g_currentState.stencilTestEnabled ? GL_TRUE : GL_FALSE;
 break;
 case GL_CULL_FACE:
 *params = g_currentState.cullFaceEnabled ? GL_TRUE : GL_FALSE;
 break;
 default:
 *params = GL_FALSE;
 break;
 }
}

void GL_API gl_hijack_GetBooleani_v(GLenum pname, GLuint index, GLboolean* params) {
 if (params) *params = GL_FALSE;
}

void GL_API gl_hijack_GetFloatv(GLenum pname, GLfloat* params) {
 if (!g_active || !params) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 
 switch (pname) {
 case GL_VIEWPORT:
 params[0] = (GLfloat)g_currentState.viewportX;
 params[1] = (GLfloat)g_currentState.viewportY;
 params[2] = (GLfloat)g_currentState.viewportWidth;
 params[3] = (GLfloat)g_currentState.viewportHeight;
 break;
 default:
 params[0] = 0.0f;
 break;
 }
}

void GL_API gl_hijack_GetFloati_v(GLenum pname, GLuint index, GLfloat* params) {
 if (params) *params = 0.0f;
}

void GL_API gl_hijack_GetDoublev(GLenum pname, GLdouble* params) {
 if (params) *params = 0.0;
}

void GL_API gl_hijack_GetDoublei_v(GLenum pname, GLuint index, GLdouble* params) {
 if (params) *params = 0.0;
}

void gl_hijack_set_draw_call_callback(DrawCallCallback callback, void* userData) {
 std::lock_guard<std::mutex> lock(g_callbackMutex);
 g_drawCallCallback = callback;
 g_drawCallCallbackUserData = userData;
}

void gl_hijack_set_state_change_callback(StateChangeCallback callback, void* userData) {
 std::lock_guard<std::mutex> lock(g_callbackMutex);
 g_stateChangeCallback = callback;
 g_stateChangeCallbackUserData = userData;
}

void gl_hijack_set_frame_boundary_callback(FrameBoundaryCallback callback, void* userData) {
 std::lock_guard<std::mutex> lock(g_callbackMutex);
 g_frameBoundaryCallback = callback;
 g_frameBoundaryCallbackUserData = userData;
}

void gl_hijack_set_error_callback(ErrorCallback callback, void* userData) {
 std::lock_guard<std::mutex> lock(g_callbackMutex);
 g_errorCallback = callback;
 g_errorCallbackUserData = userData;
}

void gl_hijack_get_state_snapshot(GLStateSnapshot* snapshot) {
 if (!snapshot) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 memcpy(snapshot, &g_currentState, sizeof(GLStateSnapshot));
}

void gl_hijack_restore_state_snapshot(const GLStateSnapshot* snapshot) {
 if (!snapshot) return;
 
 std::lock_guard<std::mutex> lock(g_stateMutex);
 memcpy(&g_currentState, snapshot, sizeof(GLStateSnapshot));
}

void gl_hijack_reset_state_to_defaults(void) {
 std::lock_guard<std::mutex> lock(g_stateMutex);
 
 g_currentState.blendEnabled = false;
 g_currentState.depthTestEnabled = true;
 g_currentState.depthWriteEnabled = true;
 g_currentState.depthFunc = GL_LESS;
 g_currentState.stencilTestEnabled = false;
 g_currentState.cullFaceEnabled = false;
 g_currentState.scissorTestEnabled = false;
 
 for (int i = 0; i < 16; i++) {
 g_currentState.textureBindings[i] = 0;
 g_currentState.vertexAttribArrayEnabled[i] = false;
 }
}

void gl_hijack_begin_frame(void) {
 std::lock_guard<std::mutex> lock(g_stateMutex);
 g_drawCallBuffer.clear();
 g_drawCallCount = 0;
 g_stateChangeCount = 0;
}

void gl_hijack_end_frame(void) {
 g_frameCount++;
 g_totalFrames++;
 
 FrameBoundaryCallback callback = nullptr;
 void* userData = nullptr;
 {
 std::lock_guard<std::mutex> lock(g_callbackMutex);
 callback = g_frameBoundaryCallback;
 userData = g_frameBoundaryCallbackUserData;
 }
 
 if (callback) {
 callback(g_frameCount.load(), userData);
 }
 
 log_message(2, " %llu : =%llu, =%llu",
 (unsigned long long)g_frameCount.load(),
 (unsigned long long)g_drawCallCount.load(),
 (unsigned long long)g_stateChangeCount.load());
}

uint64_t gl_hijack_get_frame_count(void) {
 return g_frameCount.load();
}

uint64_t gl_hijack_get_draw_call_count(void) {
 return g_drawCallCount.load();
}

void gl_hijack_get_statistics(uint64_t* totalDrawCalls, uint64_t* totalStateChanges,
 uint64_t* totalFrames) {
 if (totalDrawCalls) *totalDrawCalls = g_totalDrawCalls.load();
 if (totalStateChanges) *totalStateChanges = g_totalStateChanges.load();
 if (totalFrames) *totalFrames = g_totalFrames.load();
}

void gl_hijack_reset_statistics(void) {
 g_totalDrawCalls = 0;
 g_totalStateChanges = 0;
 g_totalFrames = 0;
}

void gl_hijack_enable_logging(bool enable) {
 std::lock_guard<std::mutex> lock(g_logMutex);
 g_loggingEnabled = enable;
}

void gl_hijack_set_log_level(int level) {
 std::lock_guard<std::mutex> lock(g_logMutex);
 g_logLevel = level;
}