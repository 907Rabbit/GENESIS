# GN-001 Test Plan

## Automated checks

- QA01: final render contains no non-grayscale pixels.
- QA02: static camera produces bounded stroke motion across consecutive frames.
- QA03: first-person controller moves and collides correctly.
- QA17: the same world seed produces the same street layout.
- QA29: benchmark memory remains within the hardware budget.
- QA30: renderer frame time is recorded at 1080p.

## Manual review

Capture the benchmark from the same street position while walking, sprinting, turning toward a bright light, turning toward a dark alley, and passing behind glass. Review silhouette stability, hatching direction, pressure variation, paper grain, and whether materials remain distinguishable without color.
