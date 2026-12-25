# Rewrite 2026 — Modern C++ Discrete-Event Simulator Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Rewrite the 1998 `dpqossim2` discrete-event QoS simulator in modern C++23 under `rewrite2026/`, fixing every deficiency found in the audit (mean-of-SDs misreported as mean latency, forced 100-sample extracts, uninitialised `NEventsHappened0`, `CALCULATE` local-assignment bug, dead `decisiondelay`/`farcalldelay`/`errorsperbit` parameters, sweep carry-over, single shared RNG stream, capped exponentials, `exit(24)` on queue overflow), as one header/source library, one executable, and a Catch2 test suite.

**Architecture:** One library `sim2026` (`include/sim2026/*.hpp`, `src/*.cpp`) built by CMake, plus `src/main.cpp` (CLI sweep runner writing CSV) and `tests/` (Catch2). A `Simulation` assembles the legacy CL1→ORB1→CL2→CS1→CL3→ORB2→CL4 topology from a `ScenarioConfig` and runs an `EventQueue` until a `BatchStats` estimator on the last device converges or a cap is hit; `run_length_sweep`/`run_lambda_sweep` build a *fresh* `Simulation` per point. All shared state (event queue, devices, generators, RNG streams, statistics) is owned by RAII values / `std::unique_ptr`; there is no global mutable state except the `RequestFactory` counter owned by a `Simulation`.

**Tech Stack:** C++23, CMake 3.31+, Catch2 3.10 (via `pkg-config`), GCC 15.3.1, `std::mt19937_64`, `std::priority_queue`, `std::deque<std::unique_ptr<Request>>`, `std::optional`, `std::function`.

**Spec:** `rewrite2026/PLAN.md` § Design Decisions (this file), grounded in `README-simulator.md` and the audit of `process/dpqossim2.c`, `stat/stat.h`, `MATH/Statistics.h`, `MATH/Student.h`, `MATH/distr.h`, `MATH/random.h`, `EVENT/event.h`, `process/process.h`, `reqgen/reqgen.h`.

## Global Constraints

- Language: C++23 (`-std=c++23`), `-Wall -Wextra -Wpedantic -Werror`, no `using namespace std` in headers, no C-style casts, no raw `new`/`delete` (use `std::make_unique`), `const`-correct, exceptions only for invalid configuration (validate in constructors; never `exit()` inside the library).
- Build: `cmake -S rewrite2026 -B rewrite2026/build -DCMAKE_BUILD_TYPE=Release && cmake --build rewrite2026/build -j && ctest --test-dir rewrite2026/build --output-on-failure`. Sanitizers: same with `-B rewrite2026/build-asan -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-sanitize-recover=all" -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"`.
- Scope: only create files under `rewrite2026/`; do not modify the 1998 tree. The root has no `.git` — Task 1 runs `git init` inside `rewrite2026/`; every task ends with a commit inside that repo.
- Preserve legacy defaults (from `process/dpqossim2.c:350–378`): CLs 20000 m, `1e8` m/s, `100e6` bit/s, protocol delay `440e-6`, BER `1e-8`, `delaypererror` `0`; ORB throughput `20e6`, marshal `2e-6`/bit, decision `1e-4`, farcall `1e-3`; CS throughput `1e6`, marshal `2e-6`/bit, decision `1e-4`, farcall `1e-3`; RG1 rate `125`/`s`, mean length `200` bits; RG2 rate `15`/`s`, mean length `400`; LOCALLOAD CL `400`/`s` mean `16000` bits, ORB `100`/`s` mean `800`, CS1 `80`/`s` mean `400` and `160`/`s` mean `24`.
- Determinism: given the same `base_seed`, two runs of the same sweep produce byte-identical CSV. Every sweep point derives its seeds as `base_seed + point_index` (documented, not randomised).
- `Time` is `double` seconds throughout; request length is `double` bits (exponential draws are continuous). No threading, no GUI, no new dependencies.

## Design Decisions

