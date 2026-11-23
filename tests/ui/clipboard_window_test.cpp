// LA FENÊTRE DE L'HISTORIQUE DU PRESSE-PAPIERS, dessinée hors jeu : les genres
// reconnus, l'aperçu sans balises, l'âge, le filtre, et les gestes.

#include "ro/ui/clipboard_window.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>

#include <imgui.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/render/skin_pieces.h"
#include "ro/ui/ui_context.h"

using ro::ui::ClipEntryView;
using ro::ui::ClipKind;
using ro::ui::ClipVerb;

namespace {

constexpr ro::ui::Viewport kViewport{.width_px = 1280.0F, .height_px = 720.0F};
constexpr float kFrameSeconds = 1.0F / 60.0F;
constexpr float kPlainPiecePixels = 8.0F;

[[nodiscard]] ro::ui::SkinArt PlainArt() {
  ro::ui::SkinArt art;
  for (std::size_t rank = 0; rank < ro::render::kSkinPieceCount; ++rank) {
    art.Set(static_cast<ro::render::SkinPiece>(rank),
            ro::ui::SkinImage{.id = 1, .width = kPlainPiecePixels, .height = kPlainPiecePixels});
  }
  return art;
}

struct ClipboardProbe {
  ro::ui::UiContext ui;
  ro::ui::SkinArt art = PlainArt();
  ro::ui::ClipboardWindowState state;
  std::array<ClipEntryView, 3> rows = {
      ClipEntryView{.serial = 7, .kind = ClipKind::kText, .text = "Poring"},
      ClipEntryView{
          .serial = 5, .kind = ClipKind::kItem, .text = "<ITEM>[Jellopy]<INFO>909</INFO></ITEM>"},
      ClipEntryView{.serial = 2, .kind = ClipKind::kPicture, .detail = "640 × 320"},
  };
  ro::ui::ClipboardWindowView view{.recording = true, .entries = rows, .capacity = 20};

  ClipboardProbe() { state.open = true; }

  ro::ui::ClipboardWindowAsk Frame() {
    ui.BeginFrame(kViewport, kFrameSeconds);
    const ro::ui::ClipboardWindowAsk ask = ro::ui::DrawClipboardWindow(view, state, art);
    ui.EndFrame();
    return ask;
  }
};

}  // namespace

TEST_CASE("Presse-papiers : le genre se lit au contenu", "[ui][clipboard]") {
  CHECK(ro::ui::ClassifyClip("Poring") == ClipKind::kText);
  CHECK(ro::ui::ClassifyClip("2000123") == ClipKind::kNumber);
  CHECK(ro::ui::ClassifyClip("12.50 -3 4,25") == ClipKind::kTriple);
  CHECK(ro::ui::ClassifyClip("1 2") == ClipKind::kText);
  CHECK(ro::ui::ClassifyClip("https://moonlight.example/wiki") == ClipKind::kWebAddress);
  CHECK(ro::ui::ClassifyClip("ligne une\nligne deux") == ClipKind::kLines);
  CHECK(ro::ui::ClassifyClip("<ITEML>000001rM&01</ITEML>") == ClipKind::kItem);
  CHECK(ro::ui::ClassifyClip("<NAVI>Kafra<INFO>prontera,150,150,0,000,0</INFO></NAVI>") ==
        ClipKind::kPlace);
  CHECK(ro::ui::ClassifyClip("<MOBL>20627:0:Senior Special Alnoldi</MOBL>") == ClipKind::kMonster);
}

TEST_CASE("Presse-papiers : l'aperçu montre ce qu'on lit", "[ui][clipboard]") {
  CHECK(ro::ui::ClipPreview("<ITEM>[Jellopy]<INFO>909</INFO></ITEM>") == "[Jellopy]");
  CHECK(ro::ui::ClipPreview("  un   deux\ttrois  ") == "un deux trois");
  CHECK(ro::ui::ClipPreview("\n\npremière\nseconde") == "première");
  CHECK(ro::ui::ClipPreview("a < b > c") == "a < b > c");
  CHECK(ro::ui::ClipPreview("<MOBL>20627:0:Senior Special Alnoldi</MOBL>") ==
        "Senior Special Alnoldi");
  CHECK(ro::ui::ClipPreview("vu <MOBL>1038:2:Osiris</MOBL> ici") == "vu Osiris ici");
}

TEST_CASE("Presse-papiers : l'âge se dit court", "[ui][clipboard]") {
  CHECK(ro::ui::ClipAgeText(3) == "à l'instant");
  CHECK(ro::ui::ClipAgeText(42) == "42 s");
  CHECK(ro::ui::ClipAgeText(180) == "3 min");
  CHECK(ro::ui::ClipAgeText(7300) == "2 h");
}

