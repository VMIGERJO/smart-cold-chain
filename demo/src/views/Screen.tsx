import type { ComponentChildren } from "preact";
import { useEffect, useRef } from "preact/hooks";
import { SCREEN } from "../sim/types.ts";

/** The display of the logger, dot by dot as its own code draws it. Without power it is blank. */
export function Screen({
  dots,
  text,
}: {
  dots: Uint8Array | undefined;
  text: string;
}): ComponentChildren {
  const canvas = useRef<HTMLCanvasElement>(null);
  useEffect(() => {
    const context = canvas.current?.getContext("2d");
    if (!context) return;
    context.clearRect(0, 0, SCREEN.width, SCREEN.height);
    if (!dots) return;
    context.fillStyle = "#1c2421";
    for (let y = 0; y < SCREEN.height; y++) {
      for (let x = 0; x < SCREEN.width; x++) {
        const byte = dots[(y * SCREEN.width) / 8 + (x >> 3)] ?? 0;
        if (((byte >> (x & 7)) & 1) === 0) context.fillRect(x, y, 1, 1);
      }
    }
  }, [dots]);
  return (
    <canvas ref={canvas} className="device-screen" width={SCREEN.width} height={SCREEN.height}>
      Display of the logger: {text}
    </canvas>
  );
}
