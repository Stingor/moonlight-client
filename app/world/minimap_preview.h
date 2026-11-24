#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "ro/render/gl_texture.h"
#include "ro/render/map_preview_paint.h"
#include "ro/render/map_scene.h"
#include "ro/ui/skin_art.h"

namespace moonclient {

// L'APERÇU RENDU DE LA CARTE MONTÉE, que la minimap montre à la place du
// bitmap de l'installation : voir `ro/render/map_preview.h`.
//
// Il se peint UNE FOIS par carte, avec les renderers de la partie, et se
// repeint quand la carte change ou que ses renderers ont été retéléversés — une
// retouche du sol ou du décor. Un échec ne se retente pas avant le changement
// suivant : la minimap retombe alors sur le bitmap.
class MinimapPreview {
 public:
  // Ce qui, outre le nom de la carte, distingue un aperçu d'un autre.
  struct Painted {
    std::uint64_t terrain_uploads = 0;
    std::uint64_t model_uploads = 0;
    std::int32_t cells_width = 0;
    std::int32_t cells_height = 0;

    [[nodiscard]] friend bool operator==(const Painted&, const Painted&) = default;
  };

  // Peint l'aperçu de `map_name` s'il n'est pas celui qu'on tient.
  void Refresh(std::string_view map_name, const Painted& painted, const ro::render::MapScene& scene,
               const ro::render::MapPreviewPainters& painters);

  // L'aperçu tenu ; vide tant qu'aucun n'a réussi.
  [[nodiscard]] ro::ui::SkinImage image() const;

 private:
  std::string map_name_;
  std::optional<Painted> painted_;
  ro::render::GlTexture texture_;
  std::int32_t width_px_ = 0;
  std::int32_t height_px_ = 0;
};

}  // namespace moonclient
