# Code signing. Pass -Thumbprint for a real certificate; otherwise a self-signed one is created/reused (local trust only).
param([Parameter(Mandatory)][string]$File, [string]$Thumbprint, [switch]$Timestamp)
if ($Thumbprint) {
    $cert = Get-ChildItem Cert:\CurrentUser\My, Cert:\LocalMachine\My -ErrorAction SilentlyContinue | Where-Object Thumbprint -eq $Thumbprint | Select-Object -First 1
} else {
    $cert = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert | Where-Object Subject -eq 'CN=SET-logo_x64' | Select-Object -First 1
    if (-not $cert) { $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject 'CN=SET-logo_x64' -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears(5) }
}
if (-not $cert) { Write-Error 'Signing certificate not found'; exit 1 }
$a = @{ FilePath = $File; Certificate = $cert; HashAlgorithm = 'SHA256' }
if ($Timestamp) { $a.TimestampServer = 'http://timestamp.digicert.com' }
$r = Set-AuthenticodeSignature @a
"Signature: $($r.Status)  Cert: $($cert.Subject)"
if (-not $r.SignerCertificate) { exit 1 }
