# AGENTS.md - FrameGeneration 项目

This is your project workspace. Follow these rules when working here.

## Session Startup

1. Read `.harness/README.md` — know your team
2. Read `PROJECT_SPEC.md` — know your rules
3. Check `P1-*.md` files — know what's done

## Team Members

| Agent | Scope |
|---|---|
| **fsr3-developer** | C++/Vulkan/FSR3 core, GL-VK interop, JNI |
| **java-minecraft-integration** | Java/Mixin/Config/HUD |
| **build-test-engineer** | Build, test, CI/CD |
| **architecture-reviewer** | Review, tech debt, milestone validation |

## Core Rules (from PROJECT_SPEC.md)

- **P0**: No placeholders, TODOs, or fake implementations
- **P0**: No personal info in code/config/logs
- **P0**: No direct copy from other projects (cite & follow license if needed)
- **P0**: Every function has real implementation
- **P0**: All API calls checked for errors
- **P0**: RAII for resource management

## Thread Safety

- FSR3 context calls MUST be locked
- Use `std::lock_guard` or `std::unique_lock`
- Avoid deadlocks: lock in fixed order

## Naming Conventions

### C++
- JNI: `Java_com_package_Class_nativeMethodName`
- Vulkan: `g_vkObjectName` / `_objectName`
- Constants: `MAX_*`, `VK_*`, `GL_*`

### Java
- Classes: PascalCase
- Methods/Variables: camelCase
- Constants: UPPER_SNAKE_CASE

## Log Prefixes

- `[FSR3]` — FSR core
- `[FSR4 Vulkan]` — Vulkan backend
- `[FSR4 ONNX]` — ONNX inference
- `[GL-VK Interop]` — OpenGL/Vulkan interop
- `[ZeroCopy]` — Zero-copy module

## Build Commands

```powershell
# Full build
.\build_full.ps1

# Native only
.\build_native.ps1

# Java only
.\gradlew build
```

## Stop Conditions

- Code compiles (0 errors)
- Warnings < 10
- Tests pass
- Follows PROJECT_SPEC.md