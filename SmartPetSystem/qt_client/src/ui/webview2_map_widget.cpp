#include "webview2_map_widget.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <atomic>
#include <cstring>
#include <string>

#include <windows.h>
#include <objbase.h>
#include "WebView2.h"

namespace {

QString hrText(HRESULT hr)
{
    return QStringLiteral("0x%1").arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0'));
}

std::wstring toWide(const QString &value)
{
    return value.toStdWString();
}

QString toQString(PCWSTR value)
{
    if (!value)
        return QString();
    return QString::fromWCharArray(value);
}

template <typename Fn>
Fn loadProc(void *loader, const char *name)
{
    FARPROC proc = GetProcAddress(static_cast<HMODULE>(loader), name);
    Fn fn = nullptr;
    static_assert(sizeof(fn) == sizeof(proc), "function pointer size mismatch");
    std::memcpy(&fn, &proc, sizeof(fn));
    return fn;
}

HRESULT getRuntimeVersionFn(void *loader, LPWSTR *versionInfo)
{
    using GetVersionFn = HRESULT (STDAPICALLTYPE *)(PCWSTR, LPWSTR *);
    auto fn = loadProc<GetVersionFn>(loader, "GetAvailableCoreWebView2BrowserVersionString");
    if (!fn)
        return E_FAIL;
    return fn(nullptr, versionInfo);
}

} // namespace

class MapEnvironmentCreatedHandler final : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler
{
public:
    explicit MapEnvironmentCreatedHandler(WebView2MapWidget *owner)
        : m_owner(owner)
    {
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override
    {
        if (!ppv)
            return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown))
            *ppv = static_cast<IUnknown *>(this);
        else if (IsEqualIID(riid, IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler))
            *ppv = static_cast<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *>(this);
        else {
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG count = --m_refs;
        if (count == 0)
            delete this;
        return count;
    }

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT errorCode, ICoreWebView2Environment *result) override
    {
        QPointer<WebView2MapWidget> owner = m_owner;
        if (owner && !owner->isClosing())
            owner->onEnvironmentCreated(errorCode, result);
        return S_OK;
    }

private:
    std::atomic<ULONG> m_refs{1};
    QPointer<WebView2MapWidget> m_owner;
};

class MapControllerCreatedHandler final : public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler
{
public:
    explicit MapControllerCreatedHandler(WebView2MapWidget *owner)
        : m_owner(owner)
    {
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override
    {
        if (!ppv)
            return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown))
            *ppv = static_cast<IUnknown *>(this);
        else if (IsEqualIID(riid, IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler))
            *ppv = static_cast<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *>(this);
        else {
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG count = --m_refs;
        if (count == 0)
            delete this;
        return count;
    }

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT errorCode, ICoreWebView2Controller *result) override
    {
        QPointer<WebView2MapWidget> owner = m_owner;
        if (owner && !owner->isClosing())
            owner->onControllerCreated(errorCode, result);
        return S_OK;
    }

private:
    std::atomic<ULONG> m_refs{1};
    QPointer<WebView2MapWidget> m_owner;
};

class MapWebMessageHandler final : public ICoreWebView2WebMessageReceivedEventHandler
{
public:
    explicit MapWebMessageHandler(WebView2MapWidget *owner)
        : m_owner(owner)
    {
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override
    {
        if (!ppv)
            return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown))
            *ppv = static_cast<IUnknown *>(this);
        else if (IsEqualIID(riid, IID_ICoreWebView2WebMessageReceivedEventHandler))
            *ppv = static_cast<ICoreWebView2WebMessageReceivedEventHandler *>(this);
        else {
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG count = --m_refs;
        if (count == 0)
            delete this;
        return count;
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2 *sender, ICoreWebView2WebMessageReceivedEventArgs *args) override
    {
        Q_UNUSED(sender);
        QPointer<WebView2MapWidget> owner = m_owner;
        if (owner && !owner->isClosing() && args)
            owner->onWebMessage(args);
        return S_OK;
    }

private:
    std::atomic<ULONG> m_refs{1};
    QPointer<WebView2MapWidget> m_owner;
};

