#include "mods/glb_parse.hpp"

#include "files/tree_archive.hpp"
#include "mods/png_texture.hpp"

#include <algorithm>
#include <bit>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iterator>
#include <utility>

namespace vexxed::glb_detail {
namespace {

constexpr std::uint32_t kGlbMagic = 0x46546C67u;
constexpr std::uint32_t kChunkJson = 0x4E4F534Au;
constexpr std::uint32_t kChunkBin = 0x004E4942u;

std::uint32_t ReadU32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}
std::uint16_t ReadU16(const std::uint8_t* p) {
  return static_cast<std::uint16_t>(p[0] | (static_cast<std::uint16_t>(p[1]) << 8));
}
float ReadF32(const std::uint8_t* p) { return std::bit_cast<float>(ReadU32(p)); }

void PutBig32(Bytes& out, std::uint32_t v) {
  for (int s = 24; s >= 0; s -= 8)
    out.push_back(static_cast<std::uint8_t>(v >> s));
}

std::string Lower(std::string s) {
  for (char& ch : s)
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return s;
}

Mat4 FromTrs(const std::array<float, 3>& t, const std::array<float, 4>& q, const std::array<float, 3>& s) {
  const float x = q[0], y = q[1], z = q[2], w = q[3];
  const float xx = x * x, yy = y * y, zz = z * z;
  const float xy = x * y, xz = x * z, yz = y * z;
  const float wx = w * x, wy = w * y, wz = w * z;
  return {
      (1 - 2 * (yy + zz)) * s[0], 2 * (xy + wz) * s[0], 2 * (xz - wy) * s[0], 0,
      2 * (xy - wz) * s[1], (1 - 2 * (xx + zz)) * s[1], 2 * (yz + wx) * s[1], 0,
      2 * (xz + wy) * s[2], 2 * (yz - wx) * s[2], (1 - 2 * (xx + yy)) * s[2], 0,
      t[0], t[1], t[2], 1,
  };
}

Mat4 NodeLocalMat(const json& node) {
  if (node.contains("matrix") && node["matrix"].is_array() && node["matrix"].size() == 16) {
    Mat4 m{};
    for (std::size_t i = 0; i < 16; ++i)
      m[i] = node["matrix"][i].get<float>();
    return m;
  }
  std::array<float, 3> t{0, 0, 0}, s{1, 1, 1};
  std::array<float, 4> r{0, 0, 0, 1};
  if (node.contains("translation") && node["translation"].is_array() && node["translation"].size() == 3)
    for (int i = 0; i < 3; ++i)
      t[i] = node["translation"][i].get<float>();
  if (node.contains("rotation") && node["rotation"].is_array() && node["rotation"].size() == 4)
    for (int i = 0; i < 4; ++i)
      r[i] = node["rotation"][i].get<float>();
  if (node.contains("scale") && node["scale"].is_array() && node["scale"].size() == 3)
    for (int i = 0; i < 3; ++i)
      s[i] = node["scale"][i].get<float>();
  return FromTrs(t, r, s);
}

std::size_t TypeComponents(const std::string& type) {
  if (type == "SCALAR") return 1;
  if (type == "VEC2") return 2;
  if (type == "VEC3") return 3;
  if (type == "VEC4") return 4;
  if (type == "MAT4") return 16;
  return 0;
}

std::size_t ComponentSize(int comp) {
  switch (comp) {
  case 5120:
  case 5121: return 1;
  case 5122:
  case 5123: return 2;
  case 5125:
  case 5126: return 4;
  default: return 0;
  }
}

} // namespace

void PutBig16(Bytes& out, std::uint16_t v) {
  out.push_back(static_cast<std::uint8_t>(v >> 8));
  out.push_back(static_cast<std::uint8_t>(v));
}

void PutBigFloat(Bytes& out, float v) { PutBig32(out, std::bit_cast<std::uint32_t>(v)); }

Mat4 IdentityMat() { return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; }

Mat4 MultiplyMat(const Mat4& a, const Mat4& b) {
  Mat4 out{};
  for (int col = 0; col < 4; ++col)
    for (int row = 0; row < 4; ++row) {
      float sum = 0;
      for (int k = 0; k < 4; ++k)
        sum += a[k * 4 + row] * b[col * 4 + k];
      out[col * 4 + row] = sum;
    }
  return out;
}

