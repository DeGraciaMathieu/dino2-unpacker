'use strict';
/* Draws models and backgrounds with WebGL, using the cameras of the game. */
const NEAR = 100, FAR = 60000;

const subtract = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const normalize = a => { const n = Math.hypot(...a) || 1; return a.map(v => v / n); };

class Renderer {
  constructor(canvas) {
    this.canvas = canvas;
    const gl = this.gl = canvas.getContext('webgl', { antialias: false, preserveDrawingBuffer: true });
    if (!gl) throw new Error('WebGL est indisponible dans ce navigateur.');
    const shader = (type, source) => {
      const s = gl.createShader(type);
      gl.shaderSource(s, source);
      gl.compileShader(s);
      if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s));
      return s;
    };
    const program = this.program = gl.createProgram();
    gl.attachShader(program, shader(gl.VERTEX_SHADER, `
      attribute vec4 position; attribute vec2 uv; attribute float light;
      varying vec2 vUv; varying float vLight;
      void main() { gl_Position = position; vUv = uv; vLight = light; }`));
    gl.attachShader(program, shader(gl.FRAGMENT_SHADER, `
      precision mediump float;
      uniform sampler2D image; varying vec2 vUv; varying float vLight;
      void main() { vec4 c = texture2D(image, vUv); if (c.a < .5) discard; gl_FragColor = vec4(c.rgb * vLight, 1.); }`));
    gl.linkProgram(program);
    gl.useProgram(program);
    this.buffer = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, this.buffer);
    [['position', 4, 0], ['uv', 2, 16], ['light', 1, 24]].forEach(([name, size, offset]) => {
      const at = gl.getAttribLocation(program, name);
      gl.enableVertexAttribArray(at);
      gl.vertexAttribPointer(at, size, gl.FLOAT, false, 28, offset);
    });
    gl.enable(gl.DEPTH_TEST);
    gl.depthFunc(gl.LEQUAL);
  }

  texture(source, smooth = false) {
    const gl = this.gl, texture = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, texture);
    if (source.pixels) gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, source.width, source.height, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(source.pixels.buffer));
    else gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, source);
    for (const wrap of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D, wrap, gl.CLAMP_TO_EDGE);
    for (const filter of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, filter, smooth ? gl.LINEAR : gl.NEAREST);
    return texture;
  }

  release(texture) { this.gl.deleteTexture(texture); }

  clear(red = 0, green = 0, blue = 0) {
    const gl = this.gl;
    gl.viewport(0, 0, this.canvas.width, this.canvas.height);
    gl.clearColor(red, green, blue, 1);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
  }

  draw(texture, vertices) {
    const gl = this.gl;
    gl.bindTexture(gl.TEXTURE_2D, texture);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(vertices), gl.DYNAMIC_DRAW);
    gl.drawArrays(gl.TRIANGLES, 0, vertices.length / 28 * 4);
  }

  /** camera: position, target, focal length for a screen of 320x240. y points down. */
  setCamera({ position, target, focal }) {
    const forward = normalize(subtract(target, position)), right = normalize(cross(forward, [0, -1, 0]));
    this.camera = { position, focal, forward, right, up: cross(right, forward) };
  }

  project(point) {
    const { position, focal, forward, right, up } = this.camera, d = subtract(point, position), z = dot(d, forward);
    return [focal * dot(d, right) / 160, focal * dot(d, up) / 120, ((FAR + NEAR) * z - 2 * FAR * NEAR) / (FAR - NEAR), z];
  }

  drawBackground(texture) {
    const v = [];
    for (const [x, y] of [[-1, 1], [1, 1], [-1, -1], [1, 1], [1, -1], [-1, -1]]) v.push(x, y, 1, 1, (x + 1) / 2, (1 - y) / 2, 1);
    this.draw(texture, v);
  }

  /** A sheet of 16x16 pieces, each one at its own distance. */
  drawPieces(texture, pieces, columns, rows) {
    const v = [];
    pieces.forEach((piece, i) => {
      const depth = (FAR + NEAR - 2 * FAR * NEAR / Math.max(NEAR, piece.depth)) / (FAR - NEAR);
      const u = i % columns / columns, t = (i / columns | 0) / rows;
      for (const [a, b] of [[0, 0], [1, 0], [0, 1], [1, 0], [1, 1], [0, 1]]) {
        v.push((piece.x + a * 16) / 160 - 1, 1 - (piece.y + b * 16) / 120, depth, 1, u + a / columns, t + b / rows, 1);
      }
    });
    if (v.length) this.draw(texture, v);
  }

  drawModel(model, texture, posed) {
    const v = [], screen = posed.points.map(point => this.project(point));
    for (const triangle of model.triangles) {
      for (const [index, u, t] of triangle) v.push(...screen[index], (u + .5) / 256, (t + .5) / 256, posed.lights[index]);
    }
    this.draw(texture, v);
  }
}

