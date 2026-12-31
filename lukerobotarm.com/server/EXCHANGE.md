# Exchange Checklist (Only When the Owner Approves)

Nothing on port `8787`, the boot scheduled task (`LukeChat`), or IIS has been modified in this task. When the owner approves deploying these changes:

1. **Static site (`lukerobotarm.com/dist`)**:
   - Build the Strict WebAssembly bundle first: `strict build LukeWeb/LukeWeb.strict web` (from repo root).
   - Build and deploy the static site: `cd lukerobotarm.com && npm run deploy` (updates `dist/` including `/strict/LukeWeb.{js,wasm}` with lazy loading after first paint).

2. **IIS error mode (`lukerobotarm.com/server/iis-luke-proxy.ps1`)**:
   - Run elevated on the IIS host: `powershell -ExecutionPolicy Bypass -File lukerobotarm.com\server\iis-luke-proxy.ps1`
   - Changes `system.webServer/httpErrors` for the `lukerobotarm` site from `errorMode="Detailed"` to `errorMode="DetailedLocalOnly"` (remote visitors no longer receive detailed IIS error pages; API JSON responses stay `existingResponse="PassThrough"`).

3. **Running chat process on port `8787` (`lukerobotarm.com/server/luke-chat.mjs`)**:
   - Restart the existing `LukeChat` task / `node server/luke-chat.mjs --listen` process so it picks up:
     - Trusted-proxy `X-Forwarded-For` handling (only accepted from loopback IIS `127.0.0.1` / `::1`, using the last entry written by IIS ARR).
     - Constrained Gemini Live token minting only (no unlocked fallback when `bidiGenerateContentSetup` is refused).
     - Strict CORS (`https://lukerobotarm.com` and `https://www.lukerobotarm.com` in release; no `*`).

4. **Future switch to the Strict server (`LukeChat/LukeChat.strict`)**:
   - Currently `LukeChat/EnvConfig.strict` defaults to port `8788` so it never collides with live `8787`.
   - To run it in production later, set `LUKE_CHAT_PORT=8787` in the process environment, build `strict build LukeChat/LukeChat.strict`, verify `GEMINI_API_KEY` and `LUKE_MONGO_URL`, and update the `LukeChat` boot task command from `node server/luke-chat.mjs --listen` to `LukeChat/LukeChat.exe`.
