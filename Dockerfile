# syntax=docker/dockerfile:1

# ── Stage 1: Builder ─────────────────────────────────────────────────────────
FROM ubuntu:24.04 AS builder

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    cmake \
    git \
    libssl-dev \
    zlib1g-dev \
    uuid-dev \
    libjsoncpp-dev \
    ca-certificates \
    nlohmann-json3-dev \
    libboost-dev \
    && rm -rf /var/lib/apt/lists/*

RUN git clone --depth 1 https://github.com/drogonframework/drogon.git /drogon \
    && cd /drogon \
    && git submodule update --init \
    && cmake -S . -B build \
    && cmake --build build -j$(nproc) \
    && cmake --install build \
    && ldconfig /usr/local/lib

RUN git clone --depth 1 https://github.com/runekrauss/freddy.git /app/freddy

WORKDIR /app

COPY CMakeLists.txt main.cc config.json ./
COPY controllers ./controllers/

RUN cmake -S . -B build && cmake --build build -j$(nproc)


# ── Stage 2: Runtime ─────────────────────────────────────────────────────────
FROM ubuntu:24.04 AS runtime

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    libssl3 \
    zlib1g \
    libuuid1 \
    libjsoncpp25 \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

RUN useradd -r -s /bin/false appuser

WORKDIR /app
COPY --from=builder /app/build/codegen_api ./
COPY --from=builder /app/config.json ./

RUN mkdir -p uploads && chown -R appuser:appuser /app
USER appuser

HEALTHCHECK --interval=15s --timeout=5s --start-period=30s --retries=3 \
    CMD bash -c "echo > /dev/tcp/localhost/8080" || exit 1

EXPOSE 8080
CMD ["./codegen_api"]
