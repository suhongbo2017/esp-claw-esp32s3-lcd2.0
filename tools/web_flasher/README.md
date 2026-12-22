# ESP-Claw Web Flasher

Static HTTPS installer for the custom ESP-Claw build, powered by
[ESP Web Tools](https://esphome.github.io/esp-web-tools/) / Web Serial.

The flasher is a standalone static directory under `docs/public/flasher/`:

- `docs/public/flasher/index.html` — installer UI
- `docs/public/flasher/manifest.json` — upgrade (keeps DATA)
- `docs/public/flasher/manifest-full.json` — full install (writes storage, wipes DATA)
- `docs/public/flasher/firmware/` — generated images (gitignored)

## Build and stage

```bash
cd application/edge_agent
idf.py build           # or: ninja (after reconfigure + rules.ninja patch)
cd ../..
python tools/web_flasher/package.py
```

The script copies from `application/edge_agent/build/`:

| image | offset |
|---|---|
| bootloader.bin | 0x0 |
| partition-table.bin | 0x9000 |
| ota_data_initial.bin | 0x10000 |
| edge_agent.bin | 0x20000 |
| system.bin | 0x620000 |
| storage.bin | 0x8aa000 (full install only) |

It also stamps `firmware/version.txt` with `git describe`; the page displays it.

## Deploy

The full docs site was removed in the single-device slimmed repo. Publish
`docs/public/flasher/` directly to GitHub Pages (or any HTTPS static host), so
`index.html` is at the site root. Web Serial requires HTTPS or localhost —
opening the page from the device's HTTP management UI cannot access
`navigator.serial`.

## Management page entry

The device UI links to `https://esp-claw.com/flasher/` (see
`frontend_source/src/constants/externalLinks.ts`). Point that constant at the
deployment of this folder if the docs are hosted on another domain.
