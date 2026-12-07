#pragma once

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "ro/core/error.h"

#include "support/armory_capture.h"

namespace ro::test_support {

// UNE CAPTURE EN TEXTE, telle que le robot du serveur l'écrit : une ligne par
// paquet, dans l'ordre où la liaison les a portés,
//
//   <C|S> <opcode> <longueur> <octets en hexadécimal>
//
// C : émis par le client, S : reçu du serveur ; l'opcode en hexadécimal. Une
// ligne « # geste : … » ouvre un geste ; les autres lignes « # » commentent,
// et l'en-tête y écrit l'état final attendu :
//
//   #   pièce <n> : <rangée|sortie>, objet <id>, +<raffinement>[, étoilée]
//   #   set <n> : '<nom>', genre <g>, job <j>, places {<slot>: <pièce>, …}
//                 [, rang <r>, marque <m>, <ouvert|verrouillé>]
//
// ⚠ LE TEXTE EST DÉJÀ DÉCOUPÉ EN TRAMES, mais il se rejoue en SEGMENTS, un par
// ligne, pour que le lecteur de trames du client refasse le découpage et
// prouve qu'il connaît la longueur de chaque opcode.

// Un pas entre deux paquets : la capture ne dit pas l'heure.
inline constexpr std::uint32_t kTextCaptureStepMs = 10;

struct CaptureGesture {
  // Vide pour ce qui précède le premier geste.
  std::string label;
  std::vector<CaptureSegment> segments;
};

struct CapturedPiece {
  std::uint32_t piece_no = 0;
  bool stored = false;
  std::uint32_t item_id = 0;
  int refine = 0;
  // L'étoile des favoris ; une capture qui ne la dit pas n'en a pas.
  bool favorite = false;
};

struct CapturedSet {
  std::uint16_t set_no = 0;
  std::string name;
  int kind = 0;
  int job = 0;
  // `slot = étage × 10 + place` → `piece_no`.
  std::map<int, std::uint32_t> places;
  // LE RANG, LA MARQUE ET LE VERROU, qu'une capture d'avant l'organisation ne
  // dit pas.
  std::optional<int> order;
  std::optional<int> color;
  std::optional<bool> locked;
};

struct TextCapture {
  std::vector<CaptureGesture> gestures;
  std::vector<CapturedPiece> expected_pieces;
  std::vector<CapturedSet> expected_sets;
};

namespace text_capture_detail {

[[nodiscard]] inline std::string_view Trimmed(std::string_view text) {
  constexpr std::string_view kBlanks = " \t\r";
  const std::size_t first = text.find_first_not_of(kBlanks);
  if (first == std::string_view::npos) {
    return {};
  }
  return text.substr(first, text.find_last_not_of(kBlanks) - first + 1);
}

// Le prochain mot, retiré du texte.
[[nodiscard]] inline std::string_view Word(std::string_view& text) {
  text = Trimmed(text);
  const std::size_t end = text.find(' ');
  const std::string_view word = text.substr(0, end);
  text = end == std::string_view::npos ? std::string_view() : text.substr(end);
  return word;
}

template <typename Number>
[[nodiscard]] std::optional<Number> Parsed(std::string_view text, int base = 10) {
  Number value{};
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, base);
  if (error != std::errc() || end != text.data() + text.size()) {
    return std::nullopt;
  }
  return value;
}

// Le premier nombre décimal qui suit `after` dans `text`.
[[nodiscard]] inline std::optional<int> NumberAfter(std::string_view text, std::string_view after) {
  const std::size_t at = text.find(after);
  if (at == std::string_view::npos) {
    return std::nullopt;
  }
  std::string_view rest = text.substr(at + after.size());
  const std::size_t end = rest.find_first_not_of("0123456789");
  return Parsed<int>(rest.substr(0, end));
}

[[nodiscard]] inline std::optional<std::vector<std::uint8_t>> HexBytes(std::string_view hex) {
  constexpr int kHexBase = 16;
  constexpr std::size_t kDigitsPerByte = 2;
  if (hex.size() % kDigitsPerByte != 0) {
    return std::nullopt;
  }
  std::vector<std::uint8_t> bytes;
  bytes.reserve(hex.size() / kDigitsPerByte);
  for (std::size_t at = 0; at < hex.size(); at += kDigitsPerByte) {
    const auto byte = Parsed<std::uint8_t>(hex.substr(at, kDigitsPerByte), kHexBase);
    if (!byte) {
      return std::nullopt;
    }
    bytes.push_back(*byte);
  }
  return bytes;
}

// « pièce 4 : sortie, objet 2501, +1 », suivi de « , étoilée » pour une favorite.
[[nodiscard]] inline std::optional<CapturedPiece> PieceLine(std::string_view line) {
  const auto piece_no = NumberAfter(line, "pièce ");
  const auto item_id = NumberAfter(line, "objet ");
  const auto refine = NumberAfter(line, "+");
  const bool stored = line.find(": rangée") != std::string_view::npos;
  const bool out = line.find(": sortie") != std::string_view::npos;
  if (!piece_no || !item_id || !refine || stored == out) {
    return std::nullopt;
  }
  return CapturedPiece{.piece_no = static_cast<std::uint32_t>(*piece_no),
                       .stored = stored,
                       .item_id = static_cast<std::uint32_t>(*item_id),
                       .refine = *refine,
                       .favorite = line.ends_with(", étoilée")};
}

// « set 2 : 'Photo', genre 0, job 0, places {1: 1, 2: 4} »
[[nodiscard]] inline std::optional<CapturedSet> SetLine(std::string_view line) {
  const auto set_no = NumberAfter(line, "set ");
  const auto kind = NumberAfter(line, "genre ");
  const auto job = NumberAfter(line, "job ");
  const std::size_t name_start = line.find('\'');
  const std::size_t name_end =
      name_start == std::string_view::npos ? name_start : line.find('\'', name_start + 1);
  const std::size_t open = line.find('{');
  const std::size_t close = line.find('}');
  if (!set_no || !kind || !job || name_end == std::string_view::npos ||
      open == std::string_view::npos || close == std::string_view::npos || close < open) {
    return std::nullopt;
  }
  CapturedSet set{.set_no = static_cast<std::uint16_t>(*set_no),
                  .name = std::string(line.substr(name_start + 1, name_end - name_start - 1)),
                  .kind = *kind,
                  .job = *job};
  std::string_view places = line.substr(open + 1, close - open - 1);
  while (!Trimmed(places).empty()) {
    const std::size_t comma = places.find(',');
    const std::string_view pair = places.substr(0, comma);
    places = comma == std::string_view::npos ? std::string_view() : places.substr(comma + 1);
    const std::size_t colon = pair.find(':');
    if (colon == std::string_view::npos) {
      return std::nullopt;
    }
    const auto slot = Parsed<int>(Trimmed(pair.substr(0, colon)));
    const auto piece_no = Parsed<std::uint32_t>(Trimmed(pair.substr(colon + 1)));
    if (!slot || !piece_no) {
      return std::nullopt;
    }
    set.places[*slot] = *piece_no;
  }
  const std::string_view after = line.substr(close + 1);
  set.order = NumberAfter(after, "rang ");
  set.color = NumberAfter(after, "marque ");
  if (after.find("verrouillé") != std::string_view::npos) {
    set.locked = true;
  } else if (after.find("ouvert") != std::string_view::npos) {
    set.locked = false;
  }
  return set;
}

}  // namespace text_capture_detail

