# Exchange of the chat server and the site

Nothing below has been done. Each part is the owner's decision. The parts do not depend on each other:
the new site works with the old chat server and the old site with the new one.

## Read this first: the chat exchanges itself at the next restart

The boot task `LukeChat` runs `node server\luke-chat.mjs --listen` (with `LUKE_RELEASE=1`) **in this working copy**
and answers on `127.0.0.1:8787`. The process holds the file it read when it started. So `git pull` changes nothing
that day, and the next restart of the task or of the computer starts whatever `server/luke-chat.mjs` is checked out
then. To decide the day yourself, do part 1 on purpose, or do the way back before a planned restart.

## 1. Chat server (2 minutes, a few seconds without new sessions)

Running voice sessions go on, they talk to Google directly. The counters of sessions per day start again at zero.
In an elevated PowerShell on the server:

```powershell
Stop-ScheduledTask -TaskName LukeChat
Get-NetTCPConnection -LocalPort 8787 -State Listen -ErrorAction SilentlyContinue |
  ForEach-Object { Stop-Process -Id $_.OwningProcess -Force }
Start-ScheduledTask -TaskName LukeChat
Start-Sleep 3
curl.exe -s http://127.0.0.1:8787/api/luke-session
curl.exe -s -o NUL -w "%{http_code}`n" -H "Origin: https://evil.example" https://lukerobotarm.com/api/luke-session
```

Good: the first answer has `"ok":true,"hasKey":true,"debug":false`, the second is `403` (the old program says `200`).
Then open https://lukerobotarm.com/#assembly and start Ask Luke once.

**Way back (1 minute):** in the repository folder take the file that ran until 2026-12-30, then run the lines
above again (the second answer is then `200`). Tried on another port beside today's other files.

```powershell
git checkout d1a492d -- lukerobotarm.com/server/luke-chat.mjs
```

`git checkout HEAD -- lukerobotarm.com/server/luke-chat.mjs` brings the new one back.

What the new program does differently: sessions are counted per visitor address without the port IIS adds, and per
/64 network for IPv6 (before, every request counted as a new address); only our own pages may call
(`http` and `https`, with and without `www`, no `*`); a token is never given without the locked setup;
a request body ends at 64 KB.

## 2. Site

1. `strict build LukeWeb/LukeWeb.strict web` in the repository folder. The site build copies
   `LukeWeb/Release/Web/LukeWeb.js` and `.wasm` as they lie there: missing files stop it, old ones go out unnoticed.
2. Keep a copy of the folder IIS serves, that copy is the way back.
3. `npm run deploy` in `lukerobotarm.com` on the computer that has `deploy-iis.ps1` (not in git).
4. Open the site, reload once without cache, look at Control and Assembly.

## 3. IIS: nothing to do on AiServer

The deployed `web.config` already sends `/api/luke-session`, `/api/luke-chat` and `/api/catalog` to port 8787, and
an answer with an error status passes IIS as the program wrote it (seen from the server itself).
`server/iis-luke-proxy.ps1` is for a server where `web.config` may not hold the rule. Run on AiServer it adds no
second rule, it only writes the error mode `DetailedLocalOnly` for the site.

## 4. Later: the Strict chat server instead of luke-chat.mjs

`LukeChat.exe` answers on port 8788 unless `LUKE_CHAT_PORT` says otherwise, so it can run beside the live one.

1. `strict build LukeChat/LukeChat.strict`, then `npm run chat-server-check` in `lukerobotarm.com`.
2. In the task `LukeChat` replace the action by
   `cmd /d /c "set LUKE_RELEASE=1&& set LUKE_CHAT_PORT=8787&& ..\LukeChat\LukeChat.exe"`, same folder as before.
   It reads `GEMINI_API_KEY` and `LUKE_MONGO_URL` like the old one (environment, else `.env`) and needs `node`
   on the path of the task for the prices from the database.
3. The lines of part 1. The second answer must be `403`.

Way back: put the old action back into the task and run the lines again.
Known limit: while it asks the database for prices (at most every 30 seconds, up to 5 seconds when the database
hangs) every other request waits.
