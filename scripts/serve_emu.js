// Static server for the browser-based NDS harness (web/index.html).
//
// melonDS has no headless mode and only reads the keyboard when it owns the
// foreground, so driving the ROM from here means stealing focus from whatever
// else is running.  A browser emulator has neither problem: synthetic key events
// are delivered to the page regardless of which window is focused, and frames
// come back off the canvas instead of off the screen.
//
//   node scripts/serve_emu.js [port]
//
// Routes
//   GET  /              web/index.html
//   GET  /rom.nds       the built ROM
//   GET  /data/...      locally mirrored EmulatorJS data (see scripts/fetch_ejs.js)
//   POST /shot?name=x   body is a data: URL; written to shots/web/x.png
//   POST /log           body is text; appended to shots/web/session.log

const fs = require("fs");
const http = require("http");
const path = require("path");
const url = require("url");

const ROOT = path.resolve(__dirname, "..");
const WEB = path.join(ROOT, "web");
const SHOTS = path.join(ROOT, "shots", "web");
const PORT = parseInt(process.argv[2] || "8099", 10);

fs.mkdirSync(SHOTS, { recursive: true });

const MIME = {
  ".html": "text/html; charset=utf-8",
  ".js": "text/javascript; charset=utf-8",
  ".css": "text/css; charset=utf-8",
  ".json": "application/json",
  ".wasm": "application/wasm",
  ".data": "application/octet-stream",
  ".nds": "application/octet-stream",
  ".png": "image/png",
};

function serveFile(res, file) {
  fs.readFile(file, (err, buf) => {
    if (err) {
      res.writeHead(404).end("not found: " + file);
      return;
    }
    res.writeHead(200, {
      "Content-Type": MIME[path.extname(file)] || "application/octet-stream",
      "Cross-Origin-Opener-Policy": "same-origin",
      "Cross-Origin-Embedder-Policy": "require-corp",
      "Cache-Control": "no-store",
    });
    res.end(buf);
  });
}

function readBody(req) {
  return new Promise((resolve) => {
    const parts = [];
    req.on("data", (c) => parts.push(c));
    req.on("end", () => resolve(Buffer.concat(parts).toString("utf8")));
  });
}

http
  .createServer(async (req, res) => {
    const u = url.parse(req.url, true);

    if (req.method === "POST" && u.pathname === "/shot") {
      const body = await readBody(req);
      const b64 = body.slice(body.indexOf(",") + 1);
      const name = (u.query.name || "shot").replace(/[^A-Za-z0-9_.-]/g, "_");
      const file = path.join(SHOTS, name + ".png");
      fs.writeFileSync(file, Buffer.from(b64, "base64"));
      console.log("shot -> " + file);
      res.writeHead(200).end(file);
      return;
    }
    if (req.method === "POST" && u.pathname === "/log") {
      const body = await readBody(req);
      fs.appendFileSync(path.join(SHOTS, "session.log"), body + "\n");
      console.log("log: " + body);
      res.writeHead(200).end("ok");
      return;
    }

    if (u.pathname === "/" || u.pathname === "/index.html") {
      serveFile(res, path.join(WEB, "index.html"));
    } else if (u.pathname === "/rom.nds") {
      serveFile(res, path.join(ROOT, "th06ds.nds"));
    } else if (u.pathname.startsWith("/data/")) {
      serveFile(res, path.join(WEB, "data", u.pathname.slice(6)));
    } else {
      serveFile(res, path.join(WEB, u.pathname.replace(/^\/+/, "")));
    }
  })
  .listen(PORT, "127.0.0.1", () => {
    console.log("th06ds emulator harness on http://127.0.0.1:" + PORT + "/");
  });
