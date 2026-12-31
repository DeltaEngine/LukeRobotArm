# LukeChat

HTTP server for Ask Luke (`/api/luke-session`, `/api/luke-chat`, `/api/luke-session/end`) and `/api/catalog` in Strict, beside `lukerobotarm.com/server/luke-chat.mjs` (live `LukeChat` stays untouched on port 8787; defaults to port `8788`).

Built on [LukeWeb](../LukeWeb/README.md).

Run tests / checks: `strict check LukeChat`
Build native binary: `strict build LukeChat/LukeChat.strict`

| Type | What it does |
| --- | --- |
| `SessionLimits` | release/debug session limits, 24-hour user/IP rate-limit slots, the tokens asked for per visitor and network, a slot given back when Google gives no token |
| `LiveSetup` | Gemini Live `bidiGenerateContentSetup` payload, prompt substitution, health check JSON |
| `ChatHttp` | HTTP request parsing, query/header backup extraction, URL encoding/decoding, route matching |
| `ChatCors` | trusted-proxy `X-Forwarded-For` handling, own pages only as origin (http and https), response framing |
| `Visitor` | the key a caller is counted under: address without the port IIS adds, IPv6 by its /64 network |
| `CatalogStore` | 30-second catalog cache reading Mongo when `LUKE_MONGO_URL` is set: `prices.mjs --catalog-file` is started beside the server, never waited for, stopped after 5 seconds, a failed read is kept as long |
| `CatalogWaiter` | a caller who asked for prices while that program runs, answered when it ends |
| `TokenPending` | non-blocking Gemini token request handle polled alongside incoming HTTP callers |
| `EnvConfig` | `.env` file loading, prompt/prices path resolution, `GEMINI_API_KEY` / port 8788 / debug config / `LUKE_VOICE=1` turns the voice on |
| `LukeChat` | concurrent TCP HTTP server (`Socket.Local`), async `auth_tokens` minting (`Http.Start`/`Poll`), request logs without key or IP |
