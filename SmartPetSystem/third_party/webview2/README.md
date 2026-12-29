# WebView2 SDK (fixed for SmartPetSystem)

- Package: `Microsoft.Web.WebView2` version `1.0.4443.33`.
- Files kept here: original `include/WebView2.h`, x64 `x64/WebView2Loader.dll`, `LICENSE.txt`, `NOTICE.txt`, `Microsoft.Web.WebView2.nuspec`.
- The original downloaded `.nupkg` is retained in the independent PoC at `E:\yuwans QT\WebView2QtPoC\third_party\webview2\`.
- `include/EventToken.h` is a minimal MinGW 8.1 compatibility shim defining the standard `EventRegistrationToken` type required by `WebView2.h`; the original SDK header `WebView2.h` is not modified.
- Runtime prerequisite: Microsoft Edge WebView2 Evergreen Runtime (verified locally with `159.0.4402.78`).
- Integration constraints: Qt `5.15.2` + MinGW `g++ 8.1.0` + CMake `3.31.6-msvc6`; no Qt WebEngine, WRL event headers, WIL, or MSVC import libraries are used.
