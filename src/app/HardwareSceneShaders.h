#pragma once

#include <string_view>

namespace webo::app {

inline constexpr std::string_view kHardwareMeshVertex = R"glsl(
layout(location = 0) in vec4 projected; // Screen X, screen Y, view Z, reciprocal W
layout(location = 1) in vec2 texcoord;
layout(location = 2) in vec4 diffuse;
uniform vec2 viewportScale;
uniform vec2 depthMap; // Lower view Z and scale to window depth
out vec2 uv;
out vec4 tint;
void main() {
  float w = 1.0 / projected.w;
  vec2 xy = projected.xy * viewportScale + vec2(-1.0, 1.0);
  float z = (projected.z - depthMap.x) * depthMap.y;
  gl_Position = vec4(xy * w, (2.0 * z - 1.0) * w, w);
  uv = texcoord;
  tint = diffuse;
}
)glsl";

inline constexpr std::string_view kHardwareResidentMeshVertex = R"glsl(
layout(location = 0) in vec4 position; // World XYZ and projection bias or billboard X offset
layout(location = 1) in vec2 texcoord;
layout(location = 2) in vec4 diffuse;
layout(location = 3) in vec4 peer0; // Other corner XYZ and tube centre-route coordinate
layout(location = 4) in vec3 peer1;
layout(location = 5) in vec3 peer2;
layout(location = 6) in vec4 facingPlane;
layout(location = 7) in float nodeIndex; // Animated node slot, negative for world-space vertices
layout(std140) uniform Camera {
  vec4 viewX, viewY, viewZ;
  vec4 lens; // Focal X/Y, centre X/Y
  vec4 eyeAndMeshScale;
  vec4 billboardX, billboardY, billboardZ;
  vec4 billboardProjection; // Native final projection, then source-to-physical Z scale
};
uniform vec2 viewportScale;
uniform vec2 depthMap; // Lower view Z and scale to window depth
uniform int projectionKind; // Primary mesh, tube, Primary billboard
uniform int centreSide; // Zero for the unfiltered banks, -1/+1 for centre mesh0/mesh4
uniform float centreColumn;
uniform sampler2D nodeMatrices; // Six texels per node: basis rows, translation and visibility, unused, UV offset
vec2 uvShift = vec2(0.0);
vec3 corner0, corner1, corner2, corner3, eyePoint;
out vec2 uv;
out vec4 tint;

bool positive(float value) {
  return value > 0.0 && !isinf(value);
}

float viewDepth(vec3 point) {
  return dot(viewZ, vec4(point, 1.0));
}

float meshDepth(float viewZ) {
  return viewZ * eyeAndMeshScale.w - position.w;
}

bool poseNode() {
  corner0 = position.xyz;
  corner1 = peer0.xyz;
  corner2 = peer1;
  corner3 = peer2;
  eyePoint = eyeAndMeshScale.xyz;
  if (nodeIndex < 0.0) return true;
  int row = int(nodeIndex);
  vec3 a = texelFetch(nodeMatrices, ivec2(0, row), 0).xyz;
  vec3 b = texelFetch(nodeMatrices, ivec2(1, row), 0).xyz;
  vec3 c = texelFetch(nodeMatrices, ivec2(2, row), 0).xyz;
  vec4 d = texelFetch(nodeMatrices, ivec2(3, row), 0);
  if (d.w < 0.5) return false;
  // The eye in node space follows the camera, so the shader inverts the pose instead of a per-frame upload.
  mat3 basis = mat3(a, b, c);
  if (!(abs(determinant(basis)) > 1e-18)) return false;
  eyePoint = inverse(basis) * (eyeAndMeshScale.xyz - d.xyz);
  uvShift = texelFetch(nodeMatrices, ivec2(5, row), 0).xy;
  corner0 = corner0.x * a + corner0.y * b + corner0.z * c + d.xyz;
  corner1 = corner1.x * a + corner1.y * b + corner1.z * c + d.xyz;
  corner2 = corner2.x * a + corner2.y * b + corner2.z * c + d.xyz;
  corner3 = corner3.x * a + corner3.y * b + corner3.z * c + d.xyz;
  return true;
}

