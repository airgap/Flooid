This `PLAN.md` is designed to be ingested by an AI agent (like Aider, GPT-Engineer, or a custom Gemini-CLI agent). It provides the strict architectural guardrails needed to prevent the agent from hallucinating or creating incompatible systems in Unreal Engine.

---

# PLAN.md: Project "Tidebreaker" (Vibe-Coded)

## 1. Executive Summary

**Goal:** Build a 2D "Creeper World" style Gacha game with advanced multi-fluid physics.
**Core Tech:** 
* **Language:** C++17 (Performance & Portability)
* **Rendering:** Raylib (WASM/Mobile/Desktop)
* **Physics:** Custom Eulerian Fluid Solver ("Vibe-Coded")
* **Target:** HTML5 (WebAssembly) & Native Mobile (Android/iOS)

---

## 2. System Architecture

| Layer | Responsibility |
| --- | --- |
| **Sim Layer (FluidSim)** | Eulerian grid handling advection, diffusion (viscosity), and multi-fluid mixing. |
| **Logic Layer (Hero/Gacha)** | C++ classes for hero stats and combat interactions. |
| **Platform Layer (Raylib)** | Handling windowing, input, and texture-based rendering of the fluid grid. |

---

## 3. Fluid Physics (The "Vibe")

Each cell in the $256 \times 256$ grid contains:
* **Densities:** A map/array of fluid amounts (e.g., "Water", "Lava", "Creeper").
* **Velocity:** A 2D vector $(u, v)$ representing momentum.
* **Viscosity:** Property-based resistance to flow.
* **Density (Mass):** Heavier fluids displace lighter ones.
* **Color Mixing:** RGB blending based on the ratio of fluid types in a cell.

---

## 4. Phase 1: The Core Simulation

### Task 1.1: Multi-Fluid Grid Implementation
* Define `FluidType` properties.
* Implement the `Advection` and `Diffusion` kernels.
* Implement `Mixing` logic and "Buoyancy" (heavier fluids sink).

### Task 1.2: Raylib Rendering Wrapper
* Convert the 2D density grid into a `raylib::Image` and `raylib::Texture`.
* Handle mouse interaction for "painting" fluid and "clearing" it.