- **Statistics fixes (the headline).** `BatchStats` collects batches of exactly `batch_size` (default 100) *after* skipping `skip` samples (default = `batch_size`, replacing the legacy 10–20), and each batch contributes its **mean** to the batch-means estimator — never its SD. Convergence: relative half-width of the batch means `<= relative_tolerance` (default 0.05) **and** at least `min_batches` (default 5) batches, else `MaxBatches` (default 10000) / `MaxEvents` (default 500000, initialised in `reset()`, fixing the uninitialised `NEventsHappened0`). `RunningStats` uses Welford's algorithm; `student_t_quantile` is computed from the regularised incomplete beta function (continued fraction), replacing the table — fixing the df=17 `2.75` typo by construction.
- **Service-time model.** `CommLine::service_time` draws a geometric number of transmissions with per-transmission success `(1 - BER)^length`, each costing propagation + `length/throughput` + protocol delay, plus `(attempts − 1) × delay_per_error`. `Orb`/`CsServer` take `std::optional<double> delay_per_request` — `std::nullopt` means *use `decision_delay`* (fixing the local-assignment bug) — plus `length/throughput + length × marshal_delay`, plus `farcall_delay` with probability `farcall_probability` (default `0.0`, a knob the original never had). Effective throughputs (ORB ≈ 4.6 Mbit/s, CS ≈ 333 kbit/s) are documented in `rewrite2026/README.md`, not hidden.
- **Generators.** `RequestGenerator` draws inter-arrivals and lengths from *uncapped* `std::exponential_distribution` (the legacy `cexpdistr` cap of 10× the mean, with its `e⁻¹⁰` atom, is dropped). `set_rate`/`set_mean_length` affect the *next* draw only.
- **Queues.** `Device` holds `std::deque<std::unique_ptr<Request>>` with `max_queue` (default 10000). When full, the arriving request is dropped, `dropped()` increments, and simulation continues (no `exit(24)`); this makes every sweep point finish.
- **Sweeps.** Length mode: `for (double v = 1.0; v <= 24000.0; v += 200.0)` (last point 23901), varying RG1 mean length only. Lambda mode: `for (double v = 1.0; v <= 1000.0; v += 50.0)` (last point 951), varying RG1 rate only. Each point gets a fresh `Simulation` (no queue/RNG/statistics carry-over). Output CSV header: `parameter,mean,half_width,samples,batches,stop_reason`.
- **RNG.** `Rng` is an interface (`uniform`, `exponential(mean)`, `geometric(success_prob)`); `MtRng` implements it over `std::mt19937_64`. One `MtRng` per generator/device, seeded from `base_seed` + a fixed per-component offset — replacing the single shared `rnd()` stream.

## Review Focus

- Zero/negative `throughput`, `signal_speed`, rate, or mean length (division by zero / infinite service time) — `ScenarioConfig` and device constructors must throw `std::invalid_argument`.
- Queue full at high load (the legacy `exit(24)` case) — request is dropped, counted, and the sweep still completes with a result row.
- Zero-length request / zero inter-arrival draw (`uniform() == 0` is possible) — fixed delays keep service time > 0; equal-time events must fire in FIFO order via the sequence tie-break.
- A sweep point that hits `max_events` before converging — result row is flagged `MaxEvents`, never reported as converged.
- Fewer than two samples / fewer than `min_batches` batches — `half_width` must not be `NaN`/`inf` in the snapshot; `RunningStats::half_width()` returns `quiet_NaN()` for `n < 2` and `BatchStats` never reports `Converged` before `min_batches`.

---

### Task 1: Project skeleton, types, and build

**Files:**
- Create: `rewrite2026/CMakeLists.txt`, `rewrite2026/tests/CMakeLists.txt`, `rewrite2026/.gitignore`, `rewrite2026/include/sim2026/types.hpp`, `rewrite2026/src/types.cpp` (empty translation unit keeping the library non-header-only), `rewrite2026/tests/test_smoke.cpp`
- Create: `rewrite2026/src/main.cpp` (stub printing `dpqossim2026` and returning 0; replaced in Task 10)

**Interfaces:**
- Produces: `namespace sim2026 { using Time = double; enum class RequestType { Chat1, Chat2, LocalLoad }; struct Request { std::uint64_t id = 0; RequestType type = RequestType::Chat1; double length_bits = 0.0; Time t_created = 0.0; Time t_accepted = 0.0; Time t_service_start = 0.0; Time t_processed = 0.0; }; class RequestFactory { public: std::unique_ptr<Request> make(RequestType type, double length_bits, Time now); std::uint64_t next_id() const; private: std::uint64_t next_id_ = 1; }; }` — `make` sets `id = next_id_++`, `t_created = now`, other times `0.0`.

- [ ] **Step 1: Write the failing test** — `tests/test_smoke.cpp`: `TEST_CASE("RequestFactory assigns increasing ids and stamps t_created")` asserting two `make()` calls give ids 1 and 2 and `t_created` equals the passed `now`.
- [ ] **Step 2: Run test to verify it fails** — Run: `cmake -S rewrite2026 -B rewrite2026/build -DCMAKE_BUILD_TYPE=Release && cmake --build rewrite2026/build -j && ctest --test-dir rewrite2026/build --output-on-failure` — Expected: FAIL (target/source missing).
- [ ] **Step 3: Implement** — `CMakeLists.txt`: `cmake_minimum_required(VERSION 3.31)`, project `dpqossim2026`, `cxx_std_23`, `add_library(sim2026 src/types.cpp)` with `target_include_directories(sim2026 PUBLIC include)` and `target_compile_options(sim2026 PRIVATE -Wall -Wextra -Wpedantic -Werror)`, `add_executable(dpqossim2026 src/main.cpp)` linked to `sim2026`; `tests/CMakeLists.txt` finds Catch2 3 via `find_package(Catch2 3 REQUIRED)` (fallback `pkg_check_modules`), builds `tests` from all `tests/test_*.cpp`, links `sim2026 Catch2::Catch2WithMain`, registers with `catch_discover_tests`. Write `types.hpp`/`types.cpp` exactly per Interfaces. `.gitignore`: `build*/`.
- [ ] **Step 4: Run test to verify it passes** — Same command as Step 2. Expected: `100% tests passed`.
- [ ] **Step 5: Commit** — `git init rewrite2026` (first run only), then `git -C rewrite2026 add -A && git -C rewrite2026 commit -m "feat: skeleton, types, RequestFactory, CMake+Catch2"`.