bool projectResident(out vec4 screen) {
  if (projectionKind == 3) {
    vec3 origin = position.xyz;
    if (nodeIndex >= 0.0) {
      if (!poseNode()) return false;
      origin = corner0;
    }
    float z = dot(billboardZ, vec4(origin, 1.0));
    float za = (z - peer0.x) * billboardProjection.z;
    float zb = (z - peer0.y) * billboardProjection.z;
    if (!positive(za) || !positive(zb)) return false;
    bool top = peer0.w > 0.0;
    float own = top ? zb : za;
    float crossed = top ? za : zb;
    float x = dot(billboardX, vec4(origin, 1.0)) + position.w;
    float y = dot(billboardY, vec4(origin, 1.0)) + (top ? -peer0.z : peer0.z);
    screen = vec4(lens.zw + vec2(x, -y) * billboardProjection.xy / vec2(own, crossed),
                  own / billboardProjection.w, 0.25 / own);
    return true;
  }
  if ((centreSide < 0 && peer0.w >= centreColumn) ||
      (centreSide > 0 && peer0.w < centreColumn)) return false;
  if (!poseNode()) return false;
  vec4 world = vec4(corner0, 1.0);
  float z = dot(viewZ, world);
  float z0 = viewDepth(corner1), z1 = viewDepth(corner2), z2 = viewDepth(corner3);
  // Mesh fans drop individual triangles. Tube quads drop both triangles
  // together if any of their four corners lies behind the camera.
  if (!positive(z) || !positive(z0) || !positive(z1) || !positive(z2)) return false;
  vec2 xy = vec2(dot(viewX, world), -dot(viewY, world)) * lens.xy / z + lens.zw;
  if (projectionKind == 2) {
    screen = vec4(xy, z - position.w, 1.0 / z);
    return true;
  }
  if (!(dot(facingPlane, vec4(eyePoint, 1.0)) > 0.0)) return false;
  float nativeZ = meshDepth(z);
  if (!positive(nativeZ) || !positive(meshDepth(z0)) || !positive(meshDepth(z1)) ||
      !positive(meshDepth(z2))) return false;
  screen = vec4(xy, nativeZ / eyeAndMeshScale.w, 0.25 / nativeZ);
  return true;
}

void main() {
  vec4 screen;
  bool shown = projectResident(screen);
  uv = texcoord + uvShift;
  tint = diffuse;
  if (!shown) {
    // Identical out-of-clip position on every corner rejects the primitive.
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    return;
  }
  float w = 1.0 / screen.w;
  vec2 xy = screen.xy * viewportScale + vec2(-1.0, 1.0);
  float z = (screen.z - depthMap.x) * depthMap.y;
  gl_Position = vec4(xy * w, (2.0 * z - 1.0) * w, w);
}
)glsl";

// Branch-1 sprites, one instance each. The pose slot places the origin; the quad is rebuilt from the camera
// exactly as makeSceneSpriteQuad (0x0047D158..0x0047D81B and 0x0047A565) does on the CPU.
inline constexpr std::string_view kHardwareSpriteInstanceVertex = R"glsl(
layout(location = 0) in vec4 spriteNode;  // Pose slot and half extents a, b, h
layout(location = 1) in vec4 spriteImage; // Image offset X and Y, width and height in pixels
layout(location = 2) in vec4 spriteUv;    // U and V of native corners P0..P3
layout(std140) uniform Camera {
  vec4 viewX, viewY, viewZ;
  vec4 lens; // Focal X/Y, centre X/Y
  vec4 eyeAndMeshScale;
  vec4 billboardX, billboardY, billboardZ;
  vec4 billboardProjection; // Native final projection, then source-to-physical Z scale
};
uniform vec2 viewportScale;
uniform vec2 depthMap;
uniform sampler2D nodeMatrices;
out vec2 uv;
out vec4 tint;

bool positive(float value) {
  return value > 0.0 && !isinf(value);
}

void main() {
  tint = vec4(1.0);
  uv = vec2(0.0);
  gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
  int row = int(spriteNode.x);
  vec4 d = texelFetch(nodeMatrices, ivec2(3, row), 0);
  if (d.w < 0.5) return;
  vec4 origin = vec4(d.xyz, 1.0);
  float ha = spriteNode.y, hb = spriteNode.z, hh = spriteNode.w;
  float z = dot(billboardZ, origin);
  float za = (z - ha) * billboardProjection.z;
  float zb = (z - hb) * billboardProjection.z;
  if (!positive(za) || !positive(zb)) return;
  float x = dot(billboardX, origin), y = dot(billboardY, origin);
  vec2 scale = billboardProjection.xy;
  float sx0 = lens.z + (x - ha) * scale.x / za, sx1 = lens.z + (x - hb) * scale.x / zb;
  float sx2 = lens.z + (x + hb) * scale.x / zb, sx3 = lens.z + (x + ha) * scale.x / za;
  float sy0 = lens.w - (y + 2.0 * hh) * scale.y / zb, sy1 = lens.w - y * scale.y / za;
  float a0 = (sx0 + sx1 + sx2 + sx3) * 0.25 + spriteImage.x;
  float a1 = sy1 - spriteImage.y;
  float a2 = sx2 - sx1, a3 = sx3 - sx0, a4 = sy1 - sy0;
  float w = spriteImage.z, h = spriteImage.w;
  float y0 = (a1 - h * 0.5 - a4 * 0.5) + h * 0.25;
  // Triangles {0,3,2} and {0,2,1} of the native quad.
  int v = gl_VertexID % 6;
  int corner = v == 0 || v == 3 ? 0 : (v == 1 ? 3 : (v == 5 ? 1 : 2));
  float cx = a0 - w * 0.5, cy = y0, depth = zb;
  vec2 coord = vec2(spriteUv.x, spriteUv.y);
  if (corner == 0) { cx -= a2 * 0.5; }
  else if (corner == 1) { cx -= a3 * 0.5; cy += a4; depth = za; coord = vec2(spriteUv.x, spriteUv.w); }
  else if (corner == 2) { cx += a3 * 0.5; cy += a4; depth = za; coord = vec2(spriteUv.z, spriteUv.w); }
  else { cx += a2 * 0.5; coord = vec2(spriteUv.z, spriteUv.y); }
  uv = coord;
  float rhw = 0.25 / depth;
  float wInv = 1.0 / rhw;
  vec2 xy = vec2(cx, cy) * viewportScale + vec2(-1.0, 1.0);
  float zz = (depth / billboardProjection.w - depthMap.x) * depthMap.y;
  gl_Position = vec4(xy * wInv, (2.0 * zz - 1.0) * wInv, wInv);
}
)glsl";

