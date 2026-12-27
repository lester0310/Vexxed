// What the game's code asks for and what is not part of this program yet. This file is C++98, like the game.
#include "game/collision_octree.hpp"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

// For functions that nothing here may call yet. A wrong result would be harder to find than this.
static void Missing(const char* name) {
    fprintf(stderr, "ERROR: the game's code called %s, which is not part of Vexxed yet\n", name);
    abort();
}

extern "C" {
// The GameCube has an instruction for this, which the original uses. It is not exact there.
float x_sqrt__Ff(float x) { return x <= 0.0f ? 0.0f : sqrtf(x); }
float x_1oversqrt__Ff(float x) { return 1.0f / sqrtf(x == 0.0f ? 0.001f : x); }

// The separate copy of CCollision::Fraction
float Distance__10CCollisionCFv(const CCollision* self) { return self->Fraction(); }

// Intersection.cpp defines these under such names, and CollisionOctree.cpp asks for them as C++ functions.
int MovingSphereCollidesWithPoint__12IntersectionFRQ212Intersection8CContactRC7vector3RC7vector3fRC7vector3(
    Intersection::CContact& contact, const vector3& start, const vector3& movement, float radius, const vector3& point);
int MovingSphereCollidesWithLine__12IntersectionFRQ212Intersection23CSphereToSegmentContactRC7vector3RC7vector3fRC7vector3RC7vector3(
    Intersection::CSphereToSegmentContact& contact, const vector3& start, const vector3& movement, float radius, const vector3& a, const vector3& b);
void Enclose__Q212Intersection4CBoxFRC11CSphereCast(Intersection::CBox* box, const CSphereCast& cast);
}
namespace Intersection {
bool MovingSphereCollidesWithPoint(CContact& contact, const vector3& start, const vector3& movement, float radius, const vector3& point) {
    return MovingSphereCollidesWithPoint__12IntersectionFRQ212Intersection8CContactRC7vector3RC7vector3fRC7vector3(contact, start, movement, radius, point) != 0;
}
bool MovingSphereCollidesWithLine(CSphereToSegmentContact& contact, const vector3& start, const vector3& movement, float radius, const vector3& a, const vector3& b) {
    return MovingSphereCollidesWithLine__12IntersectionFRQ212Intersection23CSphereToSegmentContactRC7vector3RC7vector3fRC7vector3RC7vector3(
               contact, start, movement, radius, a, b) != 0;
}
void CBox::Enclose(const CSphereCast& cast) { Enclose__Q212Intersection4CBoxFRC11CSphereCast(this, cast); }
}

// The lines that the original draws for its programmers. CollisionOctree.cpp makes a list of them when the program starts, and nothing here uses it.
namespace Rendering {
class CBufferedLineSegmentVertexes {
public:
    CBufferedLineSegmentVertexes();
    ~CBufferedLineSegmentVertexes();
};
CBufferedLineSegmentVertexes::CBufferedLineSegmentVertexes() {}
CBufferedLineSegmentVertexes::~CBufferedLineSegmentVertexes() {}
}

// Parts of CCollision that need actors
void Intersection::CContact::Reverse() { Missing("CContact::Reverse"); }
void NoWorldDirection() __asm__("WorldDirection__6CActorCFRC7vector3");
void NoWorldDirection() { Missing("CActor::WorldDirection"); }
void NoUnscaledWorldDirection() __asm__("UnscaledWorldDirection__6CActorCFRC7vector3");
void NoUnscaledWorldDirection() { Missing("CActor::UnscaledWorldDirection"); }
void NoGetUnscaledWorldDirection() __asm__("GetUnscaledWorldDirection__6CActorCFR7vector3");
void NoGetUnscaledWorldDirection() { Missing("CActor::GetUnscaledWorldDirection"); }
void NoGetWorldPosition() __asm__("GetWorldPosition__6CActorCFR7vector3");
void NoGetWorldPosition() { Missing("CActor::GetWorldPosition"); }

#ifdef __APPLE__
// macOS puts an underscore in front of the names of C functions, but not in front of names given with __asm__.
// The game uses both ways for one function, so these join them.
extern "C" {
void Reset__Q212Intersection8CContactFv(void* self);
void GetSourcePosition__10CCollisionCFR7vector3(const void* self, void* out, const void* start, const void* movement);
}
void JoinReset(void* self) __asm__("Reset__Q212Intersection8CContactFv");
void JoinReset(void* self) { Reset__Q212Intersection8CContactFv(self); }
void JoinSourcePosition(const void* self, void* out, const void* start, const void* movement) __asm__("GetSourcePosition__10CCollisionCFR7vector3");
void JoinSourcePosition(const void* self, void* out, const void* start, const void* movement) {
    GetSourcePosition__10CCollisionCFR7vector3(self, out, start, movement);
}
#endif
