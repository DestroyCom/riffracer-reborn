# Build context: repository root (see docker-compose.build.yml).

# --- music mod (Windows DLL, built natively on the build machine) ---
FROM --platform=$BUILDPLATFORM debian:bookworm-slim AS mod
RUN apt-get update \
 && apt-get install -y --no-install-recommends g++-mingw-w64-i686 cmake make zip \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY LICENSE ./
COPY brand/LICENSE.md ./LICENSE-logo.md
COPY mods/music ./mods/music
ARG MOD_VERSION=dev
RUN cmake -S mods/music -B /build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake \
      -DCMAKE_BUILD_TYPE=Release -DMOD_VERSION="${MOD_VERSION}" \
 && cmake --build /build \
 && mkdir /dist \
 && cp /build/xinput1_3.dll mods/music/riffracer-reborn.ini.example mods/music/README.md /dist/ \
 && cp LICENSE /dist/LICENSE \
 && cp LICENSE-logo.md /dist/LICENSE-logo.md \
 && cp mods/music/third_party/minhook/LICENSE.txt /dist/LICENSE-MinHook.txt \
 && cd /dist && zip -q -r /riffracer-reborn-music-mod.zip .

# --- server build ---
FROM node:22-alpine AS build
WORKDIR /app
COPY package.json package-lock.json ./
COPY server/package.json ./server/
RUN npm ci
COPY server/tsconfig.json ./server/
COPY server/src ./server/src
RUN npm run build -w server && npm prune --omit=dev

# --- runtime ---
FROM node:22-alpine
ENV NODE_ENV=production PORT=5144
WORKDIR /app
COPY --from=build /app/node_modules ./node_modules
COPY --from=build /app/server/package.json ./server/
COPY --from=build /app/server/dist ./server/dist
COPY --from=mod /riffracer-reborn-music-mod.zip ./server/downloads/
WORKDIR /app/server
# Database and uploaded files (ghosts): mount a volume here to keep them across updates.
RUN mkdir -p /app/server/data && chown node:node /app/server/data
ENV DATA_DIR=/app/server/data
USER node
EXPOSE 5144
HEALTHCHECK --interval=30s --timeout=3s CMD wget -qO- http://127.0.0.1:5144/health || exit 1
CMD ["node", "--disable-warning=ExperimentalWarning", "dist/server.js"]
