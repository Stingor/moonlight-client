// LE BANC DES CAPTURES DE L'ARMURERIE À L'ÉCHELLE : chaque onglet peint hors
// écran, avec l'habillage et les polices du jeu, à 125 % et à la plus grande
// échelle, sur l'armurerie d'essai.
//
// CACHÉ : il lit l'installation du joueur, en lecture seule, et n'écrit que
// dans le dossier qu'on lui donne.
//
//   MOONCLIENT_INSTALL=<dossier du client> MOONCLIENT_CAPTURE_OUT=<dossier>
//   ro_tests "[.capture][armory]"
//
// Une image par onglet et par échelle, `<échelle>_<surface>.png`, rognée à la
// fenêtre.

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <glad/glad.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_internal.h>

#include <catch2/catch_test_macros.hpp>

#include "ro/core/byte_source.h"
#include "ro/core/console.h"
#include "ro/formats/image.h"
#include "ro/formats/png.h"
#include "ro/render/gl_context.h"
#include "ro/render/offscreen_target.h"
#include "ro/render/skin_pieces.h"
#include "ro/render/skin_textures.h"
#include "ro/ui/armory_window.h"
#include "ro/ui/font_setup.h"
#include "ro/ui/system_fonts.h"
#include "ro/ui/ui_context.h"
#include "ro/vfs/vfs.h"

#include "game/client_config.h"
#include "ui/armory_samples.h"
#include "ui/armory_scale_samples.h"

namespace {

using ro::ui::ArmoryTab;

constexpr int kPieceCount = 24;
constexpr int kSettleFrames = 8;
constexpr float kFrameSeconds = 1.0F / 60.0F;
// L'écran d'essai à cent pour cent ; il grandit avec l'échelle.
constexpr float kScreenWidthPixels = 1600.0F;
constexpr float kScreenHeightPixels = 900.0F;
constexpr std::size_t kRgbaBytes = 4;
constexpr float kPercent = 100.0F;
constexpr std::array<float, 2> kScales = {1.25F, ro::ui::kLargestInterfaceScale};

struct Shot {
  std::string_view name;
  ArmoryTab tab = ArmoryTab::kSets;
  bool sheet = false;
  bool icons = false;
  // La garde-robe servie, sa bande au-dessus de la grille des costumes.
  bool wardrobe = false;
};

constexpr std::array<Shot, 8> kShots = {
    Shot{.name = "sets"},
    Shot{.name = "fiche_d_un_set", .sheet = true},
    Shot{.name = "pieces", .tab = ArmoryTab::kPieces},
    Shot{.name = "pieces_en_grille", .tab = ArmoryTab::kPieces, .icons = true},
    Shot{.name = "sur_moi", .tab = ArmoryTab::kOnMe},
    Shot{.name = "costumes", .tab = ArmoryTab::kLooks},
    Shot{.name = "garde_robe", .tab = ArmoryTab::kLooks, .wardrobe = true},
    Shot{.name = "journal", .tab = ArmoryTab::kJournal},
};

[[nodiscard]] ro::core::Result<ro::vfs::Vfs> MountInstallation(const std::filesystem::path& root) {
  auto source = ro::core::FileByteSource::Open(root / moonclient::kClientConfigFileName);
  if (!source) {
    return std::unexpected(source.error());
  }
  auto bytes = (*source)->ReadBlock(0, (*source)->size());
  if (!bytes) {
    return std::unexpected(bytes.error());
  }
  auto parsed = moonclient::ParseClientConfig(
      std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()));
  if (!parsed) {
    return std::unexpected(parsed.error());
  }
  return ro::vfs::Vfs::Mount(ro::vfs::MountOptions{.root = root, .archives = parsed->archives});
}

[[nodiscard]] ro::ui::SkinArt ArtOf(const ro::render::SkinTextures& textures) {
  ro::ui::SkinArt art;
  for (std::size_t rank = 0; rank < ro::render::kSkinPieceCount; ++rank) {
    const auto piece_name = static_cast<ro::render::SkinPiece>(rank);
    const ro::render::SkinTextures::Piece& piece = textures.Get(piece_name);
    art.Set(piece_name,
            piece.valid() ? ro::ui::SkinImage{.id = static_cast<ImTextureID>(piece.texture.name()),
                                              .width = static_cast<float>(piece.width),
                                              .height = static_cast<float>(piece.height)}
                          : ro::ui::SkinImage{});
  }
  return art;
}

