#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>

namespace noticewise {

class PdfError : public std::runtime_error {
public:
    PdfError(const std::string& message, int status_code)
        : std::runtime_error(message), status_code_(status_code) {}

    [[nodiscard]] int status_code() const noexcept { return status_code_; }

private:
    int status_code_;
};

struct ExtractedPdf {
    std::string text;
    int page_count = 1;
};

/// Validate PDF metadata/magic header/size and extract text (supports FlateDecode via zlib).
[[nodiscard]] ExtractedPdf extract_pdf_text(
    std::string_view raw_bytes,
    std::string_view filename,
    std::string_view content_type,
    std::size_t max_bytes,
    std::size_t max_chars
);

}  // namespace noticewise
