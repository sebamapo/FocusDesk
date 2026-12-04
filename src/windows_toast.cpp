#include "windows_toast.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QUrl>
#include <QUuid>
#include <QXmlStreamWriter>

QString timerToastXml(const QString& title,const QString& message,const QString& iconPath){
    QString xml;QXmlStreamWriter writer(&xml);
    writer.writeStartElement("toast");writer.writeAttribute("launch","focus-session");
    writer.writeStartElement("visual");writer.writeStartElement("binding");writer.writeAttribute("template","ToastGeneric");
    writer.writeEmptyElement("image");writer.writeAttribute("placement","appLogoOverride");writer.writeAttribute("src",QUrl::fromLocalFile(iconPath).toString(QUrl::FullyEncoded));
    writer.writeTextElement("text",title);writer.writeTextElement("text",message);writer.writeEndElement();writer.writeEndElement();
    writer.writeEmptyElement("audio");writer.writeAttribute("silent","true");writer.writeEndElement();
    return xml;
}

#ifdef Q_OS_WIN
#include <windows.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <propkey.h>
#include <propvarutil.h>
#include <notificationactivationcallback.h>
#include <wrl.h>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.UI.Notifications.h>
#include <QSettings>

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;
using Microsoft::WRL::ClassicCom;
using namespace winrt::Windows::UI::Notifications;
namespace {
class Activation final : public RuntimeClass<RuntimeClassFlags<ClassicCom>,INotificationActivationCallback> {
public:
    std::function<void()> callback;
    HRESULT STDMETHODCALLTYPE Activate(LPCWSTR,LPCWSTR,const NOTIFICATION_USER_INPUT_DATA*,ULONG) override {
        try{if(callback)callback();return S_OK;}catch(...){return E_FAIL;}
    }
};
class ActivationFactory final : public RuntimeClass<RuntimeClassFlags<ClassicCom>,IClassFactory> {
public:
    std::function<void()> callback;
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer,REFIID iid,void** object) override {
        if(!object)return E_POINTER;*object=nullptr;if(outer)return CLASS_E_NOAGGREGATION;
        auto instance=Make<Activation>();if(!instance)return E_OUTOFMEMORY;
        instance->callback=callback;return instance->QueryInterface(iid,object);
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL) override{return S_OK;}
};
std::wstring wide(const QString& value){return value.toStdWString();}
}
struct WindowsToast::Impl {
    QString directory,appId,clsidString,iconPath;
    QIcon icon;
    std::function<void()> callback;
    ComPtr<ActivationFactory> factory;
    ToastNotifier notifier{nullptr};
    DWORD registration=0;
    bool initialized=false,uninitialize=false;
    Impl(QString path,QIcon image):directory(QDir(path).absolutePath()),icon(std::move(image)){}
    ~Impl(){if(registration)CoRevokeClassObject(registration);notifier=nullptr;factory.Reset();if(uninitialize)RoUninitialize();}
    bool initialize(){
        if(initialized)return true;
        try{
            if(!uninitialize){auto hr=RoInitialize(RO_INIT_SINGLETHREADED);if(FAILED(hr)&&hr!=RPC_E_CHANGED_MODE)return false;uninitialize=SUCCEEDED(hr);}
            auto key=directory.toCaseFolded().toUtf8();
            auto suffix=QString::fromLatin1(QCryptographicHash::hash(key,QCryptographicHash::Sha256).toHex().left(16));
            appId="FocusDesk."+suffix;
            auto uuid=QUuid::createUuidV5(QUuid("{F8367021-61DD-477A-AEB1-7C7EE9CB9511}"),key);
            clsidString=uuid.toString();CLSID clsid{};winrt::check_hresult(CLSIDFromString(wide(clsidString).c_str(),&clsid));
            auto executable=QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
            auto arguments="--data-dir \""+QDir::toNativeSeparators(directory)+"\"";
            QSettings server("HKEY_CURRENT_USER\\Software\\Classes\\CLSID\\"+clsidString+"\\LocalServer32",QSettings::NativeFormat);
            server.setValue(".","\""+executable+"\" "+arguments+" --notification-server");server.sync();
            if(server.status()!=QSettings::NoError)return false;
            iconPath=directory+"/notification-icon.png";
            if(!icon.pixmap(96,96).save(iconPath,"PNG"))return false;
            QSettings identity("HKEY_CURRENT_USER\\Software\\Classes\\AppUserModelId\\"+appId,QSettings::NativeFormat);
            identity.setValue("DisplayName","FocusDesk");identity.setValue("IconUri",QDir::toNativeSeparators(iconPath));identity.setValue("CustomActivator",clsidString);identity.sync();
            if(identity.status()!=QSettings::NoError)return false;
            // A profile-specific shortcut/COM CLSID keeps separate portable data folders isolated.
            PWSTR programs=nullptr;winrt::check_hresult(SHGetKnownFolderPath(FOLDERID_Programs,0,nullptr,&programs));
            auto shortcut=QString::fromWCharArray(programs)+"/FocusDesk ("+suffix+").lnk";CoTaskMemFree(programs);
            ComPtr<IShellLinkW> link;winrt::check_hresult(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link)));
            winrt::check_hresult(link->SetPath(wide(executable).c_str()));winrt::check_hresult(link->SetArguments(wide(arguments).c_str()));
            winrt::check_hresult(link->SetDescription(L"FocusDesk focus timer and activity tracker"));
            winrt::check_hresult(link->SetIconLocation(wide(executable).c_str(),0));
            ComPtr<IPropertyStore> properties;winrt::check_hresult(link.As(&properties));
            PROPVARIANT value{};winrt::check_hresult(InitPropVariantFromString(wide(appId).c_str(),&value));
            auto hr=properties->SetValue(PKEY_AppUserModel_ID,value);PropVariantClear(&value);winrt::check_hresult(hr);
            winrt::check_hresult(InitPropVariantFromCLSID(clsid,&value));hr=properties->SetValue(PKEY_AppUserModel_ToastActivatorCLSID,value);PropVariantClear(&value);winrt::check_hresult(hr);
            winrt::check_hresult(properties->Commit());ComPtr<IPersistFile> file;winrt::check_hresult(link.As(&file));
            winrt::check_hresult(file->Save(wide(QDir::toNativeSeparators(shortcut)).c_str(),TRUE));
            winrt::check_hresult(SetCurrentProcessExplicitAppUserModelID(wide(appId).c_str()));
            if(!registration){
                factory=Make<ActivationFactory>();if(!factory)return false;factory->callback=callback;
                winrt::check_hresult(CoRegisterClassObject(clsid,factory.Get(),CLSCTX_LOCAL_SERVER,REGCLS_MULTIPLEUSE,&registration));
            }
            notifier=ToastNotificationManager::CreateToastNotifier(wide(appId));initialized=true;return true;
        }catch(...){return false;}
    }
};
WindowsToast::WindowsToast(QString directory,QIcon icon):impl_(std::make_unique<Impl>(std::move(directory),std::move(icon))){}
WindowsToast::~WindowsToast()=default;
void WindowsToast::setActivation(std::function<void()> callback){impl_->callback=std::move(callback);impl_->initialize();if(impl_->factory)impl_->factory->callback=impl_->callback;}
bool WindowsToast::show(const QString& title,const QString& message){
    if(!impl_->initialize())return false;
    try{
        if(impl_->notifier.Setting()!=NotificationSetting::Enabled)return false;
        auto xml=timerToastXml(title,message,impl_->iconPath);
        winrt::Windows::Data::Xml::Dom::XmlDocument document;document.LoadXml(wide(xml));
        ToastNotification toast(document);toast.Tag(L"timer");toast.Group(L"focusdesk");
        impl_->notifier.Show(toast);return true;
    }catch(...){return false;}
}
void WindowsToast::clear(){
    if(!impl_->initialized)return;
    try{ToastNotificationManager::History().Clear(wide(impl_->appId));}catch(...){}
}
#else
struct WindowsToast::Impl {};
WindowsToast::WindowsToast(QString,QIcon):impl_(std::make_unique<Impl>()){}
WindowsToast::~WindowsToast()=default;
void WindowsToast::setActivation(std::function<void()>){ }
bool WindowsToast::show(const QString&,const QString&){return false;}
void WindowsToast::clear(){ }
#endif
