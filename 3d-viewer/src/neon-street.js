// Original, procedurally generated "Neon Street" demo scene.
// Everything here — geometry, textures, signage — is authored in code,
// not sourced from any external asset or game file.
import * as THREE from 'three';
import { Reflector } from 'three/addons/objects/Reflector.js';

function canvasTexture(draw, w = 512, h = 512) {
  const c = document.createElement('canvas');
  c.width = w; c.height = h;
  const ctx = c.getContext('2d');
  draw(ctx, w, h);
  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  return tex;
}

function windowLitTexture(cols, rows, litColor) {
  return canvasTexture((ctx, w, h) => {
    ctx.fillStyle = '#141720';
    ctx.fillRect(0, 0, w, h);
    const cw = w / cols, ch = h / rows;
    for (let y = 0; y < rows; y++) {
      for (let x = 0; x < cols; x++) {
        const lit = Math.random() < 0.38;
        ctx.fillStyle = lit ? litColor : 'rgba(10,12,18,0.9)';
        const pad = cw * 0.18;
        ctx.fillRect(x * cw + pad, y * ch + pad, cw - pad * 2, ch - pad * 2);
      }
    }
  }, 256, 512);
}

function roadTexture() {
  return canvasTexture((ctx, w, h) => {
    ctx.fillStyle = '#26262b';
    ctx.fillRect(0, 0, w, h);
    for (let i = 0; i < 4000; i++) {
      const v = 30 + Math.random() * 20;
      ctx.fillStyle = `rgba(${v},${v},${v + 2},${0.05 + Math.random() * 0.08})`;
      ctx.fillRect(Math.random() * w, Math.random() * h, 2, 2);
    }
    ctx.fillStyle = '#d8c861';
    const dashH = h * 0.06;
    for (let y = 0; y < h; y += h / 10) {
      ctx.fillRect(w / 2 - 4, y, 8, dashH);
    }
  }, 256, 1024);
}

function neonSignTexture(text, fg, bg = 'rgba(8,8,14,0.0)') {
  return canvasTexture((ctx, w, h) => {
    ctx.clearRect(0, 0, w, h);
    ctx.fillStyle = bg;
    ctx.fillRect(0, 0, w, h);
    ctx.font = 'bold 120px "Arial Black", sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.shadowColor = fg;
    ctx.shadowBlur = 40;
    ctx.fillStyle = fg;
    ctx.fillText(text, w / 2, h / 2);
    ctx.shadowBlur = 20;
    ctx.fillText(text, w / 2, h / 2);
  }, 1024, 256);
}

function makeBuilding(THREE, { width, depth, height, bodyColor, windowColor }) {
  const group = new THREE.Group();
  const bodyMat = new THREE.MeshStandardMaterial({
    color: bodyColor, roughness: 0.75, metalness: 0.15,
  });
  const body = new THREE.Mesh(new THREE.BoxGeometry(width, height, depth), bodyMat);
  body.position.y = height / 2;
  body.castShadow = true;
  body.receiveShadow = true;
  group.add(body);

  const winTex = windowLitTexture(4, Math.max(4, Math.round(height / 2.2)), windowColor);
  winTex.wrapS = winTex.wrapT = THREE.RepeatWrapping;
  const winMat = new THREE.MeshStandardMaterial({
    map: winTex, emissiveMap: winTex, emissive: new THREE.Color(windowColor),
    emissiveIntensity: 1.1, roughness: 0.5, metalness: 0.2,
  });
  const faceGeo = new THREE.PlaneGeometry(width * 0.94, height * 0.94);
  const front = new THREE.Mesh(faceGeo, winMat);
  front.position.set(0, height / 2, depth / 2 + 0.02);
  group.add(front);
  const back = front.clone();
  back.position.z = -depth / 2 - 0.02;
  back.rotation.y = Math.PI;
  group.add(back);

  return group;
}

function makeNeonSign(THREE, { text, color, width = 6, height = 1.6 }) {
  const tex = neonSignTexture(text, color);
  const mat = new THREE.MeshBasicMaterial({
    map: tex, transparent: true, toneMapped: false,
  });
  const mesh = new THREE.Mesh(new THREE.PlaneGeometry(width, height), mat);
  const light = new THREE.PointLight(new THREE.Color(color), 2.2, 9, 2);
  light.position.set(0, 0, 0.6);
  mesh.add(light);
  return mesh;
}

function makeLamp(THREE) {
  const group = new THREE.Group();
  const poleMat = new THREE.MeshStandardMaterial({ color: 0x1b1d22, roughness: 0.4, metalness: 0.8 });
  const pole = new THREE.Mesh(new THREE.CylinderGeometry(0.06, 0.08, 4.2, 10), poleMat);
  pole.position.y = 2.1;
  pole.castShadow = true;
  group.add(pole);
  const arm = new THREE.Mesh(new THREE.CylinderGeometry(0.05, 0.05, 0.9, 8), poleMat);
  arm.rotation.z = Math.PI / 2.4;
  arm.position.set(0.35, 4.1, 0);
  group.add(arm);
  const bulbMat = new THREE.MeshStandardMaterial({
    color: 0xfff2cf, emissive: 0xffe9a8, emissiveIntensity: 2.2, roughness: 0.3,
  });
  const bulb = new THREE.Mesh(new THREE.SphereGeometry(0.16, 12, 12), bulbMat);
  bulb.position.set(0.72, 3.95, 0);
  group.add(bulb);
  const light = new THREE.PointLight(0xffdfa0, 6, 11, 2);
  light.position.copy(bulb.position);
  light.castShadow = false;
  group.add(light);
  return group;
}

