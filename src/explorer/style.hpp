// All layout coordinates are in logical pixels, relative to the current panel.
#pragma once

#include <aurora/aurora.h>
#include <aurora/imgui.h>

#include <string>

namespace vexxed::explorer {

constexpr ImU32 Base = IM_COL32(16, 21, 29, 255), Panel = IM_COL32(25, 33, 45, 255), Raised = IM_COL32(38, 49, 64, 255);
constexpr ImU32 Line = IM_COL32(51, 65, 83, 255), Text = IM_COL32(239, 244, 250, 255), Muted = IM_COL32(172, 187, 206, 255);
constexpr ImU32 Blue = IM_COL32(100, 181, 255, 255), Selected = IM_COL32(32, 62, 94, 255), Green = IM_COL32(100, 221, 176, 255);
constexpr ImU32 Amber = IM_COL32(246, 194, 107, 255), Red = IM_COL32(255, 133, 140, 255);

enum Font { Body, Small, Bold, Title, Large };
enum class Icon { Disc, Folder, Search, Grid, User, People, Enemy, Crown, Film, Cube, Globe, Layers, Boxes,
                  Bone, Picture, Clip, Play, Pause, Stop, Loop, Export, Import, Check, Warning, Right, Down, Close, Copy, None };

void SetUpStyle(const AuroraWindowSize* size);
float Scale();
ImVec2 Point(float x, float y);
void At(float x, float y);
float Width();
void Box(float x, float y, float w, float h, ImU32 color, float radius = 0);
void Rule(float y);
void Symbol(Icon icon, float x, float y, ImU32 color, float size = 18);
void Logo(float x, float y, float size); // the icon of the program
float Measure(const std::string& text, Font font = Body);
void Label(float x, float y, const std::string& text, ImU32 color = Text, Font font = Body, float width = 0);
void Right(float x, float y, const std::string& text, ImU32 color = Muted, Font font = Small);
bool Hit(const char* id, float x, float y, float w, float h);
bool Button(const char* name, Icon icon, float x, float y, float w, bool primary = false);
std::string FileName(const std::string& path);
std::string Count(std::size_t n);

} // namespace vexxed::explorer
