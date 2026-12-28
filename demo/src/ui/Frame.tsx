// The shared frame of the site, copied from the personal-website repository. Nothing here knows
// about the cold chain, so a shared package can replace this folder.
import type { ComponentChildren } from "preact";
import { useEffect, useRef } from "preact/hooks";
import { themeSwitch } from "./theme.ts";

const site = "https://jordivanmigerode.be";

function ThemeSwitch(): ComponentChildren {
  const button = useRef<HTMLButtonElement>(null);
  useEffect(() => {
    if (button.current) themeSwitch(button.current);
  }, []);
  return (
    <button
      ref={button}
      type="button"
      role="switch"
      aria-checked="false"
      aria-label="Dark mode"
      className="theme"
      hidden
    >
      <svg viewBox="0 0 24 24" aria-hidden="true">
        <path d="M12 7a5 5 0 1 0 0 10 5 5 0 0 0 0-10M12 1v3M12 20v3M1 12h3M20 12h3M4.2 4.2l2.1 2.1M17.7 17.7l2.1 2.1M4.2 19.8l2.1-2.1M17.7 6.3l2.1-2.1" />
      </svg>
      <svg viewBox="0 0 24 24" aria-hidden="true">
        <path d="M21 13A9 9 0 1 1 11 3a7 7 0 0 0 10 10z" />
      </svg>
    </button>
  );
}

export function Frame({ children }: { children: ComponentChildren }): ComponentChildren {
  return (
    <>
      <a className="skip" href="#main">
        Skip to content
      </a>
      <header className="top">
        <a className="name" href={`${site}/`}>
          Jordi Van Migerode
        </a>
        <nav aria-label="Site">
          <a href={`${site}/portfolio/`}>Portfolio</a>
        </nav>
        <ThemeSwitch />
      </header>
      <main id="main">{children}</main>
      <footer>
        <span>A demonstration with invented data.</span>
        <span>No cookies and no tracking.</span>
      </footer>
    </>
  );
}