### Task 2: RNG — seeded, independent streams

**Files:**
- Create: `rewrite2026/include/sim2026/rng.hpp`, `rewrite2026/src/rng.cpp`, `rewrite2026/tests/test_rng.cpp`

**Interfaces:**
- Consumes: nothing.
- Produces: `class Rng { public: virtual ~Rng() = default; virtual double uniform() = 0; /* [0,1) */ virtual double exponential(double mean) = 0; virtual std::uint64_t geometric(double success_probability) = 0; /* number of trials, >= 1 */ }; class MtRng final : public Rng { public: explicit MtRng(std::uint64_t seed); double uniform() override; double exponential(double mean) override; std::uint64_t geometric(double success_probability) override; private: std::mt19937_64 engine_; };`

- [ ] **Step 1: Write the failing test** — `test_rng.cpp`: (a) two `MtRng(42)` produce identical first 100 `uniform()` values; (b) `MtRng(42)` vs `MtRng(43)` differ in first draw; (c) 200 000 `exponential(0.5)` draws have mean within 1% of 0.5; (d) `geometric(0.5)` mean within 2% of 2.0 and all values >= 1; (e) `exponential(0.0)` throws `std::invalid_argument`, `geometric(0.0)` and `geometric(1.5)` throw.
- [ ] **Step 2: Run test to verify it fails** — `cmake --build rewrite2026/build -j && ctest --test-dir rewrite2026/build -R rng --output-on-failure` — Expected: FAIL, missing `rng.hpp`.
- [ ] **Step 3: Implement** — `uniform()` via `std::uniform_real_distribution<double>(0.0, 1.0)`; `exponential(mean)` via `std::exponential_distribution<double>(1.0 / mean)` (validate `mean > 0`, finite); `geometric(p)` via `std::geometric_distribution<std::uint64_t>(p)` (validate `0.0 < p <= 1.0`; note `std::geometric_distribution` counts failures — return `draw + 1`).
- [ ] **Step 4: Run test to verify it passes** — Same as Step 2. Expected: PASS.
- [ ] **Step 5: Commit** — `git -C rewrite2026 add -A && git -C rewrite2026 commit -m "feat: MtRng with independent seeded streams"`.

### Task 3: Statistics — Welford and computed Student-t quantile

**Files:**
- Create: `rewrite2026/include/sim2026/statistics.hpp`, `rewrite2026/src/statistics.cpp`, `rewrite2026/tests/test_statistics.cpp`

**Interfaces:**
- Produces: `double student_t_quantile(double confidence, std::int64_t df); /* two-sided central probability; confidence in (0,1), df >= 1 */ struct StatsSnapshot { std::size_t n = 0; double mean = 0.0; double sample_stddev = 0.0; double half_width = 0.0; }; class RunningStats { public: void add(double value); std::size_t count() const; double mean() const; double sample_variance() const; /* 0.0 when n < 2 */ double sample_stddev() const; double half_width(double confidence = 0.95) const; /* quiet_NaN when n < 2 */ StatsSnapshot snapshot(double confidence = 0.95) const; private: std::size_t n_ = 0; double mean_ = 0.0; double m2_ = 0.0; };`

