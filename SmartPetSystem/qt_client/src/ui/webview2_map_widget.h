#pragma once

#include <QJsonObject>
#include <QPointer>
#include <QRect>
#include <QSize>
#include <QString>
#include <QWidget>

struct ICoreWebView2;
struct ICoreWebView2Controller;
struct ICoreWebView2Environment;
struct ICoreWebView2Settings;
struct ICoreWebView2WebMessageReceivedEventArgs;

// Qt Widgets host for the embedded WebView2 map page (adapted from the verified PoC).
// Loads WebView2Loader.dll dynamically, maps the local resource folder to smartpet.local,
// and exchanges JSON messages through PostWebMessageAsJson / WebMessageReceived.
class WebView2MapWidget : public QWidget
{
    Q_OBJECT
public:
    explicit WebView2MapWidget(QWidget *parent = nullptr);
    ~WebView2MapWidget() override;

    bool initialize(const QString &resourceDir);
    bool isReady() const { return m_controller != nullptr && m_webview != nullptr; }
    bool isInitializing() const { return m_initializing; }
    bool isClosing() const { return m_closing; }
    bool postJson(const QJsonObject &object);
    void shutdown();

    QString runtimeVersion() const { return m_runtimeVersion; }
    QString lastError() const { return m_lastError; }

signals:
    void webViewReady();
    void webMessageReceived(const QJsonObject &message);
    void webViewFailed(const QString &error);
    void navigationCompleted(bool success, int errorCode);
    void boundsApplied(const QSize &widgetSize, const QRect &bounds);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    friend class MapEnvironmentCreatedHandler;
    friend class MapControllerCreatedHandler;
    friend class MapWebMessageHandler;
    friend class MapNavigationCompletedHandler;
    friend class MapNavigationStartingHandler;
    friend class MapNewWindowRequestedHandler;
    friend class MapPermissionRequestedHandler;

    void onEnvironmentCreated(long hr, ICoreWebView2Environment *environment);
    void onControllerCreated(long hr, ICoreWebView2Controller *controller);
    void onWebMessage(ICoreWebView2WebMessageReceivedEventArgs *args);
    void onNavigationCompleted(long hr, int webErrorStatus);
    bool allowNavigation(const QString &uri) const;
    void updateBounds();
    void releaseWebView();
    void fail(const QString &message);

    QString m_resourceDir;
    QString m_runtimeVersion;
    QString m_lastError;

    void *m_loader = nullptr;
    ICoreWebView2Controller *m_controller = nullptr;
    ICoreWebView2 *m_webview = nullptr;
    ICoreWebView2Settings *m_settings = nullptr;

    bool m_comInitialized = false;
    bool m_initializing = false;
    bool m_ready = false;
    bool m_closing = false;
    bool m_useVirtualHost = false;
};
