#!/usr/bin/env python3
"""
wangchuan-memory 集成模块 - 用于 FrameGeneration 项目
https://github.com/ahbms/wangchuan-memory

用法:
    from memory_integration import remember_project, recall_project, project_status

    # 记录项目决策
    remember_project("使用 Vulkan 作为渲染 API", importance=0.8, tags=["architecture", "decision"])

    # 召回相关记忆
    results = recall_project("Vulkan 渲染")
"""

from __future__ import annotations
import json
from pathlib import Path

# 确保使用本地安装的 wangchuan-memory
import sys
venv_path = Path("/tmp/wangangchuan-venv/lib/python3.12/site-packages")
if venv_path.exists():
    sys.path.insert(0, str(venv_path.parent.parent.parent))

from wangchuan import remember, recall, status
from wangchuan.facade import version as wangchuan_version


# ============== 公开 API ==============

def remember_project(content: str, importance: float = 0.7, tags: list = None) -> dict:
    """
    记录项目相关记忆

    Args:
        content: 记忆内容
        importance: 重要程度 0.0-1.0
        tags: 标签列表

    Returns:
        dict: 写入结果
    """
    if tags is None:
        tags = ["project", "framegeneration"]

    result = remember(content, importance=importance, tags=tags)
    return result


def recall_project(query: str, limit: int = 5) -> list:
    """
    召回项目相关记忆

    Args:
        query: 查询内容
        limit: 返回数量

    Returns:
        list: 记忆列表
    """
    results = recall(query, limit=limit)
    return results


def project_status() -> dict:
    """获取项目记忆状态"""
    return status()


def show_summary() -> None:
    """打印项目记忆摘要"""
    print(f"=== WangChuan Memory v{wangchuan_version()} ===")
    st = status()
    print(f"记忆数量: {st.get('memories', 0)}")
    print(f"健康状态: {st.get('healthcheck', {}).get('status', 'unknown')}")
    print(f"消息: {st.get('message', '')}")


def record_decision(decision: str, reason: str = "", tags: list = None) -> dict:
    """
    记录项目决策

    Args:
        decision: 决策内容
        reason: 决策原因
        tags: 标签

    Returns:
        dict: 写入结果
    """
    if tags is None:
        tags = ["decision"]

    full_content = f"{decision}"
    if reason:
        full_content += f"\n原因: {reason}"

    return remember_project(full_content, importance=0.8, tags=tags)


def record_architecture(component: str, description: str, tags: list = None) -> dict:
    """
    记录架构设计

    Args:
        component: 组件名称
        description: 描述
        tags: 标签

    Returns:
        dict: 写入结果
    """
    if tags is None:
        tags = ["architecture"]

    content = f"[{component}]\n{description}"
    return remember_project(content, importance=0.75, tags=tags)


def record_progress(task: str, status: str, tags: list = None) -> dict:
    """
    记录开发进度

    Args:
        task: 任务名称
        status: 状态
        tags: 标签

    Returns:
        dict: 写入结果
    """
    if tags is None:
        tags = ["progress"]

    content = f"任务: {task}\n状态: {status}"
    return remember_project(content, importance=0.6, tags=tags)


# ============== CLI 入口 ==============

if __name__ == "__main__":
    import sys

    if len(sys.argv) < 2:
        print("WangChuan Memory 集成模块")
        print("用法:")
        print("  python memory_integration.py status")
        print("  python memory_integration.py remember <内容> [--importance 0.8] [--tag tag1,tag2]")
        print("  python memory_integration.py recall <查询> [--limit 5]")
        sys.exit(0)

    cmd = sys.argv[1]

    if cmd == "status":
        show_summary()

    elif cmd == "remember" and len(sys.argv) >= 3:
        content = sys.argv[2]
        importance = 0.7
        tags = ["project"]

        # 简单参数解析
        for arg in sys.argv[3:]:
            if arg.startswith("--importance"):
                importance = float(arg.split("=")[1])
            elif arg.startswith("--tag"):
                tags = arg.split("=")[1].split(",")

        result = remember_project(content, importance=importance, tags=tags)
        print(json.dumps(result, ensure_ascii=False, indent=2))

    elif cmd == "recall" and len(sys.argv) >= 3:
        query = sys.argv[2]
        limit = 5

        for arg in sys.argv[3:]:
            if arg.startswith("--limit"):
                limit = int(arg.split("=")[1])

        results = recall_project(query, limit=limit)
        print(json.dumps(results, ensure_ascii=False, indent=2))

    else:
        print(f"未知命令: {cmd}")
        sys.exit(1)