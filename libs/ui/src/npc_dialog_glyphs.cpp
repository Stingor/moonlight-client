#include "npc_dialog_glyphs.h"

#include "ro/ui/skin_art.h"
#include "ro/ui/skin_text.h"
#include "ro/ui/skin_tooltip.h"

#include "ui_text.h"

namespace ro::ui {

float MeasureDialogPiece(std::string_view piece, void* symbol_font) {
  auto* const font = static_cast<ImFont*>(symbol_font);
  if (font == nullptr) {
    return TextWidth(piece);
  }
  // ⚠ PAR LA PILE D'IMGUI, ET NON PAR `ImFont::CalcTextSizeA` : celle-ci
  // n'arrondit pas, et la largeur d'un morceau de symboles différerait alors
  // d'un pixel de celle d'un mot ordinaire mesuré à côté.
  ImGui::PushFont(font, 0.0F);
  const float width = TextWidth(piece);
  ImGui::PopFont();
  return width;
}

ImU32 DialogInk(ImU32 script_color, ImU32 plain) {
  return script_color != 0 ? ScriptInkOn(script_color, PaintingLook().paper) : plain;
}

void AddDialogPiece(ImDrawList* into, ImVec2 at, ImU32 color, const std::string& text, bool bold,
                    ImFont* symbol_font) {
  if (symbol_font == nullptr) {
    AddTextRelief(into, at, color, text.c_str(), 0, ImVec2(0.0F, 0.0F), bold);
    return;
  }
  // Zéro garde la taille COURANTE : le symbole reste à la hauteur des lettres,
  // échelle de l'interface comprise.
  ImGui::PushFont(symbol_font, 0.0F);
  AddTextRelief(into, at, color, text.c_str(), 0, ImVec2(0.0F, 0.0F), bold);
  ImGui::PopFont();
}

}  // namespace ro::ui
