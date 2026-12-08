/**
 * Conduit gunkit bench — Three.js viewer.
 * Loads TRELLIS GLBs when present; falls back to colored proxy boxes for stubs.
 * Serve via: python gunkit_bench.py serve  (must be HTTP from Starfield root).
 */
import * as THREE from "three";
import { OrbitControls } from "three/addons/controls/OrbitControls.js";
import { GLTFLoader } from "three/addons/loaders/GLTFLoader.js";

const KIT = JSON.parse(document.getElementById("kit-data").textContent);
if (!KIT.pieces) {
  document.body.textContent = "Run: python gunkit_bench.py serve";
  throw new Error("missing kit");
}

const ROOT_URL = new URL("../../", window.location.href);
const canvas = document.getElementById("view");
const hud = document.getElementById("hud");
const loader = new GLTFLoader();

const seated = {};
let payload = "bolt";
let materialMatch = true;
let boneSeats = true;
let showCpa = false;
let preferMesh = true;
/**
 * When the spine job baked a full loom (not a chassis-only piece):
 *   true  → hero gun alone, no floating boxes
 *   false → assemble piece GLBs on bone seats; spine slot uses a proxy chassis
 * Auto: once grip has a real GLB, prefer assembly so the grip seat is visible.
 */
const gripHasGlb = !!KIT.pieces.find((p) => p.slot === "grip" && p.glb);
// Prefer piece assembly when grip art exists; rebuildScene may flip to
// full-gun preview only if the spine GLB still reads as a whole loom.
let fullGunPreview = !gripHasGlb;
/** True when the URL/hash explicitly set preview=0|1 (or lock=1). */
let previewUserLocked = false;
let spineIsFullGun = false;

KIT.pieces.forEach((p) => {
  seated[p.slot] = p.variants[0].id;
});

const glbCache = new Map(); // url -> Promise<THREE.Object3D>
const slotGroups = new Map(); // slot -> THREE.Group
let cpaGroup = null;

const renderer = new THREE.WebGLRenderer({ canvas, antialias: true, alpha: false });
renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2));
renderer.setClearColor(0x121216, 1);

const scene = new THREE.Scene();
const camera = new THREE.PerspectiveCamera(40, 1, 0.01, 50);
// Gun space: +Y forward, −Z down (grid is the XY floor). Orbit "up" must be
// +Z — default +Y makes the barrel stand vertical and the kit look mangled.
camera.up.set(0, 0, 1);
camera.position.set(0.85, 0.2, 0.45);

const controls = new OrbitControls(camera, canvas);
controls.target.set(0, 0.4, 0.0);
controls.enableDamping = true;
controls.dampingFactor = 0.08;

scene.add(new THREE.AmbientLight(0xffffff, 0.55));
const key = new THREE.DirectionalLight(0xffffff, 1.1);
key.position.set(0.8, -1.2, 1.4);
scene.add(key);
const fill = new THREE.DirectionalLight(0x88aaff, 0.35);
fill.position.set(-1.0, 0.6, 0.4);
scene.add(fill);

const grid = new THREE.GridHelper(1.6, 16, 0x2a2a34, 0x1c1c24);
grid.rotation.x = Math.PI / 2; // XY floor for +Y-forward gun space
grid.position.y = 0.35;
scene.add(grid);

function assetUrl(rel) {
  if (!rel) return null;
  return new URL(String(rel).replace(/\\/g, "/"), ROOT_URL).href;
}

function variant(slot, id) {
  const piece = KIT.pieces.find((p) => p.slot === slot);
  return piece.variants.find((v) => v.id === id) || piece.variants[0];
}

function rgbArr(c) {
  return new THREE.Color(c[0], c[1], c[2]);
}

function originOf(piece) {
  return boneSeats ? piece.boneHead : piece.cpaWorld;
}

function meshDims(root) {
  const box = new THREE.Box3().setFromObject(root);
  const dims = new THREE.Vector3();
  box.getSize(dims);
  return dims;
}

function fitToSize(root, size) {
  const dims = meshDims(root);
  const maxDim = Math.max(dims.x, dims.y, dims.z, 1e-6);
  const target = Math.max(size[0], size[1], size[2], 0.04);
  root.scale.multiplyScalar(target / maxDim);
  const box = new THREE.Box3().setFromObject(root);
  const center = new THREE.Vector3();
  box.getCenter(center);
  root.position.sub(center);
}

function boneVector(head, tail) {
  const dir = new THREE.Vector3(
    tail[0] - head[0],
    tail[1] - head[1],
    tail[2] - head[2]
  );
  const len = Math.max(dir.length(), 0.04);
  return { dir: dir.normalize(), len, head: new THREE.Vector3(head[0], head[1], head[2]) };
}

function boxCorners(box) {
  const { min, max } = box;
  return [
    new THREE.Vector3(min.x, min.y, min.z),
    new THREE.Vector3(min.x, min.y, max.z),
    new THREE.Vector3(min.x, max.y, min.z),
    new THREE.Vector3(min.x, max.y, max.z),
    new THREE.Vector3(max.x, min.y, min.z),
    new THREE.Vector3(max.x, min.y, max.z),
    new THREE.Vector3(max.x, max.y, min.z),
    new THREE.Vector3(max.x, max.y, max.z),
  ];
}

function longestAxisUnit(root) {
  const dims = meshDims(root);
  if (dims.x >= dims.y && dims.x >= dims.z) return new THREE.Vector3(1, 0, 0);
  if (dims.z >= dims.y && dims.z >= dims.x) return new THREE.Vector3(0, 0, 1);
  return new THREE.Vector3(0, 1, 0);
}

/** TRELLIS piece GLBs are often near-cubes; prefer authored +Y forward then. */
function pieceForwardAxis(root) {
  const dims = meshDims(root);
  const sorted = [dims.x, dims.y, dims.z].sort((a, b) => a - b);
  const aspect = sorted[2] / Math.max(sorted[0], 1e-6);
  if (aspect < 1.25) return new THREE.Vector3(0, 1, 0);
  return longestAxisUnit(root);
}

/**
 * Scale so longest axis ≈ targetLen, then align an axis onto boneDir.
 * axisMode: "y" | "auto" (prefer +Y when near-cube) | "longest"
 */
function orientAndScale(root, boneDir, targetLen, axisMode = "y") {
  root.position.set(0, 0, 0);
  root.quaternion.identity();
  root.scale.set(1, 1, 1);
  root.updateMatrixWorld(true);
  const dims = meshDims(root);
  const maxDim = Math.max(dims.x, dims.y, dims.z, 1e-6);
  root.scale.multiplyScalar(Math.max(targetLen, 0.04) / maxDim);
  root.updateMatrixWorld(true);
  let from;
  if (axisMode === "longest") from = longestAxisUnit(root);
  else if (axisMode === "auto") from = pieceForwardAxis(root);
  else from = new THREE.Vector3(0, 1, 0);
  root.quaternion.copy(new THREE.Quaternion().setFromUnitVectors(from, boneDir));
  root.updateMatrixWorld(true);
}

