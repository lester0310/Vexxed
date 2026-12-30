#include "previews.hpp"

#include "scene/assets.hpp" // EffectFiles
#include "video/draw_budget.hpp"
#include "video/flying_camera.hpp"
#include "video/picture.hpp"

#include <aurora/imgui.h>
#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>

namespace vexxed::editor {

using namespace vector_math;

void SetUpPicture(const Lens& lens, const Spot& window, float nearest, float farthest, float first, float last, float top, float bottom) {
  const float width = kScreenWidth / window[0], height = kScreenHeight / window[1];
  const float x = lens.corner[0] * width, y = lens.corner[1] * height, w = lens.size[0] * width, h = lens.size[1] * height;
  GXSetViewport(x, y, w, h, first, last);
  const float from = std::max({std::floor(y), std::ceil(top * height), 0.0f}), to = std::min(std::ceil(y + h), std::floor(bottom * height));
  const float left = std::max(std::floor(x), 0.0f);
  GXSetScissor(static_cast<u32>(left), static_cast<u32>(from), static_cast<u32>(std::ceil(x + w) - left), static_cast<u32>(std::max(to - from, 0.0f)));
  Mtx44 projection;
  C_MTXPerspective(projection, lens.fieldOfView, lens.size[0] / lens.size[1], nearest, farthest);
  GXSetProjection(projection, GX_PERSPECTIVE);
}

void Previews::Clear() {
  m_previews.clear();
  m_tiles.clear();
}

Previews::Preview Previews::Load(Stage& stage, const std::string& type) {
  Preview out;
  if (KindOf(type) == Kind::Trigger) // its model is only a box that the game never shows
    return out;
  out.model = stage.SampleOf(type);
  if (out.model) {
    out.low = out.model->low;
    out.high = out.model->high;
    return out;
  }
  auto effects = std::make_unique<ParticleEffects>();
  TextureCache cache;
  const auto files = EffectFiles(stage.Files(), cache);
  bool isFirst = true;
  for (const auto& [name, place] : stage.EffectsOf(type)) {
    std::string ignored;
    const std::size_t number = effects->Load(name, files, ignored);
    const auto box = number == ParticleLibrary::kNone ? std::nullopt : effects->FindBox(number);
    if (!box)
      continue;
    effects->Start(number, place);
    for (std::size_t i = 0; i < 8; ++i) {
      const Vector corner = Transform(place, {(i & 1 ? box->second : box->first)[0], (i & 2 ? box->second : box->first)[1], (i & 4 ? box->second : box->first)[2]});
      for (std::size_t axis = 0; axis < 3; ++axis) {
        out.low[axis] = isFirst ? corner[axis] : std::min(out.low[axis], corner[axis]);
        out.high[axis] = isFirst ? corner[axis] : std::max(out.high[axis], corner[axis]);
      }
      isFirst = false;
    }
  }
  if (!isFirst)
    out.effects = std::move(effects);
  return out;
}

Previews::State Previews::Show(Stage& stage, const std::string& type, const Spot& corner, const Spot& size, float top, float bottom, bool turns) {
  auto found = m_previews.find(type);
  if (found != m_previews.end() && found->second.version != stage.VersionOf(type)) {
    m_previews.erase(found);
    found = m_previews.end();
  }
  if (found == m_previews.end()) {
    constexpr double kMost = 0.006; // seconds in one frame. The last one can take longer
    if (m_spent > kMost)
      return State::Waiting;
    const auto start = std::chrono::steady_clock::now();
    found = m_previews.emplace(type, Load(stage, type)).first;
    found->second.version = stage.VersionOf(type);
    m_spent += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  }
  if (found->second.IsEmpty())
    return State::Nothing;
  if (corner[1] < bottom && corner[1] + size[1] > top)
    m_tiles.push_back({&found->second, corner, size, top, bottom, turns});
  return State::Shown;
}

void Previews::Draw(Stage& stage, const Spot& window, float seconds, float last) {
  m_spent = 0;
  constexpr float kFirstMoment = 1.5f; // seconds that an effect has run already when it is seen first
  for (const Tile& tile : m_tiles) {
    Preview& preview = *tile.preview;
    Lens lens;
    lens.corner = tile.corner;
    lens.size = tile.size;
    lens.fieldOfView = 30;
    // The box of an effect holds each spark that flies away, but what it is lies in the middle.
    const float share = preview.effects ? 0.45f : 0.85f;
    const float radius = std::max(Length(preview.high - preview.low) / 2 * share, 0.01f);
    const float distance = radius / std::sin(lens.fieldOfView / 2 * std::numbers::pi_v<float> / 180);
    FlyingCamera camera;
    camera.degrees = 28 + (tile.turns ? seconds * 40 : 0); // characters look towards smaller z, so this is their front
    camera.tilt = -15;
    const Matrix turned = camera.View();
    camera.eye = (preview.low + preview.high) * 0.5f + Vector{turned[2][0], turned[2][1], turned[2][2]} * distance;
    SetUpPicture(lens, window, distance * 0.05f, distance + radius * 5, 0, last, tile.top, tile.bottom);
    const Matrix view = camera.View();
    if (preview.model) {
      stage.DrawSample(*preview.model, view, seconds);
      continue;
    }
    Mtx place;
    for (std::size_t row = 0; row < 3; ++row)
      std::copy_n(view[row].data(), 4, place[row]);
    if (preview.movedIn != DrawnFrame()) { // the same effect can be at several places
      preview.effects->Update(preview.movedIn == 0 ? kFirstMoment : std::min(ImGui::GetIO().DeltaTime, 0.1f), place);
      preview.movedIn = DrawnFrame();
    }
    preview.effects->Draw(place, seconds, false);
  }
  m_tiles.clear();
}

} // namespace vexxed::editor
