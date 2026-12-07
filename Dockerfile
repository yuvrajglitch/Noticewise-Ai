# Stage 1: Compile the C++20 NoticeWise AI server
FROM debian:bookworm-slim AS builder

RUN apt-get update && apt-get install -y --no-install-recommends \
    g++ make libssl-dev zlib1g-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY Makefile ./
COPY include ./include
COPY src ./src

RUN make all

# Stage 2: Minimal runtime image with CA certs for OpenSSL TLS -> Gemini API
FROM debian:bookworm-slim AS runtime

RUN apt-get update && apt-get install -y --no-install-recommends \
    libssl3 zlib1g ca-certificates \
    && rm -rf /var/lib/apt/lists/* \
    && useradd -m -u 10001 noticewise

WORKDIR /app
COPY --from=builder /app/build/noticewise-server ./noticewise-server
COPY web ./web

ENV HOST=0.0.0.0
ENV PORT=10000
ENV WEB_DIR=/app/web
ENV GEMINI_MODEL=gemini-2.5-flash

USER noticewise
EXPOSE 10000

CMD ["./noticewise-server"]
