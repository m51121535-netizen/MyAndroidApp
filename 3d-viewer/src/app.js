import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import { OBJLoader } from 'three/addons/loaders/OBJLoader.js';
import { MTLLoader } from 'three/addons/loaders/MTLLoader.js';
import { EffectComposer } from 'three/addons/postprocessing/EffectComposer.js';
import { RenderPass } from 'three/addons/postprocessing/RenderPass.js';
import { UnrealBloomPass } from 'three/addons/postprocessing/UnrealBloomPass.js';
import { OutputPass } from 'three/addons/postprocessing/OutputPass.js';

import { buildNeonStreetScene } from './neon-street.js';
import { dffToThreeGroup } from './rw-to-three.js';

const canvas = document.getElementById('canvas');
const statusEl = document.getElementById('status');
const hudName = document.getElementById('hud-name');
const hudStats = document.getElementById('hud-stats');
const partTreeEl = document.getElementById('part-tree');

function setStatus(message, isError = false) {
  statusEl.textContent = message;
  statusEl.classList.toggle('error', isError);
  if (message) console[isError ? 'error' : 'log']('[viewer]', message);
}

// ---------- Renderer / scene / camera ----------
const renderer = new THREE.WebGLRenderer({ canvas, antialias: true, preserveDrawingBuffer: true });
renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
renderer.shadowMap.enabled = true;
renderer.shadowMap.type = THREE.PCFShadowMap;
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 1.05;
renderer.outputColorSpace = THREE.SRGBColorSpace;

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x101217);

// A soft procedural night-sky environment map, used only so PBR materials
// (car paint, building glass, the wet road) pick up believable specular
// reflections — it is not shown as the background.
function buildNightEnvironment() {
  const c = document.createElement('canvas');
  c.width = 256; c.height = 128;
  const ctx = c.getContext('2d');
  const grad = ctx.createLinearGradient(0, 0, 0, c.height);
  grad.addColorStop(0, '#05060c');
  grad.addColorStop(0.55, '#0c1020');
  grad.addColorStop(0.78, '#241226');
  grad.addColorStop(1, '#3a1830');
  ctx.fillStyle = grad;
  ctx.fillRect(0, 0, c.width, c.height);
  ctx.globalAlpha = 0.8;
  for (let i = 0; i < 200; i++) {
    ctx.fillStyle = Math.random() < 0.5 ? '#9fd8ff' : '#ffd8f0';
    ctx.fillRect(Math.random() * c.width, Math.random() * c.height * 0.5, 1, 1);
  }
  const tex = new THREE.CanvasTexture(c);
  tex.mapping = THREE.EquirectangularReflectionMapping;
  tex.colorSpace = THREE.SRGBColorSpace;
  const pmrem = new THREE.PMREMGenerator(renderer);
  const envMap = pmrem.fromEquirectangular(tex).texture;
  tex.dispose();
  pmrem.dispose();
  return envMap;
}
scene.environment = buildNightEnvironment();
scene.environmentIntensity = 0.6;

const camera = new THREE.PerspectiveCamera(55, 1, 0.05, 1000);
camera.position.set(0, 4.2, 22);

const controls = new OrbitControls(camera, renderer.domElement);
controls.enableDamping = true;
controls.dampingFactor = 0.08;
controls.target.set(0, 2.2, -6);
controls.maxPolarAngle = Math.PI * 0.49;
controls.minDistance = 0.5;
controls.maxDistance = 300;

// Lighting: soft hemisphere fill + a directional "moon" key light.
scene.add(new THREE.HemisphereLight(0x4a5570, 0x0a0b10, 0.55));
const keyLight = new THREE.DirectionalLight(0x9fb4ff, 0.9);
keyLight.position.set(-20, 30, 10);
keyLight.castShadow = true;
keyLight.shadow.mapSize.set(2048, 2048);
keyLight.shadow.camera.left = -40;
keyLight.shadow.camera.right = 40;
keyLight.shadow.camera.top = 40;
keyLight.shadow.camera.bottom = -40;
keyLight.shadow.camera.far = 150;
scene.add(keyLight);
scene.add(new THREE.AmbientLight(0x404050, 0.3));

const grid = new THREE.GridHelper(200, 80, 0x2a3a4a, 0x1c2430);
scene.add(grid);

// ---------- Post-processing (bloom for neon signage) ----------
const composer = new EffectComposer(renderer);
composer.addPass(new RenderPass(scene, camera));
const bloomPass = new UnrealBloomPass(new THREE.Vector2(1, 1), 0.85, 0.4, 0.15);
composer.addPass(bloomPass);
composer.addPass(new OutputPass());

