// Native, /MT bootstrap: no Qt, PowerShell, installer, or external unpacker required.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <setupapi.h>
#include <bcrypt.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <array>
#include <stdexcept>
#include "single_file_build.h"
namespace fs=std::filesystem;
namespace {
struct Handle{HANDLE value=nullptr;~Handle(){if(value&&value!=INVALID_HANDLE_VALUE)CloseHandle(value);}};
struct Resource{const char* data;DWORD size;};
Resource resource(int id){auto r=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA);if(!r)throw std::runtime_error("Embedded application data is missing.");auto h=LoadResource(nullptr,r);return {static_cast<const char*>(LockResource(h)),SizeofResource(nullptr,r)};}
std::wstring wide(const std::string& value){if(value.empty())return {};int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),int(value.size()),nullptr,0);if(!n)throw std::runtime_error("Invalid UTF-8 path.");std::wstring out(n,0);MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),int(value.size()),out.data(),n);return out;}
std::wstring quote(const std::wstring& value){std::wstring out=L"\"";size_t slashes=0;for(auto ch:value){if(ch==L'\\'){++slashes;continue;}if(ch==L'\"'){out.append(slashes*2+1,L'\\');out+=ch;}else{out.append(slashes,L'\\');out+=ch;}slashes=0;}out.append(slashes*2,L'\\');return out+L"\"";}
bool safeRelative(const fs::path& path){if(path.empty()||path.is_absolute()||path.has_root_name())return false;for(const auto& part:path)if(part==L".."||part==L"."||part.native().find(L':')!=std::wstring::npos)return false;return true;}
std::map<fs::path,std::string> readManifest(){auto r=resource(102);std::istringstream input(std::string(r.data,r.size));std::string line;std::map<fs::path,std::string> out;while(std::getline(input,line)){if(line.empty())continue;if(line.size()<66||line[64]!='\t')throw std::runtime_error("Invalid embedded manifest.");fs::path path=wide(line.substr(65));if(!safeRelative(path)||!out.emplace(path,line.substr(0,64)).second)throw std::runtime_error("Unsafe embedded path.");}if(!out.count(L"FocusDesk.exe"))throw std::runtime_error("Application missing from manifest.");return out;}
class Hash{
    BCRYPT_ALG_HANDLE algorithm_=nullptr;BCRYPT_HASH_HANDLE hash_=nullptr;std::vector<unsigned char> storage_;
public:
    Hash(){DWORD size=0,used=0;if(BCryptOpenAlgorithmProvider(&algorithm_,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)throw std::runtime_error("SHA-256 unavailable.");if(BCryptGetProperty(algorithm_,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&size),sizeof(size),&used,0)<0)throw std::runtime_error("SHA-256 setup failed.");storage_.resize(size);if(BCryptCreateHash(algorithm_,&hash_,storage_.data(),size,nullptr,0,0)<0)throw std::runtime_error("SHA-256 setup failed.");}
    ~Hash(){if(hash_)BCryptDestroyHash(hash_);if(algorithm_)BCryptCloseAlgorithmProvider(algorithm_,0);}
    void add(const char* data,size_t size){if(BCryptHashData(hash_,reinterpret_cast<PUCHAR>(const_cast<char*>(data)),ULONG(size),0)<0)throw std::runtime_error("SHA-256 failed.");}
    std::string finish(){unsigned char digest[32]{};if(BCryptFinishHash(hash_,digest,32,0)<0)throw std::runtime_error("SHA-256 failed.");constexpr char hex[]="0123456789abcdef";std::string out;for(auto byte:digest){out+=hex[byte>>4];out+=hex[byte&15];}return out;}
};
bool valid(const fs::path& directory,const std::map<fs::path,std::string>& manifest){std::array<char,65536> buffer{};for(const auto& [path,expected]:manifest){auto file=directory/path;std::error_code ec;if(fs::is_symlink(fs::symlink_status(file,ec))||!fs::is_regular_file(file,ec))return false;std::ifstream input(file,std::ios::binary);if(!input)return false;Hash hash;while(input){input.read(buffer.data(),buffer.size());hash.add(buffer.data(),size_t(input.gcount()));}if(input.bad()||hash.finish()!=expected)return false;}return true;}
struct Extraction{fs::path directory;const std::map<fs::path,std::string>* manifest;DWORD error=0;};
UINT CALLBACK cabinetCallback(void* context,UINT notification,UINT_PTR param1,UINT_PTR){
    auto& state=*static_cast<Extraction*>(context);
    try{
        if(notification==SPFILENOTIFY_FILEINCABINET){auto info=reinterpret_cast<FILE_IN_CABINET_INFO_W*>(param1);fs::path name=info->NameInCabinet;
            if(!safeRelative(name)||!state.manifest->count(name)){state.error=ERROR_INVALID_DATA;return FILEOP_ABORT;}
            auto target=state.directory/name;fs::create_directories(target.parent_path());if(target.native().size()>=MAX_PATH){state.error=ERROR_FILENAME_EXCED_RANGE;return FILEOP_ABORT;}
            wcscpy_s(info->FullTargetName,target.c_str());return FILEOP_DOIT;
        }
        if(notification==SPFILENOTIFY_FILEEXTRACTED){auto info=reinterpret_cast<FILEPATHS_W*>(param1);if(info->Win32Error)state.error=info->Win32Error;return info->Win32Error;}
        if(notification==SPFILENOTIFY_NEEDNEWCABINET){state.error=ERROR_INVALID_DATA;return ERROR_INVALID_DATA;}
        return NO_ERROR;
    }catch(...){state.error=ERROR_WRITE_FAULT;return FILEOP_ABORT;}
}
void unpack(const fs::path& directory,const std::map<fs::path,std::string>& manifest){
    fs::create_directories(directory);auto cab=directory/L"_payload.cab";auto payload=resource(101);
    {std::ofstream output(cab,std::ios::binary|std::ios::trunc);output.write(payload.data,payload.size);output.close();if(!output)throw std::runtime_error("Not enough space or permission to unpack FocusDesk.");}
    Extraction state{directory,&manifest};if(!SetupIterateCabinetW(cab.c_str(),0,cabinetCallback,&state)||state.error)throw std::runtime_error("Could not unpack FocusDesk (Windows error "+std::to_string(state.error?state.error:GetLastError())+").");
    fs::remove(cab);if(!valid(directory,manifest))throw std::runtime_error("Extracted application did not pass its integrity check.");
}
fs::path defaultCache(){PWSTR local=nullptr;if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local)))throw std::runtime_error("Local application folder unavailable.");fs::path out=fs::path(local)/L"FocusDesk"/L"runtime";CoTaskMemFree(local);return out;}
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int){
    bool quiet=false;
    try{
        SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
        int argc=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);if(!argv)throw std::runtime_error("Could not read command line.");
        fs::path root;bool verifyOnly=false,wait=false;std::vector<std::wstring> arguments;
        for(int i=1;i<argc;++i){std::wstring arg=argv[i];if(arg==L"--single-file-cache"){if(++i>=argc)throw std::runtime_error("Missing cache directory.");root=argv[i];if(!root.is_absolute())throw std::runtime_error("Cache directory must be absolute.");}else if(arg==L"--single-file-verify")verifyOnly=true;else if(arg==L"--single-file-wait")wait=true;else arguments.push_back(arg);}LocalFree(argv);
        quiet=verifyOnly||wait;
        if(root.empty())root=defaultCache();root=fs::absolute(root).lexically_normal();fs::create_directories(root);
        auto manifest=readManifest();auto directory=root/FOCUSDESK_SINGLE_FILE_ID;
        // A per-build mutex serializes extraction/repair; release it before launching Qt.
        Handle mutex{CreateMutexW(nullptr,FALSE,L"Local\\FocusDesk.SingleFile." FOCUSDESK_SINGLE_FILE_ID)};if(!mutex.value)throw std::runtime_error("Could not lock the runtime cache.");
        auto acquired=WaitForSingleObject(mutex.value,120000);if(acquired!=WAIT_OBJECT_0&&acquired!=WAIT_ABANDONED)throw std::runtime_error("Another FocusDesk launch is still preparing its files. Try again shortly.");
        if(!valid(directory,manifest)){
            auto suffix=std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());auto staging=root/(std::wstring(FOCUSDESK_SINGLE_FILE_ID)+L".staging-"+suffix);
            try{unpack(staging,manifest);if(fs::exists(directory))fs::rename(directory,root/(std::wstring(FOCUSDESK_SINGLE_FILE_ID)+L".previous-"+suffix));fs::rename(staging,directory);}
            catch(...){std::error_code ignored;if(staging.parent_path()==root&&staging.filename().native().find(L".staging-")!=std::wstring::npos)fs::remove_all(staging,ignored);throw;}
        }
        ReleaseMutex(mutex.value);if(verifyOnly)return 0;
        auto exe=directory/L"FocusDesk.exe";auto command=quote(exe.native());for(const auto& arg:arguments)command+=L" "+quote(arg);
        STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION process{};
        if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,directory.c_str(),&startup,&process))throw std::runtime_error("Could not open FocusDesk (Windows error "+std::to_string(GetLastError())+").");
        Handle thread{process.hThread},child{process.hProcess};if(wait){WaitForSingleObject(child.value,INFINITE);DWORD code=0;GetExitCodeProcess(child.value,&code);return int(code);}return 0;
    }catch(const std::exception& error){if(quiet){DWORD written=0;auto message=std::string(error.what())+"\n";WriteFile(GetStdHandle(STD_ERROR_HANDLE),message.data(),DWORD(message.size()),&written,nullptr);}else{auto message=wide(error.what());MessageBoxW(nullptr,(message+L"\n\nKeep the complete single-file executable and try again. Your activity profile has not been removed.").c_str(),L"FocusDesk could not start",MB_OK|MB_ICONERROR);}return 1;}
}