/** Long pieces (spine/barrel/weave): lay along bone, centered on the segment. */
function fitToBone(root, head, tail, pad = 1.0) {
  const { dir, len } = boneVector(head, tail);
  orientAndScale(root, dir, len * pad);
  const box = new THREE.Box3().setFromObject(root);
  const center = new THREE.Vector3();
  box.getCenter(center);
  const mid = new THREE.Vector3(
    (head[0] + tail[0]) * 0.5,
    (head[1] + tail[1]) * 0.5,
    (head[2] + tail[2]) * 0.5
  );
  root.position.add(mid).sub(center);
}

/**
 * Hang pieces (grip/mag/cell): mount face at bone HEAD, body toward TAIL (−Z).
 * TRELLIS hang GLBs are near-cubes — do NOT pick longest-axis (that was
 * spraying grip/mag as floating "corrupted" debris beside the gun). Align
 * local +Z down the hang bone, size to the stub envelope, then seat the
 * top face on the bone head.
 */
function hangFromBone(root, head, tail, stubSize, pad = 0.92) {
  const { dir, len } = boneVector(head, tail);
  const hangLen = Math.min(Math.max(stubSize[2] || len, len, 0.05), 0.11) * pad;
  const hangWidth = Math.max(Math.min(stubSize[0], stubSize[1]) || 0.05, 0.035);

  root.position.set(0, 0, 0);
  root.quaternion.identity();
  root.scale.set(1, 1, 1);
  root.updateMatrixWorld(true);

  const dims0 = meshDims(root);
  const max0 = Math.max(dims0.x, dims0.y, dims0.z, 1e-6);
  root.scale.multiplyScalar(hangLen / max0);
  root.updateMatrixWorld(true);

  // Local +Z → hang direction (matches proxy grip offset convention).
  root.quaternion.copy(
    new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(0, 0, 1), dir)
  );
  root.updateMatrixWorld(true);

  // Squash local X/Y so a cube grip becomes a stub-sized paddle, not a boulder.
  const dims1 = meshDims(root);
  const cross = Math.max(dims1.x, dims1.y, 1e-6);
  if (cross > hangWidth * 1.2) {
    const squash = Math.max(hangWidth / cross, 0.35);
    const box = new THREE.Box3().setFromObject(root);
    const center = new THREE.Vector3();
    box.getCenter(center);
    root.scale.x *= squash;
    root.scale.y *= squash;
    root.updateMatrixWorld(true);
    const box2 = new THREE.Box3().setFromObject(root);
    const center2 = new THREE.Vector3();
    box2.getCenter(center2);
    root.position.add(center).sub(center2);
  }

  const h = new THREE.Vector3(head[0], head[1], head[2]);
  root.updateMatrixWorld(true);
  const box = new THREE.Box3().setFromObject(root);
  let top = null;
  let topAlong = Infinity;
  for (const c of boxCorners(box)) {
    const along = c.clone().sub(h).dot(dir);
    if (along < topAlong) {
      topAlong = along;
      top = c;
    }
  }
  if (top) root.position.add(h.clone().sub(top));
}

/** Barrel/focus: rear at bone head, length along bone (not mid-centered crush). */
function seatFromHead(root, head, tail, pad = 0.95) {
  const { dir, len } = boneVector(head, tail);
  orientAndScale(root, dir, len * pad);
  const box = new THREE.Box3().setFromObject(root);
  let rear = null;
  let rearAlong = Infinity;
  const h = new THREE.Vector3(head[0], head[1], head[2]);
  for (const c of boxCorners(box)) {
    const along = c.clone().sub(h).dot(dir);
    if (along < rearAlong) {
      rearAlong = along;
      rear = c;
    }
  }
  if (rear) root.position.add(h.clone().sub(rear));
}

/**
 * World-space bench tweaks after bone seating (+Y forward, −Z down).
 * Keep scales near 1 so stub/bone envelopes stay proportional — crushing the
 * spine while bone-lengthing the barrel was the "thermos on a crate" look.
 */
const SEAT_TWEAKS = {
  spine: { pos: [0.0, 0.0, 0.0], scale: 1.0 },
  barrel: { pos: [0.0, 0.0, 0.0], scale: 1.0 },
  // Nest hang pieces under the chassis (+Y aft/forward, −Z deeper under).
  grip: { pos: [0.0, 0.0, 0.01], scale: 1.0 },
  mag: { pos: [0.0, 0.0, 0.01], scale: 0.95 },
  cell: { pos: [0.03, 0.0, 0.01], scale: 0.85 },
  weave: { pos: [0.0, 0.0, 0.02], scale: 0.85 },
  rods: { pos: [0.0, 0.0, 0.0], scale: 0.8 },
  focus: { pos: [0.0, 0.0, 0.0], scale: 0.9 },
};

function applySeatTweak(root, slot) {
  const t = SEAT_TWEAKS[slot];
  if (!t) return;
  if (t.scale && t.scale !== 1) {
    root.scale.multiplyScalar(t.scale);
    root.updateMatrixWorld(true);
  }
  if (t.pos) {
    root.position.x += t.pos[0];
    root.position.y += t.pos[1];
    root.position.z += t.pos[2];
  }
}

function seatAlongBoneFromHead(root, head, tail, targetLen, stubWidth = 0) {
  const { dir } = boneVector(head, tail);
  orientAndScale(root, dir, targetLen, "auto");
  // TRELLIS piece GLBs are ~cubes. After +Y→bone, mildly squash local X/Z so a
  // Wide Chamber reads as a fat tube instead of a 1:1 thermos block.
  if (stubWidth > 0.01) {
    root.updateMatrixWorld(true);
    const dims = meshDims(root);
    const cross = Math.max(dims.x, dims.z, 1e-6);
    if (cross > stubWidth * 1.15) {
      const squash = Math.max(stubWidth / cross, 0.45);
      const box = new THREE.Box3().setFromObject(root);
      const center = new THREE.Vector3();
      box.getCenter(center);
      root.scale.x *= squash;
      root.scale.z *= squash;
      root.updateMatrixWorld(true);
      const box2 = new THREE.Box3().setFromObject(root);
      const center2 = new THREE.Vector3();
      box2.getCenter(center2);
      root.position.add(center).sub(center2);
    }
  }
  root.updateMatrixWorld(true);
  const box = new THREE.Box3().setFromObject(root);
  const h = new THREE.Vector3(head[0], head[1], head[2]);
  let rear = null;
  let rearAlong = Infinity;
  for (const c of boxCorners(box)) {
    const along = c.clone().sub(h).dot(dir);
    if (along < rearAlong) {
      rearAlong = along;
      rear = c;
    }
  }
  if (rear) root.position.add(h.clone().sub(rear));
}

