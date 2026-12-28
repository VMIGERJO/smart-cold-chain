type Theme = "light" | "dark";

const key = "theme";
const system = matchMedia("(prefers-color-scheme: dark)");

/** The visitor's own choice, or undefined to follow the system. */
const toChoice = (value: string | null | undefined): Theme | undefined =>
  value === "light" || value === "dark" ? value : undefined;

const current = (): Theme =>
  toChoice(document.documentElement.dataset["theme"]) ?? (system.matches ? "dark" : "light");

/** The stylesheet reads data-theme. Without it, the colours follow the system. */
function apply(choice: Theme | undefined): void {
  if (choice) document.documentElement.dataset["theme"] = choice;
  else delete document.documentElement.dataset["theme"];
}

function remember(choice: Theme): void {
  try {
    localStorage.setItem(key, choice);
  } catch {
    // Storage is blocked: the choice lasts for this page only.
  }
}

/** Runs the light and dark switch. public/theme.js has already applied a saved choice. */
export function themeSwitch(button: HTMLElement): void {
  const showState = (): void =>
    button.setAttribute("aria-checked", String(current() === "dark"));
  button.addEventListener("click", () => {
    const next = current() === "dark" ? "light" : "dark";
    apply(next);
    remember(next);
    showState();
  });
  system.addEventListener("change", showState);
  // Another tab changed it. The key is null when all storage was cleared.
  addEventListener("storage", (event) => {
    if (event.key !== key && event.key !== null) return;
    apply(toChoice(event.newValue));
    showState();
  });
  showState();
  button.hidden = false;
}
