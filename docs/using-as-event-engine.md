# Using `sim2026` as an event engine

The library target is **`sim2026`** (`rewrite2026/include/sim2026/*.hpp`,
`rewrite2026/src/*.cpp`). It contains no GUI, no threads and no global
state. Two ways to use it:

1. **High level, fixed topology** — `Simulation` / `ScenarioConfig` /
   `run_length_sweep` / `run_lambda_sweep` (`simulation.hpp`,
   `scenario.hpp`): the legacy CL1→ORB1→CL2→CS1→CL3→ORB2→CL4 chain with
   nine generators. Use this only if that topology is what you want.
2. **Low level, arbitrary topology** — `EventQueue` + `Device` +
   `RequestGenerator` + `Rng` + `BatchStats` (below). This is what this
   guide covers: build your own servers, queues and service-time
   distributions on top of the engine.

A complete, compilable low-level example is
[`examples/custom_service_time.cpp`](../examples/custom_service_time.cpp):
a single-server queue, Poisson arrivals, exponential vs Erlang-4
service. Build it with `cmake --build build --target custom_service_time`
and run `./build/custom_service_time`.

## Consuming the library

### From a parent CMake project

```cmake
add_subdirectory(rewrite2026 ${CMAKE_BINARY_DIR}/rewrite2026 EXCLUDE_FROM_ALL)
add_executable(my_sim my_sim.cpp)
target_link_libraries(my_sim PRIVATE sim2026)
```

`EXCLUDE_FROM_ALL` keeps the `dpqossim2026` executable and the Catch2
test suite out of the parent's default build; `sim2026` is still built
when something links it. Without `EXCLUDE_FROM_ALL` the subproject also
builds the executable and the tests.

### Standalone

```sh
cmake -S rewrite2026 -B rewrite2026/build -DCMAKE_BUILD_TYPE=Release
cmake --build rewrite2026/build -j
# produces rewrite2026/build/libsim2026.a
```

Then compile a program with:

```sh
g++ -std=c++23 -I rewrite2026/include my_sim.cpp rewrite2026/build/libsim2026.a -o my_sim
```

There is no `install()` rule and no CMake package export yet — either
`add_subdirectory` (above) or the manual link line is the supported
route. Code must be C++23 (`-std=c++23`, no extensions). The library
itself is built with `-Wall -Wextra -Wpedantic -Werror`.

## The core loop

Everything is owned by the caller, in this order:

```cpp
EventQueue queue;                       // simulation clock + event heap
MtRng server_rng(seed);                 // one stream per component
MtRng generator_rng(seed + 1000);       // never share one stream everywhere
RequestFactory factory;                 // monotonic request ids
auto server = std::make_unique<MyServer>("server", queue, server_rng, /*max_queue=*/10000);
RequestGenerator generator(queue, generator_rng, factory, *server,
                           RequestType::Chat1, /*rate_per_second=*/80.0,
                           /*mean_length_bits=*/1.0);
generator.start();
queue.run_until([&] { return stats.stop_reason() != StopReason::Running; }, 2'000'000);
stats.expire(queue.event_count());      // flag MaxEvents when the cap hit between samples
```

Lifetime rule: the `EventQueue`, every `Rng`, the `RequestFactory`,
every `Device` and every `RequestGenerator` must outlive all scheduled
events. Destroy them after `run_until()` returns (or after `step()`
returns `false`); event actions capture `this`, so destroying a device
with events still pending is a dangling reference. `RequestGenerator`
needs a `Device&` destination at construction, so construct devices
before generators.

## `EventQueue` — the clock

| Member | Behaviour |
|---|---|
| `Time now() const` | Current simulation time, `double` seconds. Starts at `0.0`. |
| `void schedule(Time when, std::function<void()> action)` | Insert an event. Throws `std::invalid_argument` if `when` is non-finite or `< now()`. |
| `bool step()` | Pop the earliest event, set `now()` to its time, run its action. Returns `false` when empty. |
| `void run_until(const std::function<bool()> &should_stop, std::size_t max_events)` | `step()` while `!should_stop()` and fewer than `max_events` fired. The predicate is checked *before* each step. |
| `std::size_t event_count() const` / `bool empty() const` | Events fired so far / heap empty. |

