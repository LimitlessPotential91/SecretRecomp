// SPDX-License-Identifier: GPL-3.0-or-later
// The zip directory uses absolute offsets in this executable. Windows PowerShell
// supplies the system ZIP reader. Paths are data, never interpolated into script.
#include <windows.h>
#include "vc_setup.h"
// Zig LLD requires the loader slot even for a stub with no thread-local data.
DWORD _tls_index;
void WINAPI wWinMainCRTStartup(void) {
    static WCHAR path[32768], ps[MAX_PATH];
    DWORD n=GetModuleFileNameW(NULL,path,32768);
    if (!n || n>=32768 || !SetEnvironmentVariableW(L"SECRET_BUNDLE",path)) goto error;
    static const WCHAR suffix[]=L"\\WindowsPowerShell\\v1.0\\powershell.exe";
    n=GetSystemDirectoryW(ps,MAX_PATH);
    if (!n || n>MAX_PATH-sizeof(suffix)/sizeof(WCHAR)) goto error;
    for (DWORD i=0;i<sizeof(suffix)/sizeof(WCHAR);i++) ps[n+i]=suffix[i];
    static WCHAR command[] =
      L"powershell.exe -NoLogo -NoProfile -NonInteractive -Command \""
      L"$ErrorActionPreference='Stop';"
      L"if (!(Test-Path -LiteralPath ([IO.Path]::Combine([Environment]::SystemDirectory,'vcruntime140.dll'))) -or "
      L"!(Test-Path -LiteralPath ([IO.Path]::Combine([Environment]::SystemDirectory,'vcruntime140_1.dll')))){"
      L"Add-Type -AssemblyName System.Windows.Forms;"
      L"if ([Windows.Forms.MessageBox]::Show('Download and install the Microsoft Visual C++ runtime needed by Python?',"
      L"'SecretRecomp','YesNo') -ne 'Yes'){exit 0};"
      VC_SETUP
      L"};Add-Type -AssemblyName System.IO.Compression.FileSystem;"
      L"$file=$env:SECRET_BUNDLE;"
      L"$dst=Join-Path $env:LOCALAPPDATA ('SecretRecomp\\launcher-'+[guid]::NewGuid());"
      L"try{[IO.Compression.ZipFile]::ExtractToDirectory($file,$dst);"
      L"$env:SECRET_RECOMP_PACKAGED='1';"
      L"Push-Location -LiteralPath $dst;"
      L"try{& '.\\python\\python.exe' -E -B builder.py;$rc=$LASTEXITCODE}finally{Pop-Location}"
      L"}finally{Remove-Item -LiteralPath $dst -Recurse -Force -ErrorAction SilentlyContinue};exit $rc\"";
    static STARTUPINFOW si={sizeof(si)};
    static PROCESS_INFORMATION pi;
    if (!CreateProcessW(ps,command,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&si,&pi)) goto error;
    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess,INFINITE);
    DWORD code=1;
    GetExitCodeProcess(pi.hProcess,&code);
    CloseHandle(pi.hProcess);
    if (!code) ExitProcess(0);
error:
    MessageBoxW(NULL,L"Cannot start SecretRecomp. Check Windows PowerShell, available space in LocalAppData and the launcher download.",L"SecretRecomp",MB_ICONERROR);
    ExitProcess(1);
}