std::optional<Mat4> InvertMat(const Mat4& m) {
  double inv[16];
  const auto a = [&](int i) { return static_cast<double>(m[i]); };
  inv[0] = a(5) * a(10) * a(15) - a(5) * a(11) * a(14) - a(9) * a(6) * a(15) + a(9) * a(7) * a(14) + a(13) * a(6) * a(11) - a(13) * a(7) * a(10);
  inv[4] = -a(4) * a(10) * a(15) + a(4) * a(11) * a(14) + a(8) * a(6) * a(15) - a(8) * a(7) * a(14) - a(12) * a(6) * a(11) + a(12) * a(7) * a(10);
  inv[8] = a(4) * a(9) * a(15) - a(4) * a(11) * a(13) - a(8) * a(5) * a(15) + a(8) * a(7) * a(13) + a(12) * a(5) * a(11) - a(12) * a(7) * a(9);
  inv[12] = -a(4) * a(9) * a(14) + a(4) * a(10) * a(13) + a(8) * a(5) * a(14) - a(8) * a(6) * a(13) - a(12) * a(5) * a(10) + a(12) * a(6) * a(9);
  inv[1] = -a(1) * a(10) * a(15) + a(1) * a(11) * a(14) + a(9) * a(2) * a(15) - a(9) * a(3) * a(14) - a(13) * a(2) * a(11) + a(13) * a(3) * a(10);
  inv[5] = a(0) * a(10) * a(15) - a(0) * a(11) * a(14) - a(8) * a(2) * a(15) + a(8) * a(3) * a(14) + a(12) * a(2) * a(11) - a(12) * a(3) * a(10);
  inv[9] = -a(0) * a(9) * a(15) + a(0) * a(11) * a(13) + a(8) * a(1) * a(15) - a(8) * a(3) * a(13) - a(12) * a(1) * a(11) + a(12) * a(3) * a(9);
  inv[13] = a(0) * a(9) * a(14) - a(0) * a(10) * a(13) - a(8) * a(1) * a(14) + a(8) * a(2) * a(13) + a(12) * a(1) * a(10) - a(12) * a(2) * a(9);
  inv[2] = a(1) * a(6) * a(15) - a(1) * a(7) * a(14) - a(5) * a(2) * a(15) + a(5) * a(3) * a(14) + a(13) * a(2) * a(7) - a(13) * a(3) * a(6);
  inv[6] = -a(0) * a(6) * a(15) + a(0) * a(7) * a(14) + a(4) * a(2) * a(15) - a(4) * a(3) * a(14) - a(12) * a(2) * a(7) + a(12) * a(3) * a(6);
  inv[10] = a(0) * a(5) * a(15) - a(0) * a(7) * a(13) - a(4) * a(1) * a(15) + a(4) * a(3) * a(13) + a(12) * a(1) * a(7) - a(12) * a(3) * a(5);
  inv[14] = -a(0) * a(5) * a(14) + a(0) * a(6) * a(13) + a(4) * a(1) * a(14) - a(4) * a(2) * a(13) - a(12) * a(1) * a(6) + a(12) * a(2) * a(5);
  inv[3] = -a(1) * a(6) * a(11) + a(1) * a(7) * a(10) + a(5) * a(2) * a(11) - a(5) * a(3) * a(10) - a(9) * a(2) * a(7) + a(9) * a(3) * a(6);
  inv[7] = a(0) * a(6) * a(11) - a(0) * a(7) * a(10) - a(4) * a(2) * a(11) + a(4) * a(3) * a(10) + a(8) * a(2) * a(7) - a(8) * a(3) * a(6);
  inv[11] = -a(0) * a(5) * a(11) + a(0) * a(7) * a(9) + a(4) * a(1) * a(11) - a(4) * a(3) * a(9) - a(8) * a(1) * a(7) + a(8) * a(3) * a(5);
  inv[15] = a(0) * a(5) * a(10) - a(0) * a(6) * a(9) - a(4) * a(1) * a(10) + a(4) * a(2) * a(9) + a(8) * a(1) * a(6) - a(8) * a(2) * a(5);
  const double det = a(0) * inv[0] + a(1) * inv[4] + a(2) * inv[8] + a(3) * inv[12];
  if (std::abs(det) < 1e-12)
    return std::nullopt;
  Mat4 out{};
  for (int i = 0; i < 16; ++i)
    out[i] = static_cast<float>(inv[i] / det);
  return out;
}

