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
  const sorted = [...durations].sort((a, b) => a - b);
  return {
    name,
    runs,
    medianMs: round(percentile(sorted, 0.5)),
    p95Ms: round(percentile(sorted, 0.95)),
    maxJsStallMs: round(Math.max(0, maxJsStallMs)),
  };
}

function round(value: number): number {
  return Math.round(value * 100) / 100;
}
