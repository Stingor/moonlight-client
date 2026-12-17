// LA LISTE DES COMMANDES DÉFILE : à la molette, à l'ascenseur, aux flèches — et
// le clavier revient au champ.

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/ui/chat_command_hints.h"
#include "ro/ui/chat_input.h"
#include "ro/ui/skin_art.h"
#include "ro/ui/ui_context.h"

namespace {

using ro::ui::ChatCommandHint;

constexpr ro::ui::Viewport kViewport{.width_px = 1280.0F, .height_px = 720.0F};
constexpr float kFrameSeconds = 1.0F / 60.0F;
constexpr float kWindowWidth = 420.0F;
constexpr float kRoomForInput = 200.0F;
// La barre est basse : la liste se déroule au-dessus d'elle.
constexpr float kWindowTop = 400.0F;
// Un point loin de tout, dans le décor.
constexpr float kFarAwayX = 900.0F;
constexpr float kFarAwayY = 100.0F;
// Assez d'images pour que le clavier revienne au champ.
constexpr int kSettleFrames = 5;
constexpr std::size_t kCommandCount = 30;
constexpr const char* kListWindow = "##commandes";
const ro::ui::SkinArt kNoArt;

struct Bench {
  ro::ui::UiContext ui;
  std::array<std::string, kCommandCount> names;
  std::array<ChatCommandHint, kCommandCount> hints{};
  ro::ui::ChatInputState state;
  ro::ui::ChatLinePreview preview;

  explicit Bench(std::size_t shown = kCommandCount) {
    for (std::size_t rank = 0; rank < kCommandCount; ++rank) {
      names[rank] = "cmd" + std::to_string(rank + 10);
      hints[rank] = ChatCommandHint{.sigil = '@', .name = names[rank]};
    }
    preview.target = "Alentour";
    preview.commands = std::span<const ChatCommandHint>(hints).first(shown);
    state.wants_focus = true;
    Settle();
    // Tapée, et non posée dans le tampon : le curseur est après elle.
    ImGui::GetIO().AddInputCharacter('@');
    Settle();
  }

  void Frame() {
    ui.BeginFrame(kViewport, kFrameSeconds);
    ImGui::SetNextWindowPos(ImVec2(0.0F, kWindowTop));
    ImGui::SetNextWindowSize(ImVec2(kWindowWidth, kRoomForInput));
    ImGui::Begin("essai");
    static_cast<void>(ro::ui::ChatInputHeight(state, preview, kRoomForInput, kNoArt));
    ro::ui::ChatInputAsk asked;
    static_cast<void>(ro::ui::DrawChatInput(state, preview, &asked, kNoArt));
    ImGui::End();
    ui.EndFrame();
  }

  void Settle() {
    for (int frame = 0; frame < kSettleFrames; ++frame) {
      Frame();
    }
  }

  void Press(ImGuiKey key) {
    ImGui::GetIO().AddKeyEvent(key, true);
    Frame();
    ImGui::GetIO().AddKeyEvent(key, false);
    Frame();
  }

  [[nodiscard]] std::string_view Line() const { return state.text.data(); }

  [[nodiscard]] static const ImGuiWindow& List() {
    const ImGuiWindow* list = ImGui::FindWindowByName(kListWindow);
    REQUIRE(list != nullptr);
    return *list;
  }

  [[nodiscard]] static bool ListShown() {
    const ImGuiWindow* list = ImGui::FindWindowByName(kListWindow);
    return list != nullptr && list->Active;
  }

  static void PointAt(ImVec2 at) { ImGui::GetIO().AddMousePosEvent(at.x, at.y); }

  // Le milieu de la première rangée en vue.
  [[nodiscard]] static ImVec2 FirstRow() {
    const ImGuiWindow& list = List();
    return {list.Pos.x + list.Size.x * 0.25F,
            list.Pos.y + ImGui::GetStyle().WindowPadding.y + ImGui::GetTextLineHeight() * 0.5F};
  }
};

}  // namespace

