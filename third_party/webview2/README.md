# WebView2 SDK (vendored)

- Source: NuGet package `Microsoft.Web.WebView2` **1.0.4402.50** (https://www.nuget.org/packages/Microsoft.Web.WebView2)
- Files kept:
  - `WebView2.h` — COM interface declarations used by `src/plugins/WebViewTexture.cpp`
  - `x64/WebView2Loader.dll` — loader redistributable copied next to `QFlutter.exe` at build time
    (`CreateCoreWebView2EnvironmentWithOptions` is resolved dynamically with `LoadLibrary`/`GetProcAddress`)
  - `LICENSE.txt`, `NOTICE.txt` — package license / third-party notices
- The WebView2 **Runtime** itself is not bundled; it is preinstalled on Windows 10/11
  (`Microsoft Edge WebView2 Runtime`, or the Evergreen Bootstrapper can be installed on demand).