const TURN = Math.PI * 2 / 4096;

/** The game turns bones around y, then x, then z. */
function rotation([x, y, z]) {
  const [sx, cx, sy, cy, sz, cz] = [x, y, z].flatMap(a => [Math.sin(a * TURN), Math.cos(a * TURN)]);
  return [cy * cz + sy * sx * sz, -cy * sz + sy * sx * cz, sy * cx, cx * sz, cx * cz, -sx, -sy * cz + cy * sx * sz, sy * sz + cy * sx * cz, cy * cx];
}

const multiply = (a, b) => Array.from({ length: 9 }, (_, i) => { const r = (i / 3 | 0) * 3, c = i % 3; return a[r] * b[c] + a[r + 1] * b[c + 3] + a[r + 2] * b[c + 6]; });
const apply = (m, v) => [m[0] * v[0] + m[1] * v[1] + m[2] * v[2], m[3] * v[0] + m[4] * v[1] + m[5] * v[2], m[6] * v[0] + m[7] * v[1] + m[8] * v[2]];

/** Pose at a date, in ticks, between the two closest ones. */
function poseAt(animation, date) {
  const { poses } = animation;
  let i = poses.length - 1;
  while (i > 0 && poses[i].date > date) i--;
  const a = poses[i], b = poses[Math.min(i + 1, poses.length - 1)], t = Math.min(1, Math.max(0, (date - a.date) / a.duration));
  const angle = (p, q) => p + (((q - p + 2048) % 4096 + 4096) % 4096 - 2048) * t, line = (p, q) => p + (q - p) * t;
  return {
    root: a.root.map((value, axis) => line(value, b.root[axis])),
    advance: line(a.advance, b.advance),
    rotations: a.rotations.map((r, bone) => r.map((value, axis) => angle(value, b.rotations[bone][axis]))),
  };
}

const LIGHT = normalize([-.4, -1, -.5]);

/** Places the vertices of a model in the world. */
function poseModel(model, pose, position = [0, 0, 0], heading = 0) {
  const base = rotation([0, heading / TURN, 0]), turns = [], origins = [];
  model.bones.forEach((bone, i) => {
    const local = pose ? rotation(pose.rotations[i]) : [1, 0, 0, 0, 1, 0, 0, 0, 1];
    if (bone.parent < 0) {
      turns.push(multiply(base, local));
      origins.push(apply(base, pose && !i ? pose.root : bone.offset).map((v, axis) => v + position[axis]));
    } else {
      const offset = apply(turns[bone.parent], bone.offset);
      turns.push(multiply(turns[bone.parent], local));
      origins.push(offset.map((v, axis) => v + origins[bone.parent][axis]));
    }
  });
  const points = [], lights = [];
  for (const { position: p, normal, bone } of model.vertices) {
    points.push(apply(turns[bone], p).map((v, axis) => v + origins[bone][axis]));
    lights.push(.8 + .45 * Math.max(0, dot(apply(turns[bone], normal), LIGHT)));
  }
  return { points, lights };
}
