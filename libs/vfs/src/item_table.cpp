#include "ro/vfs/item_table.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ro/vfs/encoding.h"
#include "ro/vfs/item_info_text.h"

namespace ro::vfs {
namespace {

core::Error Refused(std::string detail) {
  return core::Error{core::ErrorCode::kCorruptData, "table des objets : " + std::move(detail)};
}

// Les lignes de description, telles que le CLIENT les pose.
//
// 🔴 UN `#` EN FIN DE LIGNE N'EST PAS DU TEXTE : c'est la marque d'un trait de
// séparation, et le script de chargement du client la traite ainsi —
//
//     if string.find(v, '#', -1) then
//         AddItemIdentifiedDesc(ItemID, v:sub(1, -2))
//         AddItemIdentifiedDesc(ItemID, "________________________")
//     else
//         AddItemIdentifiedDesc(ItemID, v)
//     end
//
// La ligne perd donc son dernier caractère, et une ligne de soulignés la suit.
//
// ⚠ ICI ET NON AU RENDU : ce module rend les lignes que la fonction d'ajout du
// client aurait produites, et tout ce qui les affiche — fenêtre, aperçu,
// infobulle — les reçoit déjà justes. Laissé au rendu, chaque afficheur aurait
// sa version de la règle, et l'un d'eux l'oublierait.
void AppendLines(std::vector<std::string>&& told, std::vector<std::string>& lines) {
  for (std::string& shown : told) {
    // ⚠ EN DERNIÈRE POSITION SEULEMENT : un « # » au milieu d'une phrase est un
    // dièse, et le script du client ne regarde lui aussi que le dernier
    // caractère.
    const bool ruled = !shown.empty() && shown.back() == '#';
    if (ruled) {
      shown.pop_back();
    }
    lines.push_back(std::move(shown));
    if (ruled) {
      lines.emplace_back(kDescriptionRule);
    }
  }
}

// Ce qui ouvre la ligne d'apparence de l'en-tête.
constexpr std::string_view kViewLinePrefix = "ViewID : ";

// LES TROIS LIGNES QUE LE SCRIPT DE CHARGEMENT POSE EN TÊTE. Voir l'en-tête.
//
// ⚠ `ItemOwnLines` LES RETIRE, dans cet ordre : une ligne ajoutée ici s'y ajoute.
[[nodiscard]] std::vector<std::string> HeaderLines(std::uint32_t item_id, std::uint16_t view_id) {
  const std::string number = std::to_string(item_id);
  std::vector<std::string> lines;
  std::string link(kDatabaseLinkPrefix);
  link += number;
  link += kDatabaseLinkInfo;
  link += ItemDatabaseUrl(item_id);
  link += kDatabaseLinkSuffix;
  lines.push_back(std::move(link));
  // ⚠ SEULEMENT S'IL Y EN A UNE : le script teste `ViewID > 0`, et une apparence
  // nulle veut dire « rien à montrer » — l'écrire serait une ligne de bruit sur
  // la moitié des objets.
  if (view_id > 0) {
    lines.push_back(std::string(kViewLinePrefix) + std::to_string(view_id));
  }
  lines.emplace_back(kDescriptionGap);
  return lines;
}

}  // namespace

core::Result<ItemEntry> DescribeItem(ItemInfoRecord record) {
  // ⚠ L'ALLER-RETOUR SE VÉRIFIE : un caractère que le CP949 n'a pas peut se
  // remplacer en silence par un caractère de repli, et la ressource désignerait
  // alors un autre fichier.
  auto archived = Utf8ToCp949(record.resource);
  const auto back = archived ? Cp949ToUtf8(*archived) : archived;
  if (!back || *back != record.resource) {
    return std::unexpected(
        Refused("objet " + std::to_string(record.item_id) + " : ressource intraduisible en CP949"));
  }
  const std::optional<formats::IconTint> tint = formats::IconTintFromWord(record.tint);
  if (!tint.has_value()) {
    return std::unexpected(Refused("objet " + std::to_string(record.item_id) +
                                   " : teinte inconnue « " + record.tint + " »"));
  }
  ItemEntry described;
  described.tint = *tint;
  described.name = std::move(record.name);
  described.resource = std::move(*archived);
  described.view_id = record.view;
  described.card_slots = record.slots;
  // ⚠ LES TROIS LIGNES DU SCRIPT AVANT CELLES DE LA TABLE : voir l'en-tête.
  described.description = HeaderLines(record.item_id, record.view);
  AppendLines(std::move(record.description), described.description);
  return described;
}

std::span<const std::string> ItemOwnLines(const ItemEntry& entry) {
  const std::span<const std::string> lines(entry.description);
  if (lines.empty() || !lines.front().starts_with(kDatabaseLinkPrefix)) {
    return lines;
  }
  // ⚠ LE BLANC CLÔT TOUJOURS L'EN-TÊTE : une première ligne de l'objet qui
  // commencerait comme celle de l'apparence vient après lui, et reste.
  std::span<const std::string> own = lines.subspan(1);
  if (!own.empty() && own.front().starts_with(kViewLinePrefix)) {
    own = own.subspan(1);
  }
  if (!own.empty() && own.front() == kDescriptionGap) {
    own = own.subspan(1);
  }
  return own;
}

void ItemTable::Put(std::uint32_t item_id, ItemEntry entry) { by_id_[item_id] = std::move(entry); }

const ItemEntry* ItemTable::Find(std::uint32_t item_id) const {
  const auto found = by_id_.find(item_id);
  return found != by_id_.end() ? &found->second : nullptr;
}

std::uint16_t ItemTable::ViewOf(std::uint32_t item_id) const {
  const ItemEntry* entry = Find(item_id);
  return entry != nullptr ? entry->view_id : 0;
}

std::string_view ItemTable::ResourceOf(std::uint32_t item_id) const {
  const ItemEntry* entry = Find(item_id);
  return entry != nullptr ? std::string_view(entry->resource) : std::string_view();
}

std::string ItemDatabaseUrl(std::uint32_t item_id) {
  return std::string(kDatabasePageUrl) + std::to_string(item_id);
}

core::Result<ItemTable> ParseItemTable(std::string_view yaml_text) {
  ItemTable table;
  auto read = ReadItemInfoText(yaml_text, [&table](ItemInfoRecord&& record) -> core::Result<void> {
    const std::uint32_t item_id = record.item_id;
    auto described = DescribeItem(std::move(record));
    if (!described) {
      return std::unexpected(described.error());
    }
    table.Put(item_id, std::move(*described));
    return {};
  });
  if (!read) {
    return std::unexpected(read.error());
  }
  return table;
}

core::Result<ItemTable> ReadItemTable(Vfs& vfs) {
  auto bytes = vfs.Read(std::string(kItemInfoPath));
  if (!bytes) {
    if (bytes.error().code == core::ErrorCode::kNotFound) {
      return ItemTable{};
    }
    return std::unexpected(bytes.error());
  }
  const std::string_view text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
  return ParseItemTable(text);
}

}  // namespace ro::vfs
