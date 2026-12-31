import { readFile } from 'node:fs/promises';
import { basename, extname, resolve } from 'node:path';
import { defineConfig, loadEnv, type Plugin } from 'vite';
import { VitePWA } from 'vite-plugin-pwa';
import { handleLukeRequest, isLukeApi } from './server/luke-chat.mjs';
import { handleCatalogRequest, isCatalogApi } from './server/prices.mjs';

function maskKey(key: string) {
  if (!key) return 'MISSING';
  if (key.length < 12) return `set (${key.length} chars, looks short)`;
  return `${key.slice(0, 4)}…${key.slice(-4)}`;
}

function lukeChatPlugin(apiKey: string, debug: boolean, mongoUrl: string, voice: boolean) {
  const env = { apiKey, debug, voice };

  function attach(server: {
    middlewares: { use: (fn: (req: unknown, res: unknown, next: () => void) => void) => void };
  }) {
    server.middlewares.use((req: { url?: string; originalUrl?: string; method?: string }, res: {
      headersSent?: boolean;
      statusCode: number;
      setHeader: (k: string, v: string) => void;
      end: (s?: string) => void;
    }, next: () => void) => {
      const url = req.originalUrl || req.url || '';
      if (isCatalogApi(url)) {
        if (mongoUrl) process.env.LUKE_MONGO_URL ||= mongoUrl;
        console.log(`[catalog] ${req.method} ${url.split('?')[0]}`);
        void handleCatalogRequest(req)
          .then((out) => {
            if (res.headersSent) return;
            res.statusCode = out.status;
            res.setHeader('Content-Type', 'application/json');
            res.setHeader('Cache-Control', 'no-store');
            res.end(out.json ? JSON.stringify(out.json) : '');
          })
          .catch((err: unknown) => {
            if (res.headersSent) return;
            res.statusCode = 500;
            res.setHeader('Content-Type', 'application/json');
            res.end(JSON.stringify({ error: String(err) }));
          });
        return;
      }
      if (!isLukeApi(url)) {
        next();
        return;
      }
      console.log(`[luke-session] ${req.method} ${url.split('?')[0]}`);
      void handleLukeRequest(req, env)
        .then((out) => {
          if (res.headersSent) return;
          res.statusCode = out.status;
          if (out.json) {
            res.setHeader('Content-Type', 'application/json');
            res.end(JSON.stringify(out.json, null, 2));
          } else {
            res.end();
          }
        })
        .catch((err: unknown) => {
          console.error('[luke-session] handler error', err);
          if (res.headersSent) return;
          res.statusCode = 500;
          res.setHeader('Content-Type', 'application/json');
          res.end(JSON.stringify({ error: String(err) }));
        });
    });
  }

  return {
    name: 'luke-chat',
    configureServer(server: { middlewares: { use: (fn: (req: unknown, res: unknown, next: () => void) => void) => void } }) {
      console.log(`[luke-session] plugin loaded, debug=${debug}, key=${maskKey(apiKey)}, voice=${voice} (LUKE_VOICE=1 turns it on)`);
      attach(server);
    },
    configurePreviewServer(server: { middlewares: { use: (fn: (req: unknown, res: unknown, next: () => void) => void) => void } }) {
      attach(server);
    },
  };
}

// Serves the locally built ../LukeControl for #simulator, only on `npm run dev`.
const simulatorTypes: Record<string, string> = {
  '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm',
};
const simulatorPlugin: Plugin = {
  name: 'luke-simulator',
  apply: 'serve',
  configureServer(server) {
    server.middlewares.use('/simulator', (req, res) => {
      const file = basename((req.url ?? '').split('?')[0]);
      readFile(resolve('../LukeControl/Release/Web', file)).then(
        (data) => {
          res.setHeader('Content-Type', simulatorTypes[extname(file)] ?? 'application/octet-stream');
          res.setHeader('Cache-Control', 'no-store');
          res.end(data);
        },
        () => {
          res.statusCode = 404;
          res.end('Build it first: strict build LukeControl/LukeControl.strict web');
        },
      );
    });
  },
};

