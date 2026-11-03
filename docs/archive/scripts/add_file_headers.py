#!/usr/bin/env python3
"""
为关键头文件补全文件头注释
"""
from pathlib import Path

HEADERS = {
    'src/main/cpp/fsr_jni_globals.h': '/**\n * @file fsr_jni_globals.h\n * @brief FSR JNI 全局变量声明\n *\n * 集中声明 fsr_jni_* 模块共用的全局变量 (FencePool, HistoryBufferPool,\n * UICompositeResources, 调试开关, Vulkan 句柄缓存等), 避免头文件相互耦合。\n * 定义在 fsr_jni_impl.cpp 中, 通过本头文件供各 JNI 模块访问。\n */\n\n',
    'src/main/cpp/fsr3_vulkan_utils.h': '/**\n * @file fsr3_vulkan_utils.h\n * @brief FSR3 Vulkan 工具函数\n *\n * 提供 Vulkan 资源创建、屏障插入、错误码转换等公用工具,\n * 被 fsr3_* 与 fsr_jni_* 模块共用。\n */\n\n',
    'src/main/cpp/vulkan_backend_factory.h': '/**\n * @file vulkan_backend_factory.h\n * @brief Vulkan 后端工厂\n *\n * 根据平台 / 设备能力选择合适的 Vulkan 后端实现 (Win32 / XCB / Headless),\n * 是 fsr3 / fsr4 模块的入口工厂。\n */\n\n',
    'src/main/cpp/fsr_auto_degradation.h': '/**\n * @file fsr_auto_degradation.h\n * @brief FSR 自动降级\n *\n * 监测帧时序、显存占用与设备能力, 必要时从 FSR4 降级到 FSR3 或更低,\n * 保证最低可玩帧率。\n */\n\n',
    'src/main/cpp/command_buffer_pool.h': '/**\n * @file command_buffer_pool.h\n * @brief Vulkan Command Buffer 对象池\n *\n * 线程安全的 VkCommandBuffer 池, 减少 Vulkan 命令录制开销。\n * 支持 acquire / release 语义, 自动追踪未释放的 buffer。\n */\n\n',
    'src/main/cpp/fsr3_context_unified.h': '/**\n * @file fsr3_context_unified.h\n * @brief FSR3 统一上下文 (单例)\n *\n * 取代早期 fsr3_context.h 的多实例设计, 提供单一全局 FSR3 上下文,\n * 配合 fsr3::FSR3ContextManager::getInstance() 使用。\n */\n\n',
    'src/main/cpp/fsr_jni_shared_globals.h': '/**\n * @file fsr_jni_shared_globals.h\n * @brief FSR JNI 共享结构体 (内联实现)\n *\n * 定义跨模块共享的 FencePool / HistoryBufferPool / UICompositeResources,\n * 方法以 inline 形式实现以避免多 TU 链接冲突。\n */\n\n',
}

for relpath, header in HEADERS.items():
    p = Path(relpath)
    if not p.exists():
        print(f'  NOT FOUND  {relpath}')
        continue
    raw = p.read_bytes()
    # 探测行尾
    newline = '\r\n' if b'\r\n' in raw[:200] else '\n'
    # 已经是 LF 形式, 需要构造正确的 newline
    if newline == '\r\n':
        header_bytes = header.replace('\n', '\r\n').encode('utf-8')
    else:
        header_bytes = header.encode('utf-8')
    # 检查是否已经有 Doxygen 头
    first_500 = raw[:500]
    if b'@file' in first_500:
        print(f'  SKIP (already has @file)  {relpath}')
        continue
    new_content = header_bytes + raw
    p.write_bytes(new_content)
    print(f'  OK  {relpath}')

print('Done')