/**
 * Builds the original "Neon Street" demo environment.
 * Returns a THREE.Group ready to add to a scene, plus suggested
 * scene-level settings (fog, background) the caller can apply.
 */
export function buildNeonStreetScene(THREE) {
  const root = new THREE.Group();
  root.name = 'Neon Street (demo map)';

  // Road — a real mirror-like Reflector for wet-asphalt reflections of the
  // neon signs/buildings, with a semi-transparent texture layered on top
  // for grime + lane markings (reflection shows through where it's clear).
  const roadGeo = new THREE.PlaneGeometry(10, 120);
  const road = new Reflector(roadGeo, {
    textureWidth: 1024,
    textureHeight: 1024,
    color: 0x303038,
    clipBias: 0.003,
  });
  road.material.transparent = false;
  road.rotation.x = -Math.PI / 2;
  root.add(road);

  const roadOverlayTex = roadTexture();
  roadOverlayTex.wrapS = THREE.ClampToEdgeWrapping;
  roadOverlayTex.wrapT = THREE.RepeatWrapping;
  roadOverlayTex.repeat.set(1, 10);
  const roadOverlayMat = new THREE.MeshStandardMaterial({
    map: roadOverlayTex,
    transparent: true,
    opacity: 0.55,
    roughness: 0.7,
    metalness: 0.1,
    depthWrite: false,
  });
  const roadOverlay = new THREE.Mesh(roadGeo, roadOverlayMat);
  roadOverlay.rotation.x = -Math.PI / 2;
  roadOverlay.position.y = 0.01;
  roadOverlay.receiveShadow = true;
  root.add(roadOverlay);

  // Sidewalks
  const sideMat = new THREE.MeshStandardMaterial({ color: 0x3a3a3f, roughness: 0.9 });
  for (const side of [-1, 1]) {
    const walk = new THREE.Mesh(new THREE.BoxGeometry(3.4, 0.2, 120), sideMat);
    walk.position.set(side * 6.7, 0.1, 0);
    walk.receiveShadow = true;
    root.add(walk);
  }

  const neonPalette = ['#ff2bd6', '#28e6ff', '#9b5cff', '#ff6a2b', '#39ff8e'];
  const signTexts = ['RAMEN', 'OPEN 24H', 'ARCADE', 'HOTEL', 'TAXI', 'NOODLES', 'CLUB'];
  let signIdx = 0;

  // Buildings + neon signs, both sides of the street
  for (const side of [-1, 1]) {
    for (let i = 0; i < 7; i++) {
      const z = -55 + i * 16 + (Math.random() - 0.5) * 3;
      const height = 6 + Math.random() * 14;
      const width = 7 + Math.random() * 3;
      const depth = 8 + Math.random() * 4;
      const neonColor = neonPalette[(i + (side > 0 ? 3 : 0)) % neonPalette.length];
      const bldg = makeBuilding(THREE, {
        width, depth, height,
        bodyColor: new THREE.Color().setHSL(0.6 + Math.random() * 0.05, 0.08, 0.14 + Math.random() * 0.05),
        windowColor: neonColor,
      });
      bldg.position.set(side * (8.4 + width / 2), 0, z);
      root.add(bldg);

      const sign = makeNeonSign(THREE, { text: signTexts[signIdx % signTexts.length], color: neonColor });
      signIdx++;
      sign.rotation.y = side > 0 ? -Math.PI / 2 : Math.PI / 2;
      sign.position.set(side * (8.4 + 0.15), 3.2 + Math.random() * 2, z + 2);
      root.add(sign);
    }
  }

  // Lamp posts down both sidewalks
  for (const side of [-1, 1]) {
    for (let i = 0; i < 8; i++) {
      const lamp = makeLamp(THREE);
      lamp.position.set(side * 5.6, 0, -50 + i * 15);
      lamp.rotation.y = side > 0 ? Math.PI : 0;
      root.add(lamp);
    }
  }

  // Simple parked "cars" (stylised boxes) for street detail
  const carColors = [0xd43b3b, 0x3b6bd4, 0xd4c23b, 0x8a3bd4];
  for (let i = 0; i < 10; i++) {
    const side = i % 2 === 0 ? -1 : 1;
    const carMat = new THREE.MeshStandardMaterial({
      color: carColors[i % carColors.length], roughness: 0.22, metalness: 0.75,
    });
    const car = new THREE.Mesh(new THREE.BoxGeometry(1.7, 0.9, 3.6), carMat);
    car.position.set(side * 4.2, 0.55, -48 + i * 11 + (Math.random() - 0.5) * 3);
    car.castShadow = true;
    root.add(car);
  }

  const suggestedFog = new THREE.FogExp2(0x05060a, 0.018);
  const suggestedBackground = new THREE.Color(0x05060a);

  return { group: root, fog: suggestedFog, background: suggestedBackground };
}
