#include "mods/glb_loader.hpp"

#include "files/vector.hpp"
#include "mods/glb_parse.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <utility>

namespace vexxed {

using namespace glb_detail;

std::optional<GlbModel> LoadGlbModel(std::span<const std::uint8_t> glbBytes, std::string& error,
                                     const std::filesystem::path& baseDir) {
  const auto glb = GlbDocument::Parse(glbBytes, error);
  if (!glb)
    return std::nullopt;
  if (!glb->doc.contains("meshes") || !glb->doc["meshes"].is_array() || glb->doc["meshes"].empty()) {
    error = "GLB contains no meshes";
    return std::nullopt;
  }

  auto mats = ReadGlbMaterials(*glb, baseDir);
  GlbModel out;
  out.model.materials = std::move(mats.set.materials);
  out.model.textureNames = std::move(mats.set.textureNames);
  out.textures = std::move(mats.textures);

  std::vector<MeshInstance> instances;
  CollectMeshNodes(glb->doc, instances);
  if (instances.empty()) {
    for (std::size_t i = 0; i < glb->doc["meshes"].size(); ++i)
      instances.push_back({i, std::nullopt, IdentityMat()});
  }

  std::size_t totalTriangles = 0;
  for (const auto& inst : instances) {
    if (inst.meshIndex >= glb->doc["meshes"].size())
      continue;
    const auto& mesh = glb->doc["meshes"][inst.meshIndex];
    if (!mesh.contains("primitives") || !mesh["primitives"].is_array())
      continue;
    const Mat4 nrmMat = NormalMat(inst.world);
    const bool flipWinding = Upper3x3Det(inst.world) < 0.f;

    for (const auto& prim : mesh["primitives"]) {
      if (!prim.contains("attributes") || !prim["attributes"].contains("POSITION"))
        continue;
      const auto& attrs = prim["attributes"];
      std::vector<float> posData, nrmData, uv0Data, uv1Data, colData;
      std::size_t vCount = 0, nCount = 0, uv0Count = 0, uv1Count = 0, colCount = 0;
      if (!glb->ReadFloats(attrs["POSITION"].get<std::size_t>(), 3, posData, vCount) || vCount == 0)
        continue;
      const bool hasNrm = attrs.contains("NORMAL") && glb->ReadFloats(attrs["NORMAL"].get<std::size_t>(), 3, nrmData, nCount) && nCount == vCount;
      const bool hasUv0 = attrs.contains("TEXCOORD_0") && glb->ReadFloats(attrs["TEXCOORD_0"].get<std::size_t>(), 2, uv0Data, uv0Count) && uv0Count == vCount;
      const bool hasUv1 = attrs.contains("TEXCOORD_1") && glb->ReadFloats(attrs["TEXCOORD_1"].get<std::size_t>(), 2, uv1Data, uv1Count) && uv1Count == vCount;
      bool hasCol = false;
      std::size_t colComps = 4;
      if (attrs.contains("COLOR_0")) {
        const auto accIdx = attrs["COLOR_0"].get<std::size_t>();
        if (glb->ReadFloats(accIdx, 4, colData, colCount) && colCount == vCount) {
          hasCol = true;
          colComps = 4;
        } else if (glb->ReadFloats(accIdx, 3, colData, colCount) && colCount == vCount) {
          hasCol = true;
          colComps = 3;
        }
      }

      std::vector<std::array<std::uint32_t, 3>> tris;
      if (!ExpandPrimitiveTriangles(*glb, prim, vCount, tris) || tris.empty())
        continue;

      std::size_t matIdx = prim.value("material", std::size_t{0});
      if (matIdx >= out.model.materials.size())
        matIdx = 0;
      const bool isTransparent = out.model.materials[matIdx].blending == MaterialSet::Blending::Transparent;

      const auto getPos = [&](std::uint32_t i) {
        return TransformPoint(inst.world, {posData[i * 3], posData[i * 3 + 1], posData[i * 3 + 2]});
      };
      const auto getNrm = [&](std::uint32_t i, const Vector& fallback) {
        if (!hasNrm)
          return fallback;
        return NormalizeOrUp(TransformDir(nrmMat, {nrmData[i * 3], nrmData[i * 3 + 1], nrmData[i * 3 + 2]}));
      };
      const auto getCol = [&](std::uint32_t i) -> std::array<std::uint8_t, 4> {
        if (!hasCol)
          return {255, 255, 255, 255};
        const auto toU8 = [](float x) { return static_cast<std::uint8_t>(std::lround(std::clamp(x, 0.f, 1.f) * 255.f)); };
        return {toU8(colData[i * colComps]), toU8(colData[i * colComps + 1]), toU8(colData[i * colComps + 2]),
                colComps == 4 ? toU8(colData[i * colComps + 3]) : std::uint8_t{255}};
      };
      const auto getUv0 = [&](std::uint32_t i) -> std::array<float, 2> {
        return hasUv0 ? std::array<float, 2>{uv0Data[i * 2], uv0Data[i * 2 + 1]} : std::array<float, 2>{0, 0};
      };
      const auto getUv1 = [&](std::uint32_t i) -> std::array<float, 2> {
        return hasUv1 ? std::array<float, 2>{uv1Data[i * 2], uv1Data[i * 2 + 1]} : getUv0(i);
      };

      if (isTransparent) {
        for (auto tri : tris) {
          if (flipWinding)
            std::swap(tri[1], tri[2]);
          const Vector p0 = getPos(tri[0]), p1 = getPos(tri[1]), p2 = getPos(tri[2]);
          const Vector faceN = NormalizeOrUp(vector_math::Cross(
              {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]}, {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]}));
          Model::Triangle t;
          t.material = matIdx;
          const std::array<Vector, 3> ps{p0, p1, p2};
          for (std::size_t c = 0; c < 3; ++c) {
            t.corners[c].position = ps[c];
            t.corners[c].normal = getNrm(tri[c], faceN);
            t.corners[c].color = getCol(tri[c]);
            t.corners[c].coordinates = {getUv0(tri[c]), getUv1(tri[c])};
          }
          t.center = {(p0[0] + p1[0] + p2[0]) / 3.f, (p0[1] + p1[1] + p2[1]) / 3.f, (p0[2] + p1[2] + p2[2]) / 3.f};
          out.model.triangles.push_back(t);
          ++totalTriangles;
        }
        continue;
      }

      // Pack opaque / alpha-tested triangles into Model::Vertices sets (<= 65535 vertices per set).
      constexpr std::size_t kMaxSetVerts = 65532;
      std::size_t triCursor = 0;
      while (triCursor < tris.size()) {
        Model::Vertices vset;
        Model::Strips strip;
        strip.material = matIdx;
        strip.vertices = out.model.vertices.size();
        std::map<std::uint32_t, std::uint16_t> remap;
        std::vector<std::uint16_t> corners;

        while (triCursor < tris.size() && remap.size() + 3 <= kMaxSetVerts && corners.size() + 3 <= kMaxGxCorners) {
          auto tri = tris[triCursor++];
          if (flipWinding)
            std::swap(tri[1], tri[2]);
          const Vector p0 = getPos(tri[0]), p1 = getPos(tri[1]), p2 = getPos(tri[2]);
          const Vector faceN = NormalizeOrUp(vector_math::Cross(
              {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]}, {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]}));
          for (std::size_t c = 0; c < 3; ++c) {
            const std::uint32_t srcIdx = tri[c];
            auto [it, inserted] = remap.emplace(srcIdx, static_cast<std::uint16_t>(remap.size()));
            if (inserted) {
              const Vector pos = getPos(srcIdx);
              const Vector nrm = getNrm(srcIdx, faceN);
              const auto col = getCol(srcIdx);
              const auto uv0 = getUv0(srcIdx);
              const auto uv1 = getUv1(srcIdx);
              for (int a = 0; a < 3; ++a)
                PutBigFloat(vset.positions, pos[a]);
              for (int a = 0; a < 3; ++a)
                vset.normals.push_back(static_cast<std::uint8_t>(
                    static_cast<std::int8_t>(std::lround(std::clamp(nrm[a], -1.f, 1.f) * 64.f))));
              vset.colors.insert(vset.colors.end(), col.begin(), col.end());
              PutBigFloat(vset.coordinates[0], uv0[0]);
              PutBigFloat(vset.coordinates[0], uv0[1]);
              PutBigFloat(vset.coordinates[1], uv1[0]);
              PutBigFloat(vset.coordinates[1], uv1[1]);
            }
            corners.push_back(it->second);
          }
          ++totalTriangles;
        }
        if (corners.empty())
          break;
        strip.commands.push_back(kGxTriangles);
        PutBig16(strip.commands, static_cast<std::uint16_t>(corners.size()));
        for (const std::uint16_t idx : corners)
          for (int attr = 0; attr < 5; ++attr)
            PutBig16(strip.commands, idx);
        out.model.vertices.push_back(std::move(vset));
        out.model.strips.push_back(std::move(strip));
      }
    }
  }

  if (totalTriangles == 0) {
    error = "GLB contains no valid triangles";
    return std::nullopt;
  }

  out.model.MeasurePieces();
  bool first = true;
  const auto grow = [&](const std::array<float, 3>& pt) {
    for (int a = 0; a < 3; ++a) {
      out.model.low[a] = first ? pt[a] : std::min(out.model.low[a], pt[a]);
      out.model.high[a] = first ? pt[a] : std::max(out.model.high[a], pt[a]);
    }
    first = false;
  };
  for (const auto& s : out.model.strips) {
    grow(s.low);
    grow(s.high);
  }
  if (!out.model.triangles.empty()) {
    grow(out.model.trianglesLow);
    grow(out.model.trianglesHigh);
  }
  return out;
}

