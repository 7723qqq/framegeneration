#ifndef GL_EXT_TYPES_H
#define GL_EXT_TYPES_H

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <GL/gl.h>
#ifdef __linux__
#include <GL/glx.h>
#include "platform_compat.h"
#endif
#include "gl_constants.h"

#ifndef APIENTRYP
#define APIENTRYP APIENTRY *
#endif

#ifndef GLAPIENTRYP
#define GLAPIENTRYP APIENTRYP
#endif

#ifndef ZEROCOPY_LOG_LEVEL
#define ZEROCOPY_LOG_LEVEL 1
#endif

#ifndef ZEROCOPY_LOG_DEBUG_ENABLED
#define ZEROCOPY_LOG_DEBUG_ENABLED 1
#endif

#ifndef ZEROCOPY_LOG_INFO_ENABLED
#define ZEROCOPY_LOG_INFO_ENABLED 1
#endif

#ifndef ZEROCOPY_LOG_WARN_ENABLED
#define ZEROCOPY_LOG_WARN_ENABLED 1
#endif

#ifndef ZEROCOPY_LOG_ERROR_ENABLED
#define ZEROCOPY_LOG_ERROR_ENABLED 1
#endif

#ifndef GLuint
typedef unsigned int GLuint;
#endif
#ifndef GLenum
typedef unsigned int GLenum;
#endif
#ifndef GLint
typedef int GLint;
#endif
#ifndef GLsizei
typedef int GLsizei;
#endif
#ifndef __gl_glext_h_
#ifdef _WIN32
typedef unsigned __int64 GLuint64;
#else
typedef unsigned long long GLuint64;
#endif
#endif
#ifndef GLubyte
typedef unsigned char GLubyte;
#endif
#ifndef GLbitfield
typedef unsigned int GLbitfield;
#endif

#ifndef GLsync
typedef struct __GLsync *GLsync;
#endif

#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_TEXTURE1
#define GL_TEXTURE1 0x84C1
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_RG8
#define GL_RG8 0x822B
#endif
#ifndef GL_RG
#define GL_RG 0x8227
#endif
#ifndef GL_R8
#define GL_R8 0x8229
#endif
#ifndef GL_DEPTH_COMPONENT24
#define GL_DEPTH_COMPONENT24 0x81A6
#endif
#ifndef GL_DEPTH24_STENCIL8
#define GL_DEPTH24_STENCIL8 0x88F0
#endif
#ifndef GL_NUM_EXTENSIONS
#define GL_NUM_EXTENSIONS 0x821D
#endif
#ifndef GL_MAJOR_VERSION
#define GL_MAJOR_VERSION 0x821B
#endif
#ifndef GL_MINOR_VERSION
#define GL_MINOR_VERSION 0x821C
#endif
#ifndef GL_EXTENSIONS
#define GL_EXTENSIONS 0x1F03
#endif
#ifndef GL_RENDERER
#define GL_RENDERER 0x1F01
#endif
#ifndef GL_VENDOR
#define GL_VENDOR 0x1F00
#endif
#ifndef GL_VERSION
#define GL_VERSION 0x1F02
#endif
#ifndef GL_TEXTURE_MIN_FILTER
#define GL_TEXTURE_MIN_FILTER 0x2801
#endif
#ifndef GL_TEXTURE_MAG_FILTER
#define GL_TEXTURE_MAG_FILTER 0x2800
#endif
#ifndef GL_LINEAR
#define GL_LINEAR 0x2601
#endif
#ifndef GL_NEAREST
#define GL_NEAREST 0x2600
#endif
#ifndef GL_TEXTURE_WRAP_S
#define GL_TEXTURE_WRAP_S 0x2802
#endif
#ifndef GL_TEXTURE_WRAP_T
#define GL_TEXTURE_WRAP_T 0x2803
#endif
#ifndef GL_COLOR_ATTACHMENT0
#define GL_COLOR_ATTACHMENT0 0x8CE0
#endif
#ifndef GL_DEPTH_ATTACHMENT
#define GL_DEPTH_ATTACHMENT 0x8D00
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#endif
#ifndef GL_FRAMEBUFFER_COMPLETE
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#endif
#ifndef GL_FRAMEBUFFER_BINDING
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#endif
#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER 0x8CA8
#endif
#ifndef GL_DRAW_FRAMEBUFFER
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#endif
#ifndef GL_READ_FRAMEBUFFER_BINDING
#define GL_READ_FRAMEBUFFER_BINDING 0x8CAA
#endif
#ifndef GL_DRAW_FRAMEBUFFER_BINDING
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#endif
#ifndef GL_COLOR_BUFFER_BIT
#define GL_COLOR_BUFFER_BIT 0x00004000
#endif
#ifndef GL_DEPTH_TEST
#define GL_DEPTH_TEST 0x0B71
#endif
#ifndef GL_STENCIL_TEST
#define GL_STENCIL_TEST 0x0B90
#endif
#ifndef GL_BLEND
#define GL_BLEND 0x0BE2
#endif
#ifndef GL_SCISSOR_TEST
#define GL_SCISSOR_TEST 0x0C11
#endif
#ifndef GL_NO_ERROR
#define GL_NO_ERROR 0
#endif
#ifndef GL_RGBA8
#define GL_RGBA8 0x8058
#endif
#ifndef GL_RGBA16F
#define GL_RGBA16F 0x881A
#endif

