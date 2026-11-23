#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string_view>
#include <vector>

#include "ro/render/gl_texture.h"
#include "ro/ui/chat_input.h"
#include "ro/ui/clipboard_window.h"

#include "capture/clipboard_history.h"

struct ImGuiContext;

namespace moonclient {

// CE QUE LA FENÊTRE DE L'HISTORIQUE ÉCHANGE AVEC L'ÉTAGE D'INTERFACE : son
// état, la vue qu'elle dessine, l'intention qu'elle rend.
struct ClipboardRound {
  ro::ui::ClipboardWindowState state;
  ro::ui::ClipboardWindowView view;
  ro::ui::ClipboardWindowAsk ask;
};

// LE BUREAU DE L'HISTORIQUE : l'historique, l'écoute des copies d'ImGui, les
// vignettes des images, et ce que la fenêtre demande.
//
// 🔴 L'ÉCOUTE SE POSE SUR LE CONTEXTE D'IMGUI, à la place de la fonction que
// le dos SDL3 y a mise, et la rappelle. Toute copie d'interface — un menu, un
// Ctrl+C dans un champ — passe par là ; aucune des trente qui existent n'a à
// le savoir.
//
// ⚠ NI COPIABLE NI DÉPLAÇABLE : le contexte d'ImGui garde son adresse.
class ClipboardDesk {
 public:
  ClipboardDesk() = default;
  ClipboardDesk(const ClipboardDesk&) = delete;
  ClipboardDesk& operator=(const ClipboardDesk&) = delete;
  ClipboardDesk(ClipboardDesk&&) = delete;
  ClipboardDesk& operator=(ClipboardDesk&&) = delete;
  ~ClipboardDesk();

  [[nodiscard]] ClipboardHistory& history() noexcept { return history_; }

  // À CHAQUE IMAGE : suit l'option, pose l'écoute, joue l'intention de l'image
  // précédente et compose la vue. Rend l'état d'option que la fenêtre demande,
  // quand elle en demande un.
  //
  // `chat_input` est la saisie où « coller dans la conversation » écrit ; nulle,
  // le geste est grisé.
  [[nodiscard]] std::optional<bool> Advance(ClipboardRound& round, bool recording,
                                            ro::ui::ChatInputState* chat_input);

 private:
  static void Tap(ImGuiContext* context, const char* text);
  void Listen();
  void StopListening() noexcept;
  void Play(const ro::ui::ClipboardWindowAsk& ask, ro::ui::ChatInputState* chat_input,
            std::uint64_t now_ms);
  void Recopy(const ClipboardEntry& entry, std::uint64_t now_ms);
  // Un presse-papiers changé AILLEURS — dans une autre application — n'a plus
  // de ligne « en cours ». Regardé deux fois par seconde, fenêtre ouverte.
  void WatchForeignCopy(std::uint64_t now_ms);
  void KeepThumbnails();

  ClipboardHistory history_;
  // Le contexte où l'écoute est posée, et la fonction qu'elle a remplacée.
  ImGuiContext* listened_ = nullptr;
  void (*forward_)(ImGuiContext*, const char*) = nullptr;
  // Les vignettes téléversées, par copie ; refaites quand l'historique bouge.
  std::map<std::uint32_t, ro::render::GlTexture> thumbnails_;
  std::uint64_t thumbnails_revision_ = 0;
  std::uint64_t next_foreign_check_ms_ = 0;
  std::vector<ro::ui::ClipEntryView> rows_;
};

}  // namespace moonclient
