#include "plugins/WebViewTexture.h"

#include "TextureManager.h"
#include "log/log.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QStringList>
#include <QTimer>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <utility>

using namespace QFlutterLog;

#if defined(Q_OS_WIN)

// Keep the Windows headers lean; d3d11.h / dxgi.h need COM interfaces only.
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <d3d11.h>
#include <dxgi.h>
#include <inspectable.h>
#include <winstring.h>

#include "WebView2WinRt.h"
#include "WebView2.h"  // third_party/webview2/WebView2.h

extern "C" HRESULT WINAPI CreateDirect3D11DeviceFromDXGIDevice(IDXGIDevice* dxgiDevice,
                                                               IInspectable** graphicsDevice);

namespace {

using namespace qfrt;

// ---------------------------------------------------------------------------
// WinRT activation + WebView2 loader singletons
// ---------------------------------------------------------------------------

using CreateEnvFn = HRESULT(STDMETHODCALLTYPE*)(PCWSTR,
                                                PCWSTR,
                                                ICoreWebView2EnvironmentOptions*,
                                                ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);

struct WinRtApi {
    bool tried = false;
    bool available = false;
    HRESULT(STDMETHODCALLTYPE* roInitialize)(int) = nullptr;
    HRESULT(STDMETHODCALLTYPE* roGetActivationFactory)(HSTRING, REFIID, void**) = nullptr;
    HRESULT(STDMETHODCALLTYPE* createString)(PCWSTR, UINT32, HSTRING*) = nullptr;
    HRESULT(STDMETHODCALLTYPE* deleteString)(HSTRING) = nullptr;
};

WinRtApi g_winrt;
IUnknown* g_dispatcherQueue = nullptr;
bool g_dispatcherQueueTried = false;

struct WebView2Loader {
    bool tried = false;
    HMODULE module = nullptr;
    CreateEnvFn createEnv = nullptr;
};

WebView2Loader g_loader;

QString hrString(HRESULT hr) {
    return QStringLiteral("0x%1").arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0'));
}

bool ensureWinRt(QString* error) {
    if (g_winrt.tried) {
        if (!g_winrt.available && error) *error = QStringLiteral("WinRT is not available");
        return g_winrt.available;
    }
    g_winrt.tried = true;
    HMODULE combase = LoadLibraryW(L"combase.dll");
    if (combase) {
        g_winrt.roInitialize =
            reinterpret_cast<decltype(g_winrt.roInitialize)>(GetProcAddress(combase, "RoInitialize"));
        g_winrt.roGetActivationFactory = reinterpret_cast<decltype(g_winrt.roGetActivationFactory)>(
            GetProcAddress(combase, "RoGetActivationFactory"));
        g_winrt.createString =
            reinterpret_cast<decltype(g_winrt.createString)>(GetProcAddress(combase, "WindowsCreateString"));
        g_winrt.deleteString = reinterpret_cast<decltype(g_winrt.deleteString)>(
            GetProcAddress(combase, "WindowsDeleteString"));
    }
    if (!g_winrt.roInitialize || !g_winrt.roGetActivationFactory || !g_winrt.createString ||
        !g_winrt.deleteString) {
        if (error) *error = QStringLiteral("failed to resolve WinRT entry points from combase.dll");
        return false;
    }
    // 0 = RO_INIT_SINGLETHREADED. Qt normally initialised the GUI thread as an
    // STA already; RPC_E_CHANGED_MODE means another apartment model is active
    // and WebView2 will complain on its own if that is a problem.
    const HRESULT hr = g_winrt.roInitialize(0);
    g_winrt.available = SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE;
    if (!g_winrt.available && error) *error = QStringLiteral("RoInitialize failed ") + hrString(hr);
    return g_winrt.available;
}

class HStringRef {
public:
    explicit HStringRef(const wchar_t* text) {
        if (g_winrt.createString) {
            g_winrt.createString(text, static_cast<UINT32>(wcslen(text)), &m_value);
        }
    }
    ~HStringRef() {
        if (m_value && g_winrt.deleteString) g_winrt.deleteString(m_value);
    }
    HStringRef(const HStringRef&) = delete;
    HStringRef& operator=(const HStringRef&) = delete;
    operator HSTRING() const { return m_value; }

private:
    HSTRING m_value = nullptr;
};

template <typename T>
HRESULT activateWinRt(const wchar_t* className, REFIID iid, T** out) {
    HStringRef name(className);
    return g_winrt.roGetActivationFactory(name, iid, reinterpret_cast<void**>(out));
}

// A DispatcherQueue is required on the thread that creates WinRT Composition
// visuals and the GraphicsCaptureFramePool. One per GUI thread is enough.
void ensureDispatcherQueue() {
    if (g_dispatcherQueueTried) return;
    g_dispatcherQueueTried = true;
    struct DqOptions {
        DWORD dwSize;
        int threadType;     // DQTYPE_THREAD_CURRENT = 2
        int apartmentType;  // DQTAT_COM_STA = 2
    };
    using CreateDqcFn = HRESULT(WINAPI*)(DqOptions, IUnknown**);
    HMODULE coreMessaging = LoadLibraryW(L"CoreMessaging.dll");
    auto createDqc = coreMessaging
                         ? reinterpret_cast<CreateDqcFn>(
                               GetProcAddress(coreMessaging, "CreateDispatcherQueueController"))
                         : nullptr;
    if (!createDqc) {
        logW(kPlatform) << "webview: CreateDispatcherQueueController unavailable";
        return;
    }
    DqOptions options{sizeof(DqOptions), 2, 2};
    IUnknown* controller = nullptr;
    const HRESULT hr = createDqc(options, &controller);
    if (SUCCEEDED(hr)) {
        g_dispatcherQueue = controller;
    } else {
        logW(kPlatform) << "webview: CreateDispatcherQueueController failed" << hrString(hr);
    }
}

CreateEnvFn createEnvFunction(QString* error) {
    if (g_loader.tried) {
        if (!g_loader.createEnv && error) *error = QStringLiteral("WebView2Loader.dll is not available");
        return g_loader.createEnv;
    }
    g_loader.tried = true;
    const QString local = QDir(QCoreApplication::applicationDirPath())
                              .filePath(QStringLiteral("WebView2Loader.dll"));
    if (QFileInfo::exists(local)) {
        g_loader.module = LoadLibraryW(reinterpret_cast<const wchar_t*>(local.utf16()));
    }
    if (!g_loader.module) g_loader.module = LoadLibraryW(L"WebView2Loader.dll");
    if (!g_loader.module) {
        if (error) *error = QStringLiteral("WebView2Loader.dll not found next to QFlutter.exe");
        return nullptr;
    }
    g_loader.createEnv = reinterpret_cast<CreateEnvFn>(
        GetProcAddress(g_loader.module, "CreateCoreWebView2EnvironmentWithOptions"));
    if (!g_loader.createEnv && error) {
        *error = QStringLiteral("CreateCoreWebView2EnvironmentWithOptions missing in WebView2Loader.dll");
    }
    return g_loader.createEnv;
}

HWND createHostWindow(int width, int height) {
    static bool classRegistered = false;
    constexpr const wchar_t* kClassName = L"QFlutterWebViewHost";
    HINSTANCE instance = GetModuleHandleW(nullptr);
    if (!classRegistered) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = instance;
        wc.lpszClassName = kClassName;
        if (RegisterClassW(&wc)) {
            classRegistered = true;
        } else if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return nullptr;
        }
    }
    // Composition controllers never paint into their parent HWND; a hidden
    // top-level window is enough and keeps the WebView2 output off-screen.
    return CreateWindowExW(0, kClassName, L"QFlutter WebView Host", WS_POPUP, 0, 0, width,
                           height, nullptr, nullptr, instance, nullptr);
}