#ifndef GL_DEDICATED_MEMORY_OBJECT_EXT
#define GL_DEDICATED_MEMORY_OBJECT_EXT 0x9581
#endif
#ifndef GL_HANDLE_TYPE_OPAQUE_WIN32_EXT
#define GL_HANDLE_TYPE_OPAQUE_WIN32_EXT 0x9605
#endif
#ifndef GL_MEMORY_OBJECT_AMD
#define GL_MEMORY_OBJECT_AMD 0x9065
#endif
#ifndef GL_MEMORY_OBJECT_SIZE_EXT
#define GL_MEMORY_OBJECT_SIZE_EXT 0x9571
#endif

#ifndef GL_LAYOUT_GENERAL_EXT
#define GL_LAYOUT_GENERAL_EXT 0x958D
#endif
#ifndef GL_LAYOUT_COLOR_ATTACHMENT_EXT
#define GL_LAYOUT_COLOR_ATTACHMENT_EXT 0x958E
#endif
#ifndef GL_LAYOUT_DEPTH_STENCIL_ATTACHMENT_EXT
#define GL_LAYOUT_DEPTH_STENCIL_ATTACHMENT_EXT 0x958F
#endif
#ifndef GL_LAYOUT_DEPTH_STENCIL_READ_ONLY_EXT
#define GL_LAYOUT_DEPTH_STENCIL_READ_ONLY_EXT 0x9590
#endif
#ifndef GL_LAYOUT_SHADER_READ_ONLY_EXT
#define GL_LAYOUT_SHADER_READ_ONLY_EXT 0x9591
#endif
#ifndef GL_LAYOUT_TRANSFER_SRC_EXT
#define GL_LAYOUT_TRANSFER_SRC_EXT 0x9592
#endif
#ifndef GL_LAYOUT_TRANSFER_DST_EXT
#define GL_LAYOUT_TRANSFER_DST_EXT 0x9593
#endif

#ifndef BYTES_PER_RGBA8_PIXEL
#define BYTES_PER_RGBA8_PIXEL 4
#endif
#ifndef BYTES_PER_RGBA16F_PIXEL
#define BYTES_PER_RGBA16F_PIXEL 8
#endif

#ifndef PFNGLCREATEMEMORYOBJECTSEXTPROC_DEFINED
#define PFNGLCREATEMEMORYOBJECTSEXTPROC_DEFINED

typedef void (GLAPIENTRYP PFNGLCREATEMEMORYOBJECTSEXTPROC)(GLsizei n, GLuint *memoryObjects);
typedef void (GLAPIENTRYP PFNGLDELETEMEMORYOBJECTSEXTPROC)(GLsizei n, const GLuint *memoryObjects);
typedef void (GLAPIENTRYP PFNGLIMPORTMEMORYWIN32HANDLEEXTPROC)(GLuint memory, GLuint64 size, GLenum handleType, void *handle);
typedef void (GLAPIENTRYP PFNGLMEMORYOBJECTPARAMETERIVEXTPROC)(GLuint memoryObject, GLenum pname, const GLint *params);
typedef void (GLAPIENTRYP PFNGLGETMEMORYOBJECTPARAMETERIVEXTPROC)(GLuint memoryObject, GLenum pname, GLint *params);
typedef void (GLAPIENTRYP PFNGLTEXSTORAGEMEM2DEXTPROC)(GLenum target, GLsizei levels, GLenum internalFormat, GLsizei width, GLsizei height, GLuint memory, GLuint64 offset);
typedef void (GLAPIENTRYP PFNGLTEXTURESTORAGEMEM2DEXTPROC)(GLuint texture, GLsizei levels, GLenum internalFormat, GLsizei width, GLsizei height, GLuint memory, GLuint64 offset);
typedef void* (GLAPIENTRYP PFNGLGETMEMORYWIN32HANDLEEXTPROC)(GLuint memory, GLenum handleType);
// Per-object handle/fd getters
typedef void (GLAPIENTRYP PFNGLGETMEMORYOBJECTWIN32HANDLEEXTPROC)(GLuint memoryObject, GLenum handleType, HANDLE *handle);
typedef void (GLAPIENTRYP PFNGLGETMEMORYOBJECTFDEXTPROC)(GLuint memoryObject, GLenum handleType, GLint *fd);
// Memory-import functions (also used by GL-Vulkan interop)
typedef void (GLAPIENTRYP PFNGLIMPORTMEMORYFDEXTPROC)(GLuint memory, GLuint64 size, GLenum handleType, GLint fd);
typedef void (GLAPIENTRYP PFNGLIMPORTMEMORYWIN32HANDLEEXTPROC)(GLuint memory, GLuint64 size, GLenum handleType, void* handle);

