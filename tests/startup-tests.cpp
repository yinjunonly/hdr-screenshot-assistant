#include <windows.h>
#include <cstdio>
#include <appmodel.h>
#include <roapi.h>
#include <winstring.h>
#include "startup_registration.h"
#include "isolated-registry.h"
static bool packaged=false;
static LONG WINAPI FixturePackage(UINT32*,PWSTR) { return packaged?ERROR_INSUFFICIENT_BUFFER:APPMODEL_ERROR_NO_PACKAGE; }
static HRESULT WINAPI FixtureFactory(HSTRING,REFIID,void**);
#define GetCurrentPackageFullName FixturePackage
#define RoGetActivationFactory FixtureFactory
#include "../src/startup_registration.cpp"
#undef GetCurrentPackageFullName
#undef RoGetActivationFactory
using namespace startup_registration;
static int rawState=0;
static bool factoryFail=true,enableDenied=false;
template<class Interface> struct FakeInspectable : Interface {
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID,void**) override{return E_NOINTERFACE;}
    ULONG STDMETHODCALLTYPE AddRef() override{return 1;} ULONG STDMETHODCALLTYPE Release() override{return 1;}
    HRESULT STDMETHODCALLTYPE GetIids(ULONG*,IID**) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetRuntimeClassName(HSTRING*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetTrustLevel(TrustLevel*) override{return E_NOTIMPL;}
};
template<class Result> struct FakeOperation : AsyncOperation<Result>, IAsyncInfo {
    Result result{};
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID,void** value) override{*value=static_cast<IAsyncInfo*>(this);return S_OK;}
    ULONG STDMETHODCALLTYPE AddRef() override{return 1;} ULONG STDMETHODCALLTYPE Release() override{return 1;}
    HRESULT STDMETHODCALLTYPE GetIids(ULONG*,IID**) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetRuntimeClassName(HSTRING*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetTrustLevel(TrustLevel*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE put_Completed(IUnknown*) override{return S_OK;}
    HRESULT STDMETHODCALLTYPE get_Completed(IUnknown**) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetResults(Result* value) override{*value=result;return S_OK;}
    HRESULT STDMETHODCALLTYPE get_Id(UINT32* id) override{*id=1;return S_OK;}
    HRESULT STDMETHODCALLTYPE get_Status(AsyncStatus* s) override{*s=Completed;return S_OK;}
    HRESULT STDMETHODCALLTYPE get_ErrorCode(HRESULT* e) override{*e=S_OK;return S_OK;}
    HRESULT STDMETHODCALLTYPE Cancel() override{return S_OK;} HRESULT STDMETHODCALLTYPE Close() override{return S_OK;}
};
static FakeOperation<int> fakeEnable;
struct FakeTask : FakeInspectable<StartupTask> {
    HRESULT STDMETHODCALLTYPE RequestEnableAsync(AsyncOperation<int>** op) override{if(!enableDenied)rawState=2;fakeEnable.result=rawState;*op=&fakeEnable;return S_OK;}
    HRESULT STDMETHODCALLTYPE Disable() override{rawState=0;return S_OK;}
    HRESULT STDMETHODCALLTYPE get_State(int* value) override{*value=rawState;return S_OK;}
    HRESULT STDMETHODCALLTYPE get_TaskId(HSTRING*) override{return E_NOTIMPL;}
} fakeTask;
static FakeOperation<StartupTask*> fakeGet;
struct FakeStatics : FakeInspectable<StartupStatics> {
    HRESULT STDMETHODCALLTYPE GetForCurrentPackageAsync(IUnknown**) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetAsync(HSTRING id,AsyncOperation<StartupTask*>** op) override{
        if(wcscmp(WindowsGetStringRawBuffer(id,nullptr),kTaskId)!=0)return E_INVALIDARG;
        fakeGet.result=&fakeTask;*op=&fakeGet;return S_OK;
    }
} fakeStatics;
static HRESULT WINAPI FixtureFactory(HSTRING name,REFIID,void** value) {
    if(factoryFail)return E_ACCESSDENIED;
    if(wcscmp(WindowsGetStringRawBuffer(name,nullptr),L"Windows.ApplicationModel.StartupTask")!=0)return E_INVALIDARG;
    *value=&fakeStatics;return S_OK;
}
int main() {
    IsolatedRegistry registry;
    HKEY absent=nullptr;
    if(Query().enabled() || RegOpenKeyExW(HKEY_CURRENT_USER,kRunKey,0,KEY_READ,&absent)!=ERROR_FILE_NOT_FOUND)return 13;
    if (!startup_registration::IsBackgroundInvocation(L"\"C:\\Program Files\\HDR\\app.exe\" --background")) {
        std::puts("FAIL: explicit background launch is recognized"); return 1;
    }
    std::puts("PASS: explicit background launch is recognized");
    if(IsBackgroundInvocation(L"app.exe --background=true") || IsBackgroundInvocation(L"app.exe --disable-startup") ||
       IsBackgroundInvocation(L"\"C:\\path --background\\app.exe\" --unknown"))return 2;
    if(!IsBackgroundInvocation(L"app.exe --unknown \"--background\""))return 3;
    if(Query().enabled() || !SetEnabled(true).enabled() || !Query().enabled() || SetEnabled(false).enabled()) {
        std::puts("FAIL: default-off startup enables and disables through actual isolated registry backend"); return 1;
    }
    packaged=true;
    if(Query().status!=Status::Error || SetEnabled(true).status!=Status::Error) {
        std::puts("FAIL: package API failure is honest and never falls back to Run"); return 1;
    }
    factoryFail=false;
    if(Query().enabled() || !SetEnabled(true).enabled() || !Query().enabled() || SetEnabled(false).enabled())return 4;
    rawState=1;if(Query().status!=Status::DisabledByUser || SetEnabled(true).status!=Status::DisabledByUser ||rawState!=1)return 5;
    rawState=3;if(SetEnabled(true).status!=Status::DisabledByPolicy ||rawState!=3)return 6;
    rawState=4;if(!Query().enabled() || SetEnabled(false).status!=Status::EnabledByPolicy || rawState!=4)return 7;
    rawState=0;enableDenied=true;if(SetEnabled(true).enabled())return 8;
    packaged=false;
    HKEY run=nullptr;RegCreateKeyExW(HKEY_CURRENT_USER,kRunKey,0,nullptr,0,KEY_ALL_ACCESS,nullptr,&run,nullptr);
    const wchar_t neighbor[]=L"untouched";
    RegSetValueExW(run,L"OtherApp",0,REG_SZ,reinterpret_cast<const BYTE*>(neighbor),sizeof(neighbor));
    if(!SetEnabled(true).enabled())return 9;
    wchar_t ownCommand[32768]={};DWORD ownBytes=sizeof(ownCommand),ownType=0;
    if(RegQueryValueExW(run,kRunValue,nullptr,&ownType,reinterpret_cast<BYTE*>(ownCommand),&ownBytes)!=ERROR_SUCCESS ||
       ownType!=REG_SZ || std::wstring(ownCommand)!=Command() || ownCommand[0]!=L'"' || std::wstring(ownCommand).find(L"\" --background")==std::wstring::npos)return 14;
    HKEY approval=nullptr;RegCreateKeyExW(HKEY_CURRENT_USER,kApprovalKey,0,nullptr,0,KEY_ALL_ACCESS,nullptr,&approval,nullptr);
    BYTE disabled[12]={3};RegSetValueExW(approval,kRunValue,0,REG_BINARY,disabled,sizeof(disabled));
    if(Query().status!=Status::DisabledByUser || SetEnabled(true).status!=Status::DisabledByUser)return 10;
    if(SetEnabled(false).enabled())return 11;
    wchar_t actual[32]={};DWORD bytes=sizeof(actual),type=0;
    if(RegQueryValueExW(run,L"OtherApp",nullptr,&type,reinterpret_cast<BYTE*>(actual),&bytes)!=0 ||wcscmp(actual,neighbor))return 12;
    RegCloseKey(approval);RegCloseKey(run);
    std::puts("PASS: isolated desktop own registration, parser matrix, packaged ABI/status/policy/denial and no fallback");
    return 0;
}
