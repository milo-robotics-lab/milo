# milo
Software for Milo, a mobile home robot.

## C++ core prototype

The unit tests use GoogleTest. Install it with `brew install googletest` on
macOS, or install the GoogleTest development package on Linux. For a custom
installation, pass `GTEST_PREFIX=/path/to/prefix` to Make.

With Make and a C++17 compiler on Linux or macOS, run `make test` for all suites.
Run `make demo` to run just the subscription test. It checks the exact sequence of
frames each subscriber receives while one handler is busy.

Each subscription currently has one reusable worker and one pending message.
New arrivals replace the pending message. Use this policy for streams where
only the latest value matters. Handlers run outside the bus lock and must
handle their own exceptions. Close subscriptions from the lifecycle thread.
Closing discards pending work and waits for an active callback to return.

Register consumers before producers with the component manager. Components
must clean up partial initialization if their start method throws. The manager
stops successfully started components in reverse order on failure or shutdown.
