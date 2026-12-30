# LukeChat

HTTP server for Ask Luke (`/api/luke-session`, `/api/luke-chat`, `/api/luke-session/end`) and `/api/catalog` in Strict, beside `lukerobotarm.com/server/luke-chat.mjs` (live `LukeChat` stays untouched on port 8787).

Built on [LukeWeb](../LukeWeb/README.md).

Run tests / checks: `strict check LukeChat`
Build native binary: `strict build LukeChat/LukeChat.strict`

| Type | What it does |
| --- | --- |
| `SessionLimits` | release/debug session limits and 24-hour user/IP rate-limit slots |
| `LiveSetup` | Gemini Live `bidiGenerateContentSetup` payload, prompt substitution, health check JSON |
| `ChatHttp` | HTTP request parsing, CORS headers, query/header backup extraction, URL route matching |
| `EnvConfig` | `.env` file loading, prompt file reading, `GEMINI_API_KEY` / port / debug resolution |
| `LukeChat` | TCP HTTP server (`Socket.Local`), Gemini `auth_tokens` minting (`Http.Fetch`), and parity runner |
