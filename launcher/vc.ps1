$ErrorActionPreference='Stop'
$installer=Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString()+'.exe')
try {
    Invoke-WebRequest -UseBasicParsing https://aka.ms/vs/17/release/vc_redist.x64.exe -OutFile $installer
    $sig=Get-AuthenticodeSignature -LiteralPath $installer
    if ($sig.Status -ne 'Valid' -or $sig.SignerCertificate.Subject -notmatch 'CN=Microsoft Corporation,') {
        throw 'Invalid Microsoft runtime signature'
    }
    $p=Start-Process -FilePath $installer -ArgumentList '/install','/passive','/norestart' -Wait -PassThru
    if ($p.ExitCode -notin 0,3010) { throw ('Microsoft runtime setup failed '+$p.ExitCode) }
} finally {
    Remove-Item -LiteralPath $installer -Force -ErrorAction SilentlyContinue
}
