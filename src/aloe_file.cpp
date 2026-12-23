#include "aloe_file.h"

#include <algorithm>
#include <fstream>
#include <ios>
#include <iterator>

namespace aloe::internal {

auto Span::join(Span fst, Span snd) -> Span {
  return Span{
    .pos = std::min(fst.pos, snd.pos),
    .end = std::max(fst.end, snd.end),
  };
}

auto Span::size() const -> Usize {
  return end - pos;
}

auto Source::open(const std::filesystem::path& path) -> std::expected<Source, std::error_code> {
  auto errc = std::error_code{};
  auto errf = [](auto ec) {
    return std::unexpected(std::make_error_code(ec));
  };

  if (path.extension() != ".aloe") {
    return errf(std::errc::invalid_argument);
  }

  const auto status = std::filesystem::status(path, errc);
  if (errc) {
    return std::unexpected(errc);
  }

  if (!std::filesystem::exists(status)) {
    return errf(std::errc::no_such_file_or_directory);
  }

  if (std::filesystem::is_directory(status)) {
    return errf(std::errc::is_a_directory);
  }

  if (!std::filesystem::is_regular_file(status)) {
    return errf(std::errc::invalid_argument);
  }

  const auto size = std::filesystem::file_size(path, errc);
  if (errc) {
    return std::unexpected(errc);
  }

  if (size == 0) {
    return Source{ path.string(), "" };
  }

  if (size >= Source::max_file_size) {
    return errf(std::errc::file_too_large);
  }

  auto file = std::ifstream{ path, std::ios::binary };
  if (!file) {
    return errf(std::errc::io_error);
  }

  auto buffer = String{};
  buffer.resize_and_overwrite(size, [&](char* buf_data, Usize buf_size) {
    return static_cast<Usize>(file.read(buf_data, static_cast<std::streamsize>(buf_size)).gcount());
  });

  if (file.fail() and !file.eof()) {
    return errf(std::errc::io_error);
  }

  return Source{ path.string(), std::move(buffer) };
}

Source::Source(String path, String text) : path_(std::move(path)), text_(std::move(text)) {
  if (!text_.empty()) {
    lines_.push_back(0);

    Usize pos = 0;
    while ((pos = text_.find('\n', pos)) != Str::npos) {
      lines_.push_back(++pos);
    }
  }
}

auto Source::path() const -> const String& {
  return path_;
}

auto Source::text() const -> const String& {
  return text_;
}

auto Source::line(U32 nth) const -> Str {
  if (nth == 0 or nth > lines_.size()) {
    return "";
  }

  auto eol = text_.find('\n', lines_[nth - 1]);
  if (eol == Str::npos) {
    eol = text_.size();
  }
  if (eol > lines_[nth - 1] and text_[eol - 1] == '\r') {
    eol--;
  }

  return (*this)[{
    .pos = lines_[nth - 1],
    .end = static_cast<U32>(eol),
  }];
}

auto Source::position(Span span) const -> std::pair<Position, Position> {
  if (lines_.empty()) {
    return {};
  }

  auto [pos, end] = span;
  return {
    position(pos),
    position(span.size() == 0 ? pos : end - 1),
  };
}

auto Source::position(U32 offset) const -> Position {
  if (lines_.empty()) {
    return {};
  }

  auto idx = static_cast<U32>(std::distance(lines_.begin(), std::ranges::upper_bound(lines_, offset)));
  return {
    .lno = idx,
    .cno = offset - lines_[idx - 1] + 1,
  };
}

auto Source::operator[](Span span) const -> Str {
  return Str(text_).substr(span.pos, span.size());
}

}  // namespace aloe::internal