- [ ] **Step 1: Write the failing test** — (a) `student_t_quantile(0.95, 1) ≈ 12.706` (±0.01), `(0.98, 17) ≈ 2.57` (±0.01, pins the legacy `2.75` typo fix), `(0.95, 10000) ≈ 1.960` (±0.005); (b) Welford on `{1,2,3,4}`: mean 2.5, sample variance 5/3, stddev `sqrt(5/3)`; (c) `half_width()` for n=1 is `quiet_NaN()`, for n=0 `count()==0`; (d) `student_t_quantile(0.95, 0)` and `(1.5, 10)` throw `std::invalid_argument`.
- [ ] **Step 2: Run test to verify it fails** — Build + `ctest -R statistics` — Expected: FAIL, missing header.
- [ ] **Step 3: Implement** — `student_t_quantile`: invert the t CDF via the regularised incomplete beta function `I_x(a, b)` with Lentz continued fraction (`betacf`, Numerical Recipes formulation), solve `p = (1 + confidence) / 2` by bisection on `t ∈ [0, 1000]` to `1e-12`. `RunningStats::add`: standard Welford update (`delta`, `mean_ += delta / n_`, `m2_ += delta * (value - mean_)`). `half_width = student_t_quantile(confidence, n_ - 1) * sqrt(sample_variance() / n_)`.
- [ ] **Step 4: Run test to verify it passes** — Same as Step 2. Expected: PASS.
- [ ] **Step 5: Commit** — `git -C rewrite2026 add -A && git -C rewrite2026 commit -m "feat: Welford RunningStats and computed Student-t quantile"`.

### Task 4: BatchStats — batch means, not batch SDs

**Files:**
- Create: `rewrite2026/include/sim2026/batch_stats.hpp`, `rewrite2026/src/batch_stats.cpp`, `rewrite2026/tests/test_batch_stats.cpp`

**Interfaces:**
- Consumes: `RunningStats`, `StatsSnapshot` (Task 3).
- Produces: `struct BatchConfig { std::size_t batch_size = 100; std::size_t skip = 100; std::size_t min_batches = 5; std::size_t max_batches = 10000; double relative_tolerance = 0.05; std::size_t max_events = 500000; }; enum class StopReason { Running, Converged, MaxBatches, MaxEvents }; class BatchStats { public: explicit BatchStats(BatchConfig config); void reset(); void add(double latency, std::size_t events_happened); StopReason stop_reason() const; StatsSnapshot snapshot() const; std::size_t batches() const; std::size_t samples() const; private: BatchConfig config_; RunningStats batch_means_; RunningStats current_batch_; std::size_t skipped_ = 0; std::size_t batches_ = 0; std::size_t events_at_reset_ = 0; StopReason reason_ = StopReason::Running; };`

- [ ] **Step 1: Write the failing test** — Feed a deterministic alternating sequence `{1.0, 3.0}` repeatedly: (a) with `skip=2`, `batch_size=2`, first two samples are skipped, then each batch of 2 contributes mean `2.0` to `batch_means_` (assert `snapshot().mean == 2.0` after 2 batches); (b) constant input `2.0` converges (`Converged`) once `batches >= min_batches` and half-width 0 <= tolerance; (c) `max_batches=3` yields `MaxBatches`; (d) `add(latency, events_happened)` with `events_happened - events_at_reset_ > max_events` yields `MaxEvents`; (e) `reset()` clears batches and records the new `events_happened` baseline; (f) `batch_size < 2` or `relative_tolerance` outside `(0, 1)` throws.
- [ ] **Step 2: Run test to verify it fails** — Build + `ctest -R batch` — Expected: FAIL, missing header.
- [ ] **Step 3: Implement** — State machine: `Skipping` (count down `skip` samples, `events_at_reset_` recorded in `reset()`), then accumulate `current_batch_` until `count() == batch_size`, push `current_batch_.mean()` into `batch_means_`, clear, re-enter `Skipping`, then check convergence (`batches_ >= min_batches && batch_means_.half_width() / batch_means_.mean() <= relative_tolerance`, guarding `mean == 0` → not converged). `snapshot()` reports `batch_means_` statistics (mean of batch means, `n = batches()`), plus `samples()` = total latencies seen.
- [ ] **Step 4: Run test to verify it passes** — Same as Step 2. Expected: PASS.
- [ ] **Step 5: Commit** — `git -C rewrite2026 add -A && git -C rewrite2026 commit -m "feat: BatchStats estimator (batch means, explicit stop reasons)"`.

### Task 5: EventQueue — heap, FIFO tie-break, max-events guard

**Files:**
- Create: `rewrite2026/include/sim2026/event_queue.hpp`, `rewrite2026/src/event_queue.cpp`, `rewrite2026/tests/test_event_queue.cpp`

**Interfaces:**
- Produces: `class EventQueue { public: Time now() const; void schedule(Time when, std::function<void()> action); /* throws if when < now() */ bool step(); /* pop earliest, set now(), run action; false if empty */ void run_until(const std::function<bool()> &should_stop, std::size_t max_events); std::size_t event_count() const; bool empty() const; private: struct Event { Time time; std::uint64_t sequence; std::function<void()> action; }; std::priority_queue<Event, std::vector<Event>, /* later time or larger sequence first */> pending_; Time now_ = 0.0; std::uint64_t next_sequence_ = 0; std::size_t event_count_ = 0; };` — Comparator orders by `(time, sequence)` ascending so equal times fire FIFO.

