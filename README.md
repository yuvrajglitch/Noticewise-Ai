# NoticeWise AI (C++20 Edition)

A high-speed, zero-framework **C++20** AI web application that converts lengthy college, university, examination, scholarship, and fee notices (pasted text or PDF) into clear student-friendly summaries, deadlines, interactive checklists, English/Hindi explanations, and strictly grounded Q&A.

## Highlights & Upgrades

- **Native C++20 HTTP/1.1 Server + OpenSSL TLS Gemini Client**: Reuses a shared `SSL_CTX` across calls, loads configuration once at startup, and enforces strict socket timeouts (`504` on timeout, `429` on quota, `503` on missing key, `502` on malformed output).
- **Pure C++20 PDF Text Extractor (`zlib` FlateDecode)**: Validates `.pdf` extension, MIME type, `%PDF-` header, 5 MB cap, and `/Encrypt` rejection, with a 2 MiB decompression-bomb cap and clear `422` OCR guidance for scanned PDFs.
- **In-Memory Static Caching + `ETag`/`304` + `gzip`**: Serves `web/` assets from memory with SHA-256 `ETag`, `304 Not Modified`, pre-compressed `gzip`, strict CSP, and `Cache-Control: no-store` on `/api/*`.
- **WCAG 2.2 AA Web UI (`web/`)**: Skip-to-main-content link, WAI-ARIA `tablist` with `ArrowLeft`/`ArrowRight`/`Home`/`End`, `aria-busy` + `role="status"` announcements, `AbortController` request cancellation, interactive checklist with reset, Copy Summary & Checklist button, and `prefers-reduced-motion`.
- **Full Automated Test Coverage**: C++20 backend tests (release + AddressSanitizer/UBSan) covering English, Hindi, FlateDecode PDF, scanned/encrypted/oversized PDFs, `504` timeout, `429` quota, prompt-injection delimiters, `ETag`/`304`, `gzip`, and `X-Forwarded-For` rate limiting, plus zero-dependency frontend unit tests via `node --test`.

## Quick Start (Linux / macOS / WSL)

### Prerequisites
- `g++` (C++20) or `clang++`, `make` (or `cmake`), OpenSSL dev headers (`libssl-dev`), and `zlib1g-dev`.
- Optional: Node.js 18+ for running `web/test_frontend.mjs`.

```bash
cp .env.example .env
# Edit .env and set your real GEMINI_API_KEY from https://aistudio.google.com/apikey

make all
./build/noticewise-server
# Open http://127.0.0.1:8080
```

## Running Tests

```bash
make test       # Runs C++20 backend suite + Node frontend unit tests
make sanitize   # Runs C++20 backend suite under AddressSanitizer + UBSan
```

## API Endpoints (`/api/v1`)

| Method | Endpoint | Description |
|---|---|---|
| `GET` | `/health` | Service status and `ai_configured` flag |
| `POST` | `/api/v1/notices/analyze` | JSON `{ "notice_text", "language": "en" \| "hi" }` → structured analysis |
| `POST` | `/api/v1/notices/analyze-pdf` | Multipart form (`file`, `language`) → PDF extraction + structured analysis |
| `POST` | `/api/v1/notices/ask` | JSON `{ "notice_text", "question", "language" }` → grounded Q&A |