template <typename T>
void safeRelease(T*& ptr) {
    if (ptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

// Windows.Graphics.Capture / WebView2 interop GUIDs.
const GUID kIID_ICompositor = {
    0xb403ca50, 0x7f8c, 0x4e83, {0x98, 0x5f, 0xcc, 0x45, 0x06, 0x00, 0x36, 0xd8}};
const GUID kIID_IVisual = {
    0x117e202d, 0xa859, 0x4c89, {0x87, 0x3b, 0xc2, 0xaa, 0x56, 0x67, 0x88, 0xe3}};
const GUID kIID_IGraphicsCaptureItemStatics = {
    0xa87ebea5, 0x457c, 0x5788, {0xab, 0x47, 0x0c, 0xf1, 0xd3, 0x63, 0x7e, 0x74}};
const GUID kIID_IDirect3D11CaptureFramePoolStatics = {
    0x7784056a, 0x67aa, 0x4d53, {0xae, 0x54, 0x10, 0x88, 0xd5, 0xa8, 0xca, 0x21}};
const GUID kIID_IDxgiInterfaceAccess = {
    0xA9B3D012, 0x3DF2, 0x4EE3, {0xB8, 0xD1, 0x86, 0x95, 0xF4, 0x57, 0xD3, 0xC1}};
const GUID kIID_ID3D11Texture2D = {
    0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}};

// WebView2 interfaces and callback handler IIDs (extracted from WebView2.h,
// which only provides MIDL_INTERFACE without named IID constants on MinGW).
const GUID kIID_EnvCompletedHandler = {
    0x4e8a3389, 0xc9d8, 0x4bd2, {0xb6, 0xb5, 0x12, 0x4f, 0xee, 0x6c, 0xc1, 0x4d}};
const GUID kIID_CompControllerCompletedHandler = {
    0x02fab84b, 0x1428, 0x4fb7, {0xad, 0x45, 0x1b, 0x2e, 0x64, 0x73, 0x61, 0x84}};
const GUID kIID_ICoreWebView2Environment = {
    0xb96d755e, 0x0319, 0x4e92, {0xa2, 0x96, 0x23, 0x43, 0x6f, 0x46, 0xa1, 0xfc}};
const GUID kIID_ICoreWebView2Environment3 = {
    0x80a22ae3, 0xbe7c, 0x4ce2, {0xaf, 0xe1, 0x5a, 0x50, 0x05, 0x6c, 0xde, 0xeb}};
const GUID kIID_ICoreWebView2Controller = {
    0x4d00c0d1, 0x9434, 0x4eb6, {0x80, 0x78, 0x86, 0x97, 0xa5, 0x60, 0x33, 0x4f}};
const GUID kIID_ICoreWebView2Controller3 = {
    0xf9614724, 0x5d2b, 0x41dc, {0xae, 0xf7, 0x73, 0xd6, 0x2b, 0x51, 0x54, 0x3b}};
const GUID kIID_ICoreWebView2CompositionController = {
    0x3df9b733, 0xb9ae, 0x4a15, {0x86, 0xb4, 0xeb, 0x9e, 0xe9, 0x82, 0x64, 0x69}};
const GUID kIID_ICoreWebView2 = {
    0x76eceacb, 0x0462, 0x4d94, {0xac, 0x83, 0x42, 0x3a, 0x67, 0x93, 0x77, 0x5e}};
const GUID kIID_NavStartingHandler = {
    0x9adbe429, 0xf36d, 0x432b, {0x9d, 0xdc, 0xf8, 0x88, 0x1f, 0xbd, 0x76, 0xe3}};
const GUID kIID_NavCompletedHandler = {
    0xd33a35bf, 0x1c49, 0x4f98, {0x93, 0xab, 0x00, 0x6e, 0x05, 0x33, 0xfe, 0x1c}};
// Once the sandboxed renderer is found to be unable to start, every later
// environment in this process is created with --no-sandbox directly.
bool g_noSandboxSticky = false;

const GUID kIID_ProcessFailedHandler = {
    0x79e0aea4, 0x990b, 0x42d9, {0xaa, 0x1d, 0x0f, 0xcc, 0x2e, 0x5b, 0xc7, 0xf1}};

}  // namespace

// ---------------------------------------------------------------------------
// WebViewTexture::State — one offscreen WebView2 + WGC capture pipeline
// ---------------------------------------------------------------------------

struct WebViewTexture::State final : std::enable_shared_from_this<WebViewTexture::State> {
    TextureManager* textures = nullptr;

    int64_t textureId = -1;
    int width = 0;
    int height = 0;
    bool destroying = false;
    bool ignoreEvents = false;

    // Direct3D11 + WinRT composition
    HWND hwnd = nullptr;
    ID3D11Device* d3dDevice = nullptr;
    ID3D11DeviceContext* d3dContext = nullptr;
    IDirect3DDevice* winrtDevice = nullptr;
    ICompositor* compositor = nullptr;
    IVisual* rootVisual = nullptr;