- [ ] **Step 1: Write the failing test** — (a) schedule at times 2.0, 1.0, 1.0 in that order, `step()` fires them in order 1.0(first), 1.0(second), 2.0 and `now()` tracks; (b) `schedule(now() - 0.1, …)` throws; (c) an action that schedules a new event at `now() + 0.5` runs before a previously scheduled event at `now() + 1.0`; (d) `run_until` stops when the predicate returns true and when `max_events` is reached, `event_count()` counts every fired event.
- [ ] **Step 2: Run test to verify it fails** — Build + `ctest -R event_queue` — Expected: FAIL, missing header.
- [ ] **Step 3: Implement** — `priority_queue` with a comparator struct; `step()` pops, sets `now_ = event.time`, increments `event_count_`, runs `action()` (actions may `schedule()`; the loop in `run_until` re-checks the heap each iteration). `schedule` validates `when >= now_` and `std::isfinite(when)`.
- [ ] **Step 4: Run test to verify it passes** — Same as Step 2. Expected: PASS.
- [ ] **Step 5: Commit** — `git -C rewrite2026 add -A && git -C rewrite2026 commit -m "feat: EventQueue with sequence FIFO tie-break"`.

### Task 6: Device base — ownership, queue, busy/idle, forwarding

**Files:**
- Create: `rewrite2026/include/sim2026/device.hpp`, `rewrite2026/src/device.cpp`, `rewrite2026/tests/test_device.cpp`
- Modify: `rewrite2026/tests/test_device.cpp` only (tests use a `TestDevice` subclass defined in the test file)

**Interfaces:**
- Consumes: `EventQueue` (Task 5), `Rng` (Task 2), `Request`/`RequestFactory` (Task 1).
- Produces: `class Device { public: Device(std::string name, EventQueue &queue, Rng &rng, std::size_t max_queue = 10000); virtual ~Device() = default; void set_next(Device *next); void set_observer(std::function<void(const Request &)> observer); void accept(std::unique_ptr<Request> request); std::size_t dropped() const; std::size_t completed() const; Time busy_time() const; bool busy() const; protected: virtual double service_time(const Request &request, Rng &rng) const = 0; EventQueue &queue_; Rng &rng_; std::string name_; std::size_t max_queue_; std::deque<std::unique_ptr<Request>> queue_; std::unique_ptr<Request> busy_; Device *next_ = nullptr; std::function<void(const Request &)> observer_; std::size_t dropped_ = 0; std::size_t completed_ = 0; Time busy_time_ = 0.0; };` — `accept` stamps `t_accepted`, drops (and counts) when `queue_.size() >= max_queue_`, otherwise enqueues and starts service if idle. Starting service pops the front into `busy_`, stamps `t_service_start`, computes `service_time`, and schedules a completion on `queue_`. On completion: stamp `t_processed`, accumulate `busy_time_`, `completed_++`, invoke `observer_` (if set) with the request, then forward to `next_->accept(std::move(request))` or discard; then start the next queued request if any.

- [ ] **Step 1: Write the failing test** — `TestDevice` with `service_time = 1.0` constant: (a) accepting one request makes `busy()` true, then after `EventQueue::step()` the observer saw `t_processed − t_created == 1.0` and `busy()` false; (b) with `max_queue = 1`, accepting two requests while busy drops the second (`dropped() == 1`); (c) two devices chained: the second's observer fires only after the first completes; (d) `completed()` and `busy_time()` accumulate over two sequential requests.
- [ ] **Step 2: Run test to verify it fails** — Build + `ctest -R device` — Expected: FAIL, missing header.
- [ ] **Step 3: Implement** — As per Interfaces; completion lambda captures `this` and moves `busy_` into a local `std::unique_ptr<Request>` before any re-entrant `accept`. Validate `max_queue >= 1` in the constructor. No `exit()` anywhere; all state changes go through `accept`/completion.
- [ ] **Step 4: Run test to verify it passes** — Same as Step 2. Expected: PASS.
- [ ] **Step 5: Commit** — `git -C rewrite2026 add -A && git -C rewrite2026 commit -m "feat: Device base with unique_ptr ownership and bounded queue"`.

### Task 7: Concrete devices — CommLine, Orb, CsServer

**Files:**
- Create: `rewrite2026/include/sim2026/devices.hpp`, `rewrite2026/src/devices.cpp`, `rewrite2026/tests/test_devices.cpp`

