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
  forecast: "M470 180H593V296H470z",
  radio: "M470 40H774V96H718V334H596V176H470z",
  dashboard: "M728 110H992V352H728z",
  alarm: "M998 76H1136V202H998z",
  report: "M998 208H1146V358H998z",
};