const strictWebTypes: Record<string, string> = {
  '.js': 'text/javascript', '.wasm': 'application/wasm',
};
const strictWebPlugin: Plugin = {
  name: 'luke-strict-web',
  configureServer(server) {
    server.middlewares.use('/strict', (req, res) => {
      const file = basename((req.url ?? '').split('?')[0]);
      if (file !== 'LukeWeb.js' && file !== 'LukeWeb.wasm') {
        res.statusCode = 404;
        res.end();
        return;
      }
      readFile(resolve('../LukeWeb/Release/Web', file)).then(
        (data) => {
          res.setHeader('Content-Type', strictWebTypes[extname(file)] ?? 'application/octet-stream');
          res.setHeader('Cache-Control', 'no-store');
          res.end(data);
        },
        () => {
          res.statusCode = 404;
          res.end('Build it first: strict build LukeWeb/LukeWeb.strict web');
        },
      );
    });
  },
  configurePreviewServer(server) {
    server.middlewares.use('/strict', (req, res) => {
      const file = basename((req.url ?? '').split('?')[0]);
      readFile(resolve('dist/strict', file)).then(
        (data) => {
          res.setHeader('Content-Type', strictWebTypes[extname(file)] ?? 'application/octet-stream');
          res.end(data);
        },
        () => {
          res.statusCode = 404;
          res.end();
        },
      );
    });
  },
  async generateBundle() {
    for (const file of ['LukeWeb.js', 'LukeWeb.wasm']) {
      this.emitFile({
        type: 'asset',
        fileName: `strict/${file}`,
        source: await readFile(resolve('../LukeWeb/Release/Web', file)),
      });
    }
  },
};

export default defineConfig(({ mode }) => {
  const env = loadEnv(mode, process.cwd(), '');
  const apiKey = env.GEMINI_API_KEY || env.GOOGLE_API_KEY || process.env.GEMINI_API_KEY || process.env.GOOGLE_API_KEY || '';
  const mongoUrl = env.LUKE_MONGO_URL || process.env.LUKE_MONGO_URL || '';
  const debug = mode !== 'production';
  const voice = (env.LUKE_VOICE || process.env.LUKE_VOICE) === '1';
  return {
    // `--mode fake`: the pages talk to ../FakeRobot on this computer, never to a real robot.
    server: mode === 'fake'
      ? { proxy: { '/robot': { target: 'http://127.0.0.1:8147', rewrite: (path) => path.replace(/^\/robot/, '') } } }
      : undefined,
    plugins: [lukeChatPlugin(apiKey, debug, mongoUrl, voice), simulatorPlugin, strictWebPlugin, VitePWA({
      // Activate updates after existing windows close; never reload during robot control.
      registerType: 'prompt',
      includeAssets: ['favicon.ico', 'app-icon-180.png'],
      manifest: {
        id: '/', name: 'Luke Robot Arm', short_name: 'Luke',
        description: 'Control your Luke Robot Arm from your phone or laptop.',
        start_url: '/#overview', scope: '/', display: 'standalone',
        theme_color: '#1a1a1a', background_color: '#1a1a1a',
        icons: [
          { src: '/app-icon-192.png', sizes: '192x192', type: 'image/png', purpose: 'any' },
          { src: '/app-icon-512.png', sizes: '512x512', type: 'image/png', purpose: 'any' },
          { src: '/app-icon-maskable-512.png', sizes: '512x512', type: 'image/png', purpose: 'maskable' },
        ],
      },
      workbox: {
        globPatterns: ['**/*.{js,css,html,png,jpg,svg,ico,wasm}'],
        navigateFallbackDenylist: [/^\/api(?:\/|$)/, /^\/ws(?:\/|$)/],
        // APIs and robot traffic stay network-only; videos are too large to precache.
        runtimeCaching: [],
      },
    })],
  };
});
