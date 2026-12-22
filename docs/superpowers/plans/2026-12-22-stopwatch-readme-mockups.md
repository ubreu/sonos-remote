# StopWatch README Mock Screenshots Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Show the four StopWatch screens as mock-up pictures in the README.

**Architecture:** Four hand-written SVG files in `docs/images/`, each drawing one screen with the coordinates of `src/devices/stopwatch/Layout.h` and the shapes of `Draw.cpp`. The README embeds them in a table.

**Tech Stack:** Plain SVG 1.1, Markdown. Checking only: `xmllint` and `rsvg-convert` via `nix-shell -p libxml2 librsvg`.

**Spec:** `docs/superpowers/specs/2026-12-22-stopwatch-readme-mockups-design.md`

## Global Constraints

- viewBox `0 0 506 506`; display content sits in `<g transform="translate(20 20)" clip-path="url(#screen)">`, clip circle cx 233, cy 233, r 233, so inner coordinates equal `Layout.h`.
- Bezel: circle cx 253, cy 253, r 249, fill `#16181c`, stroke `#3a3d44`, width 4. Display background `#000000`.
- Colours (RGB565 from `Draw.cpp` to hex): PANEL `#192031`, WHITE `#ffffff`, MUTED `#9c9e9c`, ACCENT `#6bd2e6`, WARN `#ff9600`, DOT `#424142`, MEMBER `#10353a`.
- Text: `font-family="Helvetica, Arial, sans-serif"`; title 40 px, body 28 px, small 20 px, volume number 75 px; vertical centring with `dominant-baseline="central"`.
- No scripts, no external references, no embedded raster images (GitHub strips them).
- Sample data: rooms Bedroom, Kitchen, Living Room, Office; current session "Kitchen + 1" (Kitchen, Living Room) playing "Blue in Green" by "Miles Davis"; Office plays "Morning News" on its own; Bedroom idle.

## Review Focus

- GitHub dark and light themes: the picture must read on both, so nothing outside the bezel is drawn and the background stays transparent.
- Text wider than the round display at its height: every label must stay inside the chord at its y (`chordHalfWidth`).
- A renderer without Helvetica or Arial: the generic `sans-serif` fallback must still fit.
- Narrow README columns: four images side by side at 200 px each must stay legible.
- Drift from the firmware: each shape must be traceable to a line in `Draw.cpp`.

---

### Task 1: The four screen SVGs

**Files:**
- Create: `docs/images/stopwatch-player.svg`, `docs/images/stopwatch-picker.svg`, `docs/images/stopwatch-volume.svg`, `docs/images/stopwatch-speakers.svg`

- [ ] **Step 1: Write `stopwatch-player.svg`** from `player()` and `dots()`: session name at y 92 in MUTED with the ACCENT picker arrow to its right, title at y 158 in WHITE, artist at y 198 in MUTED, previous at x 100, next at x 366, ACCENT play circle r 60 at (233, 300) showing the pause bars, three dots at y 430 with the first white.
- [ ] **Step 2: Write `stopwatch-picker.svg`** from `picker()`: "Sessions" at y 92, two pills of height 84 at y 130 and 230 (first MEMBER with ACCENT subtitle, second PANEL with MUTED subtitle), half-width `min(chordHalfWidth(y), chordHalfWidth(y + 84))`, no dots.
- [ ] **Step 3: Write `stopwatch-volume.svg`** from `volume()`: 270 degree PANEL ring of radius 215 and width 22 open at the bottom, ACCENT part for volume 35, session name at y 150, "35" at y 238, minus at (150, 340) and plus at (316, 340) with r 38, second dot white.
- [ ] **Step 4: Write `stopwatch-speakers.svg`** from `speakers()`: "Speakers" at y 82, four rows of height 60 at y 108, 178, 248, 318 in alphabetical order; Kitchen and Living Room MEMBER with a filled ACCENT mark, Bedroom PANEL with a hollow MUTED mark, Office PANEL with a hollow mark and the WARN line "playing Morning News"; third dot white.
- [ ] **Step 5: Check well-formedness**

Run: `nix-shell -p libxml2 --run 'xmllint --noout docs/images/*.svg'`
Expected: no output, exit code 0.

- [ ] **Step 6: Render and look**

Run: `nix-shell -p librsvg --run 'for f in docs/images/*.svg; do rsvg-convert -w 506 "$f" -o "<scratchpad>/$(basename "$f" .svg).png"; done'`
Expected: four PNGs; view each and confirm no text or shape crosses the display edge and nothing overlaps.

### Task 2: README

**Files:**
- Modify: `README.md` ("StopWatch controls" section)

- [ ] **Step 1:** After the section's first paragraph, add a one-row table of the four images (`<img src="docs/images/stopwatch-<name>.svg" width="200" alt="...">`) with the header cells Player, Session picker, Volume, Speakers, followed by the line "Mock-ups drawn from the firmware's layout, not photos of the device."
- [ ] **Step 2:** Add `docs/images/                    README mock-ups of the StopWatch screens` to the Project layout block.
- [ ] **Step 3: Check the links**

Run: `grep -o 'docs/images/[a-z-]*\.svg' README.md | sort -u | xargs ls`
Expected: all four files listed, no error.

- [ ] **Step 4: Commit** (only once the user asks for it; no attribution trailer)

```bash
git add docs/images README.md docs/superpowers
git commit -m "Show the StopWatch screens as mock-ups in the README"
```