class MapNavigationCompletedHandler final : public ICoreWebView2NavigationCompletedEventHandler
{
public:
    explicit MapNavigationCompletedHandler(WebView2MapWidget *owner)
        : m_owner(owner)
    {
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override
    {
        if (!ppv)
            return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown))
            *ppv = static_cast<IUnknown *>(this);
        else if (IsEqualIID(riid, IID_ICoreWebView2NavigationCompletedEventHandler))
            *ppv = static_cast<ICoreWebView2NavigationCompletedEventHandler *>(this);
        else {
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG count = --m_refs;
        if (count == 0)
            delete this;
        return count;
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2 *sender, ICoreWebView2NavigationCompletedEventArgs *args) override
    {
        Q_UNUSED(sender);
        QPointer<WebView2MapWidget> owner = m_owner;
        if (owner && !owner->isClosing() && args) {
            BOOL success = FALSE;
            COREWEBVIEW2_WEB_ERROR_STATUS status = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
            args->get_IsSuccess(&success);
            args->get_WebErrorStatus(&status);
            owner->onNavigationCompleted(success ? S_OK : E_FAIL, static_cast<int>(status));
        }
        return S_OK;
    }

private:
    std::atomic<ULONG> m_refs{1};
    QPointer<WebView2MapWidget> m_owner;
};

class MapNavigationStartingHandler final : public ICoreWebView2NavigationStartingEventHandler
{
public:
    explicit MapNavigationStartingHandler(WebView2MapWidget *owner)
        : m_owner(owner)
    {
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override
    {
        if (!ppv)
            return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown))
            *ppv = static_cast<IUnknown *>(this);
        else if (IsEqualIID(riid, IID_ICoreWebView2NavigationStartingEventHandler))
            *ppv = static_cast<ICoreWebView2NavigationStartingEventHandler *>(this);
        else {
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG count = --m_refs;
        if (count == 0)
            delete this;
        return count;
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2 *sender, ICoreWebView2NavigationStartingEventArgs *args) override
    {
        Q_UNUSED(sender);
        QPointer<WebView2MapWidget> owner = m_owner;
        if (owner && !owner->isClosing() && args) {
            LPWSTR uri = nullptr;
            if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
                const QString target = toQString(uri);
                CoTaskMemFree(uri);
                if (!owner->allowNavigation(target)) {
                    qWarning().noquote() << "[WebView2] blocked external navigation:" << target;
                    args->put_Cancel(TRUE);
                }
            }
        }
        return S_OK;
    }

private:
    std::atomic<ULONG> m_refs{1};
    QPointer<WebView2MapWidget> m_owner;
};

class MapNewWindowRequestedHandler final : public ICoreWebView2NewWindowRequestedEventHandler
{
public:
    explicit MapNewWindowRequestedHandler(WebView2MapWidget *owner)
        : m_owner(owner)
    {
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override
    {
        if (!ppv)
            return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown))
            *ppv = static_cast<IUnknown *>(this);
        else if (IsEqualIID(riid, IID_ICoreWebView2NewWindowRequestedEventHandler))
            *ppv = static_cast<ICoreWebView2NewWindowRequestedEventHandler *>(this);
        else {
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG count = --m_refs;
        if (count == 0)
            delete this;
        return count;
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2 *sender, ICoreWebView2NewWindowRequestedEventArgs *args) override
    {
        Q_UNUSED(sender);
        Q_UNUSED(args);
        QPointer<WebView2MapWidget> owner = m_owner;
        if (owner && !owner->isClosing() && args) {
            qWarning().noquote() << "[WebView2] blocked new window request";
            args->put_Handled(TRUE);
        }
        return S_OK;
    }

private:
    std::atomic<ULONG> m_refs{1};
    QPointer<WebView2MapWidget> m_owner;
};

class MapPermissionRequestedHandler final : public ICoreWebView2PermissionRequestedEventHandler
{
public:
    explicit MapPermissionRequestedHandler(WebView2MapWidget *owner)
        : m_owner(owner)
    {
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override
    {
        if (!ppv)
            return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown))
            *ppv = static_cast<IUnknown *>(this);
        else if (IsEqualIID(riid, IID_ICoreWebView2PermissionRequestedEventHandler))
            *ppv = static_cast<ICoreWebView2PermissionRequestedEventHandler *>(this);
        else {
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG count = --m_refs;
        if (count == 0)
            delete this;
        return count;
    }

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2 *sender, ICoreWebView2PermissionRequestedEventArgs *args) override
    {
        Q_UNUSED(sender);
        QPointer<WebView2MapWidget> owner = m_owner;
        if (owner && !owner->isClosing() && args) {
            args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
        }
        return S_OK;
    }

private:
    std::atomic<ULONG> m_refs{1};
    QPointer<WebView2MapWidget> m_owner;
};

