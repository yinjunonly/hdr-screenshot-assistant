'use strict';

// Dependency-free SVG -> RGBA PNG -> multi-size ICO. Requires Node 22+ and an
// already-installed Chrome/Edge. Product builds consume app.ico, not a browser.
const fs = require('node:fs');
const path = require('node:path');
const { spawn } = require('node:child_process');
const { setTimeout: delay } = require('node:timers/promises');

async function generate() {
  const outputDirectory = path.resolve(process.argv[2] || path.join(__dirname, '../obj/icon-generation'));
  const browserPath = process.env.HSA_ICON_BROWSER || [
    'C:/Program Files/Google/Chrome/Application/chrome.exe',
    'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe',
    'C:/Program Files/Microsoft/Edge/Application/msedge.exe'
  ].find(candidate => fs.existsSync(candidate));
  if (!browserPath) throw new Error('Set HSA_ICON_BROWSER to an installed Chrome/Edge executable.');
  fs.mkdirSync(outputDirectory, { recursive: true });
  // The dedicated profile never opens the user profile, and is retained as QA
  // debris rather than recursively deleting anything on a user's filesystem.
  const profile = fs.mkdtempSync(path.join(outputDirectory, 'icon-render-profile-'));
  const browser = spawn(browserPath, [
    '--headless=new', '--no-first-run', '--no-default-browser-check',
    '--disable-background-networking', '--disable-component-update',
    '--disable-extensions', '--disable-sync', '--metrics-recording-only',
    '--remote-debugging-address=127.0.0.1', '--remote-debugging-port=0',
    `--user-data-dir=${profile}`, 'about:blank'
  ], { windowsHide: true, stdio: 'ignore' });
  let socket;
  let closed;
  const exited = new Promise(resolve => browser.once('exit', resolve));
  try {
    const portFile = path.join(profile, 'DevToolsActivePort');
    for (let i = 0; i < 100 && !fs.existsSync(portFile); i++) await delay(100);
    const port = Number(fs.readFileSync(portFile, 'utf8').split(/\r?\n/)[0]);
    if (!port) throw new Error('Browser did not expose its isolated DevTools endpoint.');
    const pages = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
    socket = new WebSocket(pages.find(page => page.type === 'page').webSocketDebuggerUrl);
    await new Promise((resolve, reject) => { socket.onopen = resolve; socket.onerror = reject; });
    closed = new Promise(resolve => socket.addEventListener('close', resolve));
    let nextId = 0;
    const pending = new Map();
    socket.onmessage = event => {
      const message = JSON.parse(event.data);
      const handler = pending.get(message.id);
      if (!handler) return;
      pending.delete(message.id);
      if (message.error) handler.reject(new Error(JSON.stringify(message.error)));
      else handler.resolve(message.result);
    };
    const send = (method, params = {}) => new Promise((resolve, reject) => {
      const id = ++nextId;
      const timer = setTimeout(() => { pending.delete(id); reject(new Error(`Timed out: ${method}`)); }, 15000);
      pending.set(id, {
        resolve: result => { clearTimeout(timer); resolve(result); },
        reject: error => { clearTimeout(timer); reject(error); }
      });
      socket.send(JSON.stringify({ id, method, params }));
    });
    await send('Page.enable');
    await send('Emulation.setDefaultBackgroundColorOverride', { color: { r: 0, g: 0, b: 0, a: 0 } });
    const sizes = [16, 20, 24, 32, 48, 64, 128, 256];
    const images = [];
    for (const size of sizes) {
      const source = size <= 24 ? 'icon-small.svg' : 'icon.svg';
      const svg = fs.readFileSync(path.join(__dirname, source), 'utf8')
        .replace(/width="\d+" height="\d+"/, `width="${size}" height="${size}"`);
      await send('Emulation.setDeviceMetricsOverride', {
        width: size, height: size, deviceScaleFactor: 1, mobile: false
      });
      await send('Page.navigate', { url: `data:image/svg+xml;base64,${Buffer.from(svg).toString('base64')}` });
      // The SVG has no fonts, external assets, scripts, or asynchronous content.
      await send('Runtime.evaluate', { expression: 'document.documentElement.getBoundingClientRect().width' });
      const result = await send('Page.captureScreenshot', {
        format: 'png', clip: { x: 0, y: 0, width: size, height: size, scale: 1 }, captureBeyondViewport: true
      });
      const png = Buffer.from(result.data, 'base64');
      if (png.readUInt32BE(16) !== size || png.readUInt32BE(20) !== size || png[25] !== 6) {
        throw new Error(`Expected ${size}px RGBA PNG from ${source}.`);
      }
      images.push(png);
      fs.writeFileSync(path.join(outputDirectory, `icon-${size}.png`), png);
    }
    const header = Buffer.alloc(6 + sizes.length * 16);
    header.writeUInt16LE(1, 2);
    header.writeUInt16LE(sizes.length, 4);
    let offset = header.length;
    for (let i = 0; i < sizes.length; i++) {
      const entry = 6 + i * 16;
      header[entry] = sizes[i] === 256 ? 0 : sizes[i];
      header[entry + 1] = header[entry];
      header.writeUInt16LE(1, entry + 4);
      header.writeUInt16LE(32, entry + 6);
      header.writeUInt32LE(images[i].length, entry + 8);
      header.writeUInt32LE(offset, entry + 12);
      offset += images[i].length;
    }
    const destination = path.join(outputDirectory, 'app.ico');
    fs.writeFileSync(destination, Buffer.concat([header, ...images]));
    if (!process.argv[2]) fs.copyFileSync(destination, path.join(__dirname, 'app.ico'));
    console.log(`Generated ${destination}: ${sizes.join(', ')}px, RGBA, approved optical master at 16-24px.`);
    // Browser.close owns only this child/profile, not any user browser session.
    await send('Browser.close').catch(() => {});
    await Promise.race([exited, delay(3000)]);
  } finally {
    if (socket && socket.readyState < 2) socket.close();
    // On failure close only the child created here; never enumerate/kill browsers.
    if (browser.exitCode === null) browser.kill();
    if (closed) await Promise.race([closed, delay(1000)]);
  }
}

generate().catch(error => { console.error(error.message); process.exitCode = 1; });