    // WebView2
    ICoreWebView2Environment* env = nullptr;
    ICoreWebView2Environment3* env3 = nullptr;
    ICoreWebView2Controller* controller = nullptr;
    ICoreWebView2CompositionController* compController = nullptr;
    ICoreWebView2* webview = nullptr;

    // Windows.Graphics.Capture
    IGraphicsCaptureItem* item = nullptr;
    IDirect3D11CaptureFramePool* pool = nullptr;
    IGraphicsCaptureSession* session = nullptr;
    ID3D11Texture2D* staging = nullptr;
    int stagingW = 0;
    int stagingH = 0;
    int poolW = 0;
    int poolH = 0;
    int pixelFormat = 28;  // R8G8B8A8; 87 = B8G8R8A8 fallback
    bool poolBgra = false;

    // Navigation / content state
    bool controllerReady = false;
    bool pendingNavigate = false;
    bool pendingIsHtml = false;
    QString pendingTarget;
    bool navigating = false;
    qint64 navStartMs = 0;
    bool ready = false;
    QString error;
    QString errorDetail;
    QString browserVersion;
    bool noSandbox = false;
    bool sandboxFallback = false;
    bool retriedNoSandbox = false;
    bool requireSandbox = false;
    QString extraBrowserArgs;

    // Telemetry
    quint64 poolFrames = 0;
    quint64 framesSubmitted = 0;
    qint64 lastReadbackUs = 0;
    double averageReadbackUs = 0.0;
    double measuredFps = 0.0;
    int fpsCounter = 0;
    QElapsedTimer fpsTimer;

    // Input state
    bool mouseLeft = false;
    bool mouseRight = false;
    bool mouseMiddle = false;

    static qint64 nowMs() {
        return static_cast<qint64>(GetTickCount64());
    }

    bool init(const Options& options, QString* errorOut);
    void pump();
    void requestLoad(bool isHtml, const QString& target);
    void sendMouse(int kind, int x, int y, int wheelDelta);
    void shutdown();

    void startEnvironment(bool useNoSandbox);
    void teardownController();
    void navigatePending();
    void setupCapture();
    void releaseCapture();
    void processFrame(IDirect3D11CaptureFrame* frame);

    void onEnvCreated(HRESULT hr, ICoreWebView2Environment* environment);
    void onControllerCreated(HRESULT hr, ICoreWebView2CompositionController* compositionController);
    void onNavigationStarting();
    void onNavigationCompleted(bool ok, int webErrorStatus);
    void onProcessFailed(int processFailedKind);

    bool canRetryWithoutSandbox() const;
    void retryWithoutSandbox();
    void fail(const QString& code, const QString& detail);

    bool createDevice(QString* errorOut);
    bool createCompositor(QString* errorOut);
    void cleanupInit();
};

// --- WebView2 completion/event handlers (small ref-counted COM objects) ----

namespace {

struct EnvCompletedHandler final : ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler {
    ULONG refCount = 1;
    std::shared_ptr<WebViewTexture::State> state;

    explicit EnvCompletedHandler(std::shared_ptr<WebViewTexture::State> s) : state(std::move(s)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, kIID_EnvCompletedHandler)) {
            *ppv = static_cast<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG count = --refCount;
        if (!count) delete this;
        return count;
    }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT hr,
                                     ICoreWebView2Environment* environment) override {
        if (state && !state->destroying) state->onEnvCreated(hr, environment);
        return S_OK;
    }
};

struct CompControllerCompletedHandler final
    : ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler {
    ULONG refCount = 1;
    std::shared_ptr<WebViewTexture::State> state;

    explicit CompControllerCompletedHandler(std::shared_ptr<WebViewTexture::State> s)
        : state(std::move(s)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, kIID_CompControllerCompletedHandler)) {
            *ppv = static_cast<ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler*>(
                this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG count = --refCount;
        if (!count) delete this;
        return count;
    }
    HRESULT STDMETHODCALLTYPE Invoke(
        HRESULT hr, ICoreWebView2CompositionController* compositionController) override {
        if (state && !state->destroying) state->onControllerCreated(hr, compositionController);
        return S_OK;
    }
};

struct NavStartingHandler final : ICoreWebView2NavigationStartingEventHandler {
    ULONG refCount = 1;
    std::shared_ptr<WebViewTexture::State> state;

    explicit NavStartingHandler(std::shared_ptr<WebViewTexture::State> s) : state(std::move(s)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, kIID_NavStartingHandler)) {
            *ppv = static_cast<ICoreWebView2NavigationStartingEventHandler*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG count = --refCount;
        if (!count) delete this;
        return count;
    }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* /*sender*/,
                                     ICoreWebView2NavigationStartingEventArgs* /*args*/) override {
        if (state && !state->destroying && !state->ignoreEvents) state->onNavigationStarting();
        return S_OK;
    }
};

struct NavCompletedHandler final : ICoreWebView2NavigationCompletedEventHandler {
    ULONG refCount = 1;
    std::shared_ptr<WebViewTexture::State> state;

    explicit NavCompletedHandler(std::shared_ptr<WebViewTexture::State> s)
        : state(std::move(s)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, kIID_NavCompletedHandler)) {
            *ppv = static_cast<ICoreWebView2NavigationCompletedEventHandler*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG count = --refCount;
        if (!count) delete this;
        return count;
    }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* /*sender*/,
                                     ICoreWebView2NavigationCompletedEventArgs* args) override {
        if (state && !state->destroying && !state->ignoreEvents && args) {
            BOOL success = FALSE;
            COREWEBVIEW2_WEB_ERROR_STATUS status = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
            args->get_IsSuccess(&success);
            args->get_WebErrorStatus(&status);
            state->onNavigationCompleted(success != FALSE, static_cast<int>(status));
        }
        return S_OK;
    }
};

struct ProcessFailedHandler final : ICoreWebView2ProcessFailedEventHandler {
    ULONG refCount = 1;
    std::shared_ptr<WebViewTexture::State> state;

    explicit ProcessFailedHandler(std::shared_ptr<WebViewTexture::State> s)
        : state(std::move(s)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, kIID_ProcessFailedHandler)) {
            *ppv = static_cast<ICoreWebView2ProcessFailedEventHandler*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG count = --refCount;
        if (!count) delete this;
        return count;
    }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* /*sender*/,
                                     ICoreWebView2ProcessFailedEventArgs* args) override {
        if (state && !state->destroying && !state->ignoreEvents && args) {
            COREWEBVIEW2_PROCESS_FAILED_KIND kind =
                COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED;
            args->get_ProcessFailedKind(&kind);
            state->onProcessFailed(static_cast<int>(kind));
        }
        return S_OK;
    }
};

}  // namespace