WebView2MapWidget::WebView2MapWidget(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_NativeWindow, true);
    setAttribute(Qt::WA_DontCreateNativeAncestors, false);
    setAutoFillBackground(true);
}

WebView2MapWidget::~WebView2MapWidget()
{
    shutdown();
}

bool WebView2MapWidget::initialize(const QString &resourceDir)
{
    if (m_initializing || m_ready)
        return true;
    m_closing = false;
    m_initializing = true;
    m_resourceDir = resourceDir;
    m_lastError.clear();

    const QString pageFile = QDir(m_resourceDir).filePath(QStringLiteral("map.html"));
    if (!QFileInfo::exists(pageFile)) {
        fail(QStringLiteral("地图本地页面不存在: %1").arg(pageFile));
        return false;
    }

    if (!m_comInitialized) {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (hr == S_OK || hr == S_FALSE) {
            m_comInitialized = true;
        } else if (hr == RPC_E_CHANGED_MODE) {
            qWarning().noquote() << "[WebView2] COM already initialized in a different threading mode; continuing without CoUninitialize";
        } else {
            fail(QStringLiteral("CoInitializeEx failed: %1").arg(hrText(hr)));
            return false;
        }
    }

    const QString loaderPath = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("WebView2Loader.dll"));
    m_loader = LoadLibraryW(toWide(loaderPath).c_str());
    if (!m_loader)
        m_loader = LoadLibraryW(L"WebView2Loader.dll");
    if (!m_loader) {
        fail(QStringLiteral("WebView2Loader.dll 加载失败 (GetLastError=%1) path=%2")
                 .arg(GetLastError()).arg(loaderPath));
        return false;
    }
    qInfo().noquote() << "[WebView2] WebView2Loader.dll loaded:" << loaderPath;

    using CreateEnvironmentFn = HRESULT (STDAPICALLTYPE *)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions *,
                                                           ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *);
    auto createEnvironment = loadProc<CreateEnvironmentFn>(m_loader, "CreateCoreWebView2EnvironmentWithOptions");
    if (!createEnvironment) {
        fail(QStringLiteral("CreateCoreWebView2EnvironmentWithOptions 导出符号不存在"));
        return false;
    }

    LPWSTR version = nullptr;
    const HRESULT versionHr = getRuntimeVersionFn(m_loader, &version);
    if (version) {
        m_runtimeVersion = toQString(version);
        CoTaskMemFree(version);
    }
    qInfo().noquote() << "[WebView2] runtime version query hr=" << hrText(versionHr)
                      << " version=" << (m_runtimeVersion.isEmpty() ? QStringLiteral("<none>") : m_runtimeVersion);
    if (FAILED(versionHr) || m_runtimeVersion.isEmpty()) {
        fail(QStringLiteral("未检测到 WebView2 Runtime (hr=%1)，请安装 Microsoft Edge WebView2 Evergreen Runtime").arg(hrText(versionHr)));
        return false;
    }

    QString userDataDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (userDataDir.isEmpty())
        userDataDir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("userdata"));
    userDataDir = QDir(userDataDir).filePath(QStringLiteral("WebView2UserData"));
    if (!QDir().mkpath(userDataDir)) {
        fail(QStringLiteral("无法创建 WebView2 用户数据目录: %1").arg(userDataDir));
        return false;
    }
    qInfo().noquote() << "[WebView2] user data dir:" << userDataDir;

    auto *handler = new MapEnvironmentCreatedHandler(this);
    const std::wstring userDataWide = toWide(userDataDir);
    const HRESULT hr = createEnvironment(nullptr, userDataWide.c_str(), nullptr, handler);
    handler->Release();
    qInfo().noquote() << "[WebView2] CreateCoreWebView2EnvironmentWithOptions returned " << hrText(hr);
    if (FAILED(hr)) {
        fail(QStringLiteral("CreateCoreWebView2EnvironmentWithOptions 失败: %1").arg(hrText(hr)));
        return false;
    }
    return true;
}

