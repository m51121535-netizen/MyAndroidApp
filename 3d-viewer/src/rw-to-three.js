// Converts parsed RenderWare DFF (+ optional TXD) data — produced by the
// bundled rw-parser (GPL-3.0, https://github.com/Timic3/rw-parser) — into
// a THREE.Group of meshes. This file is original code; it only consumes
// the plain-object structures rw-parser returns.
import * as THREE from 'three';

const WRAP_MODES = {
  1: 'RepeatWrapping',
  2: 'MirroredRepeatWrapping',
  3: 'ClampToEdgeWrapping',
};

function buildTextureFromNative(THREE, native) {
  if (!native || !native.mipmaps || !native.mipmaps[0]) return null;
  const data = Uint8Array.from(native.mipmaps[0]);
  const tex = new THREE.DataTexture(data, native.width, native.height, THREE.RGBAFormat);
  tex.flipY = true;
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.wrapS = THREE[WRAP_MODES[native.uAddressing]] || THREE.RepeatWrapping;
  tex.wrapT = THREE[WRAP_MODES[native.vAddressing]] || THREE.RepeatWrapping;
  tex.generateMipmaps = true;
  tex.minFilter = THREE.LinearMipmapLinearFilter;
  tex.magFilter = THREE.LinearFilter;
  tex.anisotropy = 8;
  tex.needsUpdate = true;
  return tex;
}

/** Builds a case-insensitive texture-name -> THREE.Texture lookup from one or more parsed TXDs. */
export function buildTextureLibrary(THREE, parsedTxds) {
  const lib = new Map();
  for (const txd of [].concat(parsedTxds).filter(Boolean)) {
    const natives = txd?.textureDictionary?.textureNatives || [];
    for (const native of natives) {
      const tex = buildTextureFromNative(THREE, native);
      if (tex) lib.set(native.textureName.trim().toLowerCase(), tex);
    }
  }
  return lib;
}

function buildMaterial(THREE, rwMaterial, textureLibrary, fallbackName) {
  const { color } = rwMaterial;
  const base = new THREE.Color(color.r / 255, color.g / 255, color.b / 255);
  const opacity = (color.a ?? 255) / 255;

  let map = null;
  if (rwMaterial.isTextured && rwMaterial.texture) {
    map = textureLibrary.get(rwMaterial.texture.textureName.trim().toLowerCase()) || null;
  }

  const mat = new THREE.MeshStandardMaterial({
    name: rwMaterial.texture?.textureName || fallbackName,
    color: map ? 0xffffff : base,
    map,
    roughness: 0.75,
    metalness: 0.05,
    transparent: opacity < 0.999,
    opacity,
    side: THREE.DoubleSide,
  });
  if (map) mat.map.colorSpace = THREE.SRGBColorSpace;
  return mat;
}

function frameLocalMatrix(THREE, frame) {
  const { rotationMatrix: r, coordinatesOffset: o } = frame;
  // RW stores row vectors (right/up/at); build a column-major THREE.Matrix4.
  return new THREE.Matrix4().set(
    r.right.x, r.up.x, r.at.x, o.x,
    r.right.y, r.up.y, r.at.y, o.y,
    r.right.z, r.up.z, r.at.z, o.z,
    0, 0, 0, 1,
  );
}

function computeWorldMatrices(THREE, frameList) {
  const frames = frameList?.frames || [];
  const world = new Array(frames.length);
  const resolve = (i, guard = new Set()) => {
    if (world[i]) return world[i];
    if (guard.has(i)) return new THREE.Matrix4(); // cyclic parent chain guard
    guard.add(i);
    const f = frames[i];
    const local = frameLocalMatrix(THREE, f);
    if (f.parentFrame >= 0 && f.parentFrame < frames.length) {
      const parentWorld = resolve(f.parentFrame, guard);
      world[i] = new THREE.Matrix4().multiplyMatrices(parentWorld, local);
    } else {
      world[i] = local;
    }
    return world[i];
  };
  for (let i = 0; i < frames.length; i++) resolve(i);
  return world;
}

