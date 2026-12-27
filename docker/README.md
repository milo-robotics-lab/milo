# MILO Docker environments (PR #3)

Two development targets share one Dockerfile:

- `core`: C++17, CMake, Ninja, GoogleTest, SDL2, spdlog, magic_enum and nlohmann/json.
- `vision`: everything from `core`, plus OpenCV and ONNX Runtime 1.20.1 CPU C++ API. Works with Linux containers on both x86_64 and ARM64, including Docker Desktop on Mac M-series. Default VS Code devcontainer target.
- Jetson Dockerfile: NVIDIA TensorRT image plus C++/OpenCV and shared libraries. Inference on Jetson should use TensorRT; the ONNX Runtime CPU package is not required there.

## Build on Mac or Windows (Docker Desktop)

Run commands at repository root:

```sh
docker build --target core -f docker/Dockerfile.dev -t milo-core-dev .
docker build --target vision -f docker/Dockerfile.dev -t milo-vision-dev .
docker run --rm -it -v "$PWD:/workspace" milo-vision-dev
```

On Windows PowerShell, replace `"$PWD:/workspace"` with `"${PWD}:/workspace"` if needed.

Open the repository in VS Code, install the Dev Containers extension, and choose **Dev Containers: Reopen in Container**. The default `devcontainer.json` uses `vision`; edit `target` to `core` if only editing logging/core.

Both development images omit ROS 2. Run the standalone tests from `/workspace`
with a separate build directory for the container.

```sh
cmake -S . -B build/container -DBUILD_ROS2=OFF -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build/container -j4
ctest --test-dir build/container --output-on-failure
```

Check libraries inside the vision container:

```sh
pkg-config --modversion opencv4
pkg-config --modversion spdlog
ls /opt/onnxruntime/include/onnxruntime_cxx_api.h
ls /opt/onnxruntime/lib/libonnxruntime.so
```

ONNX Runtime headers are under `/opt/onnxruntime/include` and shared library under `/opt/onnxruntime/lib`. For CMake, use these locations or `ONNXRUNTIME_ROOT`; add their include and link paths in the application's CMake target. This Docker PR does not modify project source/build definitions.

## Jetson Orin Nano Super

Build and run directly on a compatible Jetson host (not on an ordinary Mac Docker Desktop GPU):

```sh
docker build -f docker/Dockerfile.jetson -t milo-jetson-dev .
docker run --rm -it --runtime nvidia -v "$PWD:/workspace" milo-jetson-dev
```

Follow the existing `docker/verify-tensorrt.sh` for runtime verification. GPU access and TensorRT engine deserialization must be tested on the actual Jetson; an engine is not automatically portable across TensorRT versions or hardware.

## Camera notes

Mac Docker Desktop does not give Linux containers direct access to the macOS host's camera by default. Develop using a recorded video file or stream from the host, then test physical camera capture on Jetson/Linux. For Linux/V4L2 devices, add e.g. `--device=/dev/video0` to `docker run` as needed.

## PR separation

PR #3 contains shared Docker tooling and dependencies. PR #4 should contain only Logger-related source/build changes; avoid bringing unrelated Docker history into PR #4. When a new component needs a dependency, change the shared Docker environment in PR #3 (or a subsequent Docker PR), not by copying the Dockerfile into a component branch.

## Known limitations

- No build/test executed on this generated template; run both architecture builds and the existing project unit tests before pushing.
- Jetson image compatibility is retained from the existing PR #3 but must be validated against the installed host Jetson Linux / NVIDIA runtime.
- OpenCV uses Ubuntu's packaged version, which varies by base image; project code must be compatible with it.
- Only C++ build tooling is configured here, not ROS 2, UI, Python virtual environments, or model downloads.
