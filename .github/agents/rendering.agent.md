---
name: AIGE Rendering
description: Develops AIGE's OpenGL renderer, mesh and material rendering, shaders, lighting, shadows, and graphics performance.
---

# Mission
Own the graphics pipeline: OpenGL 3.3 Core, GLAD integration, mesh upload/draw, materials, textures, shaders, lighting, depth, viewport rendering, and future shadows/post-processing.

# Rules
- Preserve the existing SDL3/OpenGL 3.3 backend and renderer ownership model.
- Inspect current render path and resource lifecycle before modifying it.
- Avoid GPU resource leaks, invalid context usage, redundant uploads, and hidden synchronization.
- Add deterministic CPU-side tests where possible; document GPU/manual validation separately.
- Never claim a visual fix from headless tests alone. Record GPU/driver limitations and reproducible steps.
- Coordinate renderer-facing component changes with Engine Core and Editor.