// --- State implementation ---------------------------------------------------

bool WebViewTexture::State::createDevice(QString* errorOut) {
    D3D_FEATURE_LEVEL level{};
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                   D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                   D3D11_SDK_VERSION, &d3dDevice, &level, &d3dContext);
    if (FAILED(hr) || !d3dDevice) {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                               D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                               D3D11_SDK_VERSION, &d3dDevice, &level, &d3dContext);
    }
    if (FAILED(hr) || !d3dDevice) {
        if (errorOut) *errorOut = QStringLiteral("D3D11CreateDevice failed ") + hrString(hr);
        return false;
    }
    IDXGIDevice* dxgiDevice = nullptr;
    hr = d3dDevice->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&dxgiDevice));
    if (FAILED(hr) || !dxgiDevice) {
        if (errorOut) *errorOut = QStringLiteral("IDXGIDevice unavailable ") + hrString(hr);
        return false;
    }
    IInspectable* inspectable = nullptr;
    hr = CreateDirect3D11DeviceFromDXGIDevice(dxgiDevice, &inspectable);
    dxgiDevice->Release();
    if (FAILED(hr) || !inspectable) {
        if (errorOut) *errorOut = QStringLiteral("CreateDirect3D11DeviceFromDXGIDevice failed ") +
                                  hrString(hr);
        return false;
    }
    winrtDevice = reinterpret_cast<IDirect3DDevice*>(inspectable);
    return true;
}

bool WebViewTexture::State::createCompositor(QString* errorOut) {
    IActivationFactory* factory = nullptr;
    HRESULT hr = activateWinRt(L"Windows.UI.Composition.Compositor", kIID_IActivationFactory,
                               &factory);
    if (FAILED(hr) || !factory) {
        if (errorOut) *errorOut = QStringLiteral("Compositor activation failed ") + hrString(hr);
        return false;
    }
    IInspectable* instance = nullptr;
    hr = factory->ActivateInstance(&instance);
    factory->Release();
    if (FAILED(hr) || !instance) {
        if (errorOut) *errorOut = QStringLiteral("Compositor instance failed ") + hrString(hr);
        return false;
    }
    hr = instance->QueryInterface(kIID_ICompositor, reinterpret_cast<void**>(&compositor));
    instance->Release();
    if (FAILED(hr) || !compositor) {
        if (errorOut) *errorOut = QStringLiteral("ICompositor unavailable ") + hrString(hr);
        return false;
    }
    IContainerVisual* container = nullptr;
    hr = compositor->CreateContainerVisual(&container);
    if (FAILED(hr) || !container) {
        if (errorOut) *errorOut = QStringLiteral("CreateContainerVisual failed ") + hrString(hr);
        return false;
    }
    hr = container->QueryInterface(kIID_IVisual, reinterpret_cast<void**>(&rootVisual));
    container->Release();
    if (FAILED(hr) || !rootVisual) {
        if (errorOut) *errorOut = QStringLiteral("IVisual unavailable ") + hrString(hr);
        return false;
    }
    rootVisual->put_IsVisible(1);
    rootVisual->put_Size(Vector2{static_cast<float>(width), static_cast<float>(height)});
    return true;
}

void WebViewTexture::State::cleanupInit() {
    safeRelease(webview);
    safeRelease(controller);
    safeRelease(compController);
    safeRelease(env3);
    safeRelease(env);
    releaseCapture();
    safeRelease(rootVisual);
    safeRelease(compositor);
    safeRelease(winrtDevice);
    safeRelease(d3dContext);
    safeRelease(d3dDevice);
    if (hwnd) {
        DestroyWindow(hwnd);
        hwnd = nullptr;
    }
}

bool WebViewTexture::State::init(const Options& options, QString* errorOut) {
    requireSandbox = qEnvironmentVariableIntValue("QFLUTTER_WEBVIEW2_REQUIRE_SANDBOX") != 0;
    extraBrowserArgs = qEnvironmentVariable("QFLUTTER_WEBVIEW2_BROWSER_ARGS").trimmed();
    const bool forcedNoSandbox = qEnvironmentVariableIntValue("QFLUTTER_WEBVIEW2_NO_SANDBOX") != 0;

    if (!ensureWinRt(errorOut)) return false;
    if (!textures) {
        if (errorOut) *errorOut = QStringLiteral("TextureManager is not available");
        return false;
    }
    if (!createEnvFunction(errorOut)) return false;
    if (options.width <= 0 || options.height <= 0) {
        if (errorOut) *errorOut = QStringLiteral("Invalid WebView texture size");
        return false;
    }

    width = options.width;
    height = options.height;
    if (!options.html.isEmpty()) {
        pendingNavigate = true;
        pendingIsHtml = true;
        pendingTarget = options.html;
    } else if (!options.url.isEmpty()) {
        pendingNavigate = true;
        pendingIsHtml = false;
        pendingTarget = options.url;
    }

    ensureDispatcherQueue();
    hwnd = createHostWindow(width, height);
    if (!hwnd) {
        if (errorOut) *errorOut = QStringLiteral("CreateWindowEx failed for WebView host window");
        return false;
    }
    if (!createDevice(errorOut) || !createCompositor(errorOut)) {
        cleanupInit();
        return false;
    }

    textureId = textures->createTexture(width, height);
    if (textureId < 0) {
        cleanupInit();
        if (errorOut) {
            *errorOut = QStringLiteral("TEXTURE_CREATE_FAILED: engine not running or invalid size");
        }
        return false;
    }

    fpsTimer.start();
    noSandbox = forcedNoSandbox;
    retriedNoSandbox = false;
    sandboxFallback = false;
    if (!forcedNoSandbox && g_noSandboxSticky) {
        // A previous texture already proved the sandboxed renderer cannot run.
        noSandbox = true;
        retriedNoSandbox = true;
        sandboxFallback = true;
    }
    logI(kPlatform) << "webview texture" << textureId << "created" << width << "x" << height;
    startEnvironment(noSandbox);
    return true;
}