**Interfaces:**
- Consumes: `Device` (Task 6), `Rng` (Task 2).
- Produces: `class CommLine final : public Device { public: CommLine(std::string name, EventQueue &, Rng &, double length_m, double signal_speed, double throughput, double protocol_delay, double bit_error_rate, double delay_per_error, std::size_t max_queue = 10000); double service_time(const Request &, Rng &) const override; }; class Orb final : public Device { public: Orb(std::string name, EventQueue &, Rng &, std::optional<double> delay_per_request, double throughput, double marshal_delay_per_bit, double decision_delay, double farcall_delay, double farcall_probability = 0.0, std::size_t max_queue = 10000); double service_time(const Request &, Rng &) const override; }; class CsServer final : public Device { public: CsServer( /* same signature as Orb */ ); double service_time(const Request &, Rng &) const override; };` — Constructors validate `length_m >= 0`, `signal_speed > 0`, `throughput > 0`, delays `>= 0`, `0.0 <= bit_error_rate < 1.0`, `0.0 <= farcall_probability <= 1.0` (`std::invalid_argument` otherwise). `Orb`/`CsServer` share a private helper `orb_like_service_time(...)` taking the resolved fixed delay (`delay_per_request.value_or(decision_delay)`).

- [ ] **Step 1: Write the failing test** — (a) `CommLine` with `BER = 0`: `service_time` equals `length/signal_speed + length_bits/throughput + protocol_delay` exactly for a fixed request (stub-free: `MtRng` is irrelevant when BER is 0); (b) `CommLine` with `BER = 0.5`, length 10 bits, `delay_per_error = 0.1`: service time is a multiple of the per-attempt cost plus `(attempts−1) × 0.1` (assert `>=` one attempt and `<=` 8 attempts with a seeded `MtRng`, and that it exceeds the BER=0 cost); (c) `Orb` with `delay_per_request = std::nullopt`: service time includes `decision_delay` (assert `>= decision_delay + length/throughput + length×marshal` and `==` that when `farcall_probability == 0`); (d) `Orb` with `farcall_probability = 1.0`: includes `farcall_delay`; (e) `CsServer` with explicit `delay_per_request = 0.25`: uses `0.25`, not `decision_delay`; (f) invalid `throughput = 0` and `BER = 1.0` throw.
- [ ] **Step 2: Run test to verify it fails** — Build + `ctest -R devices` — Expected: FAIL, missing header.
- [ ] **Step 3: Implement** — `CommLine`: `success = std::pow(1.0 - bit_error_rate, length_bits)` (guard `length_bits == 0` → success `1.0`); `attempts = rng.geometric(success)`; return `attempts × (length_m/signal_speed + length_bits/throughput + protocol_delay) + (attempts − 1) × delay_per_error`. Helper for `Orb`/`CsServer`: `fixed + length/throughput + length × marshal_delay_per_bit + (rng.uniform() < farcall_probability ? farcall_delay : 0.0)`.
- [ ] **Step 4: Run test to verify it passes** — Same as Step 2. Expected: PASS.
- [ ] **Step 5: Commit** — `git -C rewrite2026 add -A && git -C rewrite2026 commit -m "feat: CommLine, Orb, CsServer with retransmission and decision-delay fixes"`.

### Task 8: RequestGenerator — uncapped Poisson arrivals

**Files:**
- Create: `rewrite2026/include/sim2026/generator.hpp`, `rewrite2026/src/generator.cpp`, `rewrite2026/tests/test_generator.cpp`

**Interfaces:**
- Consumes: `EventQueue` (Task 5), `Rng` (Task 2), `Device` (Task 6), `RequestFactory` (Task 1).
- Produces: `class RequestGenerator { public: RequestGenerator(EventQueue &queue, Rng &rng, RequestFactory &factory, Device &next, RequestType type, double rate_per_second, double mean_length_bits); void start(); void set_rate(double rate_per_second); void set_mean_length(double mean_length_bits); double rate() const; double mean_length() const; private: void schedule_next(); void on_arrival(); EventQueue &queue_; Rng &rng_; RequestFactory &factory_; Device &next_; RequestType type_; double rate_; double mean_length_; };` — `start()` schedules the first arrival at `queue.now() + rng.exponential(1.0 / rate_)`. `on_arrival()` creates a request via `factory_.make(type_, rng.exponential(mean_length_), queue.now())`, calls `next_.accept(...)`, then `schedule_next()`. Setters validate `> 0` and affect only subsequent draws.

- [ ] **Step 1: Write the failing test** — (a) with a `TestDevice` observer counting arrivals, seeded `MtRng`, `start()` then `run_until` with `max_events = 100`: exactly 100 arrivals, all lengths `> 0`, ids strictly increasing; (b) `set_mean_length(1000)` then run 100 more arrivals: sample mean length within 15% of 1000 (seeded, deterministic); (c) `set_rate(0)` throws; (d) two generators with different seeds produce different first arrival times.
- [ ] **Step 2: Run test to verify it fails** — Build + `ctest -R generator` — Expected: FAIL, missing header.
- [ ] **Step 3: Implement** — As per Interfaces; `schedule_next()` uses `rng.exponential(1.0 / rate_)` and `on_arrival` re-schedules after accepting (so a full queue never blocks the generator).
- [ ] **Step 4: Run test to verify it passes** — Same as Step 2. Expected: PASS.
- [ ] **Step 5: Commit** — `git -C rewrite2026 add -A && git -C rewrite2026 commit -m "feat: RequestGenerator with uncapped exponential draws"`.