typedef void (GLAPIENTRYP PFNGLGENSEMAPHORESEXTPROC)(GLsizei n, GLuint *semaphores);
typedef void (GLAPIENTRYP PFNGLDELETESEMAPHORESEXTPROC)(GLsizei n, const GLuint *semaphores);
typedef void (GLAPIENTRYP PFNGLIMPORTSEMAPHOREWIN32HANDLEEXTPROC)(GLuint semaphore, GLenum handleType, void *handle);
typedef void (GLAPIENTRYP PFNGLSEMAPHOREPARAMETERUI64VEXTPROC)(GLuint semaphore, GLenum pname, const GLuint64 *params);
typedef void (GLAPIENTRYP PFNGLGETSEMAPHOREPARAMETERUI64VEXTPROC)(GLuint semaphore, GLenum pname, GLuint64 *params);

#ifndef PFNGLWAITSEMAPHOREEXTPROC_DEFINED
#define PFNGLWAITSEMAPHOREEXTPROC_DEFINED
typedef void (GLAPIENTRYP PFNGLWAITSEMAPHOREEXTPROC)(GLuint semaphore, GLuint numBufferBarriers, const GLuint *buffers, GLuint numTextureBarriers, const GLuint *textures, const GLenum *srcLayouts);
typedef void (GLAPIENTRYP PFNGLSIGNALSEMAPHOREEXTPROC)(GLuint semaphore, GLuint numBufferBarriers, const GLuint *buffers, GLuint numTextureBarriers, const GLuint *textures, const GLenum *dstLayouts);
#endif

#ifndef PFNGLWAITSEMAPHORETIMELINEEXTPROC_DEFINED
#define PFNGLWAITSEMAPHORETIMELINEEXTPROC_DEFINED
typedef void (GLAPIENTRYP PFNGLWAITSEMAPHORETIMELINEEXTPROC)(GLuint semaphore, const GLuint64 *signalValues, GLuint numBufferBarriers, const GLuint *buffers, GLuint numTextureBarriers, const GLuint *textures, const GLenum *srcLayouts);
typedef void (GLAPIENTRYP PFNGLSIGNALSEMAPHORETIMELINEEXTPROC)(GLuint semaphore, const GLuint64 *signalValues, GLuint numBufferBarriers, const GLuint *buffers, GLuint numTextureBarriers, const GLuint *textures, const GLenum *dstLayouts);
#endif

typedef void (GLAPIENTRYP PFNGLCREATETEXTURESPROC)(GLenum target, GLsizei n, GLuint* textures);
typedef void (GLAPIENTRYP PFNGLTEXTUREPARAMETERIPROC)(GLuint texture, GLenum pname, GLint param);
typedef void (GLAPIENTRYP PFNGLTEXTUREPARAMETERFPROC)(GLuint texture, GLenum pname, GLfloat param);
typedef void (GLAPIENTRYP PFNGLTEXTURESTORAGE2DPROC)(GLuint texture, GLsizei levels, GLenum internalformat, GLsizei width, GLsizei height);

typedef void (GLAPIENTRYP PFNGLCREATEFRAMEBUFFERSPROC)(GLsizei n, GLuint* framebuffers);
typedef void (GLAPIENTRYP PFNGLDELETEFRAMEBUFFERSPROC)(GLsizei n, const GLuint* framebuffers);
typedef void (GLAPIENTRYP PFNGLNAMEDFRAMEBUFFERTEXTUREPROC)(GLuint framebuffer, GLenum attachment, GLuint texture, GLint level);
typedef void (GLAPIENTRYP PFNGLNAMEDFRAMEBUFFERDRAWBUFFERSPROC)(GLuint framebuffer, GLsizei n, const GLenum* bufs);
typedef GLenum (GLAPIENTRYP PFNGLCHECKNAMEDFRAMEBUFFERSTATUSPROC)(GLuint framebuffer, GLenum target);
typedef void (GLAPIENTRYP PFNGLFRAMEBUFFERTEXTURE2DPROC)(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level);
typedef GLenum (GLAPIENTRYP PFNGLCHECKFRAMEBUFFERSTATUSPROC)(GLenum target);

typedef void (GLAPIENTRYP PFNGLBINDFRAMEBUFFERPROC)(GLenum target, GLuint framebuffer);
typedef void (GLAPIENTRYP PFNGLBLITFRAMEBUFFERPROC)(GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1, GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1, GLbitfield mask, GLenum filter);
typedef void (GLAPIENTRYP PFNGLGETINTEGERVPROC)(GLenum pname, GLint* params);
typedef void (GLAPIENTRYP PFNGLACTIVETEXTUREPROC)(GLenum texture);

typedef const GLubyte* (GLAPIENTRYP PFNGLGETSTRINGIPROC)(GLenum name, GLuint index);

typedef void (GLAPIENTRYP PFNGLGETTEXTUREPARAMETERUI64VAMDPROC)(GLuint texture, GLenum pname, GLuint64* params);
typedef void (GLAPIENTRYP PFNGLGETMEMORYPARAMETERIVEXTPROC)(GLuint memory, GLenum pname, GLint* params);

typedef void (GLAPIENTRYP PFNGLENABLEPROC)(GLenum cap);
typedef void (GLAPIENTRYP PFNGLDISABLEPROC)(GLenum cap);

#endif

#endif