function resize() {
  const w = canvas.clientWidth || window.innerWidth;
  const h = canvas.clientHeight || window.innerHeight;
  renderer.setSize(w, h, false);
  composer.setSize(w, h);
  camera.aspect = w / h;
  camera.updateProjectionMatrix();
}
window.addEventListener('resize', resize);

// ---------- Model management ----------
let currentModel = null;
let currentFog = null;
let currentBackground = scene.background;

function clearModel() {
  if (currentModel) {
    scene.remove(currentModel);
    currentModel.traverse((obj) => {
      if (obj.geometry) obj.geometry.dispose();
      if (obj.material) {
        const materials = Array.isArray(obj.material) ? obj.material : [obj.material];
        materials.forEach((m) => {
          if (m.map) m.map.dispose();
          m.dispose();
        });
      }
    });
    currentModel = null;
  }
  scene.fog = null;
  scene.background = currentBackground;
}

function frameModelToView() {
  if (!currentModel) return;
  const box = new THREE.Box3().setFromObject(currentModel);
  if (box.isEmpty()) return;
  const size = box.getSize(new THREE.Vector3());
  const center = box.getCenter(new THREE.Vector3());
  const maxDim = Math.max(size.x, size.y, size.z) || 1;
  const dist = maxDim * 1.6 / Math.tan((camera.fov * Math.PI) / 360);
  camera.position.set(center.x + dist * 0.4, center.y + dist * 0.35, center.z + dist * 0.6);
  controls.target.copy(center);
  controls.update();
}

function buildPartTree(root) {
  partTreeEl.innerHTML = '';
  let triangles = 0;
  root.traverse((obj) => {
    if (!obj.isMesh) return;
    triangles += (obj.geometry.index ? obj.geometry.index.count : obj.geometry.attributes.position.count) / 3;
    const row = document.createElement('label');
    row.className = 'part-row';
    const cb = document.createElement('input');
    cb.type = 'checkbox';
    cb.checked = obj.visible;
    cb.addEventListener('change', () => { obj.visible = cb.checked; });
    const span = document.createElement('span');
    span.textContent = obj.name || '(unnamed part)';
    row.appendChild(cb);
    row.appendChild(span);
    partTreeEl.appendChild(row);
  });
  hudStats.textContent = `${Math.round(triangles).toLocaleString()} triangles`;
}

function setModel(group, name, { fog, background, autoFrame = true, cameraPose } = {}) {
  clearModel();
  currentModel = group;
  scene.add(group);
  if (fog) scene.fog = fog;
  if (background) scene.background = background;
  hudName.textContent = name;
  buildPartTree(group);
  if (cameraPose) {
    camera.position.copy(cameraPose.position);
    controls.target.copy(cameraPose.target);
    controls.update();
  } else if (autoFrame) {
    frameModelToView();
  }
  applyWireframe(document.getElementById('toggle-wireframe').checked);
}

function applyWireframe(enabled) {
  if (!currentModel) return;
  currentModel.traverse((obj) => {
    if (!obj.isMesh) return;
    const mats = Array.isArray(obj.material) ? obj.material : [obj.material];
    mats.forEach((m) => { if ('wireframe' in m) m.wireframe = enabled; });
  });
}

// ---------- Demo scene / sample DFF ----------
const STREET_CAMERA_POSE = {
  position: new THREE.Vector3(2.5, 2.6, 24),
  target: new THREE.Vector3(0, 2.4, -6),
};

function loadDemoMap() {
  const { group, fog, background } = buildNeonStreetScene(THREE);
  setModel(group, 'Neon Street (demo map)', {
    fog, background, autoFrame: false, cameraPose: STREET_CAMERA_POSE,
  });
}

document.getElementById('btn-demo-map').addEventListener('click', () => {
  try {
    loadDemoMap();
    setStatus('Loaded the built-in neon street demo map.');
  } catch (err) {
    setStatus(`Failed to build demo map: ${err.message}`, true);
  }
});

document.getElementById('btn-demo-dff').addEventListener('click', async () => {
  try {
    // Stored as base64 text (rather than a raw .dff) so it survives plain-text
    // file tooling untouched; decode it back to bytes here.
    const res = await fetch('assets/dff-samples/sample_triangle.dff.b64');
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const b64 = (await res.text()).trim();
    const binary = atob(b64);
    const bytes = Uint8Array.from(binary, (c) => c.charCodeAt(0));
    const buf = window.Buffer.from(bytes);
    const parsed = new window.RWParser.DffParser(buf).parse();
    const group = dffToThreeGroup(THREE, parsed, null, 'sample_triangle.dff');
    setModel(group, 'sample_triangle.dff (format test model)');
    setStatus('Parsed and rendered the bundled sample .dff.');
  } catch (err) {
    setStatus(`Failed to load sample .dff: ${err.message}`, true);
  }
});