Events are ordered by `(time, sequence)`: events scheduled for the
same time fire in scheduling order (FIFO). Actions may schedule new
events during dispatch — `run_until` re-checks the heap each iteration.
`schedule()` is the only way to advance time; nothing else mutates
`now()`.

## `Rng` — random streams

```cpp
class Rng {
public:
    virtual ~Rng() = default;
    virtual double uniform() = 0;                                  // [0, 1)
    virtual double exponential(double mean) = 0;                   // throws if mean <= 0 or non-finite
    virtual std::uint64_t geometric(double success_probability) = 0; // trials, >= 1; p in (0, 1]
};

class MtRng final : public Rng { explicit MtRng(std::uint64_t seed); /* ... */ };
```

`MtRng` wraps `std::mt19937_64`. Give every component its own `MtRng`
and derive seeds deterministically, e.g. `base_seed + 1000 * index`
(the pattern `Simulation` uses). One shared stream makes arrival and
service draws interleave invisibly and makes a run hard to reproduce
component by component. `MtRng::exponential` is uncapped (unlike the
legacy `cexpdistr`, which clipped at 10× the mean). `geometric(1.0)`
returns `1` (the standard distribution requires `p < 1`, hence the
special case).

To get a distribution the interface does not have, subclass `Rng` and
store the derived reference in your `Device` (below).

## `Device` — one single-server FIFO queue

Subclass `Device` and implement exactly one hook:

```cpp
class MyServer final : public Device {
public:
    MyServer(std::string name, EventQueue &queue, Rng &rng, /*... params ...*/)
        : Device(std::move(name), queue, rng, /*max_queue=*/10000) { /* validate params */ }

    double service_time(const Request &request, Rng &rng) const override {
        // Return the service duration in seconds (>= 0) for this request.
        // Draw from `rng` (the Device's stream), not from a local engine,
        // so seeding stays reproducible per component.
        return rng.exponential(mean_service_seconds_);
    }
};
```

The base class then does everything else, in `accept()` and on
completion:

1. `accept(std::unique_ptr<Request>)` stamps `t_accepted = now()`.
   If `waiting_.size() >= max_queue` (default 10000) the request is
   dropped and `dropped()` increments — it never blocks or throws.
   Otherwise it is enqueued FIFO and service starts immediately if idle.
2. Starting service pops the front into `busy_`, stamps
   `t_service_start`, calls `service_time()`, and schedules completion
   at `now() + duration` (negative or NaN durations throw
   `std::invalid_argument`).
3. On completion the request is stamped `t_processed`, `busy_time()`
   and `completed()` accumulate, the observer (see below) runs, then
   the request is forwarded to `next_` (set with `set_next(Device*)`,
   non-owning) — **except `RequestType::LocalLoad` requests, which are
   consumed by the device they were injected into and never forwarded**
   (legacy `onprocessed` behaviour). If `next_` is null the request is
   discarded. Then the next queued request starts service.

Protected members are there for subclasses that must inspect state:
`queue_` (the `EventQueue&`), `rng_`, `name_`, `max_queue_`,
`waiting_`, `busy_`, `next_`, `observer_`. Do not manipulate
`waiting_`/`busy_` yourself — let `accept()`/completion own the state
machine. `service_time` is `const` and receives the device's `Rng&`
non-const, so draws are legal.

`set_observer(std::function<void(const Request &)>)` runs on every
completion, before forwarding, with all four time stamps set. This is
where QoS is collected (below). The observer must not destroy the
device or re-enter `accept()` on the same device; it may record
statistics or schedule new events.

`Device` is strictly one server, FIFO, non-preemptive. For *c* servers,
run *c* `Device` instances, each fed by its own `RequestGenerator`
(rate/`c`), or drive several devices from one `EventQueue` with your
own dispatcher that calls `accept()` on the least busy device. There
is no priority, processor-sharing or preemption support — model those
by subclassing `service_time` or by scheduling your own events.