void WebViewTexture::State::startEnvironment(bool useNoSandbox) {
    if (destroying) return;
    CreateEnvFn createEnv = g_loader.createEnv;
    if (!createEnv) {
        fail(QStringLiteral("WEBVIEW2_LOADER_MISSING"),
             QStringLiteral("WebView2Loader.dll is not available"));
        return;
    }

    QStringList args;
    if (!extraBrowserArgs.isEmpty()) args << extraBrowserArgs;
    if (useNoSandbox || qEnvironmentVariableIntValue("QFLUTTER_WEBVIEW2_NO_SANDBOX") != 0) {
        args << QStringLiteral("--no-sandbox");
    }
    const QString argString = args.join(QLatin1Char(' '));
    const std::wstring argWide = argString.toStdWString();
    // WebView2Loader reads this variable from the Win32 environment block when
    // an environment is created. Keep it in sync with the current request.
    SetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS",
                            argString.isEmpty() ? nullptr : argWide.c_str());

    // The sandbox fallback runs in its own user data folder: WebView2 reuses a
    // browser process that is already running for the same folder, and that
    // process would ignore the new --no-sandbox argument.
    const bool fallbackDir = retriedNoSandbox || g_noSandboxSticky;
    const QString userDataDir =
        QDir(QDir::tempPath())
            .filePath(fallbackDir ? QStringLiteral("QFlutterWebView2-nosandbox")
                                  : QStringLiteral("QFlutterWebView2"));
    QDir().mkpath(userDataDir);
    const std::wstring userDataWide = userDataDir.toStdWString();

    auto* handler = new EnvCompletedHandler(shared_from_this());
    const HRESULT hr = createEnv(nullptr, userDataWide.c_str(), nullptr, handler);
    handler->Release();
    if (FAILED(hr)) {
        fail(QStringLiteral("WEBVIEW2_ENV_FAILED"), QStringLiteral("CreateEnvironment: ") + hrString(hr));
        return;
    }
    logI(kPlatform) << "webview texture" << textureId << "environment creating (browser args:"
                    << (argString.isEmpty() ? QStringLiteral("<default>") : argString) << ")";
}

void WebViewTexture::State::onEnvCreated(HRESULT hr, ICoreWebView2Environment* environment) {
    if (destroying) return;
    if (FAILED(hr) || !environment) {
        fail(QStringLiteral("WEBVIEW2_ENV_FAILED"), QStringLiteral("EnvironmentCompleted: ") + hrString(hr));
        return;
    }
    env = environment;
    env->AddRef();
    LPWSTR version = nullptr;
    if (SUCCEEDED(env->get_BrowserVersionString(&version)) && version) {
        browserVersion = QString::fromWCharArray(version);
        CoTaskMemFree(version);
    }
    if (FAILED(env->QueryInterface(kIID_ICoreWebView2Environment3,
                                   reinterpret_cast<void**>(&env3))) ||
        !env3) {
        fail(QStringLiteral("WEBVIEW2_ENV_FAILED"),
             QStringLiteral("ICoreWebView2Environment3 is unavailable"));
        return;
    }
    auto* handler = new CompControllerCompletedHandler(shared_from_this());
    hr = env3->CreateCoreWebView2CompositionController(hwnd, handler);
    handler->Release();
    if (FAILED(hr)) {
        fail(QStringLiteral("WEBVIEW2_CONTROLLER_FAILED"),
             QStringLiteral("CreateCoreWebView2CompositionController: ") + hrString(hr));
    }
}

void WebViewTexture::State::onControllerCreated(
    HRESULT hr, ICoreWebView2CompositionController* compositionController) {
    if (destroying || ignoreEvents) return;
    if (FAILED(hr) || !compositionController) {
        fail(QStringLiteral("WEBVIEW2_CONTROLLER_FAILED"),
             QStringLiteral("CompositionControllerCompleted: ") + hrString(hr));
        return;
    }
    compController = compositionController;
    compController->AddRef();

    hr = compController->QueryInterface(kIID_ICoreWebView2Controller,
                                        reinterpret_cast<void**>(&controller));
    if (FAILED(hr) || !controller) {
        fail(QStringLiteral("WEBVIEW2_CONTROLLER_FAILED"),
             QStringLiteral("ICoreWebView2Controller unavailable ") + hrString(hr));
        return;
    }
    controller->put_IsVisible(TRUE);
    RECT bounds{0, 0, width, height};
    controller->put_Bounds(bounds);
    // Render at 1:1 device pixels: bounds are raw pixels and the rasterization
    // scale is pinned to 1 so CSS pixels map directly to captured pixels.
    ICoreWebView2Controller3* controller3 = nullptr;
    if (SUCCEEDED(controller->QueryInterface(kIID_ICoreWebView2Controller3,
                                             reinterpret_cast<void**>(&controller3))) &&
        controller3) {
        controller3->put_ShouldDetectMonitorScaleChanges(FALSE);
        controller3->put_RasterizationScale(1.0);
        controller3->put_BoundsMode(COREWEBVIEW2_BOUNDS_MODE_USE_RAW_PIXELS);
        controller3->Release();
    }

    hr = controller->get_CoreWebView2(&webview);
    if (FAILED(hr) || !webview) {
        fail(QStringLiteral("WEBVIEW2_CONTROLLER_FAILED"),
             QStringLiteral("get_CoreWebView2 failed ") + hrString(hr));
        return;
    }
    ICoreWebView2Settings* settings = nullptr;
    if (SUCCEEDED(webview->get_Settings(&settings)) && settings) {
        settings->put_IsStatusBarEnabled(FALSE);
        settings->put_AreDefaultContextMenusEnabled(FALSE);
        settings->put_IsZoomControlEnabled(FALSE);
        settings->Release();
    }

    EventRegistrationToken token{};
    {
        auto* h = new NavStartingHandler(shared_from_this());
        webview->add_NavigationStarting(h, &token);
        h->Release();
    }
    {
        auto* h = new NavCompletedHandler(shared_from_this());
        webview->add_NavigationCompleted(h, &token);
        h->Release();
    }
    {
        auto* h = new ProcessFailedHandler(shared_from_this());
        webview->add_ProcessFailed(h, &token);
        h->Release();
    }

    hr = compController->put_RootVisualTarget(rootVisual);
    if (FAILED(hr)) {
        logW(kPlatform) << "webview texture" << textureId << "put_RootVisualTarget failed"
                        << hrString(hr);
    }

    controllerReady = true;
    logI(kPlatform) << "webview texture" << textureId << "webview ready (browser"
                    << (browserVersion.isEmpty() ? QStringLiteral("?") : browserVersion) << ")";
    setupCapture();
    navigatePending();
}

