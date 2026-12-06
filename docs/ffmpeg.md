# FFmpeg on Windows

Editroom Windows decodes with the shared LGPL FFmpeg build pinned in `dependencies.lock.json`.

- Version observed: `N-129473-g979c397ce7-20261203`
- License: LGPL-2.1-or-later. The build is configured with `--disable-libx264`, `--disable-libx265` and `--disable-libfdk-aac`.
- Hardware decode: `d3d11va` is listed by `ffmpeg -hwaccels`.
- Encoders present: `h264_mf`, `hevc_mf`, `aac_mf`. Export uses those Media Foundation encoders. libx264 is not linked.
- DLLs live in `dependencies/ffmpeg/ffmpeg-master-latest-win64-lgpl-shared/bin` and are copied beside `Editroom.exe`.

The macOS script `scripts/build-ffmpeg.sh` is arm64 and uses `h264_videotoolbox`. It is not used here.

The download URL is the BtbN `latest` LGPL shared zip. The SHA-256 in the lock file is the pin. If that URL later points at a new build, bootstrap must fail the hash check instead of silently accepting it.
