// LES GESTES SUR UN LIEN DE STYLE : la recette d'une palette, qui voyage
// entière dans la conversation.

#include <cstdint>

#include <imgui.h>

#include "chat/chat_item_link.h"
#include "game/game.h"
#include "game/ui_windows.h"

namespace moonclient {

// CE QU'UN GESTE SUR UN LIEN DE STYLE DEMANDE.
//
// 🔴 AUCUN DE CES TROIS-LÀ NE TOUCHE AU PERSONNAGE, et c'est la règle de tout
// le chantier des palettes : un code vient d'un AUTRE JOUEUR, et il ne doit
// pas pouvoir changer une apparence d'un simple clic. Le clic montre, le menu
// charge dans l'éditeur, et c'est la validation qui engage.
void Game::FollowStyleLink(const ChatLinkTarget& aimed, ro::ui::ChatLinkGesture gesture,
                           std::uint32_t now_ms) {
  switch (gesture) {
    case ro::ui::ChatLinkGesture::kDescribe:
      // « Voir ce style » : le seul aperçu honnête d'une recette, qui ne veut
      // rien dire hors d'un sprite — le NÔTRE.
      if (style_preview_.has_value()) {
        static_cast<void>(style_preview_->Open(aimed.code, aimed.owner, windows_.style_preview));
      }
      break;
    case ro::ui::ChatLinkGesture::kTryStyle:
      // ⚠ LA FENÊTRE S'OUVRE AVEC : charger un code dans un éditeur fermé
      // serait un geste sans réponse visible.
      windows_.style->open = true;
      static_cast<void>(style_view_->TryCode(aimed.code, now_ms));
      break;
    case ro::ui::ChatLinkGesture::kCopyCode:
      // ⚠ LE CODE TEL QU'IL A VOYAGÉ : ré-encoder perdrait ce qu'une version
      // future y ajouterait, et ce qu'on colle ne serait plus ce qu'on a reçu.
      ImGui::SetClipboardText(aimed.code.c_str());
      break;
    case ro::ui::ChatLinkGesture::kRepost:
      PostStyleLink(aimed.code, aimed.owner);
      break;
    case ro::ui::ChatLinkGesture::kNothing:
    case ro::ui::ChatLinkGesture::kMenu:
    case ro::ui::ChatLinkGesture::kOpenDatabase:
    case ro::ui::ChatLinkGesture::kItemInfo:
    case ro::ui::ChatLinkGesture::kWhoDrops:
    case ro::ui::ChatLinkGesture::kMarketSearch:
    case ro::ui::ChatLinkGesture::kGameDatabase:
    case ro::ui::ChatLinkGesture::kVoteShop:
    case ro::ui::ChatLinkGesture::kOpenBestiary:
    case ro::ui::ChatLinkGesture::kOpenInNavigation:
    case ro::ui::ChatLinkGesture::kPlaceContents:
    case ro::ui::ChatLinkGesture::kStaffWarp:
    case ro::ui::ChatLinkGesture::kStaffNaviTag:
    case ro::ui::ChatLinkGesture::kStaffTag:
    case ro::ui::ChatLinkGesture::kCopyId:
    case ro::ui::ChatLinkGesture::kCopyName:
    case ro::ui::ChatLinkGesture::kCopyAegisName:
    case ro::ui::ChatLinkGesture::kWhisperWindow:
    case ro::ui::ChatLinkGesture::kInviteParty:
    case ro::ui::ChatLinkGesture::kInviteGuild:
    case ro::ui::ChatLinkGesture::kAddFriend:
    case ro::ui::ChatLinkGesture::kMonsterSheet:
    case ro::ui::ChatLinkGesture::kShareRespawn:
    case ro::ui::ChatLinkGesture::kGuideToTomb:
    case ro::ui::ChatLinkGesture::kWhereToFind:
    case ro::ui::ChatLinkGesture::kMobInfo:
    case ro::ui::ChatLinkGesture::kWhereIs:
    case ro::ui::ChatLinkGesture::kAddToMvpLog:
    case ro::ui::ChatLinkGesture::kInviteMvp:
    case ro::ui::ChatLinkGesture::kToggleMvpIgnored:
    case ro::ui::ChatLinkGesture::kShowImageOnce:
    case ro::ui::ChatLinkGesture::kAllowImageHost:
    case ro::ui::ChatLinkGesture::kViewImage:
    case ro::ui::ChatLinkGesture::kSeeInAlbum:
    case ro::ui::ChatLinkGesture::kPostWhereToFind:
    case ro::ui::ChatLinkGesture::kGoThere:
      break;
  }
}

}  // namespace moonclient