inline constexpr std::string_view kHardwareMeshFragment = R"glsl(
uniform sampler2D surfaceImage;
uniform sampler2D occlusionDepth;
uniform int checkOcclusion;
uniform int selectTextureAlpha;
uniform float alphaReference;
in vec2 uv;
in vec4 tint;
layout(location = 0) out vec4 colour;
layout(location = 1) out uint pipeDepth;
void main() {
  if (checkOcclusion != 0 &&
      gl_FragCoord.z >= texelFetch(occlusionDepth, ivec2(gl_FragCoord.xy), 0).r) discard;
  vec4 source = texture(surfaceImage, uv);
  colour = source * tint;
  if (selectTextureAlpha != 0) colour.a = source.a;
  if (alphaReference >= 0.0 && colour.a <= alphaReference) discard;
  pipeDepth = floatBitsToUint(gl_FragCoord.z);
}
)glsl";

inline constexpr std::string_view kHardwareSpriteFragment = R"glsl(
uniform sampler2D atlas;
uniform sampler2D scenery;
uniform highp usampler2D pipes;
uniform sampler2D beforeFluid;
uniform sampler2D afterFluid;
uniform sampler2D brickDepth;
uniform sampler2D brickColour;
uniform sampler2D lattice;
uniform usampler2D collision;
uniform sampler2D visibility;
uniform ivec4 spriteState; // Mirror U, mirror V, has attachment, depth mode
uniform ivec4 frameBox;
uniform vec4 placement;
uniform vec4 atlasUv;
uniform vec4 plane;
uniform vec4 tintStrength;
uniform vec2 depthMap;
uniform float originDepth;
uniform int height;
uniform int ringCount;
uniform int patchFluid;
uniform int requireVisibility;
uniform vec3 eye;
uniform vec3 rayOrigin;
uniform vec3 rayDx;
uniform vec3 rayDy;
out vec4 colour;

vec3 ringVertex(int ring, int step, int outer) {
  return texelFetch(lattice, ivec2((step & 31) * 2 + outer, ring), 0).xyz;
}

bool insideTerrain(vec2 centre, float z) {
  if (ringCount < 2) return false;
  vec3 p = eye + z * (rayOrigin + centre.x * rayDx + centre.y * rayDy);
  if (!(p.y >= 0.0 && p.y < float(textureSize(collision, 0).y))) return false;
  int lo = 0, hi = ringCount - 1;
  while (hi - lo > 1) {
    int mid = (lo + hi) / 2;
    if (ringVertex(mid, 0, 0).y <= p.y) lo = mid;
    else hi = mid;
  }
  float bottom = ringVertex(lo, 0, 0).y, top = ringVertex(hi, 0, 0).y;
  if (!(top > bottom && p.y >= bottom && p.y <= top)) return false;
  float v = (p.y - bottom) / (top - bottom);
  float turns = atan(-p.x, p.z) / 6.28318530718;
  int sector = min(31, int(fract(turns) * 32.0));
  vec2 a = mix(ringVertex(lo, sector, 0).xz, ringVertex(hi, sector, 0).xz, v);
  vec2 b = mix(ringVertex(lo, sector + 1, 0).xz, ringVertex(hi, sector + 1, 0).xz, v);
  float det = a.x * b.y - a.y * b.x;
  if (abs(det) < 1.0e-12) return false;
  float wa = (p.x * b.y - p.z * b.x) / det;
  float wb = (a.x * p.z - a.y * p.x) / det;
  if (!(wa + wb > 0.0)) return false;
  float u = clamp(wb / (wa + wb), 0.0, 1.0);
  vec2 c = mix(ringVertex(lo, sector, 1).xz, ringVertex(hi, sector, 1).xz, v);
  vec2 d = mix(ringVertex(lo, sector + 1, 1).xz, ringVertex(hi, sector + 1, 1).xz, v);
  vec2 inner = mix(a, b, u), delta = mix(c, d, u) - inner;
  float lengthSquared = dot(delta, delta);
  if (!(lengthSquared > 0.0)) return false;
  float layer = dot(p.xz - inner, delta) / lengthSquared;
  int column = (sector * 8 + int(u * 8.0)) & 255;
  uvec2 cell = texelFetch(collision, ivec2(column, int(p.y)), 0).rg;
  float outer = uintBitsToFloat(cell.y);
  return outer > 0.0 && layer >= 0.0 && layer <= outer && (cell.x & 0x401u) != 0u;
}

