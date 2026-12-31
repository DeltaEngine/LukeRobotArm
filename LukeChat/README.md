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

What has to change in the Strict runtime before the next trial:

1. A loop that keeps values across its turns reaches too few collections: a server of two files that only reads
   its callers ran no collection in 5,980 requests of 8 KB and reached the limit.
2. Large blocks that died stay in the heap: the server reached the limit with 2 to 13 MB alive.

Repaired after the trial, each with a test:

- A waiting caller was parsed again in every turn (every 2 ms). Its length is now worked out when bytes arrive:
  100 callers that hold back the last byte of 8 KB cost no memory, before they ended the server.
- The tables of visitors never forgot anybody. `SessionLimits` now drops what is older than a day at the first
  token request of a day. A token request still copies the tables (about 4 ms more with 6,000 visitors).
- With `LUKE_MONGO_URL` everybody waited while Windows started the price program or opened its file (3 ms usually,
  seconds at times, 22 s once while Windows searched the whole drive). The program is now started once, before the
  first caller, and asked over a connection: the loop that serves starts no program and opens no file. Who asks for
  prices gets the last ones at once. The program's memory (about 90 MB) counts into the same limit all the time,
  and if it ends, the last prices stay until the server is started again.

Run tests / checks: `strict check LukeChat`
Build native binary: `strict build LukeChat/LukeChat.strict`

| Type | What it does |
| --- | --- |
| `SessionLimits` | release/debug session limits, 24-hour user/IP rate-limit slots, the tokens asked for per visitor and network, a slot given back when Google gives no token, visitors of past days forgotten |
| `LiveSetup` | Gemini Live `bidiGenerateContentSetup` payload, prompt substitution, health check JSON |
| `ChatHttp` | HTTP request parsing, query/header backup extraction, URL encoding/decoding, route matching |
| `ChatCors` | trusted-proxy `X-Forwarded-For` handling, own pages only as origin (http and https), response framing |
| `Visitor` | the key a caller is counted under: address without the port IIS adds, IPv6 by its /64 network |
| `CatalogStore` | the prices: those of the file, or with `LUKE_MONGO_URL` those of the database, asked every 30 seconds from `prices.mjs --listen`, which runs as long as the server; after a failed look the last ones stay and the next look follows 2 seconds later |
| `CatalogWaiter` | a caller who asked for prices before the first look ended, the only one who waits |
| `Caller` | one connection: its bytes, how many the request needs (worked out when bytes arrive), 2 seconds of patience, 64 KB at most |
| `TokenPending` | non-blocking Gemini token request handle polled alongside incoming HTTP callers |
| `EnvConfig` | `.env` file loading, prompt/prices path resolution, `GEMINI_API_KEY` / port 8788 / debug config / `LUKE_VOICE=1` turns the voice on |
| `LukeChat` | concurrent TCP HTTP server (`Socket.Local`), async `auth_tokens` minting (`Http.Start`/`Poll`), request logs without key or IP |
