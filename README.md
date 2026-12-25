# dpqossim2026 — modern rewrite of the 1998 simulator

C++23 rewrite of `process/dpqossim2.c` (see `../README-simulator.md`
for what the original does). Fixes the deficiencies found in the audit
of the original: mean-of-SDs reported as mean latency, forced
100-sample extracts with dead `Nmax`, uninitialised `NEventsHappened0`,
the `CALCULATE` local-assignment bug, dead
`decisiondelay`/`farcalldelay`/`errorsperbit`, sweep carry-over, a
single shared `rnd()` stream, capped exponentials, and `exit(24)` on
queue overflow.

## Build and run

```sh
cmake -S rewrite2026 -B rewrite2026/build -DCMAKE_BUILD_TYPE=Release
cmake --build rewrite2026/build -j
ctest --test-dir rewrite2026/build --output-on-failure

./rewrite2026/build/dpqossim2026 --mode length --seed 42 --out length.csv
./rewrite2026/build/dpqossim2026 --mode lambda --seed 42 --out lambda.csv
```

Options: `--mode length|lambda` (default `length`),
`--seed N` (default 42), `--out PATH` (default stdout),
`--max-events N` (default 10,000,000 per point).

Output CSV: `parameter,mean,half_width,samples,batches,stop_reason`
where `mean` is the mean of batch means of end-to-end latency
(`Chat1`/`Chat2` at CL4) and `half_width` is the Student-t half-width
of the batch means. `stop_reason` is `Converged`, `MaxBatches`, or
`MaxEvents`.

Sanitizers:

```sh
cmake -S rewrite2026 -B rewrite2026/build-asan -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-sanitize-recover=all" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build rewrite2026/build-asan -j
ctest --test-dir rewrite2026/build-asan --output-on-failure
```

## Using the library as an event engine

To use `sim2026` without the fixed CL/ORB/CS topology — custom
servers, custom service-time distributions, your own QoS estimators —
see [`docs/using-as-event-engine.md`](docs/using-as-event-engine.md)
and the compilable example
[`examples/custom_service_time.cpp`](examples/custom_service_time.cpp)
(M/M/1 vs M/E4/1 single-server queue).

## Design

- **Topology** (unchanged): `CL1 → ORB1 → CL2 → CS1 → CL3 → ORB2 → CL4`,
  with `Chat1`/`Chat2` generators into CL1 and nine `LocalLoad`
  generators (CL ×4, ORB ×2, CS ×2). Default parameters are the
  legacy ones from `process/dpqossim2.c:350–378`.
- **EventQueue**: `std::priority_queue` ordered by `(time, sequence)`,
  so equal-time events fire FIFO. No `FREE`/`ENGA` chains, no
  `chunk()`, no `exit()` on exhaustion.
- **Devices**: single-server FIFO, `std::unique_ptr<Request>` ownership
  (waiting deque + `busy_`), bounded queue that drops (and counts)
  arrivals instead of aborting. `CommLine` models retransmissions:
  geometric attempts with per-attempt success `(1 − BER)^length`.
  `Orb`/`CsServer` take `std::optional<double> delay_per_request` —
  `nullopt` means *use `decision_delay`* — plus a
  `farcall_probability` knob (default 0).
- **Statistics**: Welford `RunningStats`; `student_t_quantile`
  computed from the regularised incomplete beta function (no table,
  so the legacy df=17 `2.75` typo is gone). `BatchStats` contributes
  each batch's **mean** (not SD), skips `skip` samples between
  batches (default 100, not 10–20), and stops on relative half-width
  ≤ tolerance, `max_batches`, or `max_events` — all explicit.
- **RNG**: one `std::mt19937_64` stream per device and per generator,
  seeded `base_seed + 1000 × component_index`. Inter-arrival and
  length draws are uncapped exponentials.
- **Sweeps**: length mode varies RG1 mean length
  1, 201, …, 23901 bits; lambda mode varies RG1 rate
  1, 51, …, 951 /s. Each point builds a **fresh** `Simulation` seeded
  `base_seed + point_index`, so points are independent and runs are
  byte-for-byte reproducible for a given seed.

## Legacy → new mapping

| Legacy | New |
|---|---|
| `EVENT/event.h` (`eventarray`, `FREE`/`ENGA`) | `include/sim2026/event_queue.hpp` |
| `process/process.h` (`processT`) | `include/sim2026/device.hpp` |
| `process/dpqossim2.c` (`COMMLINE`, `ORB`, `CS`) | `include/sim2026/devices.hpp` |
| `reqgen/reqgen.h` | `include/sim2026/generator.hpp` |
| `proc/request.h` | `include/sim2026/types.hpp` (`Request`, `RequestFactory`) |
| `MATH/random.h` (`rnd()`) | `include/sim2026/rng.hpp` (`MtRng`) |
| `MATH/distr.h` (`cexpdistr`) | `std::exponential_distribution` via `Rng` |
| `MATH/Statistics.h` (`statsC`) | `include/sim2026/statistics.hpp` (`RunningStats`) |
| `MATH/Student.h` (table) | `student_t_quantile()` (computed) |
| `stat/stat.h` (`statT`, `CALCSTAT`) | `include/sim2026/batch_stats.hpp` (`BatchStats`) |
| `process/dpqossim2.c` `main()` sweep | `include/sim2026/scenario.hpp`, `src/main.cpp` |
| `process/N01…N20dpqossim2.c` | data: `run_lambda_sweep` / `run_length_sweep` |
| `process/dpqossim1.c` `STAT` draft | deleted (never instantiated) |

## Performance notes

Effective throughputs are lower than the nominal ones because
marshaling dominates: ORB `1/(1/20e6 + 2e-6) ≈ 4.6 Mbit/s`, CS
`1/(1/1e6 + 2e-6) ≈ 333 kbit/s`. `LocalLoad` requests are consumed by
the device they are injected into (legacy `onprocessed` deleted them
there), so downstream devices see chat plus only their own local
load. At legacy defaults the chain is lightly loaded: the length
sweep takes 1m28s (120 points, all `Converged`, mean latency
5.2 ms at mean length 1 bit rising to ~292 s at 23801 bits as the
CS saturates), the lambda sweep takes 0.6 s (20 points, all
`Converged`). Queue overflows drop and count arrivals
(`dropped()` per device) instead of aborting the sweep.
