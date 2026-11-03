# OpenGL 后端

## OpenGLBackend

负责 OpenGL 资源和扩展管理。

### 类结构

```cpp
class OpenGLBackend {
public:
    OpenGLBackend();
    ~OpenGLBackend();

    // 初始化
    bool initialize(const FsrConfiguration& config);

    // 帧缓冲操作
    GLuint createFramebuffer(GLuint colorAttachment, GLuint depthAttachment);
    void deleteFramebuffer(GLuint fbo);

    // 纹理操作
    GLuint createTexture(...);
    void deleteTexture(GLuint texture);
    bool bindTextureToUnit(GLuint texture, GLenum target, uint32_t unit);

    // PBO 操作
    GLuint createPixelBuffer(GLsizeiptr size, GLenum usage);
    void deletePixelBuffer(GLuint pbo);
    bool uploadToPixelBuffer(...);

    // 内存对象操作 (GL-VK 互操作)
    GLuint createMemoryObject(...);
    void deleteMemoryObject(GLuint memoryObject);
    GLuint createTextureFromMemory(...);

    // 信号量操作
    GLuint createSemaphore(HANDLE win32Handle);
    void deleteSemaphore(GLuint semaphore);
    GLuint importSemaphore(...);

    // 查询
    GLenum getError();
    const char* getErrorString(GLenum error);

private:
    bool checkExtensions();
    bool createMemoryObjectExtensions();
    bool createSemaphoreExtensions();

    // 扩展函数指针
    PFNGLCREATEMEMORYOBJECTSEXTPROC        glCreateMemoryObjectsEXT_;
    PFNGLIMPORTMEMORYWIN32HANDLEEXTPROC    glImportMemoryWin32HandleEXT_;
    PFNGLTEXTURESTORAGEMEM2DEXTPROC        glTextureStorageMem2DEXT_;
    PFNGLCREATESEMAPHORESEXTPROC           glCreateSemaphoresEXT_;
    PFNGLIMPORTSEMAPHOREWIN32HANDLEEXTPROC glImportSemaphoreWin32HandleEXT_;

    bool hasMemoryObjectExtensions_ = false;
    bool hasSemaphoreExtensions_ = false;
};
```
