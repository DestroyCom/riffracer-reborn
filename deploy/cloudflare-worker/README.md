# Cloudflare Worker: HTTP to HTTPS bridge

Required only when the server is behind the Cloudflare proxy and port 80 of the origin is closed.

The game sends plain HTTP requests (its network client does not support modern TLS). With the Cloudflare free plan, Cloudflare reaches the origin with the protocol of the visitor: HTTP requests go to port 80 of the origin, and fail with error 521 when that port is closed. This Worker receives the requests at Cloudflare and forwards them to the origin over HTTPS (port 443).

```
Game ── HTTP ──► Cloudflare (Worker) ── HTTPS :443 ──► reverse proxy ──► Riff Racer Reborn
```

## Requirements

- DNS record of the server domain **proxied** by Cloudflare (orange cloud).
- SSL/TLS mode **Full** or **Full (strict)**, with a certificate on the origin covering the domain.
- **Always Use HTTPS** disabled for the domain, otherwise Cloudflare redirects the game to HTTPS before the Worker runs.
- If requests from the game are blocked, check *Security → Events* (Bot Fight Mode).

## Deployment with Git (automatic updates)

1. Cloudflare dashboard → *Workers & Pages* → *Create* → *Import a repository* → select the repository.
2. Settings:
   - Project name: `riffracer-http` (must match `name` in `wrangler.toml`)
   - Build command: empty
   - Deploy command: `npx wrangler deploy`
   - Enable Preview builds: off
   - Advanced settings → Path (root directory): `deploy/cloudflare-worker`
   - Variables: none
3. After the first deployment: Worker → *Settings* → *Domains & Routes* → *Add* → *Route*: `<server domain>/*`, zone of the domain.

Every push to the production branch redeploys the Worker. Routes set in the dashboard are kept.

## Checking the route

Responses that went through the Worker carry the header `x-riffracer-bridge: 1`:

```bash
curl -sI http://<server domain>/health | grep -i x-riffracer-bridge
```

No header: the route does not match, or no version of the Worker is deployed.

## Manual deployment

Copy `src/index.mjs` into a Worker created in the dashboard, then add the route as above.

## Limits

Free plan: 100,000 requests per day. Waiting for the origin does not count towards the CPU time limit, so song downloads of the music mod are not affected.