void WebView2MapWidget::onEnvironmentCreated(long hrValue, ICoreWebView2Environment *environment)
{
    const HRESULT hr = static_cast<HRESULT>(hrValue);
    qInfo().noquote() << "[WebView2] environment callback hr=" << hrText(hr);
    if (FAILED(hr) || !environment) {
        fail(QStringLiteral("WebView2 环境创建失败: %1").arg(hrText(hr)));
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(static_cast<quintptr>(winId()));
    auto *handler = new MapControllerCreatedHandler(this);
    const HRESULT controllerHr = environment->CreateCoreWebView2Controller(hwnd, handler);
    handler->Release();
    qInfo().noquote() << "[WebView2] CreateCoreWebView2Controller returned " << hrText(controllerHr);
    if (FAILED(controllerHr))
        fail(QStringLiteral("CreateCoreWebView2Controller 失败: %1").arg(hrText(controllerHr)));
}

void WebView2MapWidget::onControllerCreated(long hrValue, ICoreWebView2Controller *controller)
{
    const HRESULT hr = static_cast<HRESULT>(hrValue);
    qInfo().noquote() << "[WebView2] controller callback hr=" << hrText(hr);
    if (FAILED(hr) || !controller) {
        fail(QStringLiteral("WebView2 控制器创建失败: %1").arg(hrText(hr)));
        return;
    }

    m_controller = controller;
    m_controller->AddRef();

    HRESULT callHr = m_controller->get_CoreWebView2(&m_webview);
    if (FAILED(callHr) || !m_webview) {
        fail(QStringLiteral("get_CoreWebView2 失败: %1").arg(hrText(callHr)));
        return;
    }
    callHr = m_webview->get_Settings(&m_settings);
    if (SUCCEEDED(callHr) && m_settings) {
        m_settings->put_IsScriptEnabled(TRUE);
        m_settings->put_IsWebMessageEnabled(TRUE);
        m_settings->put_AreDevToolsEnabled(FALSE);
        m_settings->put_AreDefaultContextMenusEnabled(FALSE);
        m_settings->put_IsStatusBarEnabled(FALSE);
        m_settings->put_AreDefaultScriptDialogsEnabled(FALSE);
    }

    EventRegistrationToken token{};
    auto *messageHandler = new MapWebMessageHandler(this);
    callHr = m_webview->add_WebMessageReceived(messageHandler, &token);
    messageHandler->Release();
    qInfo().noquote() << "[WebView2] add_WebMessageReceived returned " << hrText(callHr);

    auto *navigationHandler = new MapNavigationCompletedHandler(this);
    callHr = m_webview->add_NavigationCompleted(navigationHandler, &token);
    navigationHandler->Release();

    auto *navigationStartingHandler = new MapNavigationStartingHandler(this);
    callHr = m_webview->add_NavigationStarting(navigationStartingHandler, &token);
    navigationStartingHandler->Release();

    auto *newWindowHandler = new MapNewWindowRequestedHandler(this);
    callHr = m_webview->add_NewWindowRequested(newWindowHandler, &token);
    newWindowHandler->Release();

    auto *permissionHandler = new MapPermissionRequestedHandler(this);
    callHr = m_webview->add_PermissionRequested(permissionHandler, &token);
    permissionHandler->Release();

    m_controller->put_IsVisible(isVisible() ? TRUE : FALSE);
    updateBounds();
    if (isVisible())
        m_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);

    QString targetUrl;
    ICoreWebView2_3 *webView3 = nullptr;
    if (SUCCEEDED(m_webview->QueryInterface(IID_ICoreWebView2_3, reinterpret_cast<void **>(&webView3))) && webView3) {
        const std::wstring folder = QDir::toNativeSeparators(m_resourceDir).toStdWString();
        const HRESULT mapHr = webView3->SetVirtualHostNameToFolderMapping(
            L"smartpet.local", folder.c_str(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
        webView3->Release();
        qInfo().noquote() << "[WebView2] SetVirtualHostNameToFolderMapping returned " << hrText(mapHr);
        if (SUCCEEDED(mapHr)) {
            m_useVirtualHost = true;
            targetUrl = QStringLiteral("https://smartpet.local/map.html");
        }
    }
    if (targetUrl.isEmpty()) {
        targetUrl = QUrl::fromLocalFile(QDir(m_resourceDir).filePath(QStringLiteral("map.html"))).toString();
        qInfo().noquote() << "[WebView2] virtual host unavailable, fallback to local file URL";
    }
    qInfo().noquote() << "[WebView2] Navigate:" << targetUrl;
    callHr = m_webview->Navigate(toWide(targetUrl).c_str());
    qInfo().noquote() << "[WebView2] Navigate returned " << hrText(callHr);

    m_ready = true;
    m_initializing = false;
    qInfo().noquote() << "[WebView2] CONTROLLER_READY";
    emit webViewReady();
}

bool WebView2MapWidget::allowNavigation(const QString &uri) const
{
    if (uri.startsWith(QStringLiteral("https://smartpet.local/"), Qt::CaseInsensitive))
        return true;
    if (uri.startsWith(QStringLiteral("file:"), Qt::CaseInsensitive)) {
        const QString localPage = QUrl::fromLocalFile(QDir(m_resourceDir).filePath(QStringLiteral("map.html"))).toString();
        if (uri == localPage)
            return true;
    }
    return uri == QStringLiteral("about:blank");
}

void WebView2MapWidget::onNavigationCompleted(long hrValue, int webErrorStatus)
{
    const bool success = SUCCEEDED(static_cast<HRESULT>(hrValue));
    qInfo().noquote() << "[WebView2] NAVIGATION_COMPLETED success=" << (success ? "true" : "false")
                      << " web_error_status=" << webErrorStatus;
    emit navigationCompleted(success, webErrorStatus);
    if (!success)
        fail(QStringLiteral("地图页面加载失败 (web_error_status=%1)").arg(webErrorStatus));
}

void WebView2MapWidget::onWebMessage(ICoreWebView2WebMessageReceivedEventArgs *args)
{
    LPWSTR raw = nullptr;
    const HRESULT hr = args->get_WebMessageAsJson(&raw);
    if (FAILED(hr) || !raw) {
        qWarning().noquote() << "[WebView2] get_WebMessageAsJson failed " << hrText(hr);
        return;
    }
    const QString json = toQString(raw);
    CoTaskMemFree(raw);

    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        qWarning().noquote() << "[WebView2] invalid JS message:" << json << "error=" << error.errorString();
        return;
    }
    const QJsonObject object = document.object();
    qInfo().noquote() << "[WebView2] JS_MESSAGE:" << QJsonDocument(object).toJson(QJsonDocument::Compact);
    emit webMessageReceived(object);
}

bool WebView2MapWidget::postJson(const QJsonObject &object)
{
    if (!m_webview || m_closing)
        return false;
    const QByteArray bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    const QString text = QString::fromUtf8(bytes);
    const HRESULT hr = m_webview->PostWebMessageAsJson(toWide(text).c_str());
    if (FAILED(hr)) {
        qWarning().noquote() << "[WebView2] PostWebMessageAsJson failed hr=" << hrText(hr);
        return false;
    }
    qInfo().noquote() << "[WebView2] QT_TO_JS:" << text.left(600);
    return true;
}

void WebView2MapWidget::updateBounds()
{
    if (!m_controller || m_closing)
        return;
    const HWND hwnd = reinterpret_cast<HWND>(static_cast<quintptr>(winId()));
    RECT rect{};
    if (!GetClientRect(hwnd, &rect)) {
        qWarning().noquote() << "[WebView2] GetClientRect failed";
        return;
    }
    m_controller->put_Bounds(rect);
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    emit boundsApplied(size(), QRect(rect.left, rect.top, width, height));
}

void WebView2MapWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_controller && !m_closing) {
        updateBounds();
        QTimer::singleShot(0, this, [this]() {
            if (!m_closing)
                updateBounds();
        });
    }
}

