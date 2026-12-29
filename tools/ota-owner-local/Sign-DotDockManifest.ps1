param(
  [Parameter(Mandatory=$true)][string]$ManifestBody,
  [Parameter(Mandatory=$true)][string]$SignedApp,
  [Parameter(Mandatory=$true)][string]$SignatureOut,
  [Parameter(Mandatory=$true)][string]$ExpectedFeed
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
$keyPath=Join-Path $root 'ota-manifest-rsa3072.pkcs8.dpapi'
$public=Join-Path $root 'ota-manifest-public.pem'
if(Test-Path -LiteralPath $SignatureOut){throw 'Refusing to replace an existing detached signature'}
[byte[]]$manifest=[IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $ManifestBody))
if($manifest.Length -lt 120 -or $manifest.Length -gt 1000 -or ($manifest | Where-Object {$_ -gt 127})){throw 'Noncanonical manifest bytes'}
$canonical=[Text.Encoding]::ASCII.GetString($manifest)
if($ExpectedFeed -cnotmatch '\A[A-Za-z0-9._-]+/[A-Za-z0-9._-]+\z'){throw 'ExpectedFeed must be the exact owner/repository'}
$feed=[regex]::Escape($ExpectedFeed)
$match=[regex]::Match($canonical,'\ADOTDOCK-OTA-1\nboard=lcdwiki_es3c35p\nfeed='+$feed+'\nsequence=([1-9][0-9]*)\nversion=dd\1-[0-9]+\.[0-9]+\.[0-9]+\nsize=([1-9][0-9]*)\nsha256=([a-f0-9]{64})\n\z')
if(-not $match.Success){throw 'Manifest does not meet the exact board, feed and canonical format'}
$app=Get-Item -LiteralPath $SignedApp
if($app.Length -ne [long]$match.Groups[2].Value -or $app.Length -gt 0x480000){throw 'Manifest image size mismatch'}
if((Get-FileHash -LiteralPath $app.FullName -Algorithm SHA256).Hash.ToLowerInvariant() -cne $match.Groups[3].Value){throw 'Manifest image digest mismatch'}
# The release packer's stronger generic firmware checks must also pass. A
# signed owner-specific bootstrap must never be published in the public feed.
[byte[]]$image=[IO.File]::ReadAllBytes($app.FullName)
$ascii=[Text.Encoding]::ASCII.GetString($image)
if($ascii -match '[a-z0-9-]+\.chatgpt\.site' -or $ascii.Contains('-----BEGIN PRIVATE KEY-----') -or $ascii.Contains('-----BEGIN RSA PRIVATE KEY-----')){throw 'Possible owner-specific origin or private material in image'}
[byte[]]$raw=$null
$rsa=$null
$verify=$null
try {
 $raw=[Security.Cryptography.ProtectedData]::Unprotect([IO.File]::ReadAllBytes($keyPath),$null,[Security.Cryptography.DataProtectionScope]::CurrentUser)
 $rsa=[DotDockOtaKeyHelpers]::ImportPrivate($raw)
 $verify=[DotDockOtaKeyHelpers]::ImportPublic([IO.File]::ReadAllText($public))
 $hash=[Security.Cryptography.HashAlgorithmName]::SHA256;$padding=[Security.Cryptography.RSASignaturePadding]::Pkcs1
 [byte[]]$signature=$rsa.SignData($manifest,$hash,$padding)
 if($signature.Length -ne 384 -or -not $verify.VerifyData($manifest,$signature,$hash,$padding)){throw 'Signature verification failed'}
 [IO.File]::WriteAllBytes($SignatureOut,$signature)
 'Verified detached RSA-3072 manifest signature saved.'
}finally{
 if($raw){[Array]::Clear($raw,0,$raw.Length)}
 if($rsa){$rsa.Dispose()};if($verify){$verify.Dispose()}
}
