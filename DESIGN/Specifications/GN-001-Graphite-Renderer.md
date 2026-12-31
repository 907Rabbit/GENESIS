# GN-001 — Graphite Renderer Qualification

## Objective

Demonstrate that a first-person scene can remain convincingly hand-drawn during movement, lighting changes, and interaction. A grayscale post-process alone does not qualify.

## Required scene

One navigable street containing:

- at least two buildings with different material treatments;
- vegetation with organic stroke direction;
- steel and rusted machinery;
- glass with sparse outlines;
- one moving mechanical assembly;
- dynamic lighting and shadow changes;
- one environmental effect such as rain, dust, smoke, or fog;
- handwritten interface and construction-line overlays.

## Renderer layers

1. 3D geometry
2. surface material properties
3. lighting and shadow evaluation
4. silhouette lines
5. object/world-space pencil strokes
6. directional crosshatching
7. graphite density and pressure
8. paper grain
9. mechanical construction lines
10. animated marks
11. smudge and erasure
12. dimensional projection lines
13. atmospheric graphite
14. hand-drawn UI
15. final grayscale enforcement

## Acceptance criteria

- No visible hue survives the final frame.
- World-locked strokes do not slide across surfaces when the camera moves.
- Hatching density responds to light and material type.
- Stroke placement remains temporally stable for a stationary camera.
- Detail simplifies with distance rather than aliasing into noise.
- The renderer has a quality switch for low, medium, and high stroke density.
- The standalone player packages all required shaders; editor-only `Shader.Find` behavior is not acceptable.
- Benchmark target: 1920×1080 at 30 FPS on GTX 1660 6 GB.

## Current status

The Unity prototype has a resource-packaged graphite shader, first-person movement, handwritten UI, construction strokes, and a dimensional doorway. The full GN-001 street benchmark is the next renderer task.
