#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace verify::text {

/// The text of a message made fit for a line of a log file.
///
/// Control characters become spaces, so that the text stays on one line. Every occurrence of a
/// secret becomes `[redacted]`, and anything shaped like an API key (`sk-` at the start of a word,
/// then four or more letters, digits, `_`, `-` or `*`) becomes `sk-[redacted]`: providers repeat a
/// key in their error messages, masked or not. A result longer than `max_bytes` is cut at a
/// character boundary and ends with `...`; the secrets go first, so a cut never leaves a piece of
/// one. A secret shorter than 8 bytes is not looked for, since it would hide ordinary words.
[[nodiscard]] std::string log_text(
    std::string_view message, const std::vector<std::string>& secrets, std::size_t max_bytes);

}  // namespace verify::text
