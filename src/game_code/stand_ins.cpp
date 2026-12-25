// What the game's code asks for and what is not part of this program yet. This file is C++98, like the game.
#include "game/Q_CollisionOctree.hpp"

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

// The same function under the name that other files of the game use for it
void Reset__10CCollisionFPCQ212Intersection8CContactPCQ210CCollision5CFace(CCollision* self, const void* contact, const void* face) {
    self->Reset((const Intersection::CContact*)contact, (const CCollision::CFace*)face);
}
float fn_802256B8(const CCollision* self) { return self->Fraction(); }

// Constants of collision.cpp that the original keeps in another place
extern const float lbl_8026DDD0 = 0.0001f;
extern const float lbl_8026DDD4 = 1.0f;
extern const float lbl_8026DDD8 = 1.0f;

// Kinds of faces that do not collide. The game uses this under two names, but the port sets neither.
unsigned char lbl_802A6478;

// Counters of the tests, which only the original's debug screens show
int lbl_802A6488, lbl_802A648C, lbl_802A6490, lbl_802A6494, lbl_802A6498, lbl_802A649C;
int m_DebugCountForFixedSphereCollidesWithLine__12Intersection;
int m_DebugCountForMovingPointCollidesWithSphere__12Intersection;
int m_DebugCountForMovingSphereCollidesWithConvexPolygon__12Intersection;
int m_DebugCountForMovingSphereCollidesWithLine__12Intersection;
int m_DebugCountForMovingSphereCollidesWithPoint__12Intersection;
}
namespace CollisionOctree {
s32 m_DebugCountForSphereLeafCheck;
s32 m_DebugCountForEarlyOutSphereLeafCheck;
s32 m_DebugCountForRayLeafCheck;
s32 m_DebugCountForEarlyOutRayLeafCheck;
s32 m_DebugCountForRayCastInLeaf;
s32 m_DebugCountForSphereCastInLeaf;
}

namespace x_std {
template <class T> const T& max(const T& x, const T& y) { return x < y ? y : x; }
template const float& max(const float&, const float&);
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