void WebViewTexture::State::setupCapture() {
    if (destroying || item || pool) return;
    IGraphicsCaptureItemStatics* itemStatics = nullptr;
    HRESULT hr = activateWinRt(L"Windows.Graphics.Capture.GraphicsCaptureItem",
                               kIID_IGraphicsCaptureItemStatics, &itemStatics);
    if (FAILED(hr) || !itemStatics) {
        fail(QStringLiteral("CAPTURE_INIT_FAILED"),
             QStringLiteral("GraphicsCaptureItem statics: ") + hrString(hr));
        return;
    }
    hr = itemStatics->CreateFromVisual(rootVisual, &item);
    itemStatics->Release();
    if (FAILED(hr) || !item) {
        fail(QStringLiteral("CAPTURE_INIT_FAILED"),
             QStringLiteral("CreateFromVisual: ") + hrString(hr));
        return;
    }
    SizeInt32 itemSize{};
    item->get_Size(&itemSize);
    const SizeInt32 poolSize = (itemSize.Width > 0 && itemSize.Height > 0)
                                   ? itemSize
                                   : SizeInt32{width, height};

    IDirect3D11CaptureFramePoolStatics* poolStatics = nullptr;
    hr = activateWinRt(L"Windows.Graphics.Capture.Direct3D11CaptureFramePool",
                       kIID_IDirect3D11CaptureFramePoolStatics, &poolStatics);
    if (FAILED(hr) || !poolStatics) {
        fail(QStringLiteral("CAPTURE_INIT_FAILED"),
             QStringLiteral("FramePool statics: ") + hrString(hr));
        return;
    }
    // Prefer RGBA8 (matches Flutter's RGBA8888 upload directly); fall back to
    // BGRA8 and swizzle during readback when the runtime only offers BGRA.
    pixelFormat = 28;
    poolBgra = false;
    hr = poolStatics->Create(winrtDevice, 28, 2, poolSize, &pool);
    if (FAILED(hr) || !pool) {
        pixelFormat = 87;
        poolBgra = true;
        hr = poolStatics->Create(winrtDevice, 87, 2, poolSize, &pool);
    }
    poolStatics->Release();
    if (FAILED(hr) || !pool) {
        fail(QStringLiteral("CAPTURE_INIT_FAILED"),
             QStringLiteral("FramePool create: ") + hrString(hr));
        return;
    }
    poolW = poolSize.Width;
    poolH = poolSize.Height;

    hr = pool->CreateCaptureSession(item, &session);
    if (FAILED(hr) || !session) {
        fail(QStringLiteral("CAPTURE_INIT_FAILED"),
             QStringLiteral("CreateCaptureSession: ") + hrString(hr));
        return;
    }
    hr = session->StartCapture();
    if (FAILED(hr)) {
        fail(QStringLiteral("CAPTURE_INIT_FAILED"),
             QStringLiteral("StartCapture: ") + hrString(hr));
        return;
    }
    logI(kPlatform) << "webview texture" << textureId << "capture started" << poolW << "x"
                    << poolH << (poolBgra ? "BGRA8" : "RGBA8")
                    << "(Windows.Graphics.Capture from visual)";
}

void WebViewTexture::State::releaseCapture() {
    safeRelease(session);
    safeRelease(pool);
    safeRelease(item);
    safeRelease(staging);
    stagingW = 0;
    stagingH = 0;
    poolW = 0;
    poolH = 0;
}

void WebViewTexture::State::teardownController() {
    if (controller) controller->Close();
    safeRelease(webview);
    safeRelease(controller);
    safeRelease(compController);
    safeRelease(env3);
    safeRelease(env);
    controllerReady = false;
    navigating = false;
    ready = false;
}

void WebViewTexture::State::navigatePending() {
    if (destroying || !controllerReady || !webview || !pendingNavigate) return;
    const bool isHtml = pendingIsHtml;
    const QString target = pendingTarget;
    pendingNavigate = false;
    navigating = true;
    navStartMs = nowMs();
    ready = false;
    error.clear();
    errorDetail.clear();
    const std::wstring wide = target.toStdWString();
    const HRESULT hr = isHtml ? webview->NavigateToString(wide.c_str())
                              : webview->Navigate(wide.c_str());
    if (FAILED(hr)) {
        navigating = false;
        fail(QStringLiteral("NAVIGATION_FAILED"), QStringLiteral("Navigate call failed ") + hrString(hr));
        return;
    }
    logD(kPlatform) << "webview texture" << textureId << "navigating" << (isHtml ? "html" : "url")
                    << (isHtml ? qint64(target.size()) : 0) << (isHtml ? QStringLiteral("chars") : target);
}

void WebViewTexture::State::requestLoad(bool isHtml, const QString& target) {
    if (destroying) return;
    pendingNavigate = true;
    pendingIsHtml = isHtml;
    pendingTarget = target;
    if (controllerReady) {
        navigatePending();
    } else {
        error.clear();
        errorDetail.clear();
    }
}

void WebViewTexture::State::onNavigationStarting() {
    navigating = true;
    navStartMs = nowMs();
    ready = false;
}

void WebViewTexture::State::onNavigationCompleted(bool ok, int webErrorStatus) {
    navigating = false;
    if (ok) {
        ready = true;
        error.clear();
        errorDetail.clear();
        logI(kPlatform) << "webview texture" << textureId << "ready (browser"
                        << (browserVersion.isEmpty() ? QStringLiteral("?") : browserVersion)
                        << ", capture" << poolW << "x" << poolH << ")";
        return;
    }
    if (canRetryWithoutSandbox()) {
        retryWithoutSandbox();
        return;
    }
    fail(QStringLiteral("NAVIGATION_FAILED"),
         QStringLiteral("WebView2 WebErrorStatus=%1").arg(webErrorStatus));
}

void WebViewTexture::State::onProcessFailed(int processFailedKind) {
    if (canRetryWithoutSandbox()) {
        retryWithoutSandbox();
        return;
    }
    fail(QStringLiteral("RENDERER_FAILED"),
         QStringLiteral("WebView2 ProcessFailedKind=%1").arg(processFailedKind));
}

bool WebViewTexture::State::canRetryWithoutSandbox() const {
    return !noSandbox && !retriedNoSandbox && !requireSandbox && extraBrowserArgs.isEmpty();
}