function seatPieceMesh(root, piece, v) {
  const scale = v.scale || [1, 1, 1];
  const stub = [
    piece.size[0] * scale[0],
    piece.size[1] * scale[1],
    piece.size[2] * scale[2],
  ];
  const hangSlots = new Set(["grip", "mag", "cell"]);
  if (hangSlots.has(piece.slot)) {
    hangFromBone(root, piece.boneHead, piece.boneTail, stub);
  } else if (
    piece.slot === "barrel" ||
    piece.slot === "focus" ||
    piece.slot === "rods"
  ) {
    // Stub envelope for length (variant scale applies). Cap to bone so a short
    // focus bone does not swallow a fat TRELLIS cube.
    const { len } = boneVector(piece.boneHead, piece.boneTail);
    const stubLen = Math.max(stub[0], stub[1], stub[2]);
    const stubWidth = Math.min(stub[0], stub[2]) || Math.min(stub[0], stub[1], stub[2]);
    const targetLen =
      Math.min(Math.max(stubLen, len * 0.85), Math.max(len, 0.06)) * 0.95;
    seatAlongBoneFromHead(
      root,
      piece.boneHead,
      piece.boneTail,
      targetLen,
      piece.slot === "barrel" ? stubWidth * 2.4 : stubWidth
    );
  } else if (piece.slot === "spine") {
    // Chassis: stub envelope (TRELLIS bay frames are huge open scaffolds).
    const { dir, len } = boneVector(piece.boneHead, piece.boneTail);
    const target = Math.max(stub[0], stub[1], stub[2], len);
    fitToSize(root, [target, target, target]);
    const from = pieceForwardAxis(root);
    root.quaternion.copy(new THREE.Quaternion().setFromUnitVectors(from, dir));
    root.updateMatrixWorld(true);
    const box = new THREE.Box3().setFromObject(root);
    const center = new THREE.Vector3();
    box.getCenter(center);
    const mid = new THREE.Vector3(
      (piece.boneHead[0] + piece.boneTail[0]) * 0.5,
      (piece.boneHead[1] + piece.boneTail[1]) * 0.5,
      (piece.boneHead[2] + piece.boneTail[2]) * 0.5
    );
    root.position.add(mid).sub(center);
  } else {
    fitToBone(root, piece.boneHead, piece.boneTail, 0.95);
  }
  applySeatTweak(root, piece.slot);
}

function looksLikeFullGun(root, piece) {
  if (piece.slot !== "spine") return false;
  const dims = meshDims(root);
  const sorted = [dims.x, dims.y, dims.z].sort((a, b) => a - b);
  const longest = sorted[2];
  const mid = Math.max(sorted[1], 1e-6);
  // Rifle loom: one dominant axis. Chassis bays are boxier (aspect < ~2.2).
  return longest > 0.55 && longest / mid > 2.2;
}

/** Crush solid purple/magenta chamber fill toward cool gunmetal glass. */
function tonePurpleMaterial(mat) {
  if (!mat) return;
  const crushColor = (c) => {
    if (!c) return;
    const r = c.r;
    const g = c.g;
    const b = c.b;
    const mx = Math.max(r, g, b);
    const mn = Math.min(r, g, b);
    const sat = mx > 1e-5 ? (mx - mn) / mx : 0;
    const purple = Math.max(0, (r + b) * 0.5 - g);
    if (sat > 0.22 && purple > 0.06 && b > g * 0.85) {
      const lum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
      c.setRGB(lum * 0.55 + 0.04, lum * 0.58 + 0.05, lum * 0.72 + 0.1);
    }
  };
  crushColor(mat.color);
  crushColor(mat.emissive);
  if (mat.emissiveIntensity != null && mat.emissive) {
    const e = mat.emissive;
    if (e.b > e.g && e.b > 0.15) mat.emissiveIntensity = Math.min(mat.emissiveIntensity, 0.25);
  }
  const map = mat.map;
  if (map && map.image && !map.userData.purpleToned) {
    try {
      const img = map.image;
      const w = img.width || img.videoWidth || 0;
      const h = img.height || img.videoHeight || 0;
      if (w && h) {
        const c = document.createElement("canvas");
        c.width = w;
        c.height = h;
        const ctx = c.getContext("2d", { willReadFrequently: true });
        ctx.drawImage(img, 0, 0);
        const id = ctx.getImageData(0, 0, w, h);
        const d = id.data;
        for (let i = 0; i < d.length; i += 4) {
          const r = d[i] / 255;
          const g = d[i + 1] / 255;
          const b = d[i + 2] / 255;
          const mx = Math.max(r, g, b);
          const mn = Math.min(r, g, b);
          const sat = mx > 1e-5 ? (mx - mn) / mx : 0;
          const purple = Math.max(0, (r + b) * 0.5 - g);
          if (sat > 0.22 && purple > 0.06 && b > 0.18 && b > g * 0.85) {
            const lum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
            const t = 0.88;
            const nr = lum * 0.55 + 0.04;
            const ng = lum * 0.58 + 0.05;
            const nb = lum * 0.72 + 0.1;
            d[i] = Math.round((r * (1 - t) + nr * t) * 255);
            d[i + 1] = Math.round((g * (1 - t) + ng * t) * 255);
            d[i + 2] = Math.round((b * (1 - t) + nb * t) * 255);
          }
        }
        ctx.putImageData(id, 0, 0);
        map.image = c;
        map.needsUpdate = true;
        map.userData.purpleToned = true;
      }
    } catch (err) {
      console.warn("purple tone map failed", err);
    }
  }
}

/** Spellglass / crystal channel fill — keep metal frames opaque. */
function looksLikeSpellglass(mat) {
  if (!mat) return false;
  const name = String(mat.name || "").toLowerCase();
  if (/glass|crystal|spellglass|lens|window|chamber|transluc|fluid|gel/.test(name)) {
    return true;
  }
  const metal = mat.metalness != null ? mat.metalness : 0.0;
  if (metal > 0.65) return false;
  if (!mat.color) return metal < 0.35;
  const r = mat.color.r;
  const g = mat.color.g;
  const b = mat.color.b;
  const lum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
  const mx = Math.max(r, g, b);
  const mn = Math.min(r, g, b);
  const sat = mx > 1e-5 ? (mx - mn) / mx : 0;
  // Cool / mid fill (crystal channel) — not dark gunmetal frames.
  if (lum > 0.12 && metal < 0.55 && (b >= g * 0.85 || sat < 0.35)) return true;
  if (lum > 0.28 && metal < 0.4) return true;
  return false;
}

