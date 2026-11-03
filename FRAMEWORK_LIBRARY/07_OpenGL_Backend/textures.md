# 纹理和 PBO 操作

## 纹理创建

```cpp
GLuint OpenGLBackend::createTexture(
    GLenum target,
    GLint level,
    GLenum internalFormat,
    GLsizei width,
    GLsizei height,
    GLenum format,
    GLenum type,
    const void* data
) {
    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(target, texture);
    glTexImage2D(target, level, internalFormat, width, height,
                 0, format, type, data);
    glGenerateMipmap(target);
    glBindTexture(target, 0);
    return texture;
}
```

---

## PBO 创建和上传

```cpp
GLuint OpenGLBackend::createPixelBuffer(GLsizeiptr size, GLenum usage) {
    GLuint pbo;
    glGenBuffers(1, &pbo);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, pbo);
    glBufferStorage(GL_PIXEL_UNPACK_BUFFER, size, nullptr, usage);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    return pbo;
}

bool OpenGLBackend::uploadToPixelBuffer(
    GLuint pbo,
    GLsizei width,
    GLsizei height,
    GLenum format,
    GLenum type,
    const void* data
) {
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, pbo);
    void* ptr = glMapBufferRange(GL_PIXEL_UNPACK_BUFFER, 0,
                                  width * height * 4, GL_MAP_WRITE_BIT);
    if (!ptr) {
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        return false;
    }
    memcpy(ptr, data, width * height * 4);
    glUnmapBuffer(GL_PIXEL_UNPACK_BUFFER);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    return true;
}
```

---

## 内存对象操作

```cpp
GLuint OpenGLBackend::createMemoryObject(
    VkDeviceSize size,
    VkExternalMemoryHandleTypeFlagBits handleType,
    HANDLE win32Handle
) {
    GLuint memoryObject;
    glCreateMemoryObjectsEXT(1, &memoryObject);

    // 导入 Win32 句柄
    glImportMemoryWin32HandleEXT(memoryObject, size, handleType, win32Handle);

    return memoryObject;
}

GLuint OpenGLBackend::createTextureFromMemory(
    GLenum target,
    GLint levels,
    GLenum internalFormat,
    GLsizei width,
    GLsizei height,
    GLuint memoryObject,
    VkDeviceSize offset
) {
    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(target, texture);

    // 绑定到内存对象
    glTextureStorageMem2DEXT(texture, target, levels, internalFormat,
                             width, height, memoryObject, offset);

    glBindTexture(target, 0);
    return texture;
}
```

---

## 信号量操作

```cpp
GLuint OpenGLBackend::createSemaphore(HANDLE win32Handle) {
    GLuint semaphore;
    glCreateSemaphoresEXT(1, &semaphore);
    glImportSemaphoreWin32HandleEXT(semaphore,
                                    GL_HANDLE_TYPE_OPAQUE_WIN32_EXT,
                                    win32Handle);
    return semaphore;
}
```