TEST_CASE("Presse-papiers : le filtre cherche le texte et le genre", "[ui][clipboard]") {
  const ClipEntryView poring{.kind = ClipKind::kText, .text = "Poring"};
  CHECK(ro::ui::ClipMatchesFilter(poring, ""));
  CHECK(ro::ui::ClipMatchesFilter(poring, "pOr"));
  CHECK_FALSE(ro::ui::ClipMatchesFilter(poring, "lunatic"));
  const ClipEntryView picture{.kind = ClipKind::kPicture, .detail = "640 × 320"};
  CHECK(ro::ui::ClipMatchesFilter(picture, "image"));
  CHECK(ro::ui::ClipMatchesFilter(picture, "640"));
}

TEST_CASE("Presse-papiers : fermée, la fenêtre ne rend rien", "[ui][clipboard]") {
  ClipboardProbe probe;
  probe.state.open = false;
  CHECK(probe.Frame().verb == ClipVerb::kNothing);
}

TEST_CASE("Presse-papiers : éteint et vide se dessinent sans rien demander", "[ui][clipboard]") {
  ClipboardProbe probe;
  for (int frame = 0; frame < 3; ++frame) {
    CHECK(probe.Frame().verb == ClipVerb::kNothing);
  }
  probe.view.entries = {};
  CHECK(probe.Frame().verb == ClipVerb::kNothing);
  probe.view.recording = false;
  CHECK(probe.Frame().verb == ClipVerb::kNothing);
}

TEST_CASE("Presse-papiers : un lieu porte ses liens sans rien demander seul", "[ui][clipboard]") {
  ClipboardProbe probe;
  probe.rows[0] = ClipEntryView{.serial = 9,
                                .kind = ClipKind::kPlace,
                                .text = "<NAVI>Marian<INFO>prontera,150,180</INFO></NAVI>",
                                .detail = "prontera 150,180",
                                .reachable = true};
  for (const bool staff : {false, true}) {
    probe.view.staff_tools = staff;
    for (int frame = 0; frame < 3; ++frame) {
      CHECK(probe.Frame().verb == ClipVerb::kNothing);
    }
  }
}

TEST_CASE("Presse-papiers : la touche 2 recopie la deuxième ligne", "[ui][clipboard]") {
  ClipboardProbe probe;
  static_cast<void>(probe.Frame());
  static_cast<void>(probe.Frame());
  ImGui::SetCurrentContext(probe.ui.handle());
  ImGui::GetIO().AddKeyEvent(ImGuiKey_2, true);
  const ro::ui::ClipboardWindowAsk ask = probe.Frame();
  CHECK(ask.verb == ClipVerb::kCopy);
  CHECK(ask.serial == 5);
}

namespace {

// Le brouillon ouvert sur la ligne « Poring », comme F2 ou le menu l'ouvrent.
void OpenDraft(ClipboardProbe& probe) {
  probe.state.editing_serial = 7;
  probe.state.draft = {};
  std::ranges::copy(std::string_view("Poring"), probe.state.draft.begin());
  probe.state.draft_focus = true;
  probe.state.draft_cursor_pending = true;
}

}  // namespace

TEST_CASE("Presse-papiers : Entrée renvoie la ligne modifiée", "[ui][clipboard]") {
  ClipboardProbe probe;
  static_cast<void>(probe.Frame());
  OpenDraft(probe);
  // Le focus demandé ne s'active qu'à l'image suivante : deux images avant de taper.
  static_cast<void>(probe.Frame());
  static_cast<void>(probe.Frame());
  ImGui::SetCurrentContext(probe.ui.handle());
  ImGui::GetIO().AddInputCharactersUTF8("!");
  static_cast<void>(probe.Frame());
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, true);
  const ro::ui::ClipboardWindowAsk ask = probe.Frame();
  CHECK(ask.verb == ClipVerb::kRewrite);
  CHECK(ask.serial == 7);
  CHECK(ask.text == "Poring!");
  CHECK(probe.state.editing_serial == 0);
}

TEST_CASE("Presse-papiers : Échap annule sans fermer la fenêtre", "[ui][clipboard]") {
  ClipboardProbe probe;
  static_cast<void>(probe.Frame());
  OpenDraft(probe);
  static_cast<void>(probe.Frame());
  static_cast<void>(probe.Frame());
  ImGui::SetCurrentContext(probe.ui.handle());
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
  CHECK(probe.Frame().verb == ClipVerb::kNothing);
  CHECK(probe.state.editing_serial == 0);
  CHECK(probe.state.escape_taken);
  CHECK(probe.state.open);
}

TEST_CASE("Presse-papiers : une ligne oubliée emporte son brouillon", "[ui][clipboard]") {
  ClipboardProbe probe;
  OpenDraft(probe);
  probe.state.editing_serial = 99;
  static_cast<void>(probe.Frame());
  CHECK(probe.state.editing_serial == 0);
}

TEST_CASE("Presse-papiers : une image ou un texte trop long ne se modifie pas", "[ui][clipboard]") {
  CHECK(ro::ui::ClipEditable(ClipEntryView{.text = "Poring"}));
  CHECK_FALSE(ro::ui::ClipEditable(ClipEntryView{.kind = ClipKind::kPicture}));
  const std::string long_text(ro::ui::kClipboardDraftSize, 'a');
  CHECK_FALSE(ro::ui::ClipEditable(ClipEntryView{.text = long_text}));
}
