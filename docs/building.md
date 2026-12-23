# Building

## Requirements

- Windows 10/11 x64
- Visual Studio 2026 with the **Desktop development with C++** workload (platform toolset **v145**, MSVC 14.50)
- A GPU and driver with OpenGL 3.3 Core Profile support

## Steps

1. Clone the repository.
2. Open `Genesis_Engine.sln`.
3. Pick the `x64` platform and `Debug` or `Release`.
4. Press **F5**. `Game` is the startup project; it references `Engine`, which references `Bullet`, so the libraries build first. The first build compiles Bullet (about 150 files); later ones reuse it.

## Manifest

`Game/project/Genesis_Engine.manifest` is embedded in `Genesis_Engine.exe` by the linker. It makes the program DPI aware: without it, Windows with a scale other than 100 % stretches the window and everything looks blurry. Another program that links `Engine` needs the same manifest.

## Tests

`Tests` is a console project in the same solution. It links `Engine` and its post-build step runs the test executable, so building the solution runs the tests, and a failing test makes the build fail with the test's name, file and line in the Output window. To run them by hand: `binaries/<Configuration>/Genesis_Engine_Tests.exe`.

## Benchmark

`Genesis_Engine.exe --benchmark`, with `Game/` as working directory, fills the view with 0, 1,000, 10,000 and 50,000 moving cubes without vsync, writes the time of each system to `benchmark.csv` and quits. Use Release.

## Continuous integration

Every push to `main` runs [`.github/workflows/build.yml`](../.github/workflows/build.yml) on a GitHub Windows runner with Visual Studio 2026: Debug and Release builds plus the unit tests. The badge at the top of the README shows the result of the last run.

## Publishing a release

```text
git tag v1.0.0
git push origin v1.0.0
```

The workflow builds Release, packages `Genesis_Engine.exe`, `SDL2.dll`, `assets/`, the README, the license and the third-party licenses into `Genesis_Engine-windows-x64.zip`, and publishes it as a GitHub release for that tag.

## Where things go

| Path | Content |
|---|---|
| `build/lib/<Configuration>/Engine.lib` | The engine static library |
| `build/lib/<Configuration>/Bullet.lib` | Bullet, built by `libraries/bullet/project/Bullet.vcxproj` |
| `build/<Project>/<Configuration>/` | Intermediate files (`.obj`, logs) |
| `binaries/<Configuration>/` | `Genesis_Engine.exe`, `Genesis_Engine_Tests.exe`, `SDL2.dll` and a copy of `Game/assets/` |

Both `build/` and `binaries/` are ignored by Git.

Asset paths are relative to the working directory (`assets/...`). When you press F5, Visual Studio runs the game with `Game/` as working directory, so it reads `Game/assets/` directly: an edited shader or texture shows up on the next run without rebuilding. The post-build step also copies `assets/` next to the executable, so `binaries/<Configuration>/Genesis_Engine.exe` runs on its own too.

## Configurations

| | Debug | Release |
|---|---|---|
| Subsystem | Console (log output visible) | Windows (no console) |
| Optimization | Off | Full, with link-time code generation |
| OpenGL context | Debug flag on | Normal |

## Shared settings

Compiler settings live in [`props/Common.props`](../props/Common.props) and are imported by every project: C++20, `/W4`, `/permissive-`, `/utf-8`, multi-processor compilation and the include paths for `Engine` and `libraries/`. Headers included with `<...>` are treated as external, so SDL and GLM do not add warnings.

## Troubleshooting

| Problem | Fix |
|---|---|
| `The build tools for v145 cannot be found` | Install the C++ workload of Visual Studio 2026, or right-click the solution → **Retarget solution** to an installed toolset. |
| `SDL2.dll was not found` | Build again: the post-build step copies it next to the executable. |
| Message box: `OpenGL 3.3 is not available` | Update the GPU driver. Remote desktop sessions and some VMs only expose OpenGL 1.1. |
