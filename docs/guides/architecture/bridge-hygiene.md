Bridge Hygiene and Vulnerability Audit ( Forge MDK context )

Overview:
- This document inventories observed bridge gaps and vulnerability avenues between Java (Forge mod code) and native C++/Vulkan layers, plus the integration surface to Minecraft Forge. It is a living checklist to guide immediate hardening and incremental improvements.

Key risk areas and recommended actions:
- JNI boundary surface
  - Risk: env null checks missing, exceptions not always checked, memory ownership across JNI calls.
  - Action: enforce env != null at all JNI entry points; after JNI calls, call ExceptionCheck; adopt RAII-like wrappers for local resources.

- Vulkan/GL interop and render pipelines
  - Risk: Vulkan API return codes not always verified; command buffers/memory mappings without error handling; resource lifetimes not strictly guarded; external memory handles lifetime unclear.
  - Action: introduce a VulkanGuard helper, wrap every vk* call with error check + log; propagate error status; enforce resource destruction order.

- Memory ownership and lifetimes
  - Risk: MapMemory/UnmapMemory and memory object lifetimes across GL/Vulkan boundaries can leak or crash if not paired correctly.
  - Action: track ownership via small RAII wrappers; ensure Release/Destroy is called in all paths; consider smart pointers for C++ objects holding Vulkan handles.

- Thread-safety and concurrency across languages
  - Risk: static fields in Java (Mixins, FSR managers) and native singletons could be raced across threads.
  - Action: replace with Atomic* or synchronized access; review all static globals and reduce shared mutable state.

- Build hygiene and dependencies
  - Risk: large prebuilt binaries and SDKs checked into repo; license risk; non-deterministic builds.
  - Action: move large assets to external storage or Git LFS; lock versions of external SDKs; document licenses and redistribution terms.

- Forge MDK readiness
  - Risk: current structure is not Forge MDK friendly; module packaging, dependencies, entry points missing.
  - Action: plan a staged migration to Forge MDK (see Phase 1–Phase 3 plan below).

Phase 1 (0–2 weeks): Baseline hardening
- Add env checks to all JNI entry points; add ExceptionCheck after JNI calls.
- Introduce a VulkanError macro and a small wrapper to validate Vulkan API calls; fail-fast on non-VK_SUCCESS.
- Enable compiler sanitizers (ASan/UBSan) in CMake builds for quick memory/safety feedback.
- Document a simple “bridge hygiene” checklist in CODE_REVIEW.md and add a lightweight bridge-health CI step.

Phase 2 (2–6 weeks): Stabilize bridges and thread-safety
- Sweep all Vulkan API calls across the repo to ensure return codes are checked and handled.
- Replace singletons and static mutable state in Java + native layers with thread-safe patterns (Atomic, volatile, synchronization).
- Harden JNI memory management, add unit tests for boundary conditions.

Phase 3 (6–12 weeks): Forge MDK integration (if desired)
- Introduce Forge MDK skeleton: build.gradle, settings.gradle, framegenerationMod.java, assets/lang/resources.
- Move Java code into Forge module packages; wire in a minimal entry and a simple render path hook.
- Implement a pluggable JNI interface for native code so Forge can load native libraries cleanly.

Notes:
- This document focuses on bridging hygiene first. Phase 3 (Forge integration) can be pursued after Phase 1–2 strengthen the bridge surface.
- If you want, I can generate concrete patches for Phase 1 immediately (JNI env checks, Vulkan API wrappers, sanitizer flags) and provide a PR-ready diff set.