/**
 * Make barrel (and focus) spellglass see-through. TRELLIS often bakes one
 * albedo; we also punch alpha into bright/cool texels so frames stay denser.
 */
function toneSpellglassMaterial(mat) {
  if (!mat || mat.userData.spellglassToned) return;
  const forceGlass = !!mat.userData.forceSpellglass || looksLikeSpellglass(mat);
  mat.userData.spellglassToned = true;

  const map = mat.map;
  let glassFrac = forceGlass ? 0.7 : 0.0;
  if (map && map.image && !map.userData.spellglassAlpha) {
    try {
      const img = map.image;
      const w = img.width || img.videoWidth || 0;
      const h = img.height || img.videoHeight || 0;
      if (w && h) {
        const c = document.createElement("canvas");
        c.width = w;
        c.height = h;
        const ctx = c.getContext("2d", { willReadFrequently: true });
        ctx.drawImage(img, 0, 0);
        const id = ctx.getImageData(0, 0, w, h);
        const d = id.data;
        let glassN = 0;
        const n = d.length / 4;
        for (let i = 0; i < d.length; i += 4) {
          const r = d[i] / 255;
          const g = d[i + 1] / 255;
          const b = d[i + 2] / 255;
          const lum = 0.2126 * r + 0.7152 * g + 0.0722 * b;
          const cool = b >= r * 0.9 && b >= g * 0.85;
          const glass = lum > 0.16 && (cool || lum > 0.38);
          // Metal/frame stays denser; glass fill opens up.
          const a = glass ? 72 + Math.round(lum * 90) : 210 + Math.round(lum * 40);
          d[i + 3] = Math.min(255, a);
          if (glass) glassN++;
        }
        glassFrac = glassN / Math.max(n, 1);
        ctx.putImageData(id, 0, 0);
        map.image = c;
        map.format = THREE.RGBAFormat;
        map.needsUpdate = true;
        map.userData.spellglassAlpha = true;
        mat.map = map;
      }
    } catch (err) {
      console.warn("spellglass alpha map failed", err);
    }
  }

  if (!forceGlass && glassFrac < 0.12) return;

  // Medium spellglass (~0.4): obviously translucent, still readable as a tube.
  mat.transparent = true;
  mat.opacity = forceGlass ? 0.4 : 0.55;
  mat.depthWrite = false;
  mat.side = THREE.DoubleSide;
  if (mat.roughness != null) mat.roughness = Math.min(mat.roughness, 0.18);
  if (mat.metalness != null) mat.metalness = Math.min(mat.metalness, 0.08);
  if (mat.emissive && mat.emissiveIntensity != null) {
    mat.emissiveIntensity = Math.min(mat.emissiveIntensity || 0.2, 0.3);
  }
  // Physical glass when available (three r152+ / MeshPhysicalMaterial).
  if ("transmission" in mat) {
    mat.transmission = forceGlass ? 0.55 : 0.3;
    mat.thickness = 0.4;
    mat.opacity = 1.0;
  }
  mat.needsUpdate = true;
}

function tonePieceMaterial(mat, slot) {
  tonePurpleMaterial(mat);
  if (slot === "barrel" || slot === "focus") {
    // Crystal Channel / focus caps are spellglass hardware — always translucent.
    if (slot === "barrel") mat.userData.forceSpellglass = true;
    toneSpellglassMaterial(mat);
  }
}

function loadGlb(url, slot = "") {
  const key = `${url}::${slot || "_"}`;
  if (!glbCache.has(key)) {
    glbCache.set(
      key,
      new Promise((resolve, reject) => {
        loader.load(
          url,
          (gltf) => {
            const root = gltf.scene || gltf.scenes[0];
            root.traverse((o) => {
              if (!o.isMesh) return;
              o.castShadow = false;
              o.receiveShadow = false;
              if (Array.isArray(o.material)) {
                o.material = o.material.map((m) => {
                  if (!m) return m;
                  const c = m.clone();
                  tonePieceMaterial(c, slot);
                  return c;
                });
              } else if (o.material) {
                o.material = o.material.clone();
                tonePieceMaterial(o.material, slot);
              }
            });
            resolve(root);
          },
          undefined,
          reject
        );
      })
    );
  }
  return glbCache.get(key);
}

function makeProxy(piece, v) {
  const color = rgbArr(v.color || piece.color);
  const scale = v.scale || [1, 1, 1];
  const g = new THREE.Group();
  const mat = new THREE.MeshStandardMaterial({
    color,
    roughness: 0.55,
    metalness: 0.15,
    transparent: true,
    opacity: 0.92,
  });
  if (piece.shape === "rods" && KIT.rodLayout?.length) {
    const hub = new THREE.Mesh(
      new THREE.BoxGeometry(0.06, 0.03, 0.06),
      mat.clone()
    );
    g.add(hub);
    KIT.rodLayout.forEach((h) => {
      const rod = new THREE.Mesh(
        new THREE.BoxGeometry(0.018, 0.04, 0.018),
        mat.clone()
      );
      rod.position.set(h[0], h[1], h[2]);
      g.add(rod);
    });
    return g;
  }
  const sx = piece.size[0] * scale[0];
  const sy = piece.size[1] * scale[1];
  const sz = piece.size[2] * scale[2];
  const mesh = new THREE.Mesh(new THREE.BoxGeometry(sx, sy, sz), mat);
  if (piece.slot === "spine" || piece.slot === "barrel") {
    mesh.position.y = sy * 0.45;
  } else if (piece.shape === "grip") {
    mesh.position.z = -sz * 0.35;
  }
  g.add(mesh);
  return g;
}

async function probeSpineFullGun() {
  spineIsFullGun = false;
  if (!preferMesh) return;
  const spine = KIT.pieces.find((p) => p.slot === "spine");
  if (!spine?.glb) return;
  const v = variant("spine", seated.spine);
  if (!v || v.unequipped) return;
  try {
    const src = await loadGlb(assetUrl(spine.glb), "spine");
    const probe = src.clone(true);
    spineIsFullGun = looksLikeFullGun(probe, spine);
  } catch {
    spineIsFullGun = false;
  }
}

