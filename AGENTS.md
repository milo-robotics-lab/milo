# Repository conventions

- Use PascalCase for class names and source and test filenames. For example, class `Subscription` lives in `Subscription.h`, its implementation lives in `Subscription.cpp`, and a bus test lives in `BusTest.cpp`.
- Use lowercase snake_case for directory names, such as `core_systems` and `sensor_drivers`.
- Give each class its own file by default. Use a matching header and implementation file when needed. A small private helper or a nested class used only by its owning class can live alongside that class.

## Testing conventions

- Write unit tests with GoogleTest (gtest). Give each behavior its own named test that can run independently.
- Put tests in a `test/` subdirectory of the folder containing the components under test. For example, tests for `core_systems/Bus.h` belong in `core_systems/test/BusTest.cpp`.
- Use PascalCase and the `Test` suffix for both the filename and the suite name, such as `BusTest.cpp` and `BusTest`.
- Keep each suite in one self-contained `.cpp` file, including its test cases, fixtures, setup, teardown, and test-specific helpers. Run it directly through GoogleTest. Avoid separate demo programs, entry points, or custom runners for validation.
- Prefer GoogleTest assertions and expectations whenever possible so results can be verified automatically without inspecting console output.
- End mock and fake class names and their filename stems with `Mock` or `Fake`, such as `CameraFake` in `CameraFake.h`.
- Keep small, simple mocks and fakes used by one suite in that suite's test file. Give each test double shared across suites or with a non-trivial implementation its own file under the relevant `test/` directory.