// LE RECTANGLE DE LA FENÊTRE, découpé dans l'image entière.
[[nodiscard]] ro::formats::Image Cropped(const ro::formats::Image& whole,
                                         const ImGuiWindow& window) {
  const int left = std::max(0, static_cast<int>(window.Pos.x));
  const int top = std::max(0, static_cast<int>(window.Pos.y));
  const int right = std::min(whole.width, static_cast<int>(window.Pos.x + window.Size.x));
  const int bottom = std::min(whole.height, static_cast<int>(window.Pos.y + window.Size.y));
  ro::formats::Image cut;
  cut.width = std::max(0, right - left);
  cut.height = std::max(0, bottom - top);
  cut.pixels.reserve(static_cast<std::size_t>(cut.width) * static_cast<std::size_t>(cut.height) *
                     kRgbaBytes);
  for (int row = top; row < bottom; ++row) {
    const auto from = (static_cast<std::size_t>(row) * static_cast<std::size_t>(whole.width) +
                       static_cast<std::size_t>(left)) *
                      kRgbaBytes;
    const auto length = static_cast<std::size_t>(cut.width) * kRgbaBytes;
    cut.pixels.insert(cut.pixels.end(), whole.pixels.begin() + static_cast<std::ptrdiff_t>(from),
                      whole.pixels.begin() + static_cast<std::ptrdiff_t>(from + length));
  }
  return cut;
}

}  // namespace

TEST_CASE("Armurerie : captures hors écran à l'échelle", "[.capture][armory]") {
  const std::optional<std::string> install = ro::core::Environment("MOONCLIENT_INSTALL");
  const std::optional<std::string> output = ro::core::Environment("MOONCLIENT_CAPTURE_OUT");
  if (!install.has_value() || !output.has_value()) {
    SKIP("MOONCLIENT_INSTALL et MOONCLIENT_CAPTURE_OUT nomment l'installation et la sortie");
  }
  const int widest = static_cast<int>(kScreenWidthPixels * ro::ui::kLargestInterfaceScale);
  const int tallest = static_cast<int>(kScreenHeightPixels * ro::ui::kLargestInterfaceScale);
  auto context = ro::render::GlContext::CreateHeadless(widest, tallest);
  if (!context) {
    SKIP("pas de contexte OpenGL : " + ro::core::Describe(context.error()));
  }
  auto vfs = MountInstallation(*install);
  REQUIRE(vfs.has_value());
  const ro::render::SkinTextures skin =
      ro::render::SkinTextures::Upload(ro::render::LoadSkinPieces(*vfs));
  const ro::ui::SkinArt art = ArtOf(skin);
  std::filesystem::create_directories(*output);

  for (const float scale : kScales) {
    const float screen = std::max(1.0F, scale);
    const ro::ui::Viewport viewport{.width_px = kScreenWidthPixels * screen,
                                    .height_px = kScreenHeightPixels * screen};
    auto target = ro::render::OffscreenTarget::Create(static_cast<int>(viewport.width_px),
                                                      static_cast<int>(viewport.height_px));
    REQUIRE(target.has_value());
    for (const Shot& shot : kShots) {
      CAPTURE(scale, shot.name);
      ro::ui::UiContext ui;
      ui.UseFonts(ro::ui::FontSetup{.families = ro::ui::SystemFontFamilies()});
      REQUIRE(ImGui_ImplOpenGL3_Init("#version 330"));
      ui.SetInterfaceScale(scale);
      ro::test_support::ArmorySample sample(kPieceCount);
      ro::test_support::ArmoryLookSample looks;
      if (shot.wardrobe) {
        looks.ServeWardrobe();
      }
      ro::ui::ArmoryJournalView journal = ro::test_support::ArmorySampleJournal();
      sample.view.organize = true;
      sample.view.looks = &looks.view;
      sample.view.journal = &journal;
      ro::ui::ArmoryWindowState state;
      state.open = true;
      state.tab_request = shot.tab;
      state.pieces_grid = shot.icons;
      if (shot.sheet) {
        state.open_set = sample.sets.front().set_no;
      }
      for (int frame = 0; frame < kSettleFrames; ++frame) {
        ImGui_ImplOpenGL3_NewFrame();
        ui.BeginFrame(viewport, kFrameSeconds);
        static_cast<void>(ro::ui::DrawArmoryWindow(state, sample.view, art));
        ui.EndFrame();
      }
      target->Bind();
      glViewport(0, 0, target->width(), target->height());
      glClearColor(0.0F, 0.0F, 0.0F, 1.0F);
      glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      glFinish();
      auto whole = target->ReadPixels();
      REQUIRE(whole.has_value());
      const ImGuiWindow* window = ImGui::FindWindowByName("###armory");
      REQUIRE(window != nullptr);
      auto png = ro::formats::EncodePng(Cropped(*whole, *window));
      REQUIRE(png.has_value());
      const int percent = static_cast<int>(scale * kPercent);
      const std::filesystem::path path =
          std::filesystem::path(*output) /
          (std::to_string(percent) + "_" + std::string(shot.name) + ".png");
      std::ofstream file(path, std::ios::binary);
      file.write(reinterpret_cast<const char*>(png->data()),
                 static_cast<std::streamsize>(png->size()));
      REQUIRE(file.good());
      ImGui_ImplOpenGL3_Shutdown();
    }
  }
}