vec4 sampleBody(vec2 logical) {
  if (any(lessThan(logical, placement.xy)) || any(greaterThanEqual(logical, placement.zw)))
    return vec4(0.0);
  vec2 uv = (logical - placement.xy) / (placement.zw - placement.xy);
  if (spriteState.x != 0) uv.x = 1.0 - uv.x;
  if (spriteState.y != 0) uv.y = 1.0 - uv.y;
  vec2 source = (atlasUv.xy + uv * (atlasUv.zw - atlasUv.xy)) * vec2(textureSize(atlas, 0));
  return texelFetch(atlas, clamp(ivec2(floor(source)), frameBox.xy, frameBox.zw - 1), 0);
}

void main() {
  ivec2 pixel = ivec2(gl_FragCoord.xy);
  vec2 logical = vec2(pixel.x, height - 1 - pixel.y);
  vec2 centre = logical + 0.5;
  vec4 body = sampleBody(logical);
  if (body.a <= 239.0 / 255.0 && spriteState.z == 0) discard;
  int mode = spriteState.w;
  if (requireVisibility != 0 && texelFetch(visibility, ivec2(0), 0).r == 0.0) discard;
  bool origin = mode == 2 || mode == 3;
  float denominator = plane.y + dot(plane.zw, centre);
  if (!origin && !(denominator > 0.0 && plane.x > 0.0)) discard;
  float z = origin ? originDepth : plane.x / denominator;
  float depth = (z - depthMap.x) * depthMap.y;
  float scene = texelFetch(scenery, pixel, 0).r;
  if (patchFluid != 0 && (mode == 1 || mode == 2 || mode == 5) &&
      scene == texelFetch(afterFluid, pixel, 0).r)
    scene = texelFetch(beforeFluid, pixel, 0).r;
  if (depth >= scene) discard;
  if (!origin && mode != 4 && depth >= uintBitsToFloat(texelFetch(pipes, pixel, 0).r)) discard;
  if (body.a > 239.0 / 255.0 && (origin || !insideTerrain(centre, z))) {
    // The sprite's lighting is an integer multiply before additive effects.
    vec3 rgb = floor((body.rgb * 255.0 * tintStrength.rgb + 0.001) / 255.0);
    colour = vec4(floor(rgb * tintStrength.a + 0.5) / 255.0, 1.0);
  } else if (spriteState.z != 0) {
    depth = texelFetch(brickDepth, pixel, 0).r;
    if (depth >= 1.0) discard;
    colour = vec4(texelFetch(brickColour, pixel, 0).rgb, 1.0);
  } else {
    discard;
  }
  if (mode == 5) colour = vec4(1.0);
  gl_FragDepth = depth;
}
)glsl";

inline constexpr std::string_view kHardwareVisibilityFragment = R"glsl(
uniform sampler2D coverage;
uniform ivec4 bounds;
out float visible;
void main() {
  visible = 0.0;
  for (int y = bounds.y; y < bounds.w; ++y) {
    for (int x = bounds.x; x < bounds.z; ++x) {
      if (texelFetch(coverage, ivec2(x, y), 0).r == 0.0) continue;
      visible = 1.0;
      return;
    }
  }
}
)glsl";

inline constexpr std::string_view kHardwareSkyFragment = R"glsl(
uniform sampler2D sceneColour;
uniform sampler2D sceneDepth;
out vec4 colour;
void main() {
  ivec2 pixel = ivec2(gl_FragCoord.xy);
  colour = texelFetch(sceneColour, pixel, 0);
  if (texelFetch(sceneDepth, pixel, 0).r == 1.0 && all(equal(colour.rgb, vec3(0.0))))
    colour.rgb = vec3(4.0, 8.0, 24.0) / 255.0;
}
)glsl";

}  // namespace webo::app
