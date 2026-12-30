// SPDX-License-Identifier: GPL-3.0-or-later
// The zip directory uses absolute offsets in this executable. Windows PowerShell
// supplies the system ZIP reader. Paths are data, never interpolated into script.
#include <windows.h>
#include <wchar.h>
#include "vc_setup.h"
int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR args, int show) {
    WCHAR path[32768], ps[MAX_PATH];
    DWORD n=GetModuleFileNameW(NULL,path,32768);
    if (!n || n>=32768 || !SetEnvironmentVariableW(L"SECRET_BUNDLE",path)) goto error;
    if (!GetSystemDirectoryW(ps,MAX_PATH) || wcscat_s(ps,MAX_PATH,L"\\WindowsPowerShell\\v1.0\\powershell.exe")) goto error;
    WCHAR command[] =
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
      L"$dst=Join-Path $env:LOCALAPPDATA ('SecretRecomp\\launcher-'+(Get-FileHash -LiteralPath $file).Hash.Substring(0,16));"
      L"if(!(Test-Path -LiteralPath $dst)){"
      L"$tmp=$dst+'-'+[guid]::NewGuid();"
      L"[IO.Compression.ZipFile]::ExtractToDirectory($file,$tmp);"
      L"[IO.Directory]::Move($tmp,$dst)};"
      L"$env:SECRET_LAUNCH_DIR=[IO.Path]::GetDirectoryName($file);"
      L"$env:SECRET_RECOMP_PACKAGED='1';"
      L"Set-Location -LiteralPath $dst;"
      L"& '.\\python\\python.exe' -E -B builder.py;exit $LASTEXITCODE\"";
    STARTUPINFOW si={sizeof(si)};
    PROCESS_INFORMATION pi={0};
    if (!CreateProcessW(ps,command,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&si,&pi)) goto error;
    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess,INFINITE);
    DWORD code=1;
    GetExitCodeProcess(pi.hProcess,&code);
    CloseHandle(pi.hProcess);
    if (!code) return 0;
error:
    MessageBoxW(NULL,L"Cannot start SecretRecomp. Check Windows PowerShell, available space in LocalAppData and the launcher download.",L"SecretRecomp",MB_ICONERROR);
    return 1;
}