async function buildSlot(piece) {
  const v = variant(piece.slot, seated[piece.slot]);
  const group = new THREE.Group();
  group.name = piece.slot;
  if (!v || v.unequipped) return group;

  // Full-gun TRELLIS preview mode: only the spine hero mesh — never float
  // proxy boxes on top of a loom that already has barrel/grip baked in.
  if (spineIsFullGun && fullGunPreview) {
    if (piece.slot !== "spine" || !preferMesh || !piece.glb) {
      group.userData.art = "hidden";
      return group;
    }
    try {
      const src = await loadGlb(assetUrl(piece.glb), piece.slot);
      const clone = src.clone(true);
      fitToSize(clone, [0.12, 0.75, 0.12]);
      group.add(clone);
      group.position.set(0, 0.08, 0.02);
      group.userData.art = "hero";
      return group;
    } catch (err) {
      console.warn("GLB load failed", piece.slot, err);
      group.userData.art = "hidden";
      return group;
    }
  }

  // Piece assembly: skip the full-gun loom for the spine slot so dedicated
  // barrel/weave/mag/cell/rods GLBs can seat on bones without double-gun stacking.
  const skipFullGunAsSpine =
    piece.slot === "spine" && spineIsFullGun && preferMesh && piece.glb;

  const allowMesh = preferMesh && piece.glb && !skipFullGunAsSpine;
  const url = allowMesh ? assetUrl(piece.glb) : null;
  let usedMesh = false;
  if (url) {
    try {
      const src = await loadGlb(url, piece.slot);
      const clone = src.clone(true);
      const tint = rgbArr(v.color || piece.color);
      clone.traverse((o) => {
        if (o.isMesh && o.material) {
          const mats = Array.isArray(o.material) ? o.material : [o.material];
          mats.forEach((m) => {
            // Don't wash out spellglass with slot tint.
            if (m.color && !m.userData.spellglassToned) m.color.lerp(tint, 0.2);
          });
        }
      });
      seatPieceMesh(clone, piece, v);
      group.add(clone);
      group.position.set(0, 0, 0);
      usedMesh = true;
    } catch (err) {
      console.warn("GLB load failed", piece.slot, url, err);
    }
  }
  if (!usedMesh) {
    // Proxies for hang slots sit at the bone head and extend toward the tail.
    const hang = ["grip", "mag", "cell"].includes(piece.slot);
    const proxy = makeProxy(piece, v);
    group.add(proxy);
    if (hang) {
      const { dir, len, head } = boneVector(piece.boneHead, piece.boneTail);
      group.position.copy(head);
      // Local proxy already offsets grip down in +Z; rotate group so local -Z follows bone.
      group.quaternion.setFromUnitVectors(new THREE.Vector3(0, 0, -1), dir);
      void len;
    } else {
      const o = originOf(piece);
      group.position.set(o[0], o[1], o[2]);
    }
  }
  group.userData.art = usedMesh ? "mesh" : "proxy";
  return group;
}

function rebuildCpa() {
  if (cpaGroup) {
    scene.remove(cpaGroup);
    cpaGroup = null;
  }
  if (!showCpa) return;
  cpaGroup = new THREE.Group();
  const axis = 0.04;
  Object.entries(KIT.sockets || {}).forEach(([, sock]) => {
    const p = boneSeats ? sock.bone : sock.cpa;
    const origin = new THREE.Vector3(p[0], p[1], p[2]);
    const add = (dir, color) => {
      const geo = new THREE.BufferGeometry().setFromPoints([
        origin,
        origin.clone().add(dir),
      ]);
      cpaGroup.add(
        new THREE.Line(
          geo,
          new THREE.LineBasicMaterial({ color, linewidth: 2 })
        )
      );
    };
    add(new THREE.Vector3(axis, 0, 0), 0xc45c5c);
    add(new THREE.Vector3(0, axis, 0), 0x5cc45c);
    add(new THREE.Vector3(0, 0, axis), 0x5c8cc4);
  });
  scene.add(cpaGroup);
}

async function rebuildScene() {
  for (const g of slotGroups.values()) scene.remove(g);
  slotGroups.clear();
  await probeSpineFullGun();
  // Grip art must not force assembly while the spine GLB is still a full loom —
  // that path swaps the spine for a grey proxy and leaves floating piece seats
  // (the "previewer is broken again" failure mode). Prefer the loom until a
  // chassis-only spine lands; then prefer assembly when grip exists.
  if (!previewUserLocked) {
    if (spineIsFullGun) {
      fullGunPreview = true;
    } else if (gripHasGlb) {
      fullGunPreview = false;
    }
  }
  const previewToggle = document.getElementById("preview") || document.getElementById("stack");
  if (previewToggle) previewToggle.checked = fullGunPreview;
  const jobs = KIT.pieces.map(async (piece) => {
    const g = await buildSlot(piece);
    slotGroups.set(piece.slot, g);
    scene.add(g);
  });
  await Promise.all(jobs);
  rebuildCpa();
  updateHud();
  // Frame whatever is actually in the scene (meshes or proxies), not just bone origins.
  const worldBox = new THREE.Box3();
  let hasGeo = false;
  for (const g of slotGroups.values()) {
    if (!g.children.length) continue;
    worldBox.expandByObject(g);
    hasGeo = true;
  }
  if (hasGeo && worldBox.isEmpty() === false) {
    const center = new THREE.Vector3();
    const size = new THREE.Vector3();
    worldBox.getCenter(center);
    worldBox.getSize(size);
    controls.target.copy(center);
    const radius = Math.max(size.x, size.y, size.z, 0.2) * 0.9;
    // Keep +Z as up while framing so the gun stays horizontal on screen.
    camera.up.set(0, 0, 1);
    let dir = camera.position.clone().sub(controls.target);
    if (!Number.isFinite(dir.x) || dir.lengthSq() < 1e-6) {
      dir.set(0.9, -0.35, 0.4);
    }
    // Prefer a side/3-quarter view (eye off the barrel axis).
    if (Math.abs(dir.normalize().y) > 0.85) {
      dir.set(0.9, -0.35, 0.4);
    }
    dir.normalize();
    camera.position.copy(controls.target).addScaledVector(dir, Math.max(radius * 2.4, 0.65));
    controls.update();
  } else {
    const pts = KIT.pieces
      .filter((p) => !variant(p.slot, seated[p.slot]).unequipped)
      .map(originOf);
    if (pts.length) {
      const s = pts.reduce(
        (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]],
        [0, 0, 0]
      );
      controls.target.set(s[0] / pts.length, s[1] / pts.length, s[2] / pts.length);
    }
  }
}

