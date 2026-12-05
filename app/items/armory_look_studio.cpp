#include "items/armory_look_studio.h"

#include <optional>
#include <utility>

namespace moonclient {
namespace {

class WardrobeLookStudio final : public ArmoryLookStudio {
 public:
  WardrobeLookStudio(ro::vfs::Vfs& vfs, const ro::render::SpriteCatalog& catalog,
                     ArmoryLookCanvasMaker make_canvas)
      : wardrobe_(vfs, catalog, std::nullopt), make_canvas_(std::move(make_canvas)) {}

  [[nodiscard]] std::unique_ptr<ArmoryMannequinCanvas> MakeCanvas(std::size_t direction) override {
    return make_canvas_ ? make_canvas_(wardrobe_, direction) : nullptr;
  }

 private:
  ro::render::ActorWardrobe wardrobe_;
  ArmoryLookCanvasMaker make_canvas_;
};

}  // namespace

std::unique_ptr<ArmoryLookStudio> MakeWardrobeLookStudio(ro::vfs::Vfs& vfs,
                                                         const ro::render::SpriteCatalog& catalog,
                                                         ArmoryLookCanvasMaker make_canvas) {
  return std::make_unique<WardrobeLookStudio>(vfs, catalog, std::move(make_canvas));
}

ro::render::SpriteCatalog ArmoryLookStudioCatalog(const ro::render::SpriteCatalog& full) {
  ro::render::SpriteCatalog reduced;
  reduced.tables = full.tables;
  return reduced;
}

ArmoryLookStudioMaker WardrobeLookStudioMaker(ro::vfs::Vfs& vfs,
                                              const ro::render::SpriteCatalog& full,
                                              ArmoryLookCanvasMaker make_canvas) {
  auto reduced = std::make_shared<std::optional<ro::render::SpriteCatalog>>();
  return [&vfs, &full, reduced, make_canvas = std::move(make_canvas)]() {
    if (!reduced->has_value()) {
      *reduced = ArmoryLookStudioCatalog(full);
    }
    return MakeWardrobeLookStudio(vfs, **reduced, make_canvas);
  };
}

}  // namespace moonclient