float Upper3x3Det(const Mat4& m) {
  return m[0] * (m[5] * m[10] - m[9] * m[6]) - m[4] * (m[1] * m[10] - m[9] * m[2]) + m[8] * (m[1] * m[6] - m[5] * m[2]);
}

Mat4 NormalMat(const Mat4& m) {
  if (const auto inv = InvertMat(m)) {
    return {(*inv)[0], (*inv)[4], (*inv)[8], 0, (*inv)[1], (*inv)[5], (*inv)[9], 0,
            (*inv)[2], (*inv)[6], (*inv)[10], 0, 0, 0, 0, 1};
  }
  return m;
}

Vector TransformPoint(const Mat4& m, const Vector& p) {
  return {m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12],
          m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
          m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14]};
}

Vector TransformDir(const Mat4& m, const Vector& v) {
  return {m[0] * v[0] + m[4] * v[1] + m[8] * v[2],
          m[1] * v[0] + m[5] * v[1] + m[9] * v[2],
          m[2] * v[0] + m[6] * v[1] + m[10] * v[2]};
}

Vector NormalizeOrUp(const Vector& v) {
  const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  return len > 1e-6f ? Vector{v[0] / len, v[1] / len, v[2] / len} : Vector{0, 1, 0};
}

Mat4 BoneRestToBoneMatrix(const Character::Bone& bone) {
  using namespace vector_math;
  std::array<float, 4> q = bone.restTurn;
  const float len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
  if (len > 0)
    for (float& c : q)
      c /= len;
  else
    q = {0, 0, 0, 1};
  const auto turnBy = [&](const Vector& v) {
    const Vector axis{q[0], q[1], q[2]};
    const Vector side = Cross(axis, v) * 2.0f;
    return v + side * q[3] + Cross(axis, side);
  };
  const Vector cx = turnBy({1, 0, 0});
  const Vector cy = turnBy({0, 1, 0});
  const Vector cz = turnBy({0, 0, 1});
  const Vector mv = turnBy(bone.restMove);
  return {cx[0], cx[1], cx[2], 0, cy[0], cy[1], cy[2], 0, cz[0], cz[1], cz[2], 0, mv[0], mv[1], mv[2], 1};
}

std::optional<GlbDocument> GlbDocument::Parse(std::span<const std::uint8_t> bytes, std::string& error) {
  if (bytes.size() < 20) {
    error = "GLB file is too short";
    return std::nullopt;
  }
  if (ReadU32(bytes.data()) != kGlbMagic || ReadU32(bytes.data() + 4) != 2) {
    error = "not a glTF 2.0 binary (.glb) file";
    return std::nullopt;
  }
  const std::uint32_t totalLen = ReadU32(bytes.data() + 8);
  if (totalLen > bytes.size()) {
    error = "GLB file is truncated";
    return std::nullopt;
  }
  std::size_t at = 12;
  std::span<const std::uint8_t> jsonChunk, binChunk;
  while (at + 8 <= totalLen) {
    const std::uint32_t chunkLen = ReadU32(bytes.data() + at);
    const std::uint32_t chunkType = ReadU32(bytes.data() + at + 4);
    at += 8;
    if (chunkLen > totalLen - at) {
      error = "GLB chunk extends past end of file";
      return std::nullopt;
    }
    if (chunkType == kChunkJson && jsonChunk.empty())
      jsonChunk = bytes.subspan(at, chunkLen);
    else if (chunkType == kChunkBin && binChunk.empty())
      binChunk = bytes.subspan(at, chunkLen);
    at += chunkLen;
  }
  if (jsonChunk.empty()) {
    error = "GLB has no JSON chunk";
    return std::nullopt;
  }
  json parsed = json::parse(jsonChunk.begin(), jsonChunk.end(), nullptr, false);
  if (parsed.is_discarded() || !parsed.is_object()) {
    error = "GLB JSON chunk is invalid";
    return std::nullopt;
  }
  return GlbDocument{std::move(parsed), binChunk};
}

