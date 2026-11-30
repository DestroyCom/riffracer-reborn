# Contexte de build : la racine du dépôt (voir docker-compose.yml).

# --- build ---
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
WORKDIR /app/server
USER node
EXPOSE 5144
HEALTHCHECK --interval=30s --timeout=3s CMD wget -qO- http://127.0.0.1:5144/health || exit 1
CMD ["node", "dist/server.js"]
