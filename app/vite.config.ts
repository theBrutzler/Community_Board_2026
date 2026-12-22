import { defineConfig, type Plugin } from 'vite';
import { copyFirmware } from './scripts/copy-firmware.mjs';

// Firmware-Images aus firmware/build/ holen: beim Start, beim Build und bei jedem Abruf des Manifests (immer aktuell).
const firmware = (): Plugin => ({
  name: 'pd-firmware',
  buildStart() { console.log('Firmware:', copyFirmware()); },
  configureServer(server) {
    server.middlewares.use((req, _res, next) => {
      if (req.url?.split('?')[0].endsWith('/firmware/manifest.json')) { try { copyFirmware(); } catch (e) { console.warn('Firmware:', e); } }
      next();
    });
  },
});

// Z: (Netzlaufwerk) unterstützt keine Dateiwächter, daher Polling.
export default defineConfig({ base: './', plugins: [firmware()], server: { watch: { usePolling: true, interval: 300 } } });
