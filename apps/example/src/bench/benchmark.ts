/** Timing helpers for the on-device comparison benchmarks. Not shipped. */

/** One measured operation: wall time per run plus how long the JS thread stalled. */
export interface BenchResult {
  readonly name: string;
  readonly runs: number;
  readonly medianMs: number;
  readonly p95Ms: number;
  /** Longest gap between JS timer ticks while the runs were in flight. */
  readonly maxJsStallMs: number;
}

const TICK_INTERVAL_MS = 4;

function percentile(sorted: readonly number[], fraction: number): number {
  const index = Math.min(sorted.length - 1, Math.floor(sorted.length * fraction));
  return sorted[index] ?? 0;
}

/** One library's way to do the measured operation. */
export interface Contender {
  readonly name: string;
  readonly operation: (run: number) => unknown | Promise<unknown>;
  readonly prepare?: (run: number) => unknown | Promise<unknown>;
}

/**
 * Measures the contenders in two halves, in the given order and then in reverse, so that
 * warm-up and a change in machine load do not favour the one that always runs last.
 */
export async function compare(runs: number, contenders: readonly Contender[]): Promise<BenchResult[]> {
  const half = Math.ceil(runs / 2);
  const samples = new Map<string, RunSamples>();
  for (const [offset, order] of [[0, contenders], [half, [...contenders].reverse()]] as const) {
    for (const { name, operation, prepare } of order) {
      const part = await sample(half, (run) => operation(offset + run), prepare && ((run) => prepare(offset + run)));
      const previous = samples.get(name);
      samples.set(name, {
        durations: [...(previous?.durations ?? []), ...part.durations],
        maxJsStallMs: Math.max(previous?.maxJsStallMs ?? 0, part.maxJsStallMs),
      });
    }
  }
  return contenders.map(({ name }) => summarize(name, samples.get(name)!));
}

interface RunSamples {
  readonly durations: readonly number[];
  readonly maxJsStallMs: number;
}

/**
 * Runs `operation` `runs` times in sequence, timing each run and the JS-thread stall.
 * `prepare` runs before each run and is not timed, such as clearing a cache.
 */
export async function bench(
  name: string,
  runs: number,
  operation: (run: number) => unknown | Promise<unknown>,
  prepare?: (run: number) => unknown | Promise<unknown>,
): Promise<BenchResult> {
  return summarize(name, await sample(runs, operation, prepare));
}

async function sample(
  runs: number,
  operation: (run: number) => unknown | Promise<unknown>,
  prepare?: (run: number) => unknown | Promise<unknown>,
): Promise<RunSamples> {
  let lastTick = performance.now();
  let maxJsStallMs = 0;
  const ticker = setInterval(() => {
    const now = performance.now();
    maxJsStallMs = Math.max(maxJsStallMs, now - lastTick - TICK_INTERVAL_MS);
    lastTick = now;
  }, TICK_INTERVAL_MS);

  const durations: number[] = [];
  try {
    for (let run = 0; run < runs; run++) {
      await prepare?.(run);
      const start = performance.now();
      await operation(run);
      durations.push(performance.now() - start);
      // Let the ticker observe the gap a synchronous call left behind.
      await new Promise((resolve) => setTimeout(resolve, 0));
    }
  } finally {
    clearInterval(ticker);
  }
  return { durations, maxJsStallMs };
}

function summarize(name: string, { durations, maxJsStallMs }: RunSamples): BenchResult {
  const sorted = [...durations].sort((a, b) => a - b);
  return {
    name,
    runs: sorted.length,
    medianMs: round(percentile(sorted, 0.5)),
    p95Ms: round(percentile(sorted, 0.95)),
    maxJsStallMs: round(Math.max(0, maxJsStallMs)),
  };
}

function round(value: number): number {
  return Math.round(value * 100) / 100;
}
