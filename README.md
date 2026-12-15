# phoenix-stereo

Stereo patcher for Discord Phoenix on Windows x64 (stable, ptb, canary, development). Made by yvq & fy5.

Unofficial. Modifying the client is against Discord's terms: use it at your own risk.

- Stereo microphone, constant bitrate from 128 to 510 kbps (448 recommended).
- **raw audio** (optional, on by default): no echo cancellation, noise suppression, Krisp or auto gain. Use headphones.

Use one or the other, both are in [releases](https://github.com/w8fyz/phoenix-stereo/releases/latest):

- **Patcher**: run `phoenix-stereo.exe`, click `patch`, restart Discord. `restore` puts the original file back, and `auto patch`
  patches again after each Discord update.
- **[Sunbird](https://github.com/sunbird-tools/sunbird) plugin** (0.8.0 or later): Settings > Sunbird > Plugins > `+ URL`, paste
  `https://github.com/w8fyz/phoenix-stereo/releases/download/v1.0/phoenix-stereo.js`, allow native code, restart when asked.
