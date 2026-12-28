import { type ComponentChild, render } from "preact";
import type { Modules } from "./sim/hardware.ts";
import { Frame } from "./ui/Frame.tsx";
import "./ui/style.css";
import { App } from "./views/App.tsx";
import "./views/demo.css";
import deviceUrl from "./wasm/device.wasm?url";
import hardwareUrl from "./wasm/hardware.wasm?url";

const show = (page: ComponentChild): void =>
  render(page, document.getElementById("app") ?? document.body);

async function loadModules(): Promise<Modules> {
  const [device, hardware] = await Promise.all([
    WebAssembly.compileStreaming(fetch(deviceUrl)),
    WebAssembly.compileStreaming(fetch(hardwareUrl)),
  ]);
  return { device, hardware };
}

try {
  const modules = await loadModules();
  show(
    <Frame>
      <App modules={modules} />
    </Frame>,
  );
} catch (error) {
  console.error(error);
  show(
    <Frame>
      <div className="title">
        <h1>The demo could not start</h1>
        <p>
          Your browser could not load the simulation. Reload the page, or try a newer browser.
        </p>
      </div>
    </Frame>,
  );
}
