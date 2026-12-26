# Council 6: dashboard and new renderer (26 Dec 2026)

Seven members, three rounds, all agreed.

## Owner decisions
- OpenGL 4.6 core (compute shaders may be wanted later). No Vulkan, no swappable backend.
- The renderer is its own repository, salvaged from `bptigg/new_opengl_stuff`.
- Map first. Level of detail, search for any agent, click to inspect.
- Plots must be versatile.
- News feed for governance events only; each shows as a vertical line on plots with time on the x axis.
  Plots comparing two quantities show no lines. No general news ticker.

## Renderer repository
- Salvage window, input, events, camera, shaders, buffers, textures, framebuffer.
- Rewrite the build (CMake), the app loop and layers, and shape drawing (instanced; the old circle batch overflows).
- Current Dear ImGui (docking) with its official backends, ImPlot, a font that may be redistributed. No demo code.
- No simulation knowledge; OpenGL types stay out of public headers.
- CovidSim fetches a pinned commit (FetchContent, local path override). Only the dashboard target needs it,
  so tests and batch runs build without graphics.

## Plots
- Every recorded series is registered once (name, unit, scope); a new measure needs no new plot code.
- Any series against time or against another; overlay series and runs; filter or split by group; zoom, hover, CSV export.
- Time plots share one x range. Incomplete days are greyed, and each R states its definition.
- Governance lines follow from the axis type. Stack same-time events; in run comparisons colour by run.
  A line marks timing, not proof of effect.

## Map
- Far: density cells, with small infected counts still visible. Middle: one dot per person, counts on buildings.
  Near: shape and colour by state, people spread inside buildings, labels and outlines.
- The selected or searched agent is drawn at every level.
- Picking and search use a CPU spatial grid, not a GPU pick buffer.
- In the government-knowledge view, inspecting an agent is labelled as showing the truth.

## Data
- Snapshots are copies with stable agent ids: light arrays for everyone, full detail for the selected agent
  (also while paused).
- Governance events are timestamped records made by the model (none exist yet), saved with the run.
- Who-infected-whom is recorded only when asked, uses its own random stream and is shown as an estimate.
- Each launched or side-by-side run is its own process.
- A same-seed test proves that watching changes nothing: all output files identical; it gates CI.

## Build order
1. Renderer repository: ImGui window and 100,000 dots on Linux and Windows.
2. Alongside 1: snapshots, governance event records, the same-seed test. Check stable ids, names and indoor positions.
3. Map with zoom detail, click, search, and a basic launcher.
4. Plots with governance lines.
5. Infector records and honest R (fix calibrate's R0 before the single refit).
6. Other panels, follow-a-person, hotspots, truth versus government knowledge.
7. Side-by-side and many-seed runs.
8. Port the scenario editor (deferred, see below).

## Editor: later, but hooks now (owner, 26 Dec)
The editor is worked on much later. Until then every feature keeps its hooks ready:
- Anything the editor would place or change (buildings, roads, doors, zones, settings) has a public function to add,
  remove, list and edit it, which validates and gives a reason on failure, and round-trips through the scenario file.
  Text commands use the same functions.
- The renderer is usable by the editor: camera, screen-to-world picking, shape drawing and ImGui, with nothing
  dashboard-specific in it.

## Unverified
Whether the CI machines' software drivers offer OpenGL 4.6 (and WSL). Step 1 must prove it first; try a newer pinned
Mesa if not. If it stops at 4.5, keep 4.6 for users and ask the owner how CI should check it. macOS stops at 4.1.