TEST_CASE("Commandes : la molette fait défiler, et le défilement tient", "[ui][chatbox]") {
  Bench bench;
  REQUIRE(Bench::ListShown());
  REQUIRE(Bench::List().ScrollbarY);
  CHECK(Bench::List().Scroll.y == 0.0F);

  Bench::PointAt(Bench::FirstRow());
  bench.Frame();
  ImGui::GetIO().AddMouseWheelEvent(0.0F, -1.0F);
  bench.Settle();
  const float scrolled = Bench::List().Scroll.y;
  CHECK(scrolled > 0.0F);
  bench.Settle();
  CHECK(Bench::List().Scroll.y == scrolled);
  // Le choix n'a pas bougé, et le champ a gardé le clavier.
  CHECK(bench.state.commands.chosen == 0);
  CHECK(bench.state.was_active);

  // Jusqu'au bout : la dernière commande est atteinte.
  for (std::size_t turn = 0; turn < kCommandCount; ++turn) {
    ImGui::GetIO().AddMouseWheelEvent(0.0F, -1.0F);
    bench.Frame();
  }
  bench.Settle();
  constexpr std::size_t kRowsAbove = kCommandCount - ro::ui::kChatCommandRowsShown;
  CHECK(Bench::List().Scroll.y == Bench::List().ScrollMax.y);
  CHECK(Bench::List().ScrollMax.y ==
        static_cast<float>(kRowsAbove) * ImGui::GetTextLineHeightWithSpacing());

  // Le clic prend la rangée qu'on voit, pas celle du haut de la liste.
  Bench::PointAt(Bench::FirstRow());
  ImGui::GetIO().AddMouseButtonEvent(0, true);
  bench.Frame();
  CHECK(bench.Line() == "@" + bench.names[kRowsAbove]);
}

TEST_CASE("Commandes : l'ascenseur garde la liste ouverte et rend le clavier", "[ui][chatbox]") {
  Bench bench;
  REQUIRE(Bench::List().ScrollbarY);
  const ImRect inner = Bench::List().InnerRect;
  const float rail = (inner.Max.x + Bench::List().Pos.x + Bench::List().Size.x) * 0.5F;
  // Loin sous la poignée : la piste.
  Bench::PointAt(ImVec2(rail, inner.Min.y + inner.GetHeight() * 0.75F));
  bench.Frame();
  ImGui::GetIO().AddMouseButtonEvent(0, true);
  for (int frame = 0; frame < 2 * kSettleFrames; ++frame) {
    bench.Frame();
    CHECK(Bench::ListShown());
  }
  CHECK(Bench::List().Scroll.y > 0.0F);
  ImGui::GetIO().AddMouseButtonEvent(0, false);
  for (int frame = 0; frame < 2 * kSettleFrames; ++frame) {
    bench.Frame();
    CHECK(Bench::ListShown());
  }
  CHECK(Bench::List().Scroll.y > 0.0F);
  CHECK(bench.state.was_active);
  // La frappe reprend où elle en était, et la liste revient en tête.
  ImGui::GetIO().AddInputCharacter('c');
  bench.Settle();
  CHECK(bench.Line() == "@c");
  CHECK(Bench::List().Scroll.y == 0.0F);
}

TEST_CASE("Commandes : les flèches amènent la rangée choisie en vue", "[ui][chatbox]") {
  Bench bench;
  const float row_height = ImGui::GetTextLineHeightWithSpacing();
  // Huit rangées se voient : la dixième en chasse deux.
  for (int step = 0; step < 9; ++step) {
    bench.Press(ImGuiKey_DownArrow);
  }
  CHECK(bench.state.commands.chosen == 9);
  CHECK(Bench::List().Scroll.y == 2.0F * row_height);
  // Remonter dans la fenêtre ne la fait pas défiler.
  for (int step = 0; step < 3; ++step) {
    bench.Press(ImGuiKey_UpArrow);
  }
  CHECK(bench.state.commands.chosen == 6);
  CHECK(Bench::List().Scroll.y == 2.0F * row_height);
}

TEST_CASE("Commandes : une liste qui tient n'a pas d'ascenseur", "[ui][chatbox]") {
  Bench bench(ro::ui::kChatCommandRowsShown);
  REQUIRE(Bench::ListShown());
  CHECK_FALSE(Bench::List().ScrollbarY);
  CHECK(Bench::List().ScrollMax.y == 0.0F);
}

TEST_CASE("Commandes : un clic dehors ferme la liste", "[ui][chatbox]") {
  Bench bench;
  REQUIRE(Bench::ListShown());
  Bench::PointAt(ImVec2(kFarAwayX, kFarAwayY));
  ImGui::GetIO().AddMouseButtonEvent(0, true);
  bench.Settle();
  CHECK_FALSE(Bench::ListShown());
}
