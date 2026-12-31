# lukerobotarm.com

Product site and web controller for the Luke Robot Arm ([lukerobotarm.com](https://lukerobotarm.com)). Vite + TypeScript, hash-routed single page app, installable as a PWA. Firmware lives in `../Server`.

## Requirements
- Node.js 20.19+ (required by Vite 7) and npm
- Optional: a Gemini API key for the Luke voice/chat assembly assistant
- Optional: a MongoDB connection string for the shop catalog and control limits (falls back to built-in seed prices)

## Setup
```sh
cd lukerobotarm.com
npm install
```

Create a `.env` file next to `package.json` (it is git-ignored, never commit it):
```ini
GEMINI_API_KEY=your-gemini-key   # or GOOGLE_API_KEY, needed for "Ask Luke" on #assembly
LUKE_VOICE=1                     # the voice of Ask Luke is off without it, see server/EXCHANGE.md
LUKE_MONGO_URL=mongodb://...     # optional, catalog/prices and control limits
```

## Run locally
```sh
npm run dev
```
Open http://localhost:5173. The dev server also serves the API (`/api/luke-session`, `/api/catalog`) through a Vite plugin, so no separate backend is needed. On start it logs whether the Gemini key was found (`key=MISSING` means Ask Luke will not work).

To try the control page without a robot, start the fake one of `../FakeRobot` and then the site with

```sh
npx vite --mode fake
```

`#connect` then talks HTTP (`src/robotHttp.ts`) to 127.0.0.1:8147, through a proxy of the dev server. Without `--mode fake` nothing of it is in the site. The page uses `/stop`, `/release` and the joint limits when the robot has them (`POST /fake/next`), and works without them. `npm run stop-check` checks this. What the page and the robot agree on is in `../Contract`, `npm run contract-check` compares the page with it.

To open the site on your phone in the same network: `npm run dev -- --host` and use the printed network URL. Microphone and camera need a secure context (https or localhost), so on a phone the voice and camera pages may only work on the deployed site.

## Pages
| Hash | Page |
| ---- | ---- |
| `#overview` | Product overview |
| `#assembly` | Step-by-step assembly guide with Luke voice/chat assistant (`#luke-overview`, `#luke-step-1` … `#luke-step-14` jump to a step) |
| `#connect` | Control the robot over Wi-Fi (WebSocket to `ws://<host>/ws`, default 192.168.4.1) |
| `#voice`, `#camera`, `#modules` | Voice control, camera tracking, recorded moves |
| `#shop` | Shop with catalog prices |

Old links `#guides` and `#control` still work as aliases for `#assembly` and `#connect`.

## Scripts
| Command | What it does |
| ------- | ------------ |
| `npm run dev` | Dev server with hot reload and API |
| `npm run build` | Type-check (`tsc`) and production build into `dist/` |
| `npm run preview` | Serve the `dist/` build locally (API included) |
| `npm run luke-chat-check` | Self-check of the Luke chat backend and prompt |
| `npm run prices-check` | Self-check of the catalog/price math |
| `npm run luke-chat` | Standalone API server on port 8787 (`LUKE_CHAT_PORT`), used behind IIS in production |
| `npm run luke-ping` | Ping the running dev server's Luke session endpoint |

Run `npm run build`, `npm run luke-chat-check` and `npm run prices-check` before pushing.

## Editing content
- Assembly steps: `src/pages/Assembly.html` (videos/hints) and `src/pages/Assembly.ts` (step list and navigation).
- What Luke says per step: `src/assembly/luke-assembly-prompt.ts`.
- Assembly videos: `public/Assembly00.mp4` (intro) and `Assembly01.mp4` … `Assembly13.mp4`, made from the renders on the shared drive with `scripts/compress-assembly.ps1` (720x720, 24 fps, max 2 MB). Step 14 (Wi-Fi) is an HTML phone mockup in `Assembly.html`.
- Do not edit `dist/`, it is generated.

## Deploy
Production is a static IIS site plus the `npm run luke-chat` API behind an `/api` reverse proxy (`server/iis-luke-proxy.ps1`). `npm run deploy` builds and runs the local `deploy-iis.ps1`, which is intentionally not in git.