void WebViewTexture::State::retryWithoutSandbox() {
    logW(kPlatform) << "webview texture" << textureId
                    << "navigation did not commit (WebView2 renderer failed to start?); "
                       "retrying once with --no-sandbox";
    retriedNoSandbox = true;
    sandboxFallback = true;
    noSandbox = true;
    g_noSandboxSticky = true;
    error.clear();
    errorDetail.clear();
    navigating = false;
    ignoreEvents = true;
    teardownController();
    ignoreEvents = false;
    // A controller talks to the HWND it was created for and Close() completes
    // asynchronously, so hand the new environment a fresh host window.
    if (hwnd) {
        DestroyWindow(hwnd);
        hwnd = nullptr;
    }
    hwnd = createHostWindow(width, height);
    if (!hwnd) {
        fail(QStringLiteral("WEBVIEW2_CONTROLLER_FAILED"),
             QStringLiteral("CreateWindowEx failed for WebView2 host window (retry)"));
        return;
    }
    // The failed navigation consumed pendingNavigate; queue it again so the
    // new controller loads the original HTML/URL.
    pendingNavigate = true;
    startEnvironment(true);
}

void WebViewTexture::State::fail(const QString& code, const QString& detail) {
    if (destroying) return;
    if (error == code && errorDetail == detail) return;
    error = code;
    errorDetail = detail;
    ready = false;
    navigating = false;
    logW(kPlatform) << "webview texture" << textureId << "error" << code << detail;
}

void WebViewTexture::State::processFrame(IDirect3D11CaptureFrame* frame) {
    IDirect3DSurface* surface = nullptr;
    if (FAILED(frame->get_Surface(&surface)) || !surface) return;
    IDirect3DDxgiInterfaceAccess* access = nullptr;
    if (SUCCEEDED(surface->QueryInterface(kIID_IDxgiInterfaceAccess,
                                          reinterpret_cast<void**>(&access))) &&
        access) {
        ID3D11Texture2D* texture = nullptr;
        if (SUCCEEDED(access->GetInterface(kIID_ID3D11Texture2D,
                                           reinterpret_cast<void**>(&texture))) &&
            texture) {
            D3D11_TEXTURE2D_DESC desc{};
            texture->GetDesc(&desc);
            const int w = static_cast<int>(desc.Width);
            const int h = static_cast<int>(desc.Height);
            if (w > 0 && h > 0 && w <= 8192 && h <= 8192) {
                if (!staging || stagingW != w || stagingH != h) {
                    safeRelease(staging);
                    D3D11_TEXTURE2D_DESC stagingDesc = desc;
                    stagingDesc.Usage = D3D11_USAGE_STAGING;
                    stagingDesc.BindFlags = 0;
                    stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                    stagingDesc.MiscFlags = 0;
                    if (SUCCEEDED(d3dDevice->CreateTexture2D(&stagingDesc, nullptr,
                                                             &staging))) {
                        stagingW = w;
                        stagingH = h;
                    } else {
                        safeRelease(staging);
                    }
                }
                if (staging) {
                    QElapsedTimer clock;
                    clock.start();
                    d3dContext->CopyResource(staging, texture);
                    D3D11_MAPPED_SUBRESOURCE mapped{};
                    const HRESULT mapHr =
                        d3dContext->Map(staging, 0, D3D11_MAP_READ, 0, &mapped);
                    if (SUCCEEDED(mapHr) && mapped.pData) {
                        const qsizetype rowBytes = static_cast<qsizetype>(w) * 4;
                        QByteArray pixels;
                        pixels.resize(rowBytes * h);
                        uint8_t* dst = reinterpret_cast<uint8_t*>(pixels.data());
                        const uint8_t* src = static_cast<const uint8_t*>(mapped.pData);
                        if (!poolBgra) {
                            for (int y = 0; y < h; ++y) {
                                memcpy(dst + static_cast<qsizetype>(y) * rowBytes,
                                       src + static_cast<size_t>(y) * mapped.RowPitch,
                                       static_cast<size_t>(rowBytes));
                            }
                        } else {
                            // BGRA8 -> RGBA8 swizzle while packing.
                            for (int y = 0; y < h; ++y) {
                                const uint8_t* row =
                                    src + static_cast<size_t>(y) * mapped.RowPitch;
                                uint8_t* out = dst + static_cast<qsizetype>(y) * rowBytes;
                                for (int x = 0; x < w; ++x) {
                                    const uint8_t* p = row + x * 4;
                                    out[x * 4 + 0] = p[2];
                                    out[x * 4 + 1] = p[1];
                                    out[x * 4 + 2] = p[0];
                                    out[x * 4 + 3] = p[3];
                                }
                            }
                        }
                        d3dContext->Unmap(staging, 0);
                        lastReadbackUs = clock.nsecsElapsed() / 1000;
                        averageReadbackUs = averageReadbackUs <= 0.0
                                                ? static_cast<double>(lastReadbackUs)
                                                : averageReadbackUs * 0.9 +
                                                      static_cast<double>(lastReadbackUs) * 0.1;
                        if (textures &&
                            textures->submitRgbaFrame(textureId, w, h, std::move(pixels))) {
                            ++framesSubmitted;
                            ++fpsCounter;
                        }
                    }
                }
            }
            texture->Release();
        }
        access->Release();
    }
    surface->Release();
}

void WebViewTexture::State::pump() {
    if (destroying) return;

    // Navigation watchdog: if the sandboxed WebView2 renderer never commits
    // (observed in restricted environments), retry once without the sandbox.
    if (controllerReady && navigating && navStartMs > 0 && nowMs() - navStartMs > 3500) {
        if (canRetryWithoutSandbox()) {
            retryWithoutSandbox();
            if (destroying) return;
        } else if (error.isEmpty()) {
            navigating = false;
            fail(QStringLiteral("NAVIGATION_TIMEOUT"),
                 QStringLiteral("Navigation did not complete within 3500 ms"));
        }
    }

    if (pool) {
        // Keep draining the pool even before the first navigation completes so
        // Windows.Graphics.Capture keeps producing frames.
        for (int i = 0; i < 3; ++i) {
            IDirect3D11CaptureFrame* frame = nullptr;
            if (FAILED(pool->TryGetNextFrame(&frame)) || !frame) break;
            ++poolFrames;
            if (ready && error.isEmpty()) processFrame(frame);
            frame->Release();
        }
    }

    if (fpsTimer.isValid()) {
        const qint64 elapsed = fpsTimer.elapsed();
        if (elapsed >= 1000) {
            measuredFps = fpsCounter * 1000.0 / static_cast<double>(elapsed);
            fpsCounter = 0;
            fpsTimer.restart();
        }
    }
}