std::optional<std::span<const std::uint8_t>> GlbDocument::ViewBytes(std::size_t viewIndex, std::size_t& stride) const {
  if (!doc.contains("bufferViews") || !doc["bufferViews"].is_array() || viewIndex >= doc["bufferViews"].size())
    return std::nullopt;
  const auto& bv = doc["bufferViews"][viewIndex];
  const std::size_t offset = bv.value("byteOffset", std::size_t{0});
  const std::size_t length = bv.value("byteLength", std::size_t{0});
  stride = bv.value("byteStride", std::size_t{0});
  if (offset > bin.size() || length > bin.size() - offset)
    return std::nullopt;
  return bin.subspan(offset, length);
}

bool GlbDocument::ReadFloats(std::size_t accessorIdx, std::size_t expectedComps, std::vector<float>& out,
                             std::size_t& count) const {
  if (!doc.contains("accessors") || !doc["accessors"].is_array() || accessorIdx >= doc["accessors"].size())
    return false;
  const auto& acc = doc["accessors"][accessorIdx];
  const int comp = acc.value("componentType", 0);
  const std::size_t comps = TypeComponents(acc.value("type", std::string{}));
  const std::size_t elemSize = ComponentSize(comp);
  if (comps != expectedComps || elemSize == 0)
    return false;
  count = acc.value("count", std::size_t{0});
  const bool normalized = acc.value("normalized", false);
  if (!acc.contains("bufferView")) {
    out.assign(count * comps, 0.f);
    return true;
  }
  std::size_t stride = 0;
  const auto view = ViewBytes(acc["bufferView"].get<std::size_t>(), stride);
  if (!view)
    return false;
  const std::size_t accOffset = acc.value("byteOffset", std::size_t{0});
  const std::size_t step = stride ? stride : comps * elemSize;
  if (count > 0 && (accOffset >= view->size() || (count - 1) * step + comps * elemSize > view->size() - accOffset))
    return false;
  out.resize(count * comps);
  for (std::size_t i = 0; i < count; ++i) {
    const std::uint8_t* p = view->data() + accOffset + i * step;
    for (std::size_t c = 0; c < comps; ++c) {
      const std::uint8_t* q = p + c * elemSize;
      float val = 0;
      switch (comp) {
      case 5126: val = ReadF32(q); break;
      case 5121: val = normalized ? static_cast<float>(q[0]) / 255.f : static_cast<float>(q[0]); break;
      case 5120: {
        const int s = static_cast<std::int8_t>(q[0]);
        val = normalized ? std::max(static_cast<float>(s) / 127.f, -1.f) : static_cast<float>(s);
        break;
      }
      case 5123: val = normalized ? static_cast<float>(ReadU16(q)) / 65535.f : static_cast<float>(ReadU16(q)); break;
      case 5122: {
        const int s = static_cast<std::int16_t>(ReadU16(q));
        val = normalized ? std::max(static_cast<float>(s) / 32767.f, -1.f) : static_cast<float>(s);
        break;
      }
      case 5125: val = static_cast<float>(ReadU32(q)); break;
      }
      out[i * comps + c] = std::isfinite(val) ? val : 0.f;
    }
  }
  return true;
}

bool GlbDocument::ReadInts(std::size_t accessorIdx, std::size_t expectedComps, std::vector<std::uint32_t>& out,
                           std::size_t& count) const {
  if (!doc.contains("accessors") || !doc["accessors"].is_array() || accessorIdx >= doc["accessors"].size())
    return false;
  const auto& acc = doc["accessors"][accessorIdx];
  const int comp = acc.value("componentType", 0);
  const std::size_t comps = TypeComponents(acc.value("type", std::string{}));
  const std::size_t elemSize = ComponentSize(comp);
  if (comps != expectedComps || (comp != 5121 && comp != 5123 && comp != 5125))
    return false;
  count = acc.value("count", std::size_t{0});
  if (!acc.contains("bufferView")) {
    out.assign(count * comps, 0);
    return true;
  }
  std::size_t stride = 0;
  const auto view = ViewBytes(acc["bufferView"].get<std::size_t>(), stride);
  if (!view)
    return false;
  const std::size_t accOffset = acc.value("byteOffset", std::size_t{0});
  const std::size_t step = stride ? stride : comps * elemSize;
  if (count > 0 && (accOffset >= view->size() || (count - 1) * step + comps * elemSize > view->size() - accOffset))
    return false;
  out.resize(count * comps);
  for (std::size_t i = 0; i < count; ++i) {
    const std::uint8_t* p = view->data() + accOffset + i * step;
    for (std::size_t c = 0; c < comps; ++c) {
      const std::uint8_t* q = p + c * elemSize;
      out[i * comps + c] = comp == 5121 ? q[0] : comp == 5123 ? ReadU16(q) : ReadU32(q);
    }
  }
  return true;
}

