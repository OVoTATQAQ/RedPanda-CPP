# Windows contest build

Run `./packages/mingw/build-contest.ps1` in PowerShell from this checkout.
It uses CMake 3.19 or later, Ninja, and a static 64-bit Qt 5.15 SDK with its
matching MinGW tools, Qt Test, LinguistTools, Svg and a working TLS backend.
Pass `-QtDir D:/Qt/static-qt5` to select another SDK, or `-NoSdcc` for a
separate build without SDCC. For a shared Qt or MSVC build use the existing
[build instructions](../BUILD.md) and deploy the matching file plugin.

The default SDK prefix is `build/sdk/5.15.15+redpanda0/64-ucrt`. The stock
XP-oriented archive disables SSL. This checkout uses the matching Qt network
sources from `redpanda-cpp/qtbase-xp` revision
`ac67c778ab5920a42e3e210c74326cf8161c2f74`, built for Windows 10+ with
Schannel, Qt's bundled zlib and the MinGW import libraries for secur32, crypt32,
bcrypt and ncrypt. A complete TLS-enabled Qt SDK also works. Keep the network
module, headers, features and static link metadata together. Leave the HTTPS
tests enabled. The pending-request test uses only a local test listener.

The script configures the project, builds the IDE and console pauser, runs all
four CTest targets offscreen and then installs into `build/contest-install`.
It leaves any running installation, settings and user drafts untouched. For
local iterations, close the **test copy** before replacing its executable.
Use the test copy's own configuration and a disposable source root.

To prepare a new portable contest profile, create a fresh `config` directory
beside the staged executable. Add these entries to `config/redpandacpp.ini`
and place a UTF-8 template with `%INSERT%` in `config/newfiletemplate.txt`.

```ini
[Plugins]
sessionAI=true

[Editor]
contest_drafts=true
default_file_cpp=true
auto_load_last_files=true
new_file_save_root=~/Desktop/code/Contest
```

Supply a separate MinGW toolchain or select an existing compiler in the IDE.
Portable compiler entries use `%*APP_LIBEXEC_DIR*%/mingw64/bin`. The build script
does not download a compiler or package a user's configuration. Avoid copying
history, live locks, code snapshots, work directories or API credentials.
See [the draft workflow](session-code-and-ai-naming.md#contest-drafts) for
behavior and recovery details.
