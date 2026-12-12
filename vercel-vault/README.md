# Retro Cartridge Vault (Vercel Deployment)

Public download hub & **long-passcode-protected upload studio** for ESP32-S3 Retro Game Cartridges (`.bin`) and any shared downloadable files, powered by **Vercel Serverless Functions** + **Vercel Blob**.

## Features
- **Public Downloads (No Passcode Required):** Anyone can browse the Cartridge Shelf & Shared Downloads and download `.bin` firmware images or shared files with SHA-256 checksums.
- **Long Passcode Upload Gate:** All uploads (`/api/upload`, `/api/blob-upload`, `/api/commit`) and deletions (`/api/items`) require matching the server-side `UPLOAD_PASSCODE` environment variable (minimum **24 characters**, verified with constant-time `crypto.timingSafeEqual`).
- **Auto ESP32-S3 `.bin` Validation:** Validates `0xE9` image magic + `esp_app_desc` (`PROJECT_VER`), computes exact SHA-256 server-side, and serves live `X-Cart-Sha256` headers on `/api/games/<id>.bin`.
- **Large File Support:** Files up to 4 MB upload directly via `/api/upload`; files from 4 MB to 250 MB upload directly to Vercel Blob via passcode-gated client tokens.

## Local Development & Testing
```bash
cd vercel-vault
npm test
UPLOAD_PASSCODE="your-long-48-char-passcode-here-example-123456" npm run dev
```

## Deploy to Vercel
```bash
cd vercel-vault
npx vercel login
npx vercel link --yes
npx vercel blob create-store retro-cartridge-vault-blob
# Set a long 48-char passcode:
npx vercel env add UPLOAD_PASSCODE production
npx vercel deploy --prod
```

## Publish All 5 Local Watch Games + Library OS
```bash
VAULT_URL="https://your-project.vercel.app" \
UPLOAD_PASSCODE="your-long-48-char-passcode" \
  node vercel-vault/scripts/seed-vault.mjs
```