LoadedMaterials ReadGlbMaterials(const GlbDocument& glb, const std::filesystem::path& baseDir) {
  LoadedMaterials out;
  std::vector<std::optional<Texture>> decodedImages;
  if (glb.doc.contains("images") && glb.doc["images"].is_array()) {
    for (const auto& img : glb.doc["images"]) {
      std::optional<Texture> tex;
      std::string err;
      if (img.contains("bufferView") && img["bufferView"].is_number_unsigned()) {
        std::size_t unused = 0;
        if (const auto bytes = glb.ViewBytes(img["bufferView"].get<std::size_t>(), unused))
          tex = DecodePngTexture(*bytes, err);
      } else if (!baseDir.empty() && img.contains("uri") && img["uri"].is_string()) {
        const std::string uri = img["uri"].get<std::string>();
        if (uri.find("..") == std::string::npos && uri.find(':') == std::string::npos) {
          std::ifstream in(baseDir / uri, std::ios::binary);
          if (in) {
            Bytes fileBytes{std::istreambuf_iterator<char>(in), {}};
            tex = DecodePngTexture(fileBytes, err);
          }
        }
      }
      decodedImages.push_back(std::move(tex));
    }
  }

  std::vector<int> imageToFilm(decodedImages.size(), -1);
  const auto ensureImageFilm = [&](std::size_t imgIdx) -> int {
    if (imgIdx >= decodedImages.size() || !decodedImages[imgIdx])
      return -1;
    if (imageToFilm[imgIdx] < 0) {
      imageToFilm[imgIdx] = static_cast<int>(out.textures.size());
      out.textures.push_back(Film{{*decodedImages[imgIdx]}, 0});
      out.set.textureNames.push_back("glb_image_" + std::to_string(imgIdx));
    }
    return imageToFilm[imgIdx];
  };

  std::vector<int> gltfTexToFilm;
  if (glb.doc.contains("textures") && glb.doc["textures"].is_array()) {
    for (const auto& texObj : glb.doc["textures"]) {
      int filmIdx = -1;
      if (texObj.contains("source") && texObj["source"].is_number_unsigned())
        filmIdx = ensureImageFilm(texObj["source"].get<std::size_t>());
      gltfTexToFilm.push_back(filmIdx);
    }
  }

  const auto addSolidFilm = [&](std::array<std::uint8_t, 4> rgba) -> int {
    const int idx = static_cast<int>(out.textures.size());
    out.textures.push_back(Film{{SolidColorTexture(rgba)}, 0});
    out.set.textureNames.push_back("glb_solid_" + std::to_string(idx));
    return idx;
  };

  if (glb.doc.contains("materials") && glb.doc["materials"].is_array()) {
    for (const auto& mat : glb.doc["materials"]) {
      MaterialSet::Material m;
      m.twoSided = mat.value("doubleSided", false);
      const std::string alphaMode = mat.value("alphaMode", std::string("OPAQUE"));
      if (alphaMode == "MASK")
        m.blending = MaterialSet::Blending::Holes;
      else if (alphaMode == "BLEND")
        m.blending = MaterialSet::Blending::Transparent;

      std::array<std::uint8_t, 4> factor{255, 255, 255, 255};
      int baseFilm = -1, baseCoord = 0;
      if (mat.contains("pbrMetallicRoughness") && mat["pbrMetallicRoughness"].is_object()) {
        const auto& pbr = mat["pbrMetallicRoughness"];
        if (pbr.contains("baseColorFactor") && pbr["baseColorFactor"].is_array() && pbr["baseColorFactor"].size() == 4) {
          for (int c = 0; c < 4; ++c)
            factor[c] = static_cast<std::uint8_t>(std::lround(std::clamp(pbr["baseColorFactor"][c].get<float>(), 0.f, 1.f) * 255.f));
        }
        if (pbr.contains("baseColorTexture") && pbr["baseColorTexture"].is_object()) {
          const auto idx = pbr["baseColorTexture"].value("index", std::size_t{0});
          baseCoord = std::clamp(pbr["baseColorTexture"].value("texCoord", 0), 0, 1);
          if (idx < gltfTexToFilm.size())
            baseFilm = gltfTexToFilm[idx];
        }
      }

      bool restoredLayers = false;
      if (mat.contains("extras") && mat["extras"].is_object() && mat["extras"].contains("layers") &&
          mat["extras"]["layers"].is_array()) {
        for (const auto& entry : mat["extras"]["layers"]) {
          if (!entry.is_array() || entry.size() < 6)
            continue;
          MaterialSet::Layer layer;
          layer.kind = static_cast<std::uint32_t>(std::lround(entry[0].get<float>()));
          const int texRef = static_cast<int>(std::lround(entry[1].get<float>()));
          layer.texture = (texRef >= 0 && static_cast<std::size_t>(texRef) < gltfTexToFilm.size()) ? gltfTexToFilm[texRef] : -1;
          layer.coordinates = std::clamp(static_cast<int>(std::lround(entry[2].get<float>())), 0, 1);
          layer.opacity = entry[3].get<float>();
          layer.scaleU = entry[4].get<float>();
          layer.scaleV = entry[5].get<float>();
          if (layer.texture >= 0) {
            m.layers.push_back(layer);
            restoredLayers = true;
          }
        }
      }

      if (!restoredLayers) {
        if (baseFilm >= 0) {
          MaterialSet::Layer layer;
          layer.texture = baseFilm;
          layer.coordinates = baseCoord;
          layer.kind = MaterialSet::Layer::kPicture;
          layer.opacity = static_cast<float>(factor[3]) / 255.f;
          m.layers.push_back(layer);
        } else {
          MaterialSet::Layer layer;
          layer.texture = addSolidFilm(factor);
          layer.kind = MaterialSet::Layer::kPicture;
          m.layers.push_back(layer);
        }
        if (mat.contains("emissiveTexture") && mat["emissiveTexture"].is_object()) {
          const auto idx = mat["emissiveTexture"].value("index", std::size_t{0});
          const int coord = std::clamp(mat["emissiveTexture"].value("texCoord", 0), 0, 1);
          if (idx < gltfTexToFilm.size() && gltfTexToFilm[idx] >= 0 && gltfTexToFilm[idx] != baseFilm) {
            MaterialSet::Layer glow;
            glow.texture = gltfTexToFilm[idx];
            glow.coordinates = coord;
            glow.kind = MaterialSet::Layer::kGlow;
            m.layers.push_back(glow);
          }
        }
      }

      out.set.materials.push_back(std::move(m));
      out.baseFactors.push_back(factor);
      out.hasBaseTexture.push_back(baseFilm >= 0);
    }
  }

  if (out.set.materials.empty()) {
    MaterialSet::Material fallback;
    MaterialSet::Layer layer;
    layer.texture = addSolidFilm({255, 255, 255, 255});
    layer.kind = MaterialSet::Layer::kPicture;
    fallback.layers.push_back(layer);
    out.set.materials.push_back(std::move(fallback));
    out.baseFactors.push_back({255, 255, 255, 255});
    out.hasBaseTexture.push_back(false);
  }
  return out;
}

