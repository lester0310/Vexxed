#include "hit_test.hpp"

#include "files/vector.hpp"

#include "game/Q_CollisionOctree.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <vector>

using Node = COneWayOctree<CCollisionOctreeNode>;

// Functions of the game. Vexx Decompiled defines them under these names.
extern "C" {
void Enclose__Q212Intersection4CBoxFRC11CSphereCast(Intersection::CBox* box, const CSphereCast& cast);
bool FindCollisionFromSphere__16CCollisionOctreeFR10CCollisionPC37COneWayOctree_20CCollisionOctreeNode_RC11CSphereCastRCQ212Intersection4CBox(
    CCollision& collision, const Node* node, const CSphereCast& cast, const Intersection::CBox& box);
}

namespace vexxed {
namespace {

vector3 ToGame(const std::array<float, 3>& v) {
  vector3 result;
  std::memcpy(static_cast<void*>(&result), v.data(), sizeof(result));
  return result;
}

std::array<float, 3> FromGame(const vector3& v) {
  std::array<float, 3> result;
  std::memcpy(result.data(), &v, sizeof(result));
  return result;
}

// Memory full of zeros for classes whose constructors are not part of this program yet.
template <class T>
class Zeroed {
public:
  explicit Zeroed(std::size_t count) : m_memory(count * sizeof(T) / sizeof(void*) + 1) {}
  T* Get() const { return reinterpret_cast<T*>(const_cast<void**>(m_memory.data())); }

private:
  std::vector<void*> m_memory;
};

} // namespace

struct GameHitTest::Tree {
  explicit Tree(const CollisionMesh& m) : faces(m.faces.size()), nodes(m.nodes.size()) {}

  std::vector<vector3> corners;
  Zeroed<CollisionOctree::CFace> faces;
  std::vector<const CollisionOctree::CFace*> faceLists;
  Zeroed<Node> nodes;
};

GameHitTest::GameHitTest(const CollisionMesh& mesh) : m_tree(std::make_unique<Tree>(mesh)) {
  for (const auto& corner : mesh.corners)
    m_tree->corners.push_back(ToGame(corner));
  CollisionOctree::CFace* faces = m_tree->faces.Get();
  for (std::size_t i = 0; i < mesh.faces.size(); ++i) {
    for (std::size_t k = 0; k < 3; ++k)
      faces[i].m_Vertices[k] = &m_tree->corners[mesh.faces[i].corners[k]];
    faces[i].m_Normal = ToGame(mesh.faces[i].normal);
    faces[i].m_Flags = static_cast<u16>(mesh.faces[i].flags >> 16);
    faces[i].m_MaterialIndex = static_cast<u16>(mesh.faces[i].flags);
  }
  for (const std::uint32_t number : mesh.faceLists)
    m_tree->faceLists.push_back(&faces[number]);
  Node* nodes = m_tree->nodes.Get();
  for (std::size_t i = 0; i < mesh.nodes.size(); ++i) {
    const CollisionMesh::Node& from = mesh.nodes[i];
    nodes[i].m_Bounds.m_Min = ToGame(from.low);
    nodes[i].m_Bounds.m_Max = ToGame(from.high);
    nodes[i].m_Value.m_FaceCount = static_cast<s32>(from.faces);
    nodes[i].m_Value.m_FaceList = m_tree->faceLists.data() + from.firstFace;
    nodes[i].m_Value.m_Flags = static_cast<u32>(from.children.size());
    // The game skips empty places, so only the order of the children matters.
    for (std::size_t k = 0; k < std::min<std::size_t>(from.children.size(), 8); ++k)
      nodes[i].m_Children[k] = &nodes[from.children[k]];
  }
}

GameHitTest::GameHitTest(GameHitTest&&) noexcept = default;
GameHitTest::~GameHitTest() = default;

std::optional<Hit> GameHitTest::FindHit(const CollisionMesh& mesh, const std::array<float, 3>& start,
                                        const std::array<float, 3>& movement, float radius) const {
  if (mesh.nodes.empty())
    return std::nullopt;
  // On the stack and not in a Zeroed, so that a comparison of the speed does not count a search for memory.
  alignas(CSphereCast) std::byte castMemory[sizeof(CSphereCast)];
  CSphereCast& cast = *reinterpret_cast<CSphereCast*>(castMemory);
  cast.m_Start = ToGame(start);
  cast.m_Radius = radius;
  cast.m_Movement = ToGame(movement);
  Intersection::CBox box;
  Enclose__Q212Intersection4CBoxFRC11CSphereCast(&box, cast);
  alignas(CCollision) std::byte resultMemory[sizeof(CCollision)] = {};
  CCollision& result = *reinterpret_cast<CCollision*>(resultMemory);
  result.m_targetEdge = -1;
  if (!FindCollisionFromSphere__16CCollisionOctreeFR10CCollisionPC37COneWayOctree_20CCollisionOctreeNode_RC11CSphereCastRCQ212Intersection4CBox(
          result, m_tree->nodes.Get(), cast, box))
    return std::nullopt;
  const auto number = reinterpret_cast<const CollisionOctree::CFace*>(result.m_face) - m_tree->faces.Get();
  const CollisionMesh::Face& face = mesh.faces[static_cast<std::size_t>(number)];
  // The normal of the game has no fixed length.
  Hit hit{result.Fraction(), FromGame(result.TouchPoint()),
          vector_math::Direction(FromGame(result.Normal()), {1, 0, 0}), face.normal, &face};
  if (result.m_targetEdge >= 0)
    hit.edge = EdgeOf(mesh, face, static_cast<std::size_t>(result.m_targetEdge));
  return hit;
}

} // namespace vexxed