function buildGeometryMesh(THREE, geometry, textureLibrary) {
  const vertCount = geometry.vertexInformation.length;
  const positions = new Float32Array(vertCount * 3);
  geometry.vertexInformation.forEach((v, i) => {
    positions[i * 3] = v.x; positions[i * 3 + 1] = v.y; positions[i * 3 + 2] = v.z;
  });

  const bufferGeo = new THREE.BufferGeometry();
  bufferGeo.setAttribute('position', new THREE.BufferAttribute(positions, 3));

  if (geometry.hasNormals && geometry.normalInformation.length === vertCount) {
    const normals = new Float32Array(vertCount * 3);
    geometry.normalInformation.forEach((n, i) => {
      normals[i * 3] = n.x; normals[i * 3 + 1] = n.y; normals[i * 3 + 2] = n.z;
    });
    bufferGeo.setAttribute('normal', new THREE.BufferAttribute(normals, 3));
  }

  const uvChannel = geometry.textureMappingInformation?.[0];
  if (uvChannel && uvChannel.length === vertCount) {
    const uvs = new Float32Array(vertCount * 2);
    uvChannel.forEach((uv, i) => {
      uvs[i * 2] = uv.u; uvs[i * 2 + 1] = 1 - uv.v; // RW UVs are top-left origin
    });
    bufferGeo.setAttribute('uv', new THREE.BufferAttribute(uvs, 2));
  }

  if (geometry.vertexColorInformation?.length === vertCount) {
    const colors = new Float32Array(vertCount * 3);
    geometry.vertexColorInformation.forEach((c, i) => {
      colors[i * 3] = c.r / 255; colors[i * 3 + 1] = c.g / 255; colors[i * 3 + 2] = c.b / 255;
    });
    bufferGeo.setAttribute('color', new THREE.BufferAttribute(colors, 3));
  }

  // Group triangles by materialId so each becomes a BufferGeometry group.
  const byMaterial = new Map();
  geometry.triangleInformation.forEach((tri) => {
    const list = byMaterial.get(tri.materialId) || [];
    list.push(tri.vector.x, tri.vector.y, tri.vector.z);
    byMaterial.set(tri.materialId, list);
  });
  const materialIds = [...byMaterial.keys()].sort((a, b) => a - b);
  const indices = [];
  const groups = [];
  for (const matId of materialIds) {
    const tris = byMaterial.get(matId);
    groups.push({ start: indices.length, count: tris.length, materialIndex: matId });
    indices.push(...tris);
  }
  bufferGeo.setIndex(indices);
  groups.forEach((g) => bufferGeo.addGroup(g.start, g.count, g.materialIndex));

  if (!geometry.hasNormals) bufferGeo.computeVertexNormals();
  bufferGeo.computeBoundingSphere();

  const materials = geometry.materialList.materialData.map((m, i) =>
    buildMaterial(THREE, m, textureLibrary, `material_${i}`));
  const useVertexColors = geometry.vertexColorInformation?.length === vertCount;
  if (useVertexColors) materials.forEach((m) => { m.vertexColors = true; });

  const mesh = new THREE.Mesh(bufferGeo, materials.length === 1 ? materials[0] : materials);
  mesh.castShadow = true;
  mesh.receiveShadow = true;
  return mesh;
}

/**
 * Converts a parsed RwDff (from rw-parser's DffParser) into a THREE.Group.
 * `parsedTxds` may be a single parsed RwTxd, an array of them, or omitted.
 */
export function dffToThreeGroup(THREE, parsedDff, parsedTxds, label = 'DFF model') {
  const textureLibrary = buildTextureLibrary(THREE, parsedTxds);
  const root = new THREE.Group();
  root.name = label;

  parsedDff.clumps.forEach((clump, clumpIndex) => {
    const clumpGroup = new THREE.Group();
    clumpGroup.name = `clump_${clumpIndex}`;
    const worldMatrices = computeWorldMatrices(THREE, clump.frameList);
    const geometries = clump.geometryList?.geometries || [];

    (clump.atomics || []).forEach((atomic, atomicIndex) => {
      const geometry = geometries[atomic.geometryIndex];
      if (!geometry) return;
      const mesh = buildGeometryMesh(THREE, geometry, textureLibrary);
      mesh.name = (clump.dummies && clump.dummies[atomicIndex]) || `part_${atomicIndex}`;
      const worldMatrix = worldMatrices[atomic.frameIndex] || new THREE.Matrix4();
      worldMatrix.decompose(mesh.position, mesh.quaternion, mesh.scale);
      clumpGroup.add(mesh);
    });

    root.add(clumpGroup);
  });

  // RenderWare/GTA use a Z-up world; three.js is Y-up.
  root.rotation.x = -Math.PI / 2;
  return root;
}
