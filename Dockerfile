# ---------- stage 1: optimizer (Ubuntu 22.04, known to compile it) ----------
FROM docker.io/library/ubuntu:22.04 AS cli
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends build-essential \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY . .
RUN make cli

# ---------- stage 2: Kites simulator (Debian 13 has Qt 6.8; Kites needs Qt >= 6.3) ----------
# Optional: if this stage fails, the site still works without the equivalence check.
FROM docker.io/library/debian:trixie AS kites
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential cmake perl git ca-certificates \
        qt6-base-dev libgl1-mesa-dev libxkbcommon-dev \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY Makefile .
COPY external external
# Build memory: the Makefile runs an unlimited parallel build (-j) and Render's builder is killed
# above 8 GB. Limit it to one job (slower, but fits in memory).
RUN sed -i -E 's/(--target kites_cli) -j.*/\1 -j1/' Makefile && grep -n 'target kites_cli' Makefile
# If external/Kites is empty (git submodule not checked out), clone it here.
# Kites pins Qt 6.9.2; the pin is removed so Qt 6.8 is accepted (headless CLI only).
RUN mkdir -p dist && ( \
      { [ -f external/Kites/cli/main.cpp ] || { rm -rf external/Kites && git clone --depth 1 https://github.com/hghit-harshit/Kites external/Kites; }; } \
      && sed -i -E 's/(find_package\(Qt6)[[:space:]]+[0-9][0-9.]*/\1/' external/Kites/CMakeLists.txt \
      && grep -n 'find_package(Qt6' external/Kites/CMakeLists.txt \
      && make kites \
    ) || echo "WARNING: Kites build failed, deploying without the equivalence check"

# ---------- stage 3: runtime ----------
FROM docker.io/library/debian:trixie
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update \
    && ( apt-get install -y --no-install-recommends python3 libopengl0 \
           libqt6core6t64 libqt6gui6t64 libqt6widgets6t64 libqt6network6t64 libqt6concurrent6t64 \
         || apt-get install -y --no-install-recommends python3 libopengl0 \
           libqt6core6 libqt6gui6 libqt6widgets6 libqt6network6 libqt6concurrent6 ) \
    && rm -rf /var/lib/apt/lists/* \
    && useradd -m app
WORKDIR /app
COPY --from=cli /app/dist/asmopt-cli dist/asmopt-cli
COPY --from=kites /app/dist/ dist/
COPY web web
COPY examples examples
USER app
# Render sets $PORT (default 10000); locally it falls back to 8080
ENV PORT=8080 QT_QPA_PLATFORM=offscreen
EXPOSE 8080
CMD ["sh", "-c", "python3 web/server.py --host 0.0.0.0 --port ${PORT}"]
