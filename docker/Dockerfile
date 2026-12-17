# syntax=docker/dockerfile:1

# ==========================================
# 1. 共用編譯基底 (base-build)
#    dev 和 builder 共用同一套工具鏈，確保環境 100% 一致
# ==========================================
FROM ubuntu:24.04 AS base-build

ENV DEBIAN_FRONTEND=noninteractive

# 讓 BuildKit 可以重複利用 apt 下載快取，之後常改 Dockerfile 重編會快很多
RUN rm -f /etc/apt/apt.conf.d/docker-clean \
    && echo 'Binary::apt::APT::Keep-Downloaded-Packages "true";' > /etc/apt/apt.conf.d/keep-cache

RUN --mount=type=cache,target=/var/cache/apt,sharing=locked \
    --mount=type=cache,target=/var/lib/apt,sharing=locked \
    apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    cmake \
    ninja-build \
    pkg-config \
    libgtest-dev \
    ca-certificates
    # 未來有新增第三方 -dev 函式庫，直接加在這裡

# ==========================================
# 2. 開發環境 (dev) - 給 VS Code Dev Containers 用
# ==========================================
FROM base-build AS dev

RUN --mount=type=cache,target=/var/cache/apt,sharing=locked \
    --mount=type=cache,target=/var/lib/apt,sharing=locked \
    apt-get update && apt-get install -y --no-install-recommends \
    gdb \
    git \
    openssh-client \
    sudo \
    vim

# 讓 Ubuntu 24.04 內建的非 root 帳號 ubuntu (UID 1000) 在開發容器內可臨時 sudo 測試套件
RUN echo "ubuntu ALL=(ALL) NOPASSWD:ALL" > /etc/sudoers.d/ubuntu \
    && chmod 0440 /etc/sudoers.d/ubuntu

USER ubuntu
WORKDIR /workspace

# ==========================================
# 3. 編譯與測試階段 (builder)
# ==========================================
FROM base-build AS builder

# 預設編 Release，需要時可傳 --build-arg PRESET=debug
ARG PRESET=release
# 限制平行編譯核心數，避免記憶體爆掉（依機器調整）
ARG BUILD_JOBS=4

WORKDIR /src
COPY . .

# 依序執行：設定 -> 編譯 -> 強制跑完 GoogleTest（沒過就中斷打包）
RUN cmake --preset "${PRESET}" \
    && cmake --build --preset "${PRESET}" -j "${BUILD_JOBS}" \
    && ctest --preset "${PRESET}" --output-on-failure

# Release 時自動 strip 縮小體積，Debug 時保留除錯符號
# 分別將 Server 、 Client 、 Benchmark需要的檔案（各自執行檔 + 共用 .so）整理到獨立目錄
RUN STRIP_FLAG=""; \
    if [ "${PRESET}" = "release" ]; then STRIP_FLAG="--strip"; fi; \
    cmake --install "build/${PRESET}" --prefix /opt/stage/server --component common ${STRIP_FLAG} && \
    cmake --install "build/${PRESET}" --prefix /opt/stage/server --component server ${STRIP_FLAG} && \
    cmake --install "build/${PRESET}" --prefix /opt/stage/client --component common ${STRIP_FLAG} && \
    cmake --install "build/${PRESET}" --prefix /opt/stage/client --component client ${STRIP_FLAG} && \
    cmake --install "build/${PRESET}" --prefix /opt/stage/bench --component common ${STRIP_FLAG} && \
    cmake --install "build/${PRESET}" --prefix /opt/stage/bench --component bench ${STRIP_FLAG}

# ==========================================
# 4. 乾淨的執行期基底 (runtime-base)
# ==========================================
FROM ubuntu:24.04 AS runtime-base

ENV DEBIAN_FRONTEND=noninteractive

# 未來若新增第三方庫，只把純執行期套件（非 -dev）加在這裡
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /opt/app

# ==========================================
# 5. Server 最終映像檔 (runtime-server)
# ==========================================
FROM runtime-base AS runtime-server

COPY --from=builder /opt/stage/server /opt/app
# 先建立資料目錄並設定擁有者，掛載 named volume 時才會沿用這個權限
RUN install -d -o ubuntu -g ubuntu -m 0700 /var/lib/bank
USER ubuntu

# 容器外要連得進來，必須監聽所有介面（程式預設只監聽 127.0.0.1）
ENV BANK_BIND=0.0.0.0 \
    BANK_PORT=9000 \
    BANK_DATA_DIR=/var/lib/bank
VOLUME /var/lib/bank
EXPOSE 9000
ENTRYPOINT ["/opt/app/bin/bank-server"]

# ==========================================
# 6. Client 最終映像檔 (runtime-client)
# ==========================================
FROM runtime-base AS runtime-client

COPY --from=builder /opt/stage/client /opt/app
USER ubuntu

ENTRYPOINT ["/opt/app/bin/bank-client"]

# ==========================================
# 7. Benchmark 映像檔 (runtime-bench)
# ==========================================
FROM runtime-base AS runtime-bench

COPY --from=builder /opt/stage/bench /opt/app
USER ubuntu

ENTRYPOINT ["/opt/app/bin/bank-benchmark"]
