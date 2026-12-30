/** The parts of the drawing that open something, in the order that the data flows. */
export const partNames = {
  box: "Cool box",
  probe: "Temperature probe",
  logger: "Logger",
  forecast: "Early warning",
  radio: "Radio",
  dashboard: "Dashboard",
  alarm: "Alarm",
  report: "Signed report",
} as const;
export type Part = keyof typeof partNames;
export type View = Part | "overview";
export const order = Object.keys(partNames) as Part[];

export const viewOf = (hash: string): View =>
  order.find((part) => `#${part}` === hash) ?? "overview";

/** Where each part can be clicked in the wide drawing. */
export const areas: Record<Part, string> = {
  box: "M26 78H349V384H26z",
  probe: "M96 14H434V140H358V72H96z",
  logger: "M349 144H466V300H514V352H349z",
  forecast: "M484 176H632V296H484z",
  radio: "M470 40H846V96H782V334H650V166H470z",
  dashboard: "M792 110H1056V352H792z",
  alarm: "M1062 76H1200V202H1062z",
  report: "M1062 208H1210V358H1062z",
};

/** The same for the drawing on a phone. */
export const phoneAreas: Record<Part, string> = {
  box: "M3 32H157V146H3z",
  probe: "M3 3H241V54H165V28H3z",
  logger: "M173 56H252V146H173z",
  forecast: "M274 26H387V134H274z",
  radio: "M3 154H326V175H88V261H3z",
  dashboard: "M93 178H206V261H93z",
  alarm: "M208 178H280V261H208z",
  report: "M282 178H387V261H282z",
};
