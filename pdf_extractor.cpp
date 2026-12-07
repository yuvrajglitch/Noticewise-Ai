#include "noticewise/pdf_extractor.hpp"

#include <zlib.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace noticewise {
namespace {

constexpr std::size_t kMaxDecompressedStreamBytes = 2 * 1024 * 1024;  // 2 MiB bomb guard

std::string to_lower_ascii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

bool is_allowed_mime(std::string_view content_type) {
    if (content_type.empty()) return true;
    const auto semi = content_type.find(';');
    const std::string mime = to_lower_ascii(content_type.substr(0, semi));
    return mime == "application/pdf" || mime == "application/x-pdf" ||
           mime == "application/octet-stream";
}

bool inflate_stream(std::string_view compressed, std::string& out) {
    z_stream zs{};
    if (inflateInit(&zs) != Z_OK) {
        return false;
    }
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(compressed.data()));
    zs.avail_in = static_cast<uInt>(compressed.size());

    char chunk[16384];
    out.clear();
    int ret = Z_OK;
    while (ret == Z_OK) {
        zs.next_out = reinterpret_cast<Bytef*>(chunk);
        zs.avail_out = sizeof(chunk);
        ret = inflate(&zs, 0);
        const std::size_t produced = sizeof(chunk) - zs.avail_out;
        if (out.size() + produced > kMaxDecompressedStreamBytes) {
            inflateEnd(&zs);
            return false;
        }
        out.append(chunk, produced);
    }
    inflateEnd(&zs);
    return ret == Z_STREAM_END;
}

std::string decode_pdf_literal(std::string_view raw, std::size_t& pos) {
    // Assumes raw[pos] == '('
    ++pos;
    std::string out;
    int depth = 1;
    while (pos < raw.size() && depth > 0) {
        const char ch = raw[pos++];
        if (ch == '\\' && pos < raw.size()) {
            const char next = raw[pos++];
            switch (next) {
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case '(': out.push_back('('); break;
                case ')': out.push_back(')'); break;
                case '\\': out.push_back('\\'); break;
                default: out.push_back(next); break;
            }
        } else if (ch == '(') {
            ++depth;
            out.push_back(ch);
        } else if (ch == ')') {
            --depth;
            if (depth > 0) out.push_back(ch);
        } else {
            out.push_back(ch);
        }
    }
    return out;
}

void extract_text_operators(std::string_view content, std::string& out) {
    std::size_t pos = 0;
    while (pos < content.size()) {
        const auto bt = content.find("BT", pos);
        if (bt == std::string_view::npos) break;
        const auto et = content.find("ET", bt + 2);
        if (et == std::string_view::npos) break;

        const std::string_view block = content.substr(bt + 2, et - (bt + 2));
        std::size_t i = 0;
        std::string block_text;
        while (i < block.size()) {
            if (block[i] == '(') {
                std::string piece = decode_pdf_literal(block, i);
                if (!piece.empty()) {
                    block_text.append(piece);
                }
            } else if (block[i] == 'T' && i + 1 < block.size() &&
                       (block[i + 1] == 'd' || block[i + 1] == 'D' || block[i + 1] == '*')) {
                if (!block_text.empty() && block_text.back() != '\n' && block_text.back() != ' ') {
                    block_text.push_back(' ');
                }
                i += 2;
            } else {
                ++i;
            }
        }
        if (!block_text.empty()) {
            if (!out.empty() && out.back() != '\n') out.push_back('\n');
            out.append(block_text);
        }
        pos = et + 2;
    }
}

int count_pdf_pages(std::string_view raw) {
    int count = 0;
    std::size_t pos = 0;
    while ((pos = raw.find("/Type /Page", pos)) != std::string_view::npos) {
        const std::size_t after = pos + 11;
        if (after >= raw.size() || raw[after] != 's') {
            ++count;
        }
        pos = after;
    }
    return std::max(1, count);
}

void validate_pdf_header(
    std::string_view raw_bytes,
    std::string_view filename,
    std::string_view content_type,
    std::size_t max_bytes
) {
    const std::string lower_name = to_lower_ascii(filename);
    if (lower_name.size() < 4 || lower_name.substr(lower_name.size() - 4) != ".pdf") {
        throw PdfError("Only PDF (.pdf) files are supported.", 400);
    }
    if (!is_allowed_mime(content_type)) {
        throw PdfError("Unsupported file MIME type. Please upload a valid PDF document.", 400);
    }
    if (raw_bytes.empty()) {
        throw PdfError("Uploaded PDF file is empty.", 400);
    }
    if (raw_bytes.size() > max_bytes) {
        throw PdfError("PDF exceeds the maximum allowed size of 5 MB.", 413);
    }
    if (raw_bytes.size() < 5 || raw_bytes.substr(0, 5) != "%PDF-") {
        throw PdfError("File does not appear to be a valid PDF document.", 400);
    }
    if (raw_bytes.find("/Encrypt") != std::string_view::npos) {
        throw PdfError("Encrypted or password-protected PDFs are not supported.", 422);
    }
}

}  // namespace

ExtractedPdf extract_pdf_text(
    std::string_view raw_bytes,
    std::string_view filename,
    std::string_view content_type,
    std::size_t max_bytes,
    std::size_t max_chars
) {
    validate_pdf_header(raw_bytes, filename, content_type, max_bytes);

    std::string extracted;
    std::size_t pos = 0;
    while (pos < raw_bytes.size()) {
        const auto stream_kw = raw_bytes.find("stream", pos);
        if (stream_kw == std::string_view::npos) break;

        std::size_t data_start = stream_kw + 6;
        if (data_start < raw_bytes.size() && raw_bytes[data_start] == '\r') ++data_start;
        if (data_start < raw_bytes.size() && raw_bytes[data_start] == '\n') ++data_start;

        const auto end_kw = raw_bytes.find("endstream", data_start);
        if (end_kw == std::string_view::npos) break;

        std::size_t data_end = end_kw;
        while (data_end > data_start &&
               (raw_bytes[data_end - 1] == '\n' || raw_bytes[data_end - 1] == '\r')) {
            --data_end;
        }

        const std::size_t dict_start = stream_kw > 256 ? stream_kw - 256 : 0;
        const std::string_view dict_window = raw_bytes.substr(dict_start, stream_kw - dict_start);
        const std::string_view payload = raw_bytes.substr(data_start, data_end - data_start);

        if (dict_window.find("/FlateDecode") != std::string_view::npos) {
            std::string inflated;
            if (inflate_stream(payload, inflated)) {
                extract_text_operators(inflated, extracted);
            }
        } else {
            extract_text_operators(payload, extracted);
        }
        pos = end_kw + 9;
    }

    // Trim whitespace
    const auto first = extracted.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        throw PdfError(
            "No extractable text was found in this PDF. It appears to be a scanned image; "
            "OCR is not supported yet — please paste the notice text directly.",
            422
        );
    }
    const auto last = extracted.find_last_not_of(" \t\r\n");
    std::string cleaned = "[Page 1]\n" + extracted.substr(first, last - first + 1);
    if (cleaned.size() > max_chars) {
        cleaned.resize(max_chars);
    }
    return ExtractedPdf{.text = std::move(cleaned), .page_count = count_pdf_pages(raw_bytes)};
}

}  // namespace noticewise