bool ExpandPrimitiveTriangles(const GlbDocument& glb, const json& prim, std::size_t vertexCount,
                              std::vector<std::array<std::uint32_t, 3>>& out) {
  const int mode = prim.value("mode", 4);
  if (mode != 4 && mode != 5 && mode != 6)
    return true;
  std::vector<std::uint32_t> indices;
  if (prim.contains("indices") && prim["indices"].is_number_unsigned()) {
    std::size_t count = 0;
    if (!glb.ReadInts(prim["indices"].get<std::size_t>(), 1, indices, count))
      return false;
  } else {
    indices.resize(vertexCount);
    for (std::size_t i = 0; i < vertexCount; ++i)
      indices[i] = static_cast<std::uint32_t>(i);
  }
  const auto valid = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
    return a < vertexCount && b < vertexCount && c < vertexCount && a != b && b != c && a != c;
  };
  if (mode == 4) {
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3)
      if (valid(indices[i], indices[i + 1], indices[i + 2]))
        out.push_back({indices[i], indices[i + 1], indices[i + 2]});
  } else if (mode == 5) {
    for (std::size_t i = 0; i + 2 < indices.size(); ++i) {
      const std::uint32_t a = indices[i];
      const std::uint32_t b = (i % 2 == 0) ? indices[i + 1] : indices[i + 2];
      const std::uint32_t c = (i % 2 == 0) ? indices[i + 2] : indices[i + 1];
      if (valid(a, b, c))
        out.push_back({a, b, c});
    }
  } else if (mode == 6) {
    for (std::size_t i = 1; i + 1 < indices.size(); ++i)
      if (valid(indices[0], indices[i], indices[i + 1]))
        out.push_back({indices[0], indices[i], indices[i + 1]});
  }
  return true;
}

