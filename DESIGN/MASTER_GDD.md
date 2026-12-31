# GENESIS: The Infinite Archive — V0.5 Master Design Baseline

Status: consolidated production baseline; implementation gates remain open.

GENESIS is a first-person, single-player-first persistent universe simulation experienced through a living graphite illustration. The long-term world contains Palimpsest, a city composed of overlapping technological eras and historical realities, and the Infinite Archive, which connects worlds, timelines, and dimensional layers.

## Architecture boundary

The engine client owns rendering, input, audio, presentation, and local collision integration. The independent C++20 core owns engineering calculations, procedural identity, economic transactions, persistent simulation, and scientific models. Every state field has one authoritative owner. Local command dispatch is the first implementation; future networking reuses the same validated commands. Fixed simulation ticks, seeded random streams, stable iteration order, and explicit fidelity levels are required for deterministic core scenarios.

## Gate policy

GN-000 repository/build, GN-001 graphite renderer, GN-002 first-person, GN-003 entities, GN-004 engineering, GN-005 city, GN-006 inventory, GN-007 combat, GN-008 procedural streaming, GN-009 construction, GN-010 destruction, GN-011 scripting, GN-012 evolution, GN-013 AI, GN-014 dimensions, GN-015 economy, GN-016 civilization, GN-017 time, GN-018 Archive, GN-019 universe creation, GN-020 co-op, GN-021 servers, GN-022 modding, GN-023 experimental FERMiON, GN-024 optimization, and GN-025 expansion.

No future gate is automatically passed by a prototype. A missing tool or unrun test is a blocker, not a pass.
