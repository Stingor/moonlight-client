#pragma once

#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "patcher/patch_fetcher.h"

namespace moonclient::test_support {

// Un réseau qui sert ce qu'on lui a confié, et compte ce qu'on lui demande.
//
// ⚠ IL RESPECTE LA BORNE comme le vrai : un contenu plus long que
// `limit_bytes` échoue sans rien écrire.
class FakePatchFetcher final : public patcher::PatchFetcher {
 public:
  std::map<std::string, std::string> served;
  std::vector<std::string> requested;

  ro::core::Result<std::string> FetchText(const std::string& url, std::uint64_t limit_bytes,
                                          std::stop_token /*stop*/) override {
    requested.push_back(url);
    const auto found = served.find(url);
    if (found == served.end()) {
      return ro::core::Fail(ro::core::ErrorCode::kIoFailure, url + " : 404");
    }
    if (found->second.size() > limit_bytes) {
      return ro::core::Fail(ro::core::ErrorCode::kIoFailure, url + " : au-delà de la borne");
    }
    return found->second;
  }

  ro::core::Result<void> FetchToFile(const std::string& url,
                                     const std::filesystem::path& destination,
                                     std::uint64_t limit_bytes,
                                     const patcher::FetchProgressSink& on_progress,
                                     std::stop_token stop) override {
    auto text = FetchText(url, limit_bytes, stop);
    if (!text) {
      return std::unexpected(text.error());
    }
    std::ofstream(destination, std::ios::binary) << *text;
    if (on_progress) {
      on_progress(patcher::FetchProgress{text->size(), text->size()});
    }
    return {};
  }

  // Les octets d'où chaque reprise est partie, dans l'ordre des appels.
  std::vector<std::uint64_t> resumed_from;
  // Vrai : le serveur ignore `Range` et renvoie le fichier entier.
  bool ignores_range = false;
  // Non nul : la connexion tombe après ce nombre d'octets reçus.
  std::uint64_t cut_after_bytes = 0;

  ro::core::Result<void> FetchRemainder(const std::string& url,
                                        const std::filesystem::path& partial,
                                        std::uint64_t total_bytes,
                                        const patcher::FetchProgressSink& on_progress,
                                        std::stop_token stop) override {
    std::error_code absent;
    const std::uint64_t held_bytes =
        std::filesystem::exists(partial, absent) ? std::filesystem::file_size(partial, absent) : 0;
    if (held_bytes > total_bytes) {
      return ro::core::Fail(ro::core::ErrorCode::kIoFailure, url + " : partiel trop long");
    }
    if (held_bytes == total_bytes) {
      return {};
    }
    resumed_from.push_back(held_bytes);
    auto text = FetchText(url, total_bytes, stop);
    if (!text) {
      return std::unexpected(text.error());
    }
    const std::uint64_t start_bytes = ignores_range ? 0 : held_bytes;
    std::string piece = text->substr(start_bytes);
    const bool cut = cut_after_bytes != 0 && piece.size() > cut_after_bytes;
    if (cut) {
      piece.resize(cut_after_bytes);
    }
    std::ofstream(partial, std::ios::binary | (ignores_range ? std::ios::trunc : std::ios::app))
        << piece;
    if (on_progress) {
      on_progress(patcher::FetchProgress{piece.size(), text->size() - start_bytes});
    }
    if (cut) {
      return ro::core::Fail(ro::core::ErrorCode::kIoFailure, url + " : connexion perdue");
    }
    return {};
  }
};

}  // namespace moonclient::test_support
