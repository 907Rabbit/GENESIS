# GENESIS: The Infinite Archive

GENESIS is a persistent, programmable universe simulation experienced as a first-person living graphite illustration.

This repository freezes V0.4 as the master architecture baseline and organizes the work into qualification gates. The current runnable prototype remains at `C:\Users\antho\Desktop\InkPencil`; this repository is the durable design and systems home.

## Current gate

**GN-000 — Foundation** is established here.

**GN-001 — Graphite renderer** is the active implementation gate. Its benchmark must contain a navigable street with buildings, vegetation, steel, glass, moving machinery, dynamic lighting, and environmental effects, rendered in grayscale pencil at a target of 1080p / 30 FPS on the GTX 1660 6 GB development machine.

## Engine decision

Unreal Engine is the long-term target described by V0.4, but it is not installed on the development machine. Unity 6 is therefore the active prototype engine until a renderer benchmark justifies a migration. The engine boundary is documented so simulation modules remain portable.

## Repository map

- `DESIGN` — constitution, master game design, art direction, lore, and specifications
- `ENGINE` — engine adapters and build integration
- `CORE` — entities, events, scheduling, configuration, and plugins
- `SIMULATION` — physics, engineering, biology, economy, civilization, dimensions, and universe systems
- `AI` — agents, memory, planning, local models, and FERMiON experiments
- `RENDERING` — graphite, crosshatching, paper, outlines, and erasure
- `GENERATION` — procedural terrain, cities, ecosystems, civilizations, and universes
- `PERSISTENCE` — save state and identity preservation
- `SCIENTIFIC_VALIDATION` and `TESTS` — reproducible numerical and gameplay tests

The first implementation is intentionally small: prove movement, interaction, graphite rendering, resource state, and one dimensional doorway before expanding the universe.