[[nodiscard]] inline core::Result<TextCapture> ParseTextCapture(std::string_view text) {
  using namespace text_capture_detail;
  constexpr std::string_view kGesture = "# geste : ";
  constexpr std::string_view kPieceMark = "#   pièce ";
  constexpr std::string_view kSetMark = "#   set ";
  constexpr int kHexBase = 16;
  constexpr unsigned kBitsPerByte = 8;

  TextCapture capture;
  capture.gestures.emplace_back();
  std::uint32_t at_ms = 0;
  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    const std::string_view line = Trimmed(text.substr(0, end));
    text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
    if (line.empty()) {
      continue;
    }
    if (line.front() == '#') {
      if (line.starts_with(kGesture)) {
        capture.gestures.push_back(
            CaptureGesture{.label = std::string(line.substr(kGesture.size()))});
      } else if (line.starts_with(kPieceMark)) {
        auto piece = PieceLine(line);
        if (!piece) {
          return core::Fail(core::ErrorCode::kCorruptData, "pièce attendue illisible");
        }
        capture.expected_pieces.push_back(*piece);
      } else if (line.starts_with(kSetMark)) {
        auto set = SetLine(line);
        if (!set) {
          return core::Fail(core::ErrorCode::kCorruptData, "set attendu illisible");
        }
        capture.expected_sets.push_back(std::move(*set));
      }
      continue;
    }
    std::string_view rest = line;
    const std::string_view side = Word(rest);
    const auto opcode = Parsed<std::uint16_t>(Word(rest), kHexBase);
    const auto length = Parsed<std::size_t>(Word(rest));
    auto bytes = HexBytes(Word(rest));
    if ((side != "C" && side != "S") || !opcode || !length || !bytes || !Trimmed(rest).empty()) {
      return core::Fail(core::ErrorCode::kCorruptData, "ligne de capture illisible");
    }
    // L'opcode et la longueur de la ligne disent ce que portent ses octets.
    if (bytes->size() != *length || bytes->size() < sizeof(std::uint16_t) ||
        ((*bytes)[0] | ((*bytes)[1] << kBitsPerByte)) != *opcode) {
      return core::Fail(core::ErrorCode::kCorruptData, "ligne de capture contredite");
    }
    at_ms += kTextCaptureStepMs;
    capture.gestures.back().segments.push_back(CaptureSegment{
        .direction = side == "C" ? CaptureDirection::kToServer : CaptureDirection::kToClient,
        .at_ms = at_ms,
        .bytes = std::move(*bytes)});
  }
  return capture;
}

}  // namespace ro::test_support
