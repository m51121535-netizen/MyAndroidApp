# 3D Model &amp; Map Viewer

A browser-based 3D viewer/renderer built with [three.js](https://threejs.org/). Open `index.html`
on any web server (or GitHub Pages) — no build step, no backend required.

## Features

- **Loads multiple model formats**
  - `.dff` (+ optional `.txd` for textures) — GTA San Andreas RenderWare models, parsed with
    the bundled [rw-parser](https://github.com/Timic3/rw-parser) library.
  - `.obj` (+ optional `.mtl`)
  - `.glb` / `.gltf`
- **Built-in "Neon Street" demo map** — an original, procedurally generated night-time street
  scene (buildings, glowing neon signs, streetlights, parked cars, fog) used to show off the
  renderer without depending on any external/copyrighted assets.
- **A tiny bundled `.dff` test model** (`assets/dff-samples/sample_triangle.dff.b64`, stored as
  base64 text) — an original, hand-built single-triangle file used to prove out DFF support
  end-to-end.
- Zmodeler-style dark UI: part/frame list with per-part visibility toggles, wireframe toggle,
  ground grid toggle, touch rotate/zoom (drag to orbit, pinch to zoom, two-finger pan).
- PBR materials, soft shadows, ACES tone mapping, and a bloom pass for neon glow.
- **High-quality render export** — renders the current view at 4× resolution and downloads it
  as a PNG.

## Using it

1. Open `index.html` in a browser (serve it over `http://`/`https://`, not `file://`, since
   loading the module scripts requires a real origin).
2. Click **Load Neon Street (demo map)** to see the built-in scene, or **Load sample .dff** to
   confirm DFF parsing works.
3. Use the file pickers to load your own `.dff`+`.txd`, `.obj`(+`.mtl`), or `.glb`/`.gltf` files.
4. Toggle wireframe / grid / bloom from the **View** section, or click **Frame model** to
   re-center the camera on the loaded model.
5. Click **Export high-quality render (4×)** to download a high-resolution PNG of the current view.

## Project layout

```
index.html              entry point
style.css               UI styling
src/app.js              scene setup, UI wiring, file loaders, render export
src/rw-to-three.js      converts parsed DFF/TXD data into a THREE.Group
src/neon-street.js      the original procedural "Neon Street" demo map
vendor/three/           vendored three.js (core + the addons we use) — no CDN dependency
vendor/rw-parser.bundle.js   bundled rw-parser + Buffer polyfill (see NOTICE.md)
assets/dff-samples/     the tiny original test .dff
```

## On the bundled demo map

Everything in the Neon Street scene is generated in code (`src/neon-street.js`) — geometry,
window/sign textures, materials — rather than pulled from a mod site or the real game. This
sandbox's network access only allows package registries (npm/pip) and GitHub, so assets from
sites like Sketchfab/OpenGameArt/CGTrader/Quaternius etc. couldn't be downloaded automatically.
If you have your own licensed high-detail map (e.g. a `.glb` export of a scene you own the rights
to), just load it through the **.glb / .gltf** file picker — it'll render through the same
PBR/bloom pipeline.

**No GTA San Andreas game files are included in this project.** The `.dff`/`.txd` loader only
provides *format support* — point it at your own legally-obtained files to view them.

## Licensing / credits

See [NOTICE.md](NOTICE.md) for third-party licenses (rw-parser is GPL-3.0; three.js is MIT).
