#include "text.hpp"

#include "picture.hpp"

#include <dolphin/gx.h>

#include <algorithm>
#include <vector>

namespace vexxed {

void PrintText(const Font& font, const Texture& texture, std::string_view text, float x, float y, const TextStyle& style) {
  struct Quad {
    const Font::Letter* letter;
    float left, top;
  };
  std::vector<Quad> quads;
  quads.reserve(text.size());
  const float side = SideWidth();
  const float start = x, scaleDown = style.scaleDown != 0 ? style.scaleDown : style.scale;
  for (const char character : text) {
    if (character == '\n') {
      x = start;
      y += font.LineHeight() * scaleDown;
      continue;
    }
    const Font::Letter& letter = font.Get(character);
    const float width = letter.width * style.scale;
    if (character != ' ' && x < kScreenWidth + side && y < kScreenHeight && x + width > -side && y + letter.height * scaleDown > 0)
      quads.push_back({&letter, x, y});
    x += width;
  }
  if (quads.empty())
    return;

  SetUpFlatDrawing();
  UseTexture(texture);
  GXSetNumChans(1);
  GXSetChanCtrl(GX_COLOR0A0, GX_FALSE, GX_SRC_VTX, GX_SRC_VTX, 0, GX_DF_NONE, GX_AF_NONE);
  GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
  GXSetTevOp(GX_TEVSTAGE0, GX_MODULATE);

  GXClearVtxDesc();
  GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
  GXSetVtxDesc(GX_VA_CLR0, GX_DIRECT);
  GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
  GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
  const auto corner = [](float px, float py, const Color& color, float s, float t) {
    GXPosition3f32(px, py, 0);
    GXColor4u8(color.red, color.green, color.blue, color.alpha);
    GXTexCoord2f32(s, t);
  };
  constexpr std::size_t kMostQuads = 0xFFFF / 4; // GX counts corners with 16 bits
  for (std::size_t first = 0; first < quads.size(); first += kMostQuads) {
    const std::size_t last = std::min(first + kMostQuads, quads.size());
    GXBegin(GX_QUADS, GX_VTXFMT0, static_cast<u16>((last - first) * 4));
    for (std::size_t i = first; i < last; ++i) {
      const auto& [letter, left, top] = quads[i];
      const float right = left + letter->width * style.scale;
      const float bottom = top + letter->height * scaleDown;
      corner(left, top, style.upper, letter->left, letter->top);
      corner(right, top, style.upper, letter->right, letter->top);
      corner(right, bottom, style.lower, letter->right, letter->bottom);
      corner(left, bottom, style.lower, letter->left, letter->bottom);
    }
    GXEnd();
  }
}

} // namespace vexxed