## `Request`, `RequestFactory`, `RequestGenerator`

```cpp
struct Request {
    std::uint64_t id;
    RequestType type;      // Chat1, Chat2, LocalLoad
    double length_bits;
    Time t_created, t_accepted, t_service_start, t_processed;
};

class RequestFactory {
public:
    std::unique_ptr<Request> make(RequestType type, double length_bits, Time now);
    std::uint64_t next_id() const;
};
```

`make()` assigns the next id (starting at 1, per factory) and stamps
`t_created = now`; the other stamps are set by the device lifecycle.
Ids are unique only within one factory — use one factory per
simulation.

`RequestGenerator(queue, rng, factory, next_device, type, rate_per_second,
mean_length_bits)`:

- `start()` schedules the first arrival at `now() + exponential(1/rate)`.
- Each arrival creates a request with length
  `exponential(mean_length_bits)` and calls `next.accept(...)`, then
  reschedules itself. Lengths and inter-arrivals are uncapped.
- `set_rate()` / `set_mean_length()` validate `> 0` and affect only
  subsequent draws (the already-scheduled next arrival keeps the old
  rate). `rate()` / `mean_length()` read the current values.
- One generator has exactly one destination device. For two traffic
  classes, use two generators with different `RequestType` values
  into the same or different devices.

## Service-time distributions

`service_time()` may use only the three `Rng` draws, but that covers
most families by composition:

| Distribution | `service_time` implementation |
|---|---|
| Deterministic (`D`) | `return constant;` |
| Exponential (`M`) | `return rng.exponential(mean);` |
| Erlang-k | sum of `k` calls to `rng.exponential(mean / k)` |
| Hyperexponential | `rng.uniform() < p ? rng.exponential(mean1) : rng.exponential(mean2)` (normalise so the mixture mean is the target) |
| Geometric trials / retries | `rng.geometric(success_probability)` attempts × per-attempt cost (as `CommLine` does with BER) |
| Length-dependent (legacy style) | `fixed + length_bits / throughput + length_bits * marshal_delay_per_bit` (as `Orb`/`CsServer`) |

For a distribution with no closed form in terms of `uniform()` —
e.g. lognormal, Pareto, Weibull — extend `Rng` and keep a reference
to the derived object in the device:

```cpp
class LognormalRng final : public Rng {
public:
    explicit LognormalRng(std::uint64_t seed) : engine_(seed) {}
    double uniform() override { return std::uniform_real_distribution<double>(0.0, 1.0)(engine_); }
    double exponential(double mean) override {
        if (!(mean > 0.0) || !std::isfinite(mean)) throw std::invalid_argument("mean");
        return std::exponential_distribution<double>(1.0 / mean)(engine_);
    }
    std::uint64_t geometric(double p) override {
        if (!(p > 0.0) || p > 1.0) throw std::invalid_argument("p");
        if (p == 1.0) return 1;
        return std::geometric_distribution<std::uint64_t>(p)(engine_) + 1;
    }
    double lognormal(double mu, double sigma) {
        return std::lognormal_distribution<double>(mu, sigma)(engine_);
    }
private:
    std::mt19937_64 engine_;
};

class LognormalServer final : public Device {
public:
    LognormalServer(std::string name, EventQueue &queue, LognormalRng &rng, double mu, double sigma)
        : Device(std::move(name), queue, rng), lognormal_(rng), mu_(mu), sigma_(sigma) {}
    double service_time(const Request &, Rng &) const override {
        return lognormal_.lognormal(mu_, sigma_);
    }
private:
    LognormalRng &lognormal_;
    double mu_, sigma_;
};
```

(The device's `Rng&` member is the same object, so pass the
`LognormalRng` to the base constructor and keep the derived reference
for the draw.)

## Measuring QoS

### `RunningStats` — one stream of samples

Welford mean/variance, sample stddev (`/ (n−1)`, `0.0` when `n < 2`),
and a Student-t `half_width(confidence = 0.95)` (quiet `NaN` when
`n < 2`). `student_t_quantile(confidence, df)` is computed from the
regularised incomplete beta function — no table. `snapshot()`
returns `{n, mean, sample_stddev, half_width}`.

