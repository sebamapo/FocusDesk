#include "platform.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QDateTime>
#ifdef Q_OS_WIN
#include <windows.h>
#include <wtsapi32.h>
#endif

PlatformServices::PlatformServices(QObject* parent) : QObject(parent) {
    QCoreApplication::instance()->installNativeEventFilter(this);
}
PlatformServices::~PlatformServices() {
    QCoreApplication::instance()->removeNativeEventFilter(this);
#ifdef Q_OS_WIN
    if (window_) WTSUnRegisterSessionNotification(reinterpret_cast<HWND>(window_));
    if(rawInput_){RAWINPUTDEVICE devices[2]={{1,2,RIDEV_REMOVE,nullptr},{1,6,RIDEV_REMOVE,nullptr}};RegisterRawInputDevices(devices,2,sizeof(RAWINPUTDEVICE));}
#endif
}
void PlatformServices::registerWindow(quintptr handle) {
    window_ = handle;
#ifdef Q_OS_WIN
    WTSRegisterSessionNotification(reinterpret_cast<HWND>(handle), NOTIFY_FOR_THIS_SESSION);
    RAWINPUTDEVICE devices[2]={{1,2,RIDEV_INPUTSINK,reinterpret_cast<HWND>(handle)},{1,6,RIDEV_INPUTSINK,reinterpret_cast<HWND>(handle)}};
    rawInput_=RegisterRawInputDevices(devices,2,sizeof(RAWINPUTDEVICE))!=FALSE;
#endif
}
focusdesk::Observation PlatformServices::observe() const {
    focusdesk::Observation result;
#ifdef Q_OS_WIN
    LASTINPUTINFO last{sizeof(LASTINPUTINFO), 0};
    if (!GetLastInputInfo(&last)) return result;
    // DWORD subtraction handles wrapping 32-bit tick counts.
    result.idleMs = static_cast<DWORD>(GetTickCount() - last.dwTime);
    if (locked_ || suspended_) { result.state = "locked"; return result; }
    HWND foreground = GetForegroundWindow();
    if (!foreground) return result;
    DWORD pid = 0;
    GetWindowThreadProcessId(foreground, &pid);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return result;
    wchar_t path[32768];
    DWORD length = 32768;
    bool ok = QueryFullProcessImageNameW(process, 0, path, &length);
    CloseHandle(process);
    if (!ok) return result;
    auto filename = QString::fromWCharArray(path, static_cast<int>(length));
    result.key = filename.toLower();
    result.name = QFileInfo(filename).completeBaseName();
    result.state = "active";
    result.window=reinterpret_cast<quintptr>(foreground);result.processId=pid;
    if(captureTitles_){wchar_t title[1025]{};auto count=GetWindowTextW(foreground,title,1025);if(count>0)result.title=QString::fromWCharArray(title,count);}
#endif
    return result;
}
bool PlatformServices::minimizeRestricted(const focusdesk::Observation& observed)const{
    return intervene(observed,false);
}
bool PlatformServices::closeRestricted(const focusdesk::Observation& observed)const{return intervene(observed,true);}
bool PlatformServices::intervene(const focusdesk::Observation& observed,bool close)const{
#ifdef Q_OS_WIN
    auto target=reinterpret_cast<HWND>(observed.window);
    if(locked_||suspended_||observed.state!="active"||!target||!observed.processId||observed.key.isEmpty())return false;
    if(target==reinterpret_cast<HWND>(window_)||observed.processId==GetCurrentProcessId()||target==GetShellWindow()||target==GetDesktopWindow())return false;
    if(!IsWindow(target)||!IsWindowVisible(target)||IsIconic(target)||GetForegroundWindow()!=target)return false;
    DWORD pid=0;GetWindowThreadProcessId(target,&pid);if(pid!=observed.processId)return false;
    // Revalidate the executable identity as well as the HWND/PID before acting.
    auto current=observe();if(current.window!=observed.window||current.processId!=observed.processId||current.key!=observed.key||current.title!=observed.title)return false;
    if(GetForegroundWindow()!=target)return false;
    return close?PostMessageW(target,WM_CLOSE,0,0)!=FALSE:ShowWindowAsync(target,SW_MINIMIZE)!=FALSE;
#else
    Q_UNUSED(observed);Q_UNUSED(close);return false;
#endif
}
bool PlatformServices::nativeEventFilter(const QByteArray&, void* data, qintptr*) {
#ifdef Q_OS_WIN
    auto msg = static_cast<MSG*>(data);
    if(msg->message==WM_INPUT&&watchReturn_&&!locked_&&!suspended_){
        // No key code, mouse coordinates or raw payload is read or retained.
        watchReturn_=false;emit inputReturned(QDateTime::currentMSecsSinceEpoch());
    }
    if (msg->message == WM_WTSSESSION_CHANGE) {
        if (msg->wParam == WTS_SESSION_LOCK || msg->wParam == WTS_REMOTE_DISCONNECT || msg->wParam == WTS_CONSOLE_DISCONNECT) {
            locked_ = true; emit unavailable();
        } else if (msg->wParam == WTS_SESSION_UNLOCK || msg->wParam == WTS_REMOTE_CONNECT || msg->wParam == WTS_CONSOLE_CONNECT) locked_ = false;
    }
    if (msg->message == WM_POWERBROADCAST) {
        if (msg->wParam == PBT_APMSUSPEND) { suspended_ = true; emit unavailable(); }
        else if (msg->wParam == PBT_APMRESUMEAUTOMATIC || msg->wParam == PBT_APMRESUMESUSPEND) suspended_ = false;
    }
#else
    Q_UNUSED(data);
#endif
    return false;
}