// ---------- File loaders ----------
function readArrayBuffer(file) {
  return new Promise((resolve, reject) => {
    const reader = new FileReader();
    reader.onload = () => resolve(reader.result);
    reader.onerror = () => reject(reader.error);
    reader.readAsArrayBuffer(file);
  });
}
function readText(file) {
  return new Promise((resolve, reject) => {
    const reader = new FileReader();
    reader.onload = () => resolve(reader.result);
    reader.onerror = () => reject(reader.error);
    reader.readAsText(file);
  });
}

document.getElementById('file-dff').addEventListener('change', async (e) => {
  const dffFile = e.target.files[0];
  if (!dffFile) return;
  try {
    const dffBuf = window.Buffer.from(await readArrayBuffer(dffFile));
    const parsedDff = new window.RWParser.DffParser(dffBuf).parse();

    const txdFiles = [...document.getElementById('file-txd').files];
    const parsedTxds = [];
    for (const txdFile of txdFiles) {
      const txdBuf = window.Buffer.from(await readArrayBuffer(txdFile));
      parsedTxds.push(new window.RWParser.TxdParser(txdBuf).parse());
    }

    const group = dffToThreeGroup(THREE, parsedDff, parsedTxds, dffFile.name);
    setModel(group, dffFile.name);
    setStatus(`Loaded ${dffFile.name}${parsedTxds.length ? ` with ${parsedTxds.length} texture dictionary(ies)` : ' (no textures provided)'}.`);
  } catch (err) {
    setStatus(`Failed to parse .dff: ${err.message}`, true);
  }
});

document.getElementById('file-obj').addEventListener('change', async (e) => {
  const objFile = e.target.files[0];
  if (!objFile) return;
  try {
    const objText = await readText(objFile);
    const mtlFile = document.getElementById('file-mtl').files[0];
    const loader = new OBJLoader();
    if (mtlFile) {
      const mtlText = await readText(mtlFile);
      const materials = new MTLLoader().parse(mtlText, '');
      materials.preload();
      loader.setMaterials(materials);
    }
    const obj = loader.parse(objText);
    obj.traverse((o) => { if (o.isMesh) { o.castShadow = true; o.receiveShadow = true; } });
    setModel(obj, objFile.name);
    setStatus(`Loaded ${objFile.name}.`);
  } catch (err) {
    setStatus(`Failed to parse .obj: ${err.message}`, true);
  }
});

document.getElementById('file-glb').addEventListener('change', async (e) => {
  const file = e.target.files[0];
  if (!file) return;
  try {
    const arrayBuffer = await readArrayBuffer(file);
    const loader = new GLTFLoader();
    const gltf = await new Promise((resolve, reject) => {
      loader.parse(arrayBuffer, '', resolve, reject);
    });
    gltf.scene.traverse((o) => { if (o.isMesh) { o.castShadow = true; o.receiveShadow = true; } });
    setModel(gltf.scene, file.name);
    setStatus(`Loaded ${file.name}.`);
  } catch (err) {
    setStatus(`Failed to parse .glb/.gltf: ${err.message}`, true);
  }
});

// ---------- View toggles ----------
document.getElementById('toggle-wireframe').addEventListener('change', (e) => applyWireframe(e.target.checked));
document.getElementById('toggle-grid').addEventListener('change', (e) => { grid.visible = e.target.checked; });
document.getElementById('toggle-bloom').addEventListener('change', (e) => {
  bloomPass.enabled = e.target.checked;
});
document.getElementById('btn-frame').addEventListener('click', frameModelToView);

// ---------- High-quality render export ----------
document.getElementById('btn-render').addEventListener('click', () => {
  const scale = 4;
  const prevW = canvas.clientWidth, prevH = canvas.clientHeight;
  const targetW = prevW * scale, targetH = prevH * scale;
  try {
    renderer.setPixelRatio(1);
    renderer.setSize(targetW, targetH, false);
    composer.setSize(targetW, targetH);
    camera.aspect = targetW / targetH;
    camera.updateProjectionMatrix();
    composer.render();

    canvas.toBlob((blob) => {
      const url = URL.createObjectURL(blob);
      const a = document.createElement('a');
      a.href = url;
      a.download = 'render.png';
      a.click();
      URL.revokeObjectURL(url);
    }, 'image/png');
    setStatus(`Exported a ${targetW}×${targetH} render.`);
  } finally {
    renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
    resize();
  }
});

// ---------- Boot ----------
resize();
loadDemoMap();

let lastT = performance.now();
function animate(t) {
  const dt = Math.min((t - lastT) / 1000, 0.05);
  lastT = t;
  controls.update();
  composer.render();
  requestAnimationFrame(animate);
}
requestAnimationFrame(animate);

window.__viewerReady = true; // used by the headless smoke test