void CollectMeshNodes(const json& doc, std::vector<MeshInstance>& out) {
  if (!doc.contains("nodes") || !doc["nodes"].is_array())
    return;
  const auto& nodes = doc["nodes"];
  std::vector<bool> active(nodes.size(), false);
  const auto visit = [&](auto&& self, std::size_t idx, const Mat4& parentMat, int depth) -> void {
    if (idx >= nodes.size() || depth > 64 || active[idx])
      return;
    active[idx] = true;
    const auto& node = nodes[idx];
    const Mat4 world = MultiplyMat(parentMat, NodeLocalMat(node));
    if (node.contains("mesh") && node["mesh"].is_number_unsigned()) {
      MeshInstance inst{node["mesh"].get<std::size_t>(), std::nullopt, world};
      if (node.contains("skin") && node["skin"].is_number_unsigned())
        inst.skinIndex = node["skin"].get<std::size_t>();
      out.push_back(inst);
    }
    if (node.contains("children") && node["children"].is_array()) {
      for (const auto& child : node["children"])
        if (child.is_number_unsigned())
          self(self, child.get<std::size_t>(), world, depth + 1);
    }
    active[idx] = false;
  };

  if (doc.contains("scenes") && doc["scenes"].is_array() && !doc["scenes"].empty()) {
    const std::size_t sceneIdx = std::min(doc.value("scene", std::size_t{0}), doc["scenes"].size() - 1);
    const auto& scene = doc["scenes"][sceneIdx];
    if (scene.contains("nodes") && scene["nodes"].is_array()) {
      for (const auto& root : scene["nodes"])
        if (root.is_number_unsigned())
          visit(visit, root.get<std::size_t>(), IdentityMat(), 0);
      return;
    }
  }
  for (std::size_t i = 0; i < nodes.size(); ++i)
    if (nodes[i].contains("mesh"))
      visit(visit, i, IdentityMat(), 0);
}

std::optional<std::size_t> ParseTargetNameIndex(const std::string& name) {
  const std::string low = Lower(name);
  if (low.starts_with("face_")) {
    try {
      const auto n = std::stoull(low.substr(5));
      if (n >= 1)
        return static_cast<std::size_t>(n - 1);
    } catch (...) {
    }
  }
  return std::nullopt;
}

std::optional<std::size_t> MatchJointName(const std::string& name, const std::vector<std::string>& boneNames,
                                          const Character& original) {
  const std::string low = Lower(name);
  for (std::size_t i = 0; i < boneNames.size() && i < original.bones.size(); ++i)
    if (Lower(boneNames[i]) == low)
      return i;
  if (low.starts_with("bone_") || low.starts_with("bone")) {
    const std::string rest = low.starts_with("bone_") ? low.substr(5) : low.substr(4);
    if (!rest.empty() && std::all_of(rest.begin(), rest.end(), [](unsigned char c) { return std::isdigit(c); })) {
      const auto idx = std::stoull(rest);
      if (idx < original.bones.size())
        return static_cast<std::size_t>(idx);
    }
  }
  const std::uint32_t crc = Crc32(name.data(), name.size());
  for (std::size_t i = 0; i < original.bones.size(); ++i)
    if (original.bones[i].nameCrc != 0 && original.bones[i].nameCrc == crc)
      return i;
  return std::nullopt;
}

} // namespace vexxed::glb_detail