### `BatchStats` — batch means, the recommended estimator

Feed completed latencies from a device observer:

```cpp
BatchStats stats(BatchConfig{}); // batch_size=100, skip=100, min_batches=5,
                                 // max_batches=10000, tolerance=0.05, max_events=500000
server->set_observer([&](const Request &request) {
    if (request.type == RequestType::Chat1) {
        stats.add(request.t_processed - request.t_created, queue.event_count());
    }
});
queue.run_until([&] { return stats.stop_reason() != StopReason::Running; }, 2'000'000);
stats.expire(queue.event_count()); // flag MaxEvents if the cap hit between samples
const auto snapshot = stats.snapshot();
```

Semantics: the first `skip` samples are discarded, then batches of
exactly `batch_size` contribute their **mean** (never their SD) to a
batch-means estimator; `skip` samples are discarded between batches
too. `snapshot()` reports the batch-means statistics (`n` = number of
batches). Stop reasons: `Converged` (at least `min_batches` batches
and relative half-width ≤ `relative_tolerance`), `MaxBatches`,
`MaxEvents` (checked in `add()` and by `expire()`). `reset(events)`
clears everything and re-baselines the event counter — call it before
re-running the same `BatchStats` on a new `Simulation`. Do not read
`mean` as a sample mean: with zero batches it is `0.0` and
`stop_reason()` is still `Running`.

### Other QoS quantities

From the observer, accumulate your own `RunningStats` for:

- **Waiting time**: `request.t_service_start - request.t_accepted`
  (queueing only, excludes service).
- **Service time**: `request.t_processed - request.t_service_start`.
- **Response time**: `request.t_processed - request.t_created`
  (what `BatchStats` above measures end-to-end at the last device).

From the device, after the run: `completed()`, `dropped()`,
`busy_time()`, and utilisation `busy_time() / queue.now()`. A
`dropped() > 0` result means the arrival process exceeded the
`max_queue` cap at some point — report it alongside the mean, it is
not an error.

## Worked example: M/M/1 vs M/E4/1

`examples/custom_service_time.cpp` runs one server at arrival rate
80/s, mean service 0.01 s (utilisation ρ = 0.8), once exponential
and once Erlang-4, with default `BatchConfig`. Observed output:

```
M/M/1 (exponential service): stop=1 mean_response=0.0463631 half_width=0.00231397 batches=638 samples=127600 completed=127600 dropped=0 utilisation=0.795915
M/E4/1 (Erlang-4 service): stop=1 mean_response=0.0353284 half_width=0.00176512 batches=388 samples=77600 completed=77600 dropped=0 utilisation=0.803181
```

(stop=1 is `StopReason::Converged`.) Theory: M/M/1 mean response
`1/(100−80) = 0.050 s`; M/E4/1 ≈ `0.025 + 0.010 = 0.035 s` — the
lower-variance service distribution queues less at the same mean and
utilisation. Same mean service, same arrival process, only
`service_time()` changed: that is the intended use of the library as
an event engine.

## Pitfalls

- `schedule()` in the past (or non-finite) throws; `service_time()`
  returning `< 0` or NaN throws from `Device::start_service()`.
- `RequestGenerator::start()` must be called after construction, and
  every generator must be started or its destination device sees
  nothing. Starting a generator after the queue has advanced is fine:
  the first arrival is drawn from the current `now()`.
- `BatchStats` needs at least `skip + batch_size × min_batches`
  samples to converge; a heavily saturated system may hit
  `max_events` first — read `stop_reason()` before trusting `mean`.
- `LocalLoad` requests never reach a second device. If your model
  needs background load that *does* traverse the chain, use a
  `Chat1`/`Chat2` generator into the first device, or add a new
  `RequestType` value and remove the special case in
  `Device::on_completion` (`src/device.cpp`).
- `Device` completion order is: stamp → `busy_time`/`completed` →
  observer → forward → start next. An observer that calls `accept()`
  on the same device enqueues behind the request about to start —
  it does not pre-empt the queue.
