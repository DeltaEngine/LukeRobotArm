# LukeChat

HTTP server for Ask Luke (`/api/luke-session`, `/api/luke-chat`, `/api/luke-session/end`) and `/api/catalog` in Strict, beside `lukerobotarm.com/server/luke-chat.mjs` (live `LukeChat` stays untouched on port 8787).

Built on [LukeWeb](../LukeWeb/README.md).

Run tests / checks: `strict check LukeChat`
Build native binary: `strict build LukeChat/LukeChat.strict`
Against attacks and beside `luke-chat.mjs`: `npm run chat-server-check` in `lukerobotarm.com` (port 8788, 256 MB limit, its own token service)

A request may have 64 KB (413 above) and 2 seconds to arrive (408 after). Callers are read side by side, a silent one holds up nobody. An Error while answering is a 400 and one line in the log, never the end of the server. The key is no argument of any method, so no error trace can show it.

Not as in `luke-chat.mjs`, to be done before it replaces it:
- One token request to Google at a time. Everybody else, also `/api/catalog`, waits for it: up to 48 seconds when Google does not answer (two kinds of token, two tries, 12 seconds each).
- `/api/catalog` is always the seed, the Mongo database (`LUKE_MONGO_URL`) is not read.
- No line in the log per request.

`LUKE_CHAT_TOKEN_URL` puts another token service in place of Google's for the check. Only an address on this computer (`http://127.0.0.1:<port>/...`) is taken, the key is sent there.

| Type | What it does |
| --- | --- |
| `SessionLimits` | release/debug session limits and 24-hour user/IP rate-limit slots |
| `LiveSetup` | Gemini Live `bidiGenerateContentSetup` payload, prompt substitution, health check JSON |
| `ChatHttp` | HTTP request parsing, CORS headers, query/header backup extraction, URL route matching |
| `EnvConfig` | `.env` file loading, prompt file reading, `GEMINI_API_KEY` / port / debug resolution |
| `Caller` | one open connection: reads what has arrived, knows when the request is whole, too large or too late |
| `SessionToken` | Gemini `auth_tokens` minting (`Http.Fetch`), two tries, a failure is an answer with status 0 |
| `LukeChat` | TCP HTTP server (`Socket.Local`), session routes, and parity runner |
