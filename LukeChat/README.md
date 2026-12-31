# LukeChat

HTTP server for Ask Luke (`/api/luke-session`, `/api/luke-chat`, `/api/luke-session/end`) and `/api/catalog` in Strict, beside `lukerobotarm.com/server/luke-chat.mjs` (live `LukeChat` stays untouched on port 8787; defaults to port `8788`).

Built on [LukeWeb](../LukeWeb/README.md).

## State: not ready to replace luke-chat.mjs

Trial of 2026-12-31: 10 requests a second under a memory limit of 0.25 GB, Google and the database as stand-ins.
Every answer was right and the quick ones took 2 to 3 ms, but the memory is given back too late.

| Run | Result |
| --- | --- |
| ordinary visitors (a new one every 20 s), database, 77 minutes | 45 to 59 MB, still up |
| the same with 1 request in 100 too large (a request line of 100 KB) | ended at the limit after 92 minutes |
| voice off, no database, 1 request in 100 too large | ended at the limit after 151 minutes |
| a new visitor every second, database | ended at the limit after 65 minutes |
| 2,200 POST requests with a body of 8 KB, voice off | ended at the limit in under a minute |
| `luke-chat.mjs`, a new visitor every second, database, 89 minutes | 91 to 109 MB, still up |

What has to change before the next trial, the first two in the Strict runtime:

1. A loop that keeps values across its turns reaches too few collections: a server of two files that only reads
   its callers ran no collection in 5,980 requests of 8 KB and reached the limit.
2. Large blocks that died stay in the heap: the server reached the limit with 2 to 13 MB alive.
3. `Caller.IsDue` converts and parses every waiting caller again in every turn (every 2 ms).
4. `SessionLimits` never forgets a visitor and copies its dictionaries for every token request.
5. With `LUKE_MONGO_URL`: who asks for prices while the price program runs waits for it (0.4 s usually, 5 s at
   most) although older prices are at hand, the program's memory (about 95 MB) counts into the same limit, and
   `Process.Launch` returns only when Windows has started it (3 ms usually, seconds at times), nobody is answered
   meanwhile. Trial servers with a database answered nobody for 14 and 22 s once each (the call they stood in is
   not logged), the one without a database never.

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
