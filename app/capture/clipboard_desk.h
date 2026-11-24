#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ro/render/gl_texture.h"
#include "ro/ui/chat_input.h"
#include "ro/ui/clipboard_window.h"
#include "ro/ui/rich_text.h"
#include "ro/vfs/item_link.h"
#include "ro/vfs/item_table.h"
#include "ro/vfs/item_words.h"

#include "capture/clipboard_history.h"
#include "chat/chat_monster_link.h"

struct ImGuiContext;

namespace moonclient {

// CE QUE LA FENÊTRE DE L'HISTORIQUE ÉCHANGE AVEC L'ÉTAGE D'INTERFACE : son
// état, la vue qu'elle dessine, l'intention qu'elle rend.
struct ClipboardRound {
  ro::ui::ClipboardWindowState state;
  ro::ui::ClipboardWindowView view;
  ro::ui::ClipboardWindowAsk ask;
  // RANGÉ DANS UNE CONVERSATION : l'interrupteur que le profil de disposition
  // retient, et que la partie recopie des onglets à chaque image — voir
  // `ChatTabsView::FollowPanelDock`.
  bool docked = false;
};

// CE QUE LA FENÊTRE DEMANDE ET QUE LE BUREAU NE SAIT PAS FAIRE SEUL : changer
// l'option, guider la navigation, téléporter le staff.
struct ClipboardDeskAsk {
  // L'état d'option demandé, quand la fenêtre en demande un.
  std::optional<bool> recording;
  // Le lieu d'une ligne, à rejoindre ; `warp` dit par le `@warp` du staff
  // plutôt que par le guidage.
  std::optional<ro::ui::RichPlace> place;
  bool warp = false;
  // Le monstre d'une ligne, à décrire ; `summon` dit par le `@monster` du
  // staff plutôt que par sa fiche.
  std::optional<MonsterLink> monster;
  // L'item d'une ligne, à décrire ; `summon` dit par le `@item` du staff.
  std::optional<ro::vfs::ItemLink> item;
  bool summon = false;
};

// CE QUE LE JEU PRÊTE AU BUREAU POUR LIRE LES LIGNES : le droit du staff, qui
// montre ses gestes, et les tables qui nomment un item dont la balise ne porte
// que des codes. Nulles, l'item se nomme par son identifiant.
struct ClipboardLinkContext {
  bool staff_tools = false;
  const ro::vfs::ItemTable* items = nullptr;
  const ro::vfs::ItemWords* item_words = nullptr;
};

// CE QUE LES OPTIONS DEMANDENT DE L'HISTORIQUE : s'il note, combien il
// retient, s'il se garde d'une session à l'autre, et dans quel fichier.
struct ClipboardKeeping {
  bool recording = false;
  bool saved = false;
  std::size_t capacity = kClipboardHistoryCapacity;
  std::filesystem::path file;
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
  // précédente et compose la vue. Rend ce que la fenêtre demande au-delà.
  //
  // `chat_input` est la saisie où « coller dans la conversation » écrit ; nulle,
  // le geste est grisé.
  [[nodiscard]] ClipboardDeskAsk Advance(ClipboardRound& round, const ClipboardKeeping& keeping,
                                         ro::ui::ChatInputState* chat_input,
                                         const ClipboardLinkContext& context);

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
  // Les lieux et les monstres des lignes, lus dans leur balise : `reachable`,
  // `describable` et `detail`.
  void MarkLinks(const ClipboardLinkContext& context);
  // LE FICHIER DE L'HISTORIQUE GARDÉ : relu quand la garde s'allume, réécrit
  // peu après chaque changement, effacé quand elle s'éteint.
  //
  // 🔴 IL N'EXISTE QUE TANT QUE L'HISTORIQUE ET SA GARDE SONT ALLUMÉS. Un
  // fichier trouvé au lancement, garde éteinte, est effacé aussi : le réglage a
  // pu être retouché à la main, et ce qui a été copié ne traîne pas.
  void KeepOnDisk(const ClipboardKeeping& keeping, std::uint64_t now_ms);
  void WriteKept(std::uint64_t now_ms);

  ClipboardHistory history_;
  // Le contexte où l'écoute est posée, et la fonction qu'elle a remplacée.
  ImGuiContext* listened_ = nullptr;
  void (*forward_)(ImGuiContext*, const char*) = nullptr;
  // Les vignettes téléversées, par copie ; refaites quand l'historique bouge.
  std::map<std::uint32_t, ro::render::GlTexture> thumbnails_;
  std::uint64_t thumbnails_revision_ = 0;
  std::uint64_t next_foreign_check_ms_ = 0;
  // Une copie que le bureau pose lui-même et note à sa façon : l'écoute la
  // laisse passer.
  bool quiet_ = false;
  std::vector<ro::ui::ClipEntryView> rows_;
  // Les libellés des lieux et des monstres, que `detail` des lignes désigne :
  // refaits avec elles.
  std::vector<std::string> link_labels_;
  // Le fichier gardé, vide tant que la garde n'est pas allumée ; la révision
  // qu'il porte, et quand l'écrire.
  std::filesystem::path kept_file_;
  std::uint64_t kept_revision_ = 0;
  std::uint64_t write_due_ms_ = 0;
  // Le fichier a été effacé une fois, garde éteinte : inutile de le refaire à
  // chaque image.
  bool absence_checked_ = false;
};

}  // namespace moonclient
