import { Frame, Title } from "@vmigerjo/ui-kit";
import "@vmigerjo/ui-kit/style.css";
import "@vmigerjo/ui-kit/demo.css";
import { type ComponentChildren, render } from "preact";
import { useEffect, useState } from "preact/hooks";
import "../src/views/demo.css";
import { Checked, download } from "../src/views/Checked.tsx";
import type { CheckResult, TripData } from "../src/views/trip-data.ts";
import { TripView } from "../src/views/TripView.tsx";

const REFRESH_MS = 5000;

interface ListedTrip {
  id: string;
  number: number;
  device: string;
}

async function ask(path: string, options?: RequestInit): Promise<Response> {
  const response = await fetch(path, options);
  if (!response.ok) {
    const { detail } = (await response.json()) as { detail: string };
    throw new Error(detail);
  }
  return response;
}

const reason = (error: unknown): string =>
  error instanceof Error ? error.message : String(error);

/** Asks again every few seconds. Keeps the last answer if the gateway stops answering. */
function useRefreshed<T>(
  path: string | undefined,
  read: (response: Response) => Promise<T>,
): { value: T | undefined; problem: string; asked: boolean } {
  const [state, setState] = useState<{ path?: string; value?: T; problem: string }>({
    problem: "",
  });
  useEffect(() => {
    if (!path) return;
    let stopped = false;
    const refresh = async (): Promise<void> => {
      try {
        const value = await read(await ask(path));
        if (!stopped) setState({ path, value, problem: "" });
      } catch (error) {
        const problem = reason(error);
        if (!stopped) setState((before) => ({ ...before, problem }));
      }
    };
    void refresh();
    const timer = setInterval(() => void refresh(), REFRESH_MS);
    return () => {
      stopped = true;
      clearInterval(timer);
    };
  }, [path, read]);
  const asked = state.path === path;
  return { value: asked ? state.value : undefined, problem: state.problem, asked };
}

function CheckFile(): ComponentChildren {
  const [result, setResult] = useState<CheckResult>();
  const check = async (file: File | undefined): Promise<void> => {
    if (!file) return;
    const headers = { "content-type": "application/jose+json" };
    const response = await ask("/api/check", { method: "POST", body: file, headers });
    setResult((await response.json()) as CheckResult);
  };
  return (
    <section className="panel report" aria-labelledby="check-title">
      <h2 id="check-title">Check a report</h2>
      <label className="field">
        A report that this gateway signed
        <input
          type="file"
          accept=".json"
          onChange={(event) => void check(event.currentTarget.files?.[0])}
        />
      </label>
      {result && <Checked result={result} />}
    </section>
  );
}

function Problem({ text }: { text: string | undefined }): ComponentChildren {
  return (
    text && (
      <p className="panel" role="alert">
        <strong>PROBLEM:</strong> {text}
      </p>
    )
  );
}

function Choose(props: {
  trips: ListedTrip[];
  id: string | undefined;
  onChoose: (id: string) => void;
  children: ComponentChildren;
}): ComponentChildren {
  return (
    <section className="panel choose" aria-label="Trip">
      <label className="field">
        Trip
        <select
          value={props.id}
          onChange={(event) => props.onChoose(event.currentTarget.value)}
        >
          {props.trips.map(({ id, number, device }) => (
            <option key={id} value={id}>
              Trip {number} of device {device}
            </option>
          ))}
        </select>
      </label>
      {props.children}
    </section>
  );
}

const readTrips = async (response: Response): Promise<ListedTrip[]> =>
  (await response.json()) as ListedTrip[];
const readTrip = async (response: Response): Promise<TripData> =>
  (await response.json()) as TripData;

/** Makes a report of the trip and saves it as a file. */
function ReportButton(props: {
  trip: TripData | undefined;
  onProblem: (problem: string) => void;
}): ComponentChildren {
  const { trip, onProblem } = props;
  const make = async (): Promise<void> => {
    if (!trip) return;
    try {
      const response = await ask(`/api/trips/${trip.id}/report`, { method: "POST" });
      download(await response.text(), trip.number);
      onProblem("");
    } catch (error) {
      onProblem(reason(error));
    }
  };
  return (
    <button type="button" onClick={() => void make()} disabled={!trip}>
      Make a signed report
    </button>
  );
}

function Dashboard(): ComponentChildren {
  const { value: trips = [], problem, asked } = useRefreshed("/api/trips", readTrips);
  const [chosen, setChosen] = useState<string>();
  const id = chosen ?? trips[0]?.id;
  const trip = useRefreshed(id && `/api/trips/${id}`, readTrip);
  const [reportProblem, setReportProblem] = useState("");
  return (
    <>
      <Title title="Cold chain gateway">Trips that this computer received.</Title>
      <Problem text={[problem, trip.problem, reportProblem].find(Boolean)} />
      {asked && trips.length === 0 && <p className="panel">No trip has arrived yet.</p>}
      {trips.length > 0 && (
        <Choose trips={trips} id={id} onChoose={setChosen}>
          <ReportButton trip={trip.value} onProblem={setReportProblem} />
        </Choose>
      )}
      {trip.value && <TripView trip={trip.value} />}
      <CheckFile />
    </>
  );
}

render(
  <Frame name="Cold chain gateway" home="/" links={[]} footer={<span>Local use only.</span>}>
    <Dashboard />
  </Frame>,
  document.getElementById("app") ?? document.body,
);