function updateHud() {
  const mesh = [];
  const proxy = [];
  KIT.pieces.forEach((p) => {
    const v = variant(p.slot, seated[p.slot]);
    if (!v || v.unequipped) return;
    const art = slotGroups.get(p.slot)?.userData?.art || "proxy";
    if (art === "mesh" || art === "hero") mesh.push(p.label);
    else if (art === "proxy") proxy.push(p.label);
  });
  const http = location.protocol.startsWith("http");
  let msg =
    `+Y forward · ${mesh.length ? "mesh: " + mesh.join(", ") : "no meshes"}` +
    (proxy.length ? ` · proxy: ${proxy.join(", ")}` : "");
  if (spineIsFullGun && fullGunPreview) {
    msg += " · full-gun TRELLIS preview (piece seats hidden — no floating boxes)";
  } else if (spineIsFullGun) {
    msg += " · spine GLB still reads as a full loom; chassis proxy + hang seats (grip/mag/cell)";
  }
  if (!http) msg += " · open via: python gunkit_bench.py serve";
  hud.textContent = msg;
}

function evaluate() {
  const parts = {};
  for (const slot of Object.keys(seated)) {
    const v = variant(slot, seated[slot]);
    if (v && !v.unequipped) parts[slot] = v;
  }
  const illegal = [];
  const notes = [];
  let heat = 1;
  let projectileSize = 1;
  let projectileDamage = 1;
  let projectileHealth = 1;
  let projectilePierce = 1;
  let projectileRange = 1;
  const ids = new Set(Object.values(parts).map((p) => p.id));
  const payloadIds = new Set(KIT.payloads.map((p) => p.id));
  for (const p of Object.values(parts)) {
    for (const f of p.forbids || []) {
      if (payloadIds.has(f)) {
        if (f === payload) illegal.push(p.name + " cannot fire " + payload + " weaves");
      } else if (ids.has(f)) {
        const other = Object.values(parts).find((x) => x.id === f);
        illegal.push(p.name + " forbids " + other.name);
      }
    }
    if (p.projectile_size != null) projectileSize *= Number(p.projectile_size);
    if (p.projectile_damage != null) projectileDamage *= Number(p.projectile_damage);
    if (p.projectile_health != null) projectileHealth *= Number(p.projectile_health);
    if (p.projectile_pierce != null) projectilePierce *= Number(p.projectile_pierce);
    if (p.projectile_range != null) projectileRange *= Number(p.projectile_range);
  }
  const rods = parts.rods,
    barrel = parts.barrel,
    focus = parts.focus;
  const spine = parts.spine,
    grip = parts.grip,
    cell = parts.cell;
  const mag = parts.mag,
    weave = parts.weave;
  if (rods && rods.id === "pulse") {
    heat += 1;
    notes.push("Pulse: mechanical afterpulse — second heat tick (not a second spell)");
  }
  if (rods && rods.id === "conduit")
    notes.push(
      `Conduit Rods: pierce ×${projectilePierce.toFixed(2)}, range ×${projectileRange.toFixed(2)} (added to grid weave)`
    );
  if (rods && rods.id === "harvest")
    notes.push("Harvest: cell siphon on hit; sear if crumb returns to an empty cell");
  if (rods && rods.id === "braid") {
    heat += materialMatch ? 0.5 : 1;
    notes.push("Braid: dual mag-feed channels — mismatch heat unless mag covers both");
  }
  if (rods && rods.id === "silence")
    notes.push("Silence: quiet turbine; Pulse afterpulse feeds poorly");
  if (barrel && barrel.id === "iris_ports") {
    heat += 1;
    notes.push("Iris Ports: extra byproduct heat dump per shot");
  }
  if (barrel && barrel.id === "wide_chamber") {
    heat += 1;
    notes.push(
      `Wide Chamber: size ×${projectileSize.toFixed(2)}, health ×${projectileHealth.toFixed(2)}; longer charge, +heat`
    );
  }
  if (barrel && barrel.id === "hex_prism") {
    heat += 0.5;
    notes.push(
      `Hex Prism: shell facets — health ×${projectileHealth.toFixed(2)}; heat for full shell (no extra projectiles)`
    );
  }
  if (barrel && barrel.id === "narrow_lance") {
    notes.push(
      `Narrow Lance: size ×${projectileSize.toFixed(2)}, damage ×${projectileDamage.toFixed(2)}`
    );
  }
  if (barrel && barrel.id === "deep_well") {
    heat += 0.5;
    notes.push("Deep Well: pre-charge buffer; early-fire lockup; holding cooks heat");
  }
  if (barrel && barrel.id === "echo_helix") {
    heat += 1;
    notes.push("Echo Helix: delayed second heat tick (no second weave); bore lock if early re-fire");
  }
  if (barrel && barrel.id === "ferro_rail")
    notes.push(
      `Ferro Rail: pierce ×${projectilePierce.toFixed(2)}, health ×${projectileHealth.toFixed(2)}`
    );
  if (barrel && barrel.id === "venturi_throat")
    notes.push(
      `Venturi Throat: range ×${projectileRange.toFixed(2)}, health ×${projectileHealth.toFixed(2)}`
    );
  if (focus && focus.id === "gate") {
    notes.push("Gate Cap: bore open window throttled; slower RPM feel");
    if (rods && rods.id === "pulse")
      notes.push("Gate+Pulse: afterpulse timing breaks");
    if (grip && grip.id === "index_latch")
      notes.push("Gate+Index Latch: stacked hold — molasses cadence");
  }
  if (focus && focus.id === "mirror") {
    if (barrel && barrel.id === "iris_ports") {
      heat += 1;
      notes.push("Mirror+Iris: recycle + open ports = +heat");
    } else notes.push("Mirror Cap: byproduct recycle; lockup chance");
  }
  if (focus && focus.id === "null") {
    notes.push("Null Cap: damps gun muzzle tell (not the weave)");
    if (spine && spine.id === "hush_rail")
      notes.push("Null+Hush Rail: very quiet; heat still lingers");
  }
  if (focus && focus.id === "check_valve") {
    notes.push("Check-Valve Cap: blocks reverse byproduct");
    if (barrel && barrel.id === "iris_ports") {
      heat += 0.5;
      notes.push("Check-Valve+Iris: dump lags — +heat");
    }
  }
  if (focus && focus.id === "vent_flare") {
    heat += 1;
    notes.push("Vent-Flare Cap: louder forward dump; +heat; brighter tell");
  }
  if (focus && focus.id === "heat_cap") {
    notes.push("Heat-Sink Cap: muzzle heat into wrap (sear while hot)");
    if (spine && spine.id === "heat_channel")
      notes.push("Heat-Sink+Heat-Channel: fighting over heat path");
  }
  if (focus && focus.id === "baffle")
    notes.push("Baffle Cap: muffled byproduct path; slight charge delay");
  if (spine && spine.id === "open_socket") {
    heat *= 1.5;
    notes.push("Open Socket: heat multiplier on every mag shot");
  }
  if (spine && spine.id === "lattice_mk2") {
    heat += 1;
    notes.push("Mk II Lattice Bay: heavier spin-up, +heat per mag shot");
  }
  if (spine && spine.id === "lattice_mk3") {
    heat += 1.25;
    notes.push("Mk III Lattice Bay: denser bay heat tax");
  }
  if (spine && spine.id === "lattice_mk4") {
    heat += 1.5;
    notes.push("Mk IV Lattice Bay: long spin-up, +heat");
  }
  if (spine && spine.id === "lattice_mk5") {
    heat += 1.75;
    notes.push("Mk V Lattice Bay: maximum bay heat tax");
  }
  if (spine && spine.id === "heat_channel") {
    notes.push("Heat-Channel Spine: routes byproduct into the cell bay");
    if (cell && cell.id === "bleed_cell")
      notes.push("Heat-Channel + Bleed Cell: sear while held");
  }
  if (spine && spine.id === "rigid_keel")
    notes.push("Rigid Keel: locks rod spin — fewer jams");
  if (spine && spine.id === "twin_bay") {
    heat += 1;
    notes.push("Twin Bay: dual compile path; +heat, heavier spin-up");
  }
  if (spine && spine.id === "hush_rail") {
    heat += 0.5;
    notes.push("Hush Rail: muffles vent tell; heat lingers (+heat)");
    if (barrel && barrel.id === "iris_ports")
      notes.push("Hush Rail + Iris Ports: loud dump fights the hush");
  }
  if (rods && rods.id === "material" && !materialMatch) {
    heat += 1;
    notes.push("Material rods + off-material mag: mismatch heat tax");
  }
  if (mag && mag.id === "wild_deck") {
    heat += 1;
    notes.push("Wild Deck: mismatch heat every shot");
  }
  if (mag && mag.id === "dense_stack") {
    heat += 0.5;
    notes.push("Dense Stack: +heat if you dump the whole cassette");
  }
  if (mag && mag.id === "purge_clip")
    notes.push("Purge Clip: vents heat on reload; smaller effective mag");
  if (mag && mag.id === "school_match" && !materialMatch) {
    heat += 1;
    notes.push("School-Match + off-school: hard starve / mismatch tax");
  }
  if (weave && weave.id === "filter_plate")
    notes.push("Filter Plate: strips mismatch heat; magnitude tax");
  if (weave && weave.id === "echo_plate") {
    heat += 1;
    notes.push("Echo Plate: cached re-fire; +heat");
  }
  if (weave && weave.id === "lattice_shunt") {
    if (spine && spine.id === "open_socket")
      notes.push("Lattice Shunt + Open Socket: spare nodes feed the collar");
    else notes.push("Lattice Shunt: idle without Open Socket");
  }
  if (weave && weave.corruption) {
    heat += Number(weave.heat_add || 0);
    const inst = Number(weave.instability_add || 0);
    notes.push(
      `Corruption [${weave.corruption}]: whole-spell warp; instability +${Math.round(inst * 100)}%; heat +${Number(weave.heat_add || 0).toFixed(2)}`
    );
    if (weave.tier === "mk2")
      notes.push("Mk II corrupted plate: denser warp — needs lattice depth");
  }
  if (cell && cell.id === "bleed_cell" && grip && grip.id === "live_veins")
    notes.push("Bleed Cell + Live Veins: sear while held");
  if (cell && cell.id === "shunt_cell") {
    heat += 1;
    notes.push("Shunt Cell: excess dumps as wrap heat");
  }
  if (cell && cell.id === "crystal_stack")
    notes.push("Crystal Stack: second charge still bills heat; long spin-up");
  if (cell && cell.id === "dry_cell")
    notes.push("Dry Cell: empty means click — no caster tap");
  if (!cell) {
    notes.push(
      grip && grip.id === "tap_collar"
        ? "Empty cell: Tap Collar stamina/essence spike"
        : "Empty cell: grip taps the caster harder"
    );
  }
  if (grip && grip.id === "dampers")
    notes.push("Dampers: lower RPM, cannot overcharge from the caster");
  if (grip && grip.id === "needle_plate")
    notes.push("Needle Plate: user drain every shot");
  if (grip && grip.id === "brace_ring")
    notes.push("Brace Ring: fewer lockups; slower aim settle");
  if (grip && grip.id === "insulator")
    notes.push("Insulator: blocks sear path; slower Aether draw");
  if (grip && grip.id === "index_latch")
    notes.push("Index Latch: hold-to-release; Pulse timing breaks");
  const costs = Object.values(parts)
    .map((p) => p.cost)
    .filter(Boolean);
  return {
    ok: illegal.length === 0,
    ships: illegal.length === 0 && costs.length > 0,
    illegal,
    notes,
    heat: Math.round(heat * 100) / 100,
    projectile_size: Math.round(projectileSize * 1000) / 1000,
    projectile_damage: Math.round(projectileDamage * 1000) / 1000,
    projectile_health: Math.round(projectileHealth * 1000) / 1000,
    projectile_pierce: Math.round(projectilePierce * 1000) / 1000,
    projectile_range: Math.round(projectileRange * 1000) / 1000,
    parts,
  };
}

