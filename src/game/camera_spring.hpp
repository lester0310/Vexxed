// The spring that pulls the camera to the place where it wants to be.
// CBlendedCamera::Setup takes both numbers from the settings of the game, and CGameSettings::CGameSettings sets them. The 20 and
// 1.1 * sqrt(20) of CBlendedCamera::Initialize never last: Setup replaces them. The follow camera and the shots of a level are one camera
// in the original, so both use these.
#pragma once

namespace vexxed {

inline constexpr float kCameraStiffness = 40.0f;
inline constexpr float kCameraDamping = 8.94f;

} // namespace vexxed