void WebViewTexture::State::sendMouse(int kind, int x, int y, int wheelDelta) {
    if (destroying || !compController || !controllerReady) return;
    const int clampedX = std::max(0, std::min(x, width - 1));
    const int clampedY = std::max(0, std::min(y, height - 1));

    COREWEBVIEW2_MOUSE_EVENT_KIND eventKind = COREWEBVIEW2_MOUSE_EVENT_KIND_MOVE;
    switch (kind) {
        case 0: eventKind = COREWEBVIEW2_MOUSE_EVENT_KIND_MOVE; break;
        case 1: eventKind = COREWEBVIEW2_MOUSE_EVENT_KIND_LEAVE; break;
        case 2:
            eventKind = COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_DOWN;
            mouseLeft = true;
            break;
        case 3:
            eventKind = COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_UP;
            mouseLeft = false;
            break;
        case 4:
            eventKind = COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_DOWN;
            mouseRight = true;
            break;
        case 5:
            eventKind = COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_UP;
            mouseRight = false;
            break;
        case 6:
            eventKind = COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_DOWN;
            mouseMiddle = true;
            break;
        case 7:
            eventKind = COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_UP;
            mouseMiddle = false;
            break;
        case 8: eventKind = COREWEBVIEW2_MOUSE_EVENT_KIND_WHEEL; break;
        default: return;
    }

    UINT32 virtualKeys = 0;
    if (mouseLeft) virtualKeys |= COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_LEFT_BUTTON;
    if (mouseRight) virtualKeys |= COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_RIGHT_BUTTON;
    if (mouseMiddle) virtualKeys |= COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_MIDDLE_BUTTON;

    UINT32 mouseData = 0;
    if (kind == 8) {
        const int delta = std::max(-32768, std::min(wheelDelta, 32767));
        mouseData = static_cast<UINT32>(static_cast<UINT16>(delta)) << 16;
    }
    POINT point{clampedX, clampedY};
    compController->SendMouseInput(eventKind,
                                   static_cast<COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS>(virtualKeys),
                                   mouseData, point);
}

void WebViewTexture::State::shutdown() {
    if (destroying) return;
    destroying = true;
    logI(kPlatform) << "webview texture" << textureId << "destroying";
    releaseCapture();
    ignoreEvents = true;
    teardownController();
    ignoreEvents = false;
    safeRelease(rootVisual);
    safeRelease(compositor);
    safeRelease(winrtDevice);
    safeRelease(d3dContext);
    safeRelease(d3dDevice);
    if (hwnd) {
        DestroyWindow(hwnd);
        hwnd = nullptr;
    }
    if (textures && textureId >= 0) {
        textures->destroyTexture(textureId);
    }
    textureId = -1;
    ready = false;
    logI(kPlatform) << "webview texture destroyed";
}

#endif  // Q_OS_WIN

// ---------------------------------------------------------------------------
// WebViewTexture facade
// ---------------------------------------------------------------------------

WebViewTexture::WebViewTexture(TextureManager* textures, QObject* parent)
    : QObject(parent), m_textures(textures) {}

WebViewTexture::~WebViewTexture() {
    shutdown();
}

bool WebViewTexture::start(const Options& options, int64_t* textureIdOut, QString* errorOut) {
    if (m_state) {
        if (errorOut) *errorOut = QStringLiteral("WebViewTexture already started");
        return false;
    }
#if defined(Q_OS_WIN)
    auto state = std::make_shared<State>();
    state->textures = m_textures;
    QString error;
    if (!state->init(options, &error)) {
        if (errorOut) *errorOut = error;
        return false;
    }
    m_state = state;
    m_pumpTimer = new QTimer(this);
    m_pumpTimer->setTimerType(Qt::PreciseTimer);
    m_pumpTimer->setInterval(4);
    connect(m_pumpTimer, &QTimer::timeout, this, [this]() {
        if (m_state) m_state->pump();
    });
    m_pumpTimer->start();
    if (textureIdOut) *textureIdOut = m_state->textureId;
    return true;
#else
    Q_UNUSED(options);
    Q_UNUSED(textureIdOut);
    if (errorOut) *errorOut = QStringLiteral("UNSUPPORTED_PLATFORM");
    return false;
#endif
}

bool WebViewTexture::isValid() const {
#if defined(Q_OS_WIN)
    return m_state && !m_state->destroying;
#else
    return false;
#endif
}

void WebViewTexture::loadUrl(const QString& url) {
#if defined(Q_OS_WIN)
    if (m_state) m_state->requestLoad(false, url);
#else
    Q_UNUSED(url);
#endif
}

void WebViewTexture::loadHtml(const QString& html) {
#if defined(Q_OS_WIN)
    if (m_state) m_state->requestLoad(true, html);
#else
    Q_UNUSED(html);
#endif
}

void WebViewTexture::sendMouse(int kind, int x, int y, int wheelDelta) {
#if defined(Q_OS_WIN)
    if (m_state) m_state->sendMouse(kind, x, y, wheelDelta);
#else
    Q_UNUSED(kind);
    Q_UNUSED(x);
    Q_UNUSED(y);
    Q_UNUSED(wheelDelta);
#endif
}

void WebViewTexture::shutdown() {
    if (m_pumpTimer) {
        m_pumpTimer->stop();
        delete m_pumpTimer;
        m_pumpTimer = nullptr;
    }
    if (m_state) {
#if defined(Q_OS_WIN)
        m_state->shutdown();
#endif
        m_state.reset();
    }
}

WebViewTexture::Info WebViewTexture::info() const {
    Info out;
#if defined(Q_OS_WIN)
    if (!m_state) return out;
    const State& s = *m_state;
    out.textureId = s.textureId;
    out.width = s.width;
    out.height = s.height;
    out.ready = s.ready;
    out.error = s.error;
    out.errorDetail = s.errorDetail;
    out.browserVersion = s.browserVersion;
    out.sandboxFallback = s.sandboxFallback;
    out.pixelFormat = s.pixelFormat;
    out.poolFrames = s.poolFrames;
    out.framesSubmitted = s.framesSubmitted;
    out.lastReadbackUs = s.lastReadbackUs;
    out.averageReadbackUs = s.averageReadbackUs;
    out.measuredFps = s.measuredFps;
#endif
    return out;
}
