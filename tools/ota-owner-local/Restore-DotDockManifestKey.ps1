param(
  [Parameter(Mandatory=$true)][string]$Archive
)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Security.Cryptography.ProtectedData
Add-Type -TypeDefinition @'
using System;
using System.Security.Cryptography;
public static class DotDockOtaKeyHelpers {
 public static RSA ImportPrivate(byte[] pkcs8) {
  var rsa=RSA.Create();
  try { rsa.ImportPkcs8PrivateKey(pkcs8,out int n); if(n!=pkcs8.Length||rsa.KeySize!=3072) throw new CryptographicException("Invalid OTA key"); return rsa; }
  catch { rsa.Dispose(); throw; }
 }
 public static RSA ImportPublic(string pem) {
  var rsa=RSA.Create();
  try { rsa.ImportFromPem(pem); if(rsa.KeySize!=3072) throw new CryptographicException("Invalid OTA public key"); return rsa; }
  catch { rsa.Dispose(); throw; }
 }
}
'@
$root=Join-Path $env:USERPROFILE '.dotdock-local-security\owner-keys'
$private=Join-Path $root 'ota-manifest-rsa3072.pkcs8.dpapi'
$pub=Join-Path $root 'ota-manifest-public.pem'
if((Test-Path -LiteralPath $private) -or (Test-Path -LiteralPath $pub)){throw 'Refusing to replace an existing manifest key'}
if(-not (Test-Path -LiteralPath $root)){throw 'Initialize the independently secured owner key vault first'}
$inputCode=Read-Host -AsSecureString 'Enter your existing DotDock 64-character recovery code'
$ptr=[Runtime.InteropServices.Marshal]::SecureStringToBSTR($inputCode)
[byte[]]$code=$null;[byte[]]$plain=$null
$rsa=$null
try {
 $hex=[Runtime.InteropServices.Marshal]::PtrToStringBSTR($ptr)
 if($hex -notmatch '\A[0-9a-fA-F]{64}\z'){throw 'Recovery code format invalid'}
 $code=[Convert]::FromHexString($hex)
 [byte[]]$b=[IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Archive))
 if($b.Length -lt 1000 -or $b.Length -gt 10000 -or [Text.Encoding]::ASCII.GetString($b,0,8) -cne 'DDMANV1!'){throw 'Wrong manifest recovery archive'}
 $plain=New-Object byte[] ($b.Length-36)
 $aes=[Security.Cryptography.AesGcm]::new($code,16)
 try{$aes.Decrypt([byte[]]$b[8..19],[byte[]]$b[36..($b.Length-1)],[byte[]]$b[20..35],$plain,[byte[]]$b[0..7])}finally{$aes.Dispose()}
 $rsa=[DotDockOtaKeyHelpers]::ImportPrivate($plain)
 [IO.File]::WriteAllBytes($private,[Security.Cryptography.ProtectedData]::Protect($plain,$null,[Security.Cryptography.DataProtectionScope]::CurrentUser))
 [IO.File]::WriteAllText($pub,$rsa.ExportSubjectPublicKeyInfoPem()+[Environment]::NewLine,[Text.Encoding]::ASCII)
 'Restored owner-local manifest signing key.'
}finally{
 [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($ptr)
 foreach($arr in @($code,$plain)){if($arr -is [byte[]]){[Array]::Clear($arr,0,$arr.Length)}}
 if($rsa){$rsa.Dispose()}
}