### Task 9: Simulation assembly and run

**Files:**
- Create: `rewrite2026/include/sim2026/simulation.hpp`, `rewrite2026/src/simulation.cpp`, `rewrite2026/tests/test_simulation.cpp`

**Interfaces:**
- Consumes: all of Tasks 2–8.
- Produces: `struct DeviceParams { double commline_length_m = 20000.0; double signal_speed = 1e8; double commline_throughput = 100e6; double protocol_delay = 440e-6; double bit_error_rate = 1e-8; double delay_per_error = 0.0; double orb_throughput = 20e6; double cs_throughput = 1e6; double marshal_delay_per_bit = 2e-6; double decision_delay = 1e-4; double farcall_delay = 1e-3; }; struct GeneratorParams { double rate = 0.0; double mean_length_bits = 0.0; }; struct ScenarioConfig { DeviceParams devices; GeneratorParams chat1; GeneratorParams chat2; GeneratorParams local_cl; GeneratorParams local_orb; GeneratorParams local_cs1; GeneratorParams local_cs2; BatchConfig batches; std::uint64_t base_seed = 42; std::size_t max_events_per_point = 10'000'000; }; class Simulation { public: Simulation(const ScenarioConfig &config, double chat1_rate, double chat1_mean_length_bits); void run(); const BatchStats &chat_stats() const; const EventQueue &event_queue() const; std::size_t dropped_total() const; private: /* owns EventQueue, RequestFactory, MtRng streams, devices, generators; wires CL1→ORB1→CL2→CS1→CL3→ORB2→CL4; observer on CL4 only */ };` — The constructor builds devices with the legacy parameters (`Orb`/`CsServer` with `delay_per_request = std::nullopt`), wires `set_next`, registers the `BatchStats` observer on CL4 for `Chat1`/`Chat2` only, creates the nine generators, and calls `start()` on each. `run()` calls `queue.run_until([this] { return chat_stats().stop_reason() != StopReason::Running; }, max_events_per_point)`. `chat_stats()` returns the CL4 `BatchStats` reference.

- [ ] **Step 1: Write the failing test** — With a small config (rates scaled down ×10, `max_events_per_point = 200000`): (a) `run()` returns with `stop_reason() != Running`; (b) `chat_stats().snapshot().mean` is finite and in `[0.0005, 0.05]` seconds; (c) two `Simulation`s with the same config/seed produce identical `snapshot()`; (d) a `ScenarioConfig` with `chat1.rate = 0` throws.
- [ ] **Step 2: Run test to verify it fails** — Build + `ctest -R simulation` — Expected: FAIL, missing header.
- [ ] **Step 3: Implement** — As per Interfaces; seed each `MtRng` as `base_seed + 1000 * component_index` (documented order: CL1, ORB1, CL2, CS1, CL3, ORB2, CL4, then generators in declaration order). The CL4 observer feeds `BatchStats::add(request.t_processed - request.t_created, queue.event_count())` for `Chat1`/`Chat2` only.
- [ ] **Step 4: Run test to verify it passes** — Same as Step 2. Expected: PASS.
- [ ] **Step 5: Commit** — `git -C rewrite2026 add -A && git -C rewrite2026 commit -m "feat: Simulation assembling legacy topology per sweep point"`.

### Task 10: Sweep runner, CSV, and CLI

**Files:**
- Create: `rewrite2026/include/sim2026/scenario.hpp`, `rewrite2026/src/scenario.cpp`, `rewrite2026/tests/test_scenario.cpp`
- Modify: `rewrite2026/src/main.cpp` (replace stub)

**Interfaces:**
- Consumes: `Simulation` (Task 9).
- Produces: `struct SweepResult { double parameter = 0.0; double mean = 0.0; double half_width = 0.0; std::size_t samples = 0; std::size_t batches = 0; StopReason stop = StopReason::Running; }; std::vector<SweepResult> run_length_sweep(const ScenarioConfig &config, std::uint64_t base_seed); /* RG1 mean length: 1.0, +200.0, while <= 24000.0; rate = config.chat1.rate */ std::vector<SweepResult> run_lambda_sweep(const ScenarioConfig &config, std::uint64_t base_seed); /* RG1 rate: 1.0, +50.0, while <= 1000.0; mean length = config.chat1.mean_length_bits */ std::string to_csv(const std::vector<SweepResult> &results); /* header + one row per result, std::setprecision(10) */` — Each point constructs a fresh `Simulation(config, rate, mean_length)` and derives its seed as `base_seed + point_index`.