function rgb(c) {
  const r = Math.round(c[0] * 255),
    g = Math.round(c[1] * 255),
    b = Math.round(c[2] * 255);
  return `rgb(${r},${g},${b})`;
}

function renderVerdict() {
  const v = evaluate();
  const rows = KIT.pieces
    .map((p) => {
      const choice = variant(p.slot, seated[p.slot]);
      const sw = rgb(choice.color || p.color);
      const art = slotGroups.get(p.slot)?.userData?.art;
      const badge = choice.unequipped
        ? ""
        : art === "hero"
          ? '<span class="pill ok">full-gun preview</span>'
          : art === "mesh"
            ? '<span class="pill ok">mesh</span>'
            : art === "hidden"
              ? '<span class="pill warn">hidden in preview</span>'
              : '<span class="pill warn">proxy</span>';
      return `<div style="margin:6px 0"><span class="slot-swatch" style="background:${sw}"></span><span class="muted">${p.label}</span> ${badge}
        <div class="name">${choice.name}</div>
        ${choice.mutates ? `<div class="muted">${choice.mutates}</div>` : ""}
        ${choice.cost ? `<div class="muted">${choice.cost}</div>` : ""}
        <div class="muted"><code>${p.omod}</code> · ${p.cpaChild}${p.cpaParent ? " ← " + p.cpaParent : ""}</div>
        ${p.glb ? `<div class="muted"><code>${p.glb}</code></div>` : `<div class="muted">no GLB yet</div>`}
      </div>`;
    })
    .join("");
  const issues = v.illegal.map((t) => `<li>${t}</li>`).join("");
  const notes = v.notes.map((t) => `<li>${t}</li>`).join("");
  document.getElementById("verdict").innerHTML = `
      <h1>Combo</h1>
      <div>
        <span class="pill ${v.ok ? "ok" : "bad"}">${v.ok ? "legal" : "illegal"}</span>
        <span class="pill ${v.ships ? "ok" : "warn"}">${v.ships ? "can ship" : "no-ship / blocked"}</span>
      </div>
      <div class="heat">${v.heat}</div>
      <div class="muted">heat ticks this mag shot</div>
      <div class="muted" style="margin-top:8px">adds to grid weave — size ×${v.projectile_size} · damage ×${v.projectile_damage} · health ×${v.projectile_health} · pierce ×${v.projectile_pierce} · range ×${v.projectile_range}</div>
      ${issues ? `<h2>Forbids</h2><ul>${issues}</ul>` : ""}
      ${notes ? `<h2>Costs</h2><ul>${notes}</ul>` : ""}
      <h2>Seated</h2>
      ${rows}
      <h2>How this maps</h2>
      <p>CLI: <code>python gunkit_bench.py serve</code>. Assembly seats piece GLBs on bones (+Y forward, −Z down; orbit up is +Z so the gun stays horizontal). Hang slots (grip/mag/cell) mount at the bone head and drop toward −Z. TRELLIS parts are not CPA-authored, so offsets are approximate.</p>
      ${
        spineIsFullGun
          ? "<p class=\"muted\">Spine GLB still reads as a full loom — preview mode hides piece seats. Chassis remesh preferred for clean assembly.</p>"
          : "<p class=\"muted\">Spine is chassis-sized; piece meshes seat on bones. TRELLIS parts are not CPA-authored, so offsets are approximate.</p>"
      }
    `;
}

