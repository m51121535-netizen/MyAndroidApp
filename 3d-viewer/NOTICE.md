# Third-party notices

## rw-parser (GPL-3.0)

`vendor/rw-parser.bundle.js` is a browser bundle of **rw-parser**
(https://github.com/Timic3/rw-parser) by Timic3, plus a small bridge entry
point (`build/rw-bridge-entry.mjs`, included in this repo) and the
`buffer` polyfill package (MIT) so it can run without Node.

rw-parser is licensed under the **GNU General Public License v3.0**. The full
license text is included at `vendor/LICENSE-rw-parser-GPL-3.0.txt`. Source for
the unmodified library is available at the link above.

Everything else in this repository (the DFF→three.js conversion code in
`src/rw-to-three.js`, the viewer app, and the procedural demo map) is original
code and not derived from rw-parser's source.

## three.js (MIT)

`vendor/three/` contains an unmodified copy of three.js (core build +
the OrbitControls, GLTFLoader, OBJLoader, MTLLoader and post-processing
addons we use), vendored locally so the page works without a CDN. License:
`vendor/three/LICENSE` (MIT), © three.js authors.

## Demo map ("Neon Street")

Fully original, procedurally generated in `src/neon-street.js` — no external
assets, textures, or models were used.

## Sample `.dff`

`assets/dff-samples/sample_triangle.dff.b64` (base64-encoded) is a tiny,
hand-built RenderWare file written from scratch to exercise the DFF parsing
pipeline. It contains no game assets.