- [ ] **Step 1: Write the failing test** — Use a scaled-down config (all rates ×0.1, `max_events_per_point = 50000`): (a) `run_length_sweep` returns rows for parameters `1, 201, 401, …` and every row has a finite mean; (b) two runs with the same seed give identical `to_csv()` output; (c) `to_csv` first line is exactly `parameter,mean,half_width,samples,batches,stop_reason` and rows carry the `StopReason` name (`Converged`/`MaxBatches`/`MaxEvents`).
- [ ] **Step 2: Run test to verify it fails** — Build + `ctest -R scenario` — Expected: FAIL, missing header.
- [ ] **Step 3: Implement** — `scenario.cpp` as per Interfaces; a `SweepResult` is filled from `Simulation::chat_stats()` after `run()`. `main.cpp`: parse `--mode length|lambda` (default `length`), `--seed N` (default 42), `--out PATH` (default stdout), `--max-events N` (default `10'000'000`); build the legacy-default `ScenarioConfig`, run the chosen sweep, write `to_csv` to the path or `std::cout`. Unknown flag or bad value → print usage to `std::cerr`, return 2.
- [ ] **Step 4: Run test to verify it passes, and the binary runs** — `ctest -R scenario` PASS; then `cmake --build rewrite2026/build -j && ./rewrite2026/build/dpqossim2026 --mode length --seed 42 | head -n 4` — Expected: CSV header plus rows, first data row finite.
- [ ] **Step 5: Commit** — `git -C rewrite2026 add -A && git -C rewrite2026 commit -m "feat: sweep runner, CSV output, CLI"`.

### Task 11: Hardening, README, and final verification

**Files:**
- Create: `rewrite2026/README.md`
- Modify: none expected (fix what verification surfaces)

**Interfaces:**
- Consumes: all previous tasks.

- [ ] **Step 1: Sanitizer build and full test run** — Configure `rewrite2026/build-asan` with `-fsanitize=address,undefined -fno-sanitize-recover=all`, build, run `ctest` — Expected: all tests pass, no sanitizer diagnostics.
- [ ] **Step 2: Full sweep end-to-end** — Release build, run `./rewrite2026/build/dpqossim2026 --mode length --seed 42 --out rewrite2026/build/length.csv` — Expected: all 120 length points present (1 … 23901), every row finite, no `exit`-style abort; time it and record wall time. Run `--mode lambda --seed 42` and confirm all 20 points present.
- [ ] **Step 3: Determinism check** — Run the length sweep twice to different files, `diff` them — Expected: identical.
- [ ] **Step 4: Write `rewrite2026/README.md`** — Build/run commands, the legacy→new mapping table (each file/class and what replaced it, including `statT` → `BatchStats`, `rnd()` → `MtRng`, `eventarray` → `EventQueue`, `processT` → `Device`, `STAT` draft → deleted), the effective-throughput note, and the wall-time vs legacy `dpqossim2` (0.8 s for 13 points before saturation) from Step 2.
- [ ] **Step 5: Final verification and commit** — Clean rebuild from scratch (`rm -rf rewrite2026/build rewrite2026/build-asan`, Release configure/build, `ctest`, one CLI run), `git -C rewrite2026 add -A && git -C rewrite2026 commit -m "docs: README, sanitizer and sweep verification"`. Confirm with `git -C rewrite2026 status --short` that only `rewrite2026/` files were added.

## Self-Review Notes

- **Spec coverage:** each audit finding maps to a task — mean-of-SDs → Task 4; forced extracts / `Nmax` dead code → Task 4; uninitialised `NEventsHappened0` → Task 4 (`reset()` baseline); `CALCULATE` bug → Task 7; dead `decisiondelay`/`farcalldelay`/`errorsperbit` → Task 7; Student typo → Task 3; Welford/cancellation → Task 3; carry-over → Task 9 (fresh `Simulation` per point) + Task 10; single `rnd()` stream → Task 2; capped exponentials → Task 8; `exit(24)` queue overflow → Task 6; Student-table/fixed skip → Tasks 3–4; `exit()` in library → Global Constraints.
- **Type consistency:** `Time`, `Request`, `Rng`/`MtRng`, `RunningStats`, `BatchConfig`/`BatchStats`/`StopReason`, `EventQueue`, `Device`, `CommLine`/`Orb`/`CsServer`, `RequestGenerator`, `ScenarioConfig`/`Simulation`, `SweepResult`/`run_length_sweep`/`run_lambda_sweep`/`to_csv` are defined once and used with the same names/signatures in every later task.
- **Review Focus coverage:** invalid values → Task 7/9 tests; queue full → Task 6 test (b); zero-length/zero-interarrival + FIFO equal times → Task 5 test (a) and Task 6; `MaxEvents` flagging → Task 4 test (d) and Task 10 test (c); `n < 2` half-width → Task 3 test (c) and Task 4 convergence gating.
