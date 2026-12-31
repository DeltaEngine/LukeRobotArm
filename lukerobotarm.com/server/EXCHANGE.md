# Exchange of the chat server and the site

Nothing below has been done. Each part is the owner's decision. The parts do not depend on each other:
the new site works with the old chat server and the old site with the new one. Only the voice of Ask Luke
needs both new ones and its switch, see "The voice of Ask Luke" below.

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

Good: the first answer has `"ok":true,"hasKey":true,"debug":false` and `"voice":false` (or `true` with the
switch below), the second is `403` (the old program says `200`). Then open https://lukerobotarm.com/#assembly.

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

Limits of a visitor online (`RELEASE` in `server/luke-chat.mjs`, the same numbers in `LukeChat/SessionLimits.strict`):
one session a day, three sessions a day for a network, 45 minutes. Every reconnect inside the session asks for a
new token and starts the 45 minutes again, so tokens are counted too: 12 a day for a visitor, 36 for a network,
then the answer is 429 "Luke was started too often today". When Google gives no token the visitor keeps the
session of the day (a reconnect keeps its slot, a new session is given back), the request stays counted.
The chat server does not see when Google closes a voice connection later, as it did without credit.

## The voice of Ask Luke: off until `LUKE_VOICE=1`

The voice costs credit at Google. Without credit every session ended after a second, so the voice is a switch
of the chat server now, and it is **off** unless the server is started with `LUKE_VOICE=1`.

- Off: `GET /api/luke-session` answers `"voice":false`. The Assembly page then says from its first moment that
  Luke's voice is not available at the moment, keeps the videos and written steps and links to Control, Voice and
  Modules. A session request is answered with 503 and the same sentence, uses no session of the visitor and
  asks Google nothing. The old site shows that sentence in place of its endless tries.
- On: put the line `LUKE_VOICE=1` into `lukerobotarm.com\.env` (not in git, create the file if it is missing),
  then run the lines of part 1. The first answer then has `"voice":true`. No new build of the site.
  Remove the line and run the lines again to turn it off.
- The new site with the old chat server stays quiet as well: that server does not answer `voice` at all.
- The page named Voice (`#voice`) uses the speech recognition of the browser and no Google credit. It is not
  switched. It says from the start when the browser has no speech recognition or the device no microphone.

`LukeChat.exe` reads the same switch from the same places.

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

**Not yet (trial of 2026-12-31).** Under a memory limit of 0.25 GB `LukeChat.exe` answered right and in 2 to 3 ms,
but it ended at the limit after 65 to 151 minutes as soon as one request in a hundred was a too large one, and
about 2,200 ordinary POST requests with a body of 8 KB end it in under a minute, also with the voice off. With
ordinary visitors only it stayed at 59 MB. Its memory is given back too late, see `LukeChat/README.md`. Do the
steps below only after that is repaired and a new trial of some hours stays flat. With `LUKE_MONGO_URL` set two
more things count: the price program is started every 30 seconds and its memory (about 95 MB) counts into the
same limit, and while Windows starts it nobody is answered (3 ms usually, seconds at times). Servers of the
trial that start it answered nobody for 14 and 22 s once each, the one without a database never.

`LukeChat.exe` answers on port 8788 unless `LUKE_CHAT_PORT` says otherwise, so it can run beside the live one.

1. `strict build LukeChat/LukeChat.strict`, then `npm run chat-server-check` in `lukerobotarm.com`.
2. In the task `LukeChat` replace the action by
   `cmd /d /c "set LUKE_RELEASE=1&& set LUKE_CHAT_PORT=8787&& ..\LukeChat\LukeChat.exe"`, same folder as before.
   It reads `GEMINI_API_KEY` and `LUKE_MONGO_URL` like the old one (environment, else `.env`) and needs `node`
   on the path of the task for the prices from the database.
3. The lines of part 1. The second answer must be `403`.

Way back: put the old action back into the task and run the lines again.
It does not wait for the database: `prices.mjs --catalog-file` runs beside it, at most every 30 seconds and for
at most 5 seconds. Only who asks for prices waits for that answer. After a look that gave nothing nobody waits
again, the last prices (or those of the file) are answered at once while the next looks run.
