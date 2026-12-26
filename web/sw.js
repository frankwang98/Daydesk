// Build script replaces the ID with a digest of the published app assets.
const PREFIX = "daydesk-web:" + self.registration.scope + ":";
const CACHE = PREFIX + "__BUILD_ID__";
const paths = ["./","./index.html","./style.css","./app.js","./core.mjs","./storage.mjs","./daydesk.wasm","./manifest.webmanifest","./icon.svg","./icon-192.png","./icon-512.png"];
const urls = new Set(paths.map(path => new URL(path,self.registration.scope).href));
self.addEventListener("install", event => event.waitUntil(caches.open(CACHE).then(cache => cache.addAll(paths))));
self.addEventListener("activate", event => event.waitUntil((async()=>{
  for(const key of await caches.keys())if(key.startsWith(PREFIX)&&key!==CACHE)await caches.delete(key);
  await self.clients.claim();
})()));
self.addEventListener("fetch", event => {
  if(event.request.method!=="GET"||!urls.has(event.request.url))return;
  event.respondWith(caches.open(CACHE).then(async cache=>await cache.match(event.request) || fetch(event.request)));
});
