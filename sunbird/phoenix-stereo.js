// @description Stereo microphone at up to 510 kbps, with optional raw audio
// @version 1.1.0
// @author 9at
// @platform windows-x86_64
// @min-sunbird 2026.12.08
// @permissions native
// @restart

const LIBRARY = "https://raw.githubusercontent.com/9at00/phoenix-stereo/2048cf413743b04a534383e55528fa1e43069335/sunbird/phoenix-stereo.dll";
const SHA256 = "e0bde899468514986b61262195aa90dc4f632af046cbb6e9f3fcada676e58ebb";

let library;

const settings = phoenix.settings.define({
  bitrate: {
    type: "select",
    title: "Bitrate",
    description: "Constant bitrate sent to the voice server",
    options: [
      { value: "128", label: "128 kbps" },
      { value: "256", label: "256 kbps" },
      { value: "384", label: "384 kbps" },
      { value: "448", label: "448 kbps (recommended)" },
      { value: "510", label: "510 kbps" },
    ],
    default: "448",
    onChange: (bitrate) => apply(bitrate, settings.raw),
  },
  raw: {
    type: "switch",
    title: "Raw audio",
    description: "No echo cancellation, noise suppression, Krisp or auto gain. Use headphones",
    default: true,
    onChange: (raw) => apply(settings.bitrate, raw),
  },
  check: {
    type: "button",
    title: "Show status",
    onPress: () => phoenix.ui.toast(describe(status())),
  },
});

function status() {
  if (library === undefined) return ["off", "the native library is not loaded"];
  const [state, ...text] = (phoenix.native.call(library, "stereo_status") ?? "failed no answer").split(" ");
  return [state, text.join(" ")];
}

function describe([state, text]) {
  return `Stereo ${state === "restart" ? "ready, restart Discord" : state}: ${text}`;
}

async function apply(bitrate, raw) {
  if (library === undefined) return;
  phoenix.native.call(library, "stereo_apply", `${Number(bitrate) * 1000} ${raw ? 1 : 0}`);
  let now = status();
  for (let i = 0; i < 120 && now[0] === "busy"; i++) {
    await phoenix.sleep(250);
    now = status();
  }
  if (now[0] === "active") return phoenix.log.info(describe(now));
  if (now[0] === "restart") phoenix.settings.requestRestart();
  else phoenix.log.error(describe(now));
  phoenix.ui.toast(describe(now));
}

async function start() {
  if (!phoenix.native) return phoenix.log.warn("waiting for native code to be allowed");
  library = await phoenix.native.load(LIBRARY, SHA256);
  await apply(settings.bitrate, settings.raw);
}

start().catch((error) => {
  phoenix.log.error(`stereo: ${error}`);
  phoenix.ui.toast(`Stereo failed: ${error?.message ?? error}`);
});