async function render() {
  await rebuildScene();
  renderVerdict();
}

function applyPreset(id) {
  const pre = KIT.presets.find((p) => p.id === id);
  if (!pre) return;
  Object.assign(seated, pre.seated);
  payload = pre.payload;
  materialMatch = pre.materialMatch !== false;
  document.getElementById("payload").value = payload;
  document.getElementById("match").checked = materialMatch;
  KIT.pieces.forEach((p) => {
    const sel = document.getElementById("slot-" + p.slot);
    if (sel) sel.value = seated[p.slot];
  });
  syncHash();
  render();
}

function syncHash() {
  const q = new URLSearchParams({
    ...seated,
    payload,
    match: materialMatch ? "1" : "0",
    seats: boneSeats ? "bone" : "cpa",
    mesh: preferMesh ? "1" : "0",
    preview: fullGunPreview ? "1" : "0",
  });
  history.replaceState(null, "", "#" + q.toString());
}

function readHash() {
  if (!location.hash) return;
  const q = new URLSearchParams(location.hash.slice(1));
  KIT.pieces.forEach((p) => {
    if (q.has(p.slot)) seated[p.slot] = q.get(p.slot);
  });
  if (q.has("payload")) payload = q.get("payload");
  if (q.has("match")) materialMatch = q.get("match") !== "0";
  if (q.has("seats")) boneSeats = q.get("seats") !== "cpa";
  if (q.has("mesh")) preferMesh = q.get("mesh") !== "0";
  if (q.has("preview")) fullGunPreview = q.get("preview") === "1";
  // Only lock=1 freezes preview across reloads. A bare preview=0 from an old
  // broken default must not trap users in proxy-chassis assembly forever.
  if (q.get("lock") === "1") previewUserLocked = true;
}

function fillControls() {
  const pre = document.getElementById("preset");
  KIT.presets.forEach((p) => {
    const o = document.createElement("option");
    o.value = p.id;
    o.textContent = p.name;
    pre.appendChild(o);
  });
  pre.addEventListener("change", () => applyPreset(pre.value));
  const box = document.getElementById("slots");
  KIT.pieces.forEach((p) => {
    const lab = document.createElement("label");
    lab.textContent =
      p.label +
      (p.inDefaultObts ? "" : " (bench)") +
      (p.glb ? " · GLB" : " · stub");
    const sel = document.createElement("select");
    sel.id = "slot-" + p.slot;
    p.variants.forEach((v) => {
      const o = document.createElement("option");
      o.value = v.id;
      o.textContent = v.name;
      sel.appendChild(o);
    });
    sel.value = seated[p.slot];
    sel.addEventListener("change", () => {
      seated[p.slot] = sel.value;
      syncHash();
      render();
    });
    box.appendChild(lab);
    box.appendChild(sel);
  });
  const pay = document.getElementById("payload");
  KIT.payloads.forEach((p) => {
    const o = document.createElement("option");
    o.value = p.id;
    o.textContent = p.name;
    pay.appendChild(o);
  });
  pay.value = payload;
  pay.addEventListener("change", () => {
    payload = pay.value;
    syncHash();
    render();
  });
  document.getElementById("match").addEventListener("change", (e) => {
    materialMatch = e.target.checked;
    syncHash();
    render();
  });
  document.getElementById("mode").checked = boneSeats;
  document.getElementById("mode").addEventListener("change", (e) => {
    boneSeats = e.target.checked;
    syncHash();
    render();
  });
  document.getElementById("cpa").checked = showCpa;
  document.getElementById("cpa").addEventListener("change", (e) => {
    showCpa = e.target.checked;
    rebuildCpa();
  });
  const meshToggle = document.getElementById("mesh");
  if (meshToggle) {
    meshToggle.checked = preferMesh;
    meshToggle.addEventListener("change", (e) => {
      preferMesh = e.target.checked;
      syncHash();
      render();
    });
  }
  const previewToggle = document.getElementById("preview") || document.getElementById("stack");
  if (previewToggle) {
    previewToggle.checked = fullGunPreview;
    previewToggle.addEventListener("change", (e) => {
      fullGunPreview = e.target.checked;
      previewUserLocked = true;
      syncHash();
      render();
    });
  }
}

function resize() {
  const w = canvas.clientWidth;
  const h = canvas.clientHeight;
  renderer.setSize(w, h, false);
  camera.aspect = w / Math.max(h, 1);
  camera.updateProjectionMatrix();
}

function tick() {
  resize();
  controls.update();
  renderer.render(scene, camera);
  requestAnimationFrame(tick);
}

readHash();
fillControls();
document.getElementById("payload").value = payload;
document.getElementById("match").checked = materialMatch;
KIT.pieces.forEach((p) => {
  const sel = document.getElementById("slot-" + p.slot);
  if (sel) sel.value = seated[p.slot];
});
syncHash();
render();
tick();