void WebView2MapWidget::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_controller && !m_closing) {
        m_controller->put_IsVisible(TRUE);
        updateBounds();
    }
}

void WebView2MapWidget::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    if (m_controller && !m_closing)
        m_controller->put_IsVisible(FALSE);
}

void WebView2MapWidget::fail(const QString &message)
{
    m_lastError = message;
    m_ready = false;
    m_initializing = false;
    qCritical().noquote() << "[WebView2][ERROR]" << message;
    releaseWebView();
    emit webViewFailed(message);
}

void WebView2MapWidget::releaseWebView()
{
    if (m_controller)
        m_controller->put_IsVisible(FALSE);
    if (m_settings) {
        m_settings->Release();
        m_settings = nullptr;
    }
    if (m_webview) {
        m_webview->Release();
        m_webview = nullptr;
    }
    if (m_controller) {
        m_controller->Close();
        m_controller->Release();
        m_controller = nullptr;
    }
    if (m_loader) {
        FreeLibrary(static_cast<HMODULE>(m_loader));
        m_loader = nullptr;
    }
    m_ready = false;
    m_initializing = false;
    m_useVirtualHost = false;
}

void WebView2MapWidget::shutdown()
{
    if (m_closing)
        return;
    m_closing = true;
    releaseWebView();
    if (m_comInitialized) {
        CoUninitialize();
        m_comInitialized = false;
    }
    qInfo().noquote() << "[WebView2] CLOSED_AND_RELEASED";
}
