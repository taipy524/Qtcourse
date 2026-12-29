# Leaflet 1.9.4 (local map assets)

- Version: Leaflet `1.9.4`.
- Source: downloaded from `https://unpkg.com/leaflet@1.9.4/dist/` (`leaflet.js`, `leaflet.css`, marker/layer images) and `https://unpkg.com/leaflet@1.9.4/LICENSE`.
- License: BSD 2-Clause, see local `LICENSE`.
- Used locally by `map.html`/`map.js` through the WebView2 `smartpet.local` virtual host; no CDN script dependency.
- Base map tiles are requested online from `https://tile.openstreetmap.org/{z}/{x}/{y}.png` with visible `© OpenStreetMap contributors` attribution. No offline/bulk tile downloading is implemented.
