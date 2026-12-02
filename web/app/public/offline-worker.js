const shell = '/offline/index.html';
const shellCache = 'niko-offline-shell-v1';
self.addEventListener('install', event => {
  event.waitUntil(caches.open(shellCache).then(cache => cache.add(shell)).then(() => self.skipWaiting()));
});
self.addEventListener('activate', event => event.waitUntil(self.clients.claim()));
self.addEventListener('fetch', event => {
  if (event.request.mode !== 'navigate' || new URL(event.request.url).origin !== self.location.origin) return;
  event.respondWith(fetch(event.request).catch(async () => (await caches.open(shellCache)).match(shell)));
});
