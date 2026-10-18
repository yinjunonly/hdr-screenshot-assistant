#include "startup_registration.h"
#include <shellapi.h>
#include <appmodel.h>
#include <roapi.h>
#include <winstring.h>
#include <asyncinfo.h>
#include <vector>
namespace startup_registration {
namespace {
constexpr wchar_t kRunKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kApprovalKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
State Failure(DWORD error) { return {Status::Error,error}; }
// Minimal SDK ABI declarations, limited to this application's StartupTask.
template<class Result> struct AsyncOperation : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE put_Completed(IUnknown*)=0;
    virtual HRESULT STDMETHODCALLTYPE get_Completed(IUnknown**)=0;
    virtual HRESULT STDMETHODCALLTYPE GetResults(Result*)=0;
};
struct StartupTask : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE RequestEnableAsync(AsyncOperation<int>**)=0;
    virtual HRESULT STDMETHODCALLTYPE Disable()=0;
    virtual HRESULT STDMETHODCALLTYPE get_State(int*)=0;
    virtual HRESULT STDMETHODCALLTYPE get_TaskId(HSTRING*)=0;
};
struct StartupStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetForCurrentPackageAsync(IUnknown**)=0;
    virtual HRESULT STDMETHODCALLTYPE GetAsync(HSTRING,AsyncOperation<StartupTask*>**)=0;
};
constexpr GUID kStaticsId={0xee5b60bd,0xa148,0x41a7,{0xb2,0x6e,0xe8,0xb8,0x8a,0x1e,0x62,0xf8}};
constexpr GUID kAsyncInfoId={0x00000036,0,0,{0xc0,0,0,0,0,0,0,0x46}};
template<class Result> HRESULT Finish(AsyncOperation<Result>* operation,Result* value) {
    if(!operation || !value)return E_UNEXPECTED;
    IAsyncInfo* info=nullptr;
    HRESULT result=operation->QueryInterface(kAsyncInfoId,reinterpret_cast<void**>(&info));
    if(FAILED(result)) return result;
    if(!info)return E_UNEXPECTED;
    DWORD start=GetTickCount();
    for(;;) {
        AsyncStatus status=Started;
        result=info->get_Status(&status);
        if(FAILED(result)) break;
        if(status==Completed) { result=operation->GetResults(value); break; }
        if(status==Error) { info->get_ErrorCode(&result); if(SUCCEEDED(result)) result=E_FAIL; break; }
        if(status==Canceled) { result=HRESULT_FROM_WIN32(ERROR_CANCELLED); break; }
        if(GetTickCount()-start>=5000) { info->Cancel(); result=HRESULT_FROM_WIN32(ERROR_TIMEOUT); break; }
        Sleep(10);
    }
    info->Release(); return result;
}
State PackagedState(bool change,bool enabled) {
    HRESULT initialized=RoInitialize(RO_INIT_SINGLETHREADED);
    if(FAILED(initialized) && initialized!=RPC_E_CHANGED_MODE) return Failure(initialized);
    StartupStatics* statics=nullptr; StartupTask* task=nullptr;
    AsyncOperation<StartupTask*>* operation=nullptr;
    AsyncOperation<int>* enableOperation=nullptr;
    HSTRING className=nullptr,taskId=nullptr;
    const wchar_t runtimeClass[]=L"Windows.ApplicationModel.StartupTask";
    HRESULT result=WindowsCreateString(runtimeClass,static_cast<UINT32>(wcslen(runtimeClass)),&className);
    if(SUCCEEDED(result)) result=RoGetActivationFactory(className,kStaticsId,reinterpret_cast<void**>(&statics));
    if(SUCCEEDED(result)) result=WindowsCreateString(kTaskId,static_cast<UINT32>(wcslen(kTaskId)),&taskId);
    if(SUCCEEDED(result)) result=statics?statics->GetAsync(taskId,&operation):E_UNEXPECTED;
    if(SUCCEEDED(result)) result=Finish(operation,&task);
    int raw=-1;
    if(SUCCEEDED(result)) result=task?task->get_State(&raw):E_UNEXPECTED;
    // A user's or administrator's decision is never bypassed by a registry write.
    if(SUCCEEDED(result) && change && enabled && raw==0) {
        result=task->RequestEnableAsync(&enableOperation);
        if(SUCCEEDED(result)) result=Finish(enableOperation,&raw);
    } else if(SUCCEEDED(result) && change && !enabled && raw==2) result=task->Disable();
    if(SUCCEEDED(result)) result=task->get_State(&raw);
    if(enableOperation) enableOperation->Release();
    if(operation) operation->Release();
    if(task) task->Release(); if(statics) statics->Release();
    WindowsDeleteString(taskId); WindowsDeleteString(className);
    if(SUCCEEDED(initialized)) RoUninitialize();
    if(FAILED(result)) return Failure(result);
    switch(raw) {
    case 0:return {}; case 1:return {Status::DisabledByUser,0};
    case 2:return {Status::Enabled,0}; case 3:return {Status::DisabledByPolicy,0};
    case 4:return {Status::EnabledByPolicy,0}; default:return Failure(ERROR_INVALID_DATA);
    }
}
std::wstring Command() {
    std::vector<wchar_t> path(32768);
    DWORD size=GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
    if(!size || size>=path.size()) return {};
    return L"\""+std::wstring(path.data(),size)+L"\" --background";
}
State DesktopQuery() {
    HKEY key=nullptr;
    LONG result=RegOpenKeyExW(HKEY_CURRENT_USER,kRunKey,0,KEY_QUERY_VALUE,&key);
    if(result==ERROR_FILE_NOT_FOUND) return {};
    if(result!=ERROR_SUCCESS) return Failure(result);
    DWORD type=0,size=0;
    result=RegQueryValueExW(key,kRunValue,nullptr,&type,nullptr,&size);
    std::vector<wchar_t> value(size/sizeof(wchar_t)+1,0);
    if(result==ERROR_SUCCESS && type==REG_SZ && size%sizeof(wchar_t)==0)
        result=RegQueryValueExW(key,kRunValue,nullptr,&type,reinterpret_cast<BYTE*>(value.data()),&size);
    else if(result==ERROR_SUCCESS) result=ERROR_INVALID_DATA;
    RegCloseKey(key);
    if(result==ERROR_FILE_NOT_FOUND) return {};
    if(result!=ERROR_SUCCESS) return Failure(result);
    if(std::wstring(value.data())!=Command()) return {};
    result=RegOpenKeyExW(HKEY_CURRENT_USER,kApprovalKey,0,KEY_QUERY_VALUE,&key);
    if(result==ERROR_SUCCESS) {
        BYTE approval[12]={}; type=0; size=sizeof(approval);
        result=RegQueryValueExW(key,kRunValue,nullptr,&type,approval,&size); RegCloseKey(key);
        if(result==ERROR_SUCCESS) {
            if(type!=REG_BINARY || size<4) return Failure(ERROR_INVALID_DATA);
            if(approval[0]==3 || approval[0]==7) return {Status::DisabledByUser,0};
            if(approval[0]!=2 && approval[0]!=6) return Failure(ERROR_INVALID_DATA);
        } else if(result!=ERROR_FILE_NOT_FOUND) return Failure(result);
    } else if(result!=ERROR_FILE_NOT_FOUND) return Failure(result);
    return {Status::Enabled,0};
}
State DesktopSet(bool enabled) {
    State before=DesktopQuery();
    if(enabled && before.status==Status::DisabledByUser) return before;
    if(!before.known()) return before;
    HKEY key=nullptr;
    LONG result=enabled?RegCreateKeyExW(HKEY_CURRENT_USER,kRunKey,0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr):
        RegOpenKeyExW(HKEY_CURRENT_USER,kRunKey,0,KEY_SET_VALUE,&key);
    if(!enabled && result==ERROR_FILE_NOT_FOUND) return {};
    if(result!=ERROR_SUCCESS) return Failure(result);
    std::wstring command=Command();
    if(enabled && command.empty()) { RegCloseKey(key); return Failure(ERROR_BAD_PATHNAME); }
    result=enabled?RegSetValueExW(key,kRunValue,0,REG_SZ,reinterpret_cast<const BYTE*>(command.c_str()),
        static_cast<DWORD>((command.size()+1)*sizeof(wchar_t))):RegDeleteValueW(key,kRunValue);
    RegCloseKey(key);
    if(!enabled && result==ERROR_FILE_NOT_FOUND) result=ERROR_SUCCESS;
    return result==ERROR_SUCCESS?DesktopQuery():Failure(result);
}
}
State Query() {
    UINT32 length=0; LONG identity=GetCurrentPackageFullName(&length,nullptr);
    if(identity==APPMODEL_ERROR_NO_PACKAGE) return DesktopQuery();
    return identity==ERROR_INSUFFICIENT_BUFFER?PackagedState(false,false):Failure(identity);
}
State SetEnabled(bool enabled) {
    UINT32 length=0; LONG identity=GetCurrentPackageFullName(&length,nullptr);
    if(identity==APPMODEL_ERROR_NO_PACKAGE) return DesktopSet(enabled);
    return identity==ERROR_INSUFFICIENT_BUFFER?PackagedState(true,enabled):Failure(identity);
}
bool IsBackgroundInvocation(const wchar_t* commandLine) {
    int count=0;
    wchar_t** arguments=CommandLineToArgvW(commandLine?commandLine:L"", &count);
    if (!arguments) return false;
    bool background=false;
    for (int i=1;i<count;++i) if (wcscmp(arguments[i],L"--background")==0) background=true;
    LocalFree(arguments);
    return background;
}
}