std::optional<GlbCharacter> LoadGlbCharacter(std::span<const std::uint8_t> glbBytes, const Character& original,
                                             const std::vector<std::string>& boneNames,
                                             const ExpressionTargets* originalTargets, std::string& error,
                                             const std::filesystem::path& baseDir) {
  if (original.bones.empty()) {
    error = "original character has no skeleton";
    return std::nullopt;
  }
  const auto glb = GlbDocument::Parse(glbBytes, error);
  if (!glb)
    return std::nullopt;
  if (!glb->doc.contains("meshes") || !glb->doc["meshes"].is_array() || glb->doc["meshes"].empty()) {
    error = "GLB contains no meshes";
    return std::nullopt;
  }

  auto mats = ReadGlbMaterials(*glb, baseDir);
  GlbCharacter out;
  out.character.bones = original.bones;
  out.character.materials = std::move(mats.set.materials);
  out.character.textureNames = std::move(mats.set.textureNames);
  out.textures = std::move(mats.textures);

  std::vector<MeshInstance> instances;
  CollectMeshNodes(glb->doc, instances);
  if (instances.empty()) {
    for (std::size_t i = 0; i < glb->doc["meshes"].size(); ++i)
      instances.push_back({i, std::nullopt, IdentityMat()});
  }

  // Prefer skinned mesh nodes if any exist (ignores stray camera/light/helper meshes).
  const bool anySkinned = std::any_of(instances.begin(), instances.end(),
                                      [](const MeshInstance& m) { return m.skinIndex.has_value(); });

  const std::size_t expectedTargets = originalTargets ? originalTargets->targets.size() : 0;
  std::vector<std::vector<ExpressionTargets::Move>> targetMoves(expectedTargets);
  bool hasAnyMorphs = false;

  std::size_t totalTriangles = 0;
  for (const auto& inst : instances) {
    if (anySkinned && !inst.skinIndex)
      continue;
    if (inst.meshIndex >= glb->doc["meshes"].size())
      continue;
    const auto& mesh = glb->doc["meshes"][inst.meshIndex];
    if (!mesh.contains("primitives") || !mesh["primitives"].is_array())
      continue;

    // Build joint -> original bone mapping and compute alignment matrix from glTF mesh space to Vexx space.
    std::vector<std::uint16_t> jointToBone;
    Mat4 alignMat = inst.world;
    if (inst.skinIndex && glb->doc.contains("skins") && glb->doc["skins"].is_array() &&
        *inst.skinIndex < glb->doc["skins"].size()) {
      const auto& skin = glb->doc["skins"][*inst.skinIndex];
      const auto& nodes = glb->doc["nodes"];
      std::vector<std::size_t> joints;
      if (skin.contains("joints") && skin["joints"].is_array()) {
        for (const auto& j : skin["joints"])
          if (j.is_number_unsigned())
            joints.push_back(j.get<std::size_t>());
      }
      jointToBone.assign(joints.size(), 0);
      std::vector<bool> matched(joints.size(), false);
      for (std::size_t j = 0; j < joints.size(); ++j) {
        const std::size_t nodeIdx = joints[j];
        if (nodeIdx < nodes.size() && nodes[nodeIdx].contains("name") && nodes[nodeIdx]["name"].is_string()) {
          if (const auto boneIdx = MatchJointName(nodes[nodeIdx]["name"].get<std::string>(), boneNames, original)) {
            jointToBone[j] = static_cast<std::uint16_t>(*boneIdx);
            matched[j] = true;
          }
        }
      }
      if (std::none_of(matched.begin(), matched.end(), [](bool m) { return m; }) &&
          joints.size() == original.bones.size()) {
        for (std::size_t j = 0; j < joints.size(); ++j) {
          jointToBone[j] = static_cast<std::uint16_t>(j);
          matched[j] = true;
        }
      }

      // Compute exact mesh-to-Vexx space alignment from inverseBindMatrices: v_vexx = inv(R_orig) * IBM_glb * v_mesh.
      alignMat = IdentityMat();
      if (skin.contains("inverseBindMatrices") && skin["inverseBindMatrices"].is_number_unsigned()) {
        std::vector<float> ibms;
        std::size_t ibmCount = 0;
        if (glb->ReadFloats(skin["inverseBindMatrices"].get<std::size_t>(), 16, ibms, ibmCount)) {
          std::optional<std::size_t> refJoint;
          for (std::size_t j = 0; j < joints.size() && j < ibmCount; ++j) {
            if (matched[j] && jointToBone[j] == 0) {
              refJoint = j;
              break;
            }
            if (matched[j] && !refJoint)
              refJoint = j;
          }
          if (refJoint) {
            Mat4 ibm{};
            std::copy_n(ibms.data() + (*refJoint) * 16, 16, ibm.begin());
            const Mat4 origRest = BoneRestToBoneMatrix(original.bones[jointToBone[*refJoint]]);
            if (const auto invOrig = InvertMat(origRest))
              alignMat = MultiplyMat(*invOrig, ibm);
          }
        }
      }
    }

    const Mat4 nrmMat = NormalMat(alignMat);
    const bool flipWinding = Upper3x3Det(alignMat) < 0.f;

    std::vector<std::string> meshTargetNames;
    if (mesh.contains("extras") && mesh["extras"].is_object() && mesh["extras"].contains("targetNames") &&
        mesh["extras"]["targetNames"].is_array()) {
      for (const auto& tn : mesh["extras"]["targetNames"])
        meshTargetNames.push_back(tn.is_string() ? tn.get<std::string>() : "");
    }

    // Reuse vertex ranges when multiple primitives of the same mesh share identical vertex attribute accessors.
    using AttrKey = std::array<int, 5>;
    std::map<AttrKey, std::pair<std::size_t, std::size_t>> sharedVerts;

    for (const auto& prim : mesh["primitives"]) {
      if (!prim.contains("attributes") || !prim["attributes"].contains("POSITION"))
        continue;
      const auto& attrs = prim["attributes"];
      const int posAcc = attrs["POSITION"].get<int>();
      const int nrmAcc = attrs.contains("NORMAL") && attrs["NORMAL"].is_number_integer() ? attrs["NORMAL"].get<int>() : -1;
      const int uvAcc = attrs.contains("TEXCOORD_0") && attrs["TEXCOORD_0"].is_number_integer() ? attrs["TEXCOORD_0"].get<int>() : -1;
      const int jntAcc = attrs.contains("JOINTS_0") && attrs["JOINTS_0"].is_number_integer() ? attrs["JOINTS_0"].get<int>() : -1;
      const int wgtAcc = attrs.contains("WEIGHTS_0") && attrs["WEIGHTS_0"].is_number_integer() ? attrs["WEIGHTS_0"].get<int>() : -1;
      const AttrKey attrKey{posAcc, nrmAcc, uvAcc, jntAcc, wgtAcc};

      std::size_t vCount = 0;
      std::size_t baseVertex = out.character.vertices.size();
      std::size_t baseUv = out.character.coordinates.size();
      std::vector<std::array<std::uint32_t, 3>> tris;

      if (const auto found = sharedVerts.find(attrKey); found != sharedVerts.end()) {
        std::vector<float> dummyPos;
        if (!glb->ReadFloats(static_cast<std::size_t>(posAcc), 3, dummyPos, vCount) || vCount == 0)
          continue;
        if (!ExpandPrimitiveTriangles(*glb, prim, vCount, tris) || tris.empty())
          continue;
        baseVertex = found->second.first;
        baseUv = found->second.second;
      } else {
        std::vector<float> posData, nrmData, uvData, wgtData;
        std::vector<std::uint32_t> jntData;
        std::size_t nCount = 0, uvCount = 0, jCount = 0, wCount = 0;
        if (!glb->ReadFloats(static_cast<std::size_t>(posAcc), 3, posData, vCount) || vCount == 0)
          continue;
        const bool hasNrm = nrmAcc >= 0 && glb->ReadFloats(static_cast<std::size_t>(nrmAcc), 3, nrmData, nCount) && nCount == vCount;
        const bool hasUv = uvAcc >= 0 && glb->ReadFloats(static_cast<std::size_t>(uvAcc), 2, uvData, uvCount) && uvCount == vCount;
        const bool hasSkin = !jointToBone.empty() && jntAcc >= 0 && wgtAcc >= 0 &&
                             glb->ReadInts(static_cast<std::size_t>(jntAcc), 4, jntData, jCount) && jCount == vCount &&
                             glb->ReadFloats(static_cast<std::size_t>(wgtAcc), 4, wgtData, wCount) && wCount == vCount;

        if (!ExpandPrimitiveTriangles(*glb, prim, vCount, tris) || tris.empty())
          continue;

        if (baseVertex + vCount > 65535 || baseUv + vCount > 65535) {
          error = "GLB character exceeds 65,535 vertices (GX 16-bit index limit)";
          return std::nullopt;
        }
        sharedVerts.emplace(attrKey, std::pair{baseVertex, baseUv});

        for (std::size_t i = 0; i < vCount; ++i) {
          Character::Vertex v;
          v.position = TransformPoint(alignMat, {posData[i * 3], posData[i * 3 + 1], posData[i * 3 + 2]});
          v.normal = hasNrm ? NormalizeOrUp(TransformDir(nrmMat, {nrmData[i * 3], nrmData[i * 3 + 1], nrmData[i * 3 + 2]}))
                            : Vector{0, 1, 0};
          if (hasSkin) {
            std::array<std::pair<float, std::uint16_t>, 4> pairs{};
            std::size_t n = 0;
            for (std::size_t k = 0; k < 4; ++k) {
              const float w = wgtData[i * 4 + k];
              if (w <= 0.f)
                continue;
              const std::uint32_t j = jntData[i * 4 + k];
              const std::uint16_t bone = j < jointToBone.size() ? jointToBone[j] : 0;
              bool merged = false;
              for (std::size_t m = 0; m < n; ++m) {
                if (pairs[m].second == bone) {
                  pairs[m].first += w;
                  merged = true;
                  break;
                }
              }
              if (!merged && n < 4)
                pairs[n++] = {w, bone};
            }
            std::sort(pairs.begin(), pairs.begin() + static_cast<std::ptrdiff_t>(n),
                      [](const auto& a, const auto& b) { return a.first > b.first; });
            const std::size_t keep = std::min<std::size_t>(n, 3);
            float sum = 0.f;
            for (std::size_t k = 0; k < keep; ++k)
              sum += pairs[k].first;
            if (sum > 0.f) {
              for (std::size_t k = 0; k < keep; ++k) {
                v.bones[k] = pairs[k].second;
                v.weights[k] = pairs[k].first / sum;
              }
              v.normalBone = v.bones[0];
            } else {
              v.weights = {1.f, 0.f, 0.f};
              v.bones = {0, 0, 0};
              v.normalBone = 0;
            }
          } else {
            v.weights = {1.f, 0.f, 0.f};
            v.bones = {0, 0, 0};
            v.normalBone = 0;
          }
          out.character.vertices.push_back(v);
          out.character.coordinates.push_back(hasUv ? std::array<float, 2>{uvData[i * 2], uvData[i * 2 + 1]}
                                                    : std::array<float, 2>{0.f, 0.f});
        }

        if (prim.contains("targets") && prim["targets"].is_array()) {
          const auto& targetsArr = prim["targets"];
          if (targetMoves.size() < targetsArr.size() && expectedTargets == 0)
            targetMoves.resize(targetsArr.size());
          for (std::size_t t = 0; t < targetsArr.size(); ++t) {
            const auto& targetObj = targetsArr[t];
            if (!targetObj.contains("POSITION"))
              continue;
            std::size_t destTarget = t;
            if (t < meshTargetNames.size()) {
              if (const auto parsed = ParseTargetNameIndex(meshTargetNames[t]))
                destTarget = *parsed;
            }
            if (destTarget >= targetMoves.size()) {
              if (expectedTargets > 0)
                continue;
              targetMoves.resize(destTarget + 1);
            }
            std::vector<float> deltas;
            std::size_t dCount = 0;
            if (!glb->ReadFloats(targetObj["POSITION"].get<std::size_t>(), 3, deltas, dCount) || dCount != vCount)
              continue;
            for (std::size_t i = 0; i < vCount; ++i) {
              const Vector d = TransformDir(alignMat, {deltas[i * 3], deltas[i * 3 + 1], deltas[i * 3 + 2]});
              if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > 1e-10f) {
                targetMoves[destTarget].push_back({static_cast<std::uint32_t>(baseVertex + i), d});
                hasAnyMorphs = true;
              }
            }
          }
        }
      }

      std::size_t matIdx = prim.value("material", std::size_t{0});
      if (matIdx >= out.character.materials.size())
        matIdx = 0;

      std::size_t triCursor = 0;
      while (triCursor < tris.size()) {
        Character::Piece piece;
        piece.material = matIdx;
        const std::size_t chunkTris = std::min(tris.size() - triCursor, kMaxGxCorners / 3);
        piece.commands.push_back(kGxTriangles);
        PutBig16(piece.commands, static_cast<std::uint16_t>(chunkTris * 3));
        for (std::size_t k = 0; k < chunkTris; ++k) {
          auto tri = tris[triCursor++];
          if (flipWinding)
            std::swap(tri[1], tri[2]);
          for (std::size_t c = 0; c < 3; ++c) {
            const auto vIdx = static_cast<std::uint16_t>(baseVertex + tri[c]);
            const auto uvIdx = static_cast<std::uint16_t>(baseUv + tri[c]);
            PutBig16(piece.commands, vIdx);
            PutBig16(piece.commands, vIdx);
            PutBig16(piece.commands, uvIdx);
          }
          ++totalTriangles;
        }
        out.character.pieces.push_back(std::move(piece));
      }
    }
  }

  if (totalTriangles == 0 || out.character.vertices.empty()) {
    error = "GLB contains no valid character geometry";
    return std::nullopt;
  }

  out.character.low = out.character.high = out.character.vertices.front().position;
  for (const auto& v : out.character.vertices)
    for (int a = 0; a < 3; ++a) {
      out.character.low[a] = std::min(out.character.low[a], v.position[a]);
      out.character.high[a] = std::max(out.character.high[a], v.position[a]);
    }

  if (hasAnyMorphs || originalTargets) {
    ExpressionTargets targets;
    targets.targets = std::move(targetMoves);
    out.targets = std::move(targets);
  }
  return out;
}

} // namespace vexxed